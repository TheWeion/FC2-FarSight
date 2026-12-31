// Soldiers seeing the goggles. The engine works out each soldier's sight of each target in turn; a hook there
// gives this one look, at a player whose glow this soldier can see, the light of day. See docs/detection.md.
#include "detect.h"

#include "detect_model.h"
#include "engine.h"
#include "player.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace NightVision::Detect {
namespace {
    // CSensorySystem::AdjustFOV(target agent, visual target, context, night term), __thiscall: sets a soldier's
    // cones for one target, once each vision update. The term, 1 by day, is what darkness leaves of his sight.
    using AdjustFn = void(__fastcall*)(uint8_t* senses, void* unused, uint8_t* target, void* visual,
                                       uint8_t* context, float sight);
    FCSE::Relocation<AdjustFn> g_adjust{FCSE::Uplay(0x00A01C60)};
    AdjustFn g_original = nullptr;
    // CSensorySystemKB::GetKBEntryForEntity: what a soldier knows of a target.
    using KnowledgeFn = bool(__fastcall*)(void* knowledge, void* unused, const uint32_t* id, uint8_t** entry);
    FCSE::Relocation<KnowledgeFn> g_knowledge{FCSE::Uplay(0x00A235C0)};
    constexpr ptrdiff_t kEntityPosition = 0x60;
    constexpr ptrdiff_t kCameraPosition = 0x08;
    constexpr ptrdiff_t kCameraFront = 0x48;

    constexpr ptrdiff_t kSensesOwner = 0x10;
    constexpr ptrdiff_t kSensesKnowledge = 0x24;
    constexpr ptrdiff_t kSensesNightLoss = 0x40;
    // The context's target is still the last one's here; its eye and view are this soldier's.
    // The environment's clock, and when dawn and dusk begin, each followed by when it ends, all in seconds from midnight.
    FCSE::Relocation<uint8_t**> g_environment{FCSE::Uplay(0x00FE4174)};
    constexpr ptrdiff_t kTime = 0x260, kDawn = 0x4DC, kDusk = 0x4E4;
    constexpr ptrdiff_t kContextEye = 0x10;
    constexpr ptrdiff_t kContextView = 0x28;
    constexpr ptrdiff_t kAgentId = 0x0C;
    constexpr ptrdiff_t kAgentFuzzy = 0x868; // the visibility from which he notices
    constexpr ptrdiff_t kEntryVisibility = 0x44;
    // Virtuals of an agent: its class hierarchy, and whether it is a player.
    constexpr ptrdiff_t kHierarchySlot = 0x04;
    constexpr ptrdiff_t kIsAPlayerSlot = 0xBC;

    constexpr char kChannel[] = "flashlight.beam";
    constexpr uint32_t kBeamVersion = 1;

    struct Glow {
        Emission emission;
        float head[3];
        float facing[3];
    };
    std::mutex g_lock; // over g_glow, g_channel and g_seen; never held while calling out
    // Soldiers may be updated on several threads, and Combat Overhaul keeps one lamp for all: held through each look
    // at the player while it models sight, so that no other soldier's falls while the lamp is lit for this one.
    std::recursive_mutex g_look;
    Glow g_glow = {};
    Channel g_channel;
    // The soldiers with the glow before them now, and those already logged as having noticed it.
    enum class Seen : uint8_t { Before, Logged };
    std::unordered_map<uint32_t, Seen> g_seen;
    std::atomic<bool> g_on{false};
    std::atomic<bool> g_heard{false}; // whether a mod that models sight by the channel is there
    thread_local bool t_sending = false;

    void OnBeam(const char*, const void* data, size_t size, void*) {
        Beam beam;
        if (t_sending || size != sizeof(beam)) {
            return;
        }
        std::memcpy(&beam, data, sizeof(beam));
        if (beam.version == kBeamVersion) {
            const std::lock_guard lock(g_lock);
            g_channel.Heard(beam.lit != 0);
        }
    }

    uint32_t Send(const void* data, size_t size) {
        t_sending = true;
        const uint32_t listeners = FCSE::ApiPointer()->Send(kChannel, data, size);
        t_sending = false;
        return listeners;
    }

    template <class T>
    T Call(const uint8_t* object, ptrdiff_t slot) {
        return Field<T(__fastcall*)(const void*, void*)>(Field<void*>(object, 0), slot)(object, nullptr);
    }

    // The class at depth six of an agent's hierarchy: CPawnAgent's, which no animal has. 0 for none.
    uint32_t PawnClass(const uint8_t* agent) {
        const auto* hierarchy = Call<const uint8_t*>(agent, kHierarchySlot);
        return Field<uint32_t>(hierarchy, 0x04) > 5 ? Field<uint32_t>(hierarchy, 0x1C) : 0;
    }

    // Whether this look at the player is a soldier's with the glow before him.
    bool Sees(const Glow& glow, const uint8_t* senses, const uint8_t* target, const uint8_t* context, float sight) {
        if (!Glows(glow.emission, Night(sight, Field<float>(senses, kSensesNightLoss)), glow.head, glow.facing,
                   &Field<float>(context, kContextEye), &Field<float>(context, kContextView))) {
            return false;
        }
        const auto* soldier = Field<const uint8_t*>(senses, kSensesOwner);
        const uint32_t pawn = PawnClass(soldier);
        return pawn != 0 && pawn == PawnClass(target);
    }

    // Logs the first time a soldier notices the player by the glow: what he made of him at his last look,
    // which had it too.
    void Note(const Glow& glow, uint8_t* senses, const uint8_t* target, const uint8_t* context, bool sees) {
        const auto* soldier = Field<const uint8_t*>(senses, kSensesOwner);
        const uint32_t id = Field<uint32_t>(soldier, kAgentId);
        {
            const std::lock_guard lock(g_lock);
            const auto found = g_seen.find(id);
            if (!sees) {
                if (found != g_seen.end() && found->second == Seen::Before) {
                    g_seen.erase(found);
                }
                return;
            }
            if (found == g_seen.end()) {
                g_seen.emplace(id, Seen::Before);
                return;
            }
            if (found->second == Seen::Logged) {
                return;
            }
        }
        uint8_t* entry = nullptr;
        if (!g_knowledge(Field<void*>(senses, kSensesKnowledge), nullptr, &Field<uint32_t>(target, kAgentId), &entry) ||
            entry == nullptr || Field<float>(entry, kEntryVisibility) < Field<float>(soldier, kAgentFuzzy)) {
            return;
        }
        const float* eye = &Field<float>(context, kContextEye);
        FCSE::Logf("detection: soldier %08X notices the player, his goggles' light in view, from %.1f m (%s)", id,
                   std::hypot(eye[0] - glow.head[0], eye[1] - glow.head[1], eye[2] - glow.head[2]),
                   g_heard ? "by Combat Overhaul's sight" : "by the game's own sight");
        const std::lock_guard lock(g_lock);
        g_seen[id] = Seen::Logged;
    }

    void __fastcall AdjustDetour(uint8_t* senses, void* unused, uint8_t* target, void* visual, uint8_t* context,
                                 float sight) {
        if (!g_on || !Call<bool>(target, kIsAPlayerSlot)) {
            g_original(senses, unused, target, visual, context, sight);
            return;
        }
        std::unique_lock look(g_look, std::defer_lock);
        if (g_heard) {
            look.lock();
        }
        Glow glow;
        {
            const std::lock_guard lock(g_lock);
            glow = g_glow;
        }
        const bool sees = Sees(glow, senses, target, context, sight);
        Note(glow, senses, target, context, sees);
        if (!sees) {
            g_original(senses, unused, target, visual, context, sight);
            return;
        }
        if (!g_heard) {
            // What the engine itself does for three seconds after a muzzle flash.
            g_original(senses, unused, target, visual, context, 1.0f);
            return;
        }
        // Combat Overhaul reads the lamp inside this call, so it is lit for this soldier's look alone. No
        // range: seen, but shining on no one.
        Beam beam = {kBeamVersion, 1, {}, {}, 0.0f, 0.0f};
        std::memcpy(beam.position, glow.head, sizeof(beam.position));
        std::memcpy(beam.direction, glow.facing, sizeof(beam.direction));
        const auto ask = [](bool (Channel::*what)()) {
            const std::lock_guard lock(g_lock);
            return (g_channel.*what)();
        };
        if (ask(&Channel::Light)) {
            Send(&beam, sizeof(beam));
        }
        g_original(senses, unused, target, visual, context, sight);
        if (ask(&Channel::Dark)) {
            beam = {kBeamVersion, 0, {}, {}, 0.0f, 0.0f};
            Send(&beam, sizeof(beam));
        }
    }

    // Where the player's head is and the way it looks; false outside a session.
    bool Pose(Glow& glow) {
        const uint8_t *entity = Player::Entity(), *view = Player::SceneCamera();
        if (view == nullptr) {
            return false;
        }
        // The camera's height but the body's place: Third Person holds the camera behind him.
        glow.head[0] = Field<float>(entity, kEntityPosition);
        glow.head[1] = Field<float>(entity, kEntityPosition + 4);
        glow.head[2] = Field<float>(view, kCameraPosition + 8);
        std::memcpy(glow.facing, view + kCameraFront, sizeof(glow.facing));
        return true;
    }
}

bool Install() {
    FCSE::ApiPointer()->Listen(kChannel, &OnBeam, nullptr);
    if (!g_knowledge || !Player::g_terminal || !Player::g_activeCamera || !Player::g_sceneCamera || !Hook(g_adjust, &AdjustDetour, &g_original)) {
        FCSE::Logf("detection: the soldiers' sight was not found in this build, so night vision gives no one away");
        return false;
    }
    return true;
}

void Update(const Emission& emission) {
    if (g_original == nullptr) {
        return;
    }
    // The first frame, when every plugin has loaded: an empty message, which no listener takes for a beam,
    // counts them. Ours is one.
    static const uint32_t listeners = Send("", 0);
    g_heard = listeners > 1;
    Glow glow = {emission, {}, {}};
    const bool on = (emission.illuminator > 0.0f || emission.eyeGlow > 0.0f) && Pose(glow);
    if (on) {
        const std::lock_guard lock(g_lock);
        g_glow = glow;
    }
    g_on = on;
}

void Unload() {
    g_on = false;
    const std::lock_guard lock(g_lock);
    g_seen.clear();
}

float Torch() {
    {
        const std::lock_guard lock(g_lock);
        if (!g_channel.flashlight) {
            return 0.0f;
        }
    }
    const uint8_t* environment = g_environment ? *g_environment.get() : nullptr;
    if (environment == nullptr) {
        return 0.0f;
    }
    const auto since = [&](ptrdiff_t begins) {
        const float from = Field<float>(environment, begins), to = Field<float>(environment, begins + 4);
        return std::clamp((Field<float>(environment, kTime) - from) / (std::max)(to - from, 0.01f), 0.0f, 1.0f);
    };
    return 1.0f - since(kDawn) + since(kDusk);
}

}
