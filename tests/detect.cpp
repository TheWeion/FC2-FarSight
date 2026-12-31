// Who sees the goggles, and how our light shares the flashlight's channel. Built for Windows with src/detect.cpp
// it also runs the engine's own sight code from the Steam build's Dunia.dll: detect.exe <Dunia.dll> [overhaul]
#include "detect_model.h"

#ifdef _WIN32
#include "detect.h"
#include "engine.h"

#include <windows.h>

#include <cstring>
#include <vector>
#endif

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <string>

using namespace NightVision;
using Detect::Channel;
using Detect::Glows;

namespace {
    constexpr float kRadians = 3.14159265f / 180.0f;

    // The player at the origin looking along +Y; the soldier `metres` away, `off` degrees round from where
    // the player looks, turned `turned` degrees from facing him.
    bool Seen(const Emission& emission, float metres, float off = 0, float turned = 0, float night = 1) {
        const float head[3] = {0, 0, 1.7f}, facing[3] = {0, 1, 0};
        const float eye[3] = {metres * std::sin(off * kRadians), metres * std::cos(off * kRadians), 1.7f};
        const float back = (off + 180 + turned) * kRadians;
        const float view[3] = {std::sin(back), std::cos(back), 0};
        return Glows(emission, night, head, facing, eye, view);
    }

    // Combat Overhaul's side of the channel: the last message it had.
    struct Overhaul {
        bool lit = false;
        std::string from = "none";
    };

    // One soldier's look with our glow before him; the flashlight may send `during` it (-1 for nothing).
    // Returns whose lamp the look was made by.
    std::string Look(Channel& channel, Overhaul& overhaul, int during = -1) {
        if (channel.Light()) {
            overhaul = {true, "ours"};
        }
        const std::string had = overhaul.lit ? overhaul.from : "none";
        if (during >= 0) {
            channel.Heard(during != 0);
            overhaul = {during != 0, "flashlight"};
        }
        if (channel.Dark()) {
            overhaul = {false, "ours"};
        }
        return had;
    }
}

#ifdef _WIN32
// The hook on the engine's real CSensorySystem::AdjustFOV, given a soldier, the player and their surroundings.
namespace {
    uint8_t* g_base = nullptr;
    FCSE_MessageFn g_plugin = nullptr;
    bool g_overhaul = false;
    std::vector<Detect::Beam> g_sent; // ours, as Combat Overhaul hears them
    float g_focusAtMessage = 0;
    std::vector<std::string> g_log;

    void Jump(uint8_t* from, const void* to) {
        DWORD was;
        assert(VirtualProtect(from, 5, PAGE_EXECUTE_READWRITE, &was));
        from[0] = 0xE9;
        const int32_t offset = static_cast<int32_t>(static_cast<const uint8_t*>(to) - from - 5);
        std::memcpy(from + 1, &offset, 4);
    }
    uintptr_t ResolveFrom(FCSE_GameBuild, uint32_t rva) { return reinterpret_cast<uintptr_t>(g_base + rva); }
    // As FCSE does: the displaced start of the function, then a jump to the rest. AdjustFOV's is six bytes.
    bool HookFn(void* target, void* detour, void** original) {
        auto* from = static_cast<uint8_t*>(target);
        const uint8_t start[] = {0x83, 0xEC, 0x14, 0x55, 0x8B, 0xE9};
        assert(from == g_base + 0xA01C60 && std::memcmp(from, start, sizeof(start)) == 0);
        auto* moved = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT, PAGE_EXECUTE_READWRITE));
        std::memcpy(moved, start, sizeof(start));
        Jump(moved + sizeof(start), from + sizeof(start));
        *original = moved;
        Jump(from, detour);
        return true;
    }
    void LogFn(const char* line) {
        std::printf("  log: %s\n", line);
        g_log.push_back(line);
    }
    bool ListenFn(const char*, FCSE_MessageFn onMessage, void*) {
        g_plugin = onMessage;
        return true;
    }

    alignas(16) uint8_t g_soldier[0xA00], g_player[0xA00], g_senses[0x300], g_context[0x60], g_cones[0x40];
    alignas(16) uint8_t g_clock[0x40], g_environment[0x500], g_terminal[0x10], g_implementation[0x100];
    alignas(16) uint8_t g_proxy[0x10], g_entity[0x80], g_camera[0x80], g_entry[0x60];
    uint32_t g_hierarchy[8] = {0, 6, 0, 0, 0, 0, 0, 0xCAFE}, g_animal[8] = {0, 6, 0, 0, 0, 0, 0, 0xBEA5};
    void* g_soldierTable[64];
    void* g_playerTable[64];

    uint32_t SendFn(const char*, const void* data, size_t size) {
        g_plugin("NightVision", data, size, nullptr);
        if (g_overhaul && size == sizeof(Detect::Beam)) {
            g_sent.push_back(*static_cast<const Detect::Beam*>(data));
            g_focusAtMessage = Field<float>(g_cones, 0x08);
        }
        return g_overhaul ? 2 : 1;
    }

    const void* __fastcall Hierarchy(const uint8_t* agent) { return Field<const void*>(agent, 0x9F0); }
    bool __fastcall Yes(const void*) { return true; }
    bool __fastcall No(const void*) { return false; }
    bool __cdecl NotDriving(void*) { return false; }
    uint8_t* __cdecl Terminal() { return g_terminal; }
    uint8_t* __fastcall Camera(void*) { return g_camera; }
    bool __fastcall Knowledge(void*, void*, const uint32_t* id, uint8_t** entry) {
        assert(*id == 7);
        *entry = g_entry;
        return true;
    }

    // One vision update of the soldier's, and the focus cone's length the engine then gave him.
    float Look() {
        const float authored[] = {60, 90, 60, 90};
        std::memcpy(g_cones + 0x08, authored, sizeof(authored));
        std::memcpy(g_cones + 0x1C, authored, sizeof(authored));
        const auto night = reinterpret_cast<float(__fastcall*)(void*)>(g_base + 0xA01200);
        const auto adjust = reinterpret_cast<void(__fastcall*)(void*, void*, void*, void*, void*, float)>(g_base + 0xA01C60);
        uint8_t visual[0x10] = {};
        Field<void*>(visual, 0x04) = Field<void*>(visual, 0x08) = g_player;
        adjust(g_senses, nullptr, g_player, visual, g_context, night(g_senses));
        return Field<float>(g_cones, 0x08);
    }

    void RunEngine(const char* dll) {
        g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(dll, nullptr, DONT_RESOLVE_DLL_REFERENCES));
        assert(g_base != nullptr);
        static FCSE_PluginAPI api = {};
        api.apiVersion = FCSE_API_VERSION;
        api.Log = &LogFn;
        api.ResolveFrom = &ResolveFrom;
        api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; };
        api.Hook = &HookFn;
        api.Listen = &ListenFn;
        api.Send = &SendFn;
        assert(FCSE::Bind(&api));

        Jump(g_base + 0x9603D0, reinterpret_cast<void*>(&No)); // aims a sniper rifle
        Jump(g_base + 0x0E7410, reinterpret_cast<void*>(&NotDriving));
        Jump(g_base + 0x831870, reinterpret_cast<void*>(&Terminal));
        Jump(g_base + 0x57C1B0, reinterpret_cast<void*>(&Camera));
        Jump(g_base + 0x504CE0, reinterpret_cast<void*>(&Camera));
        Jump(g_base + 0xA235C0, reinterpret_cast<void*>(&Knowledge));
        Field<void*>(g_base, 0x1606360) = g_clock;
        Field<void*>(g_base, 0xFE4174) = g_environment;
        Field<double>(g_clock, 0x30) = 1000;
        // Dawn from 5 to 6, dusk from 18 to 19.
        Field<float>(g_environment, 0x4DC) = 5;
        Field<float>(g_environment, 0x4E0) = 6;
        Field<float>(g_environment, 0x4E4) = 18;
        Field<float>(g_environment, 0x4E8) = 19;
        Field<float>(g_environment, 0x260) = 1;

        g_soldierTable[1] = g_playerTable[1] = reinterpret_cast<void*>(&Hierarchy);
        g_soldierTable[47] = reinterpret_cast<void*>(&No);
        g_playerTable[47] = reinterpret_cast<void*>(&Yes);
        Field<void*>(g_soldier, 0) = g_soldierTable;
        Field<void*>(g_player, 0) = g_playerTable;
        Field<void*>(g_soldier, 0x9F0) = Field<void*>(g_player, 0x9F0) = g_hierarchy;
        Field<uint32_t>(g_soldier, 0x0C) = 5;
        Field<uint32_t>(g_player, 0x0C) = 7;
        Field<float>(g_soldier, 0x868) = 0.3f;
        Field<uint32_t>(g_soldier, 0x26C) = 1;
        Field<void*>(g_senses, 0x10) = g_soldier;
        Field<float>(g_senses, 0x40) = 0.5f;
        // He stands 20 m ahead of the player, facing him.
        Field<void*>(g_context, 0x04) = g_cones;
        Field<float>(g_context, 0x14) = 20;
        Field<float>(g_context, 0x18) = 1.7f;
        Field<float>(g_context, 0x2C) = -1;
        Field<void*>(g_terminal, 0x04) = g_implementation;
        Field<void*>(g_implementation, 0x08) = g_proxy;
        Field<void*>(g_proxy, 0x0C) = g_entity;
        Field<float>(g_camera, 0x0C) = -3; // held behind him, as Third Person does
        Field<float>(g_camera, 0x10) = 1.7f;
        Field<float>(g_camera, 0x4C) = 1;

        assert(Look() == 30); // the game's own night
        assert(Detect::Install());
        assert(Look() == 30);
        const Emission& gen1 = SpecOf(Device::Gen1).emission;
        Detect::Update(gen1);
        const float glow = g_overhaul ? 30.0f : 60.0f; // Combat Overhaul's sight is its own: only the lamp tells it
        const size_t messages = g_overhaul ? 2 : 0;
        assert(Look() == glow && g_sent.size() == messages);
        if (g_overhaul) {
            // Lit before the engine's code ran, dark again after it.
            assert(g_sent[0].lit == 1 && g_sent[0].range == 0 && g_sent[0].position[1] == 0 && g_sent[1].lit == 0);
            assert(g_focusAtMessage == 30);
        }
        // He has made nothing of it yet; then he does, and it is said once.
        assert(g_log.empty());
        Field<float>(g_entry, 0x44) = 0.4f;
        Look();
        Look();
        assert(g_log.size() == 1);

        // Nothing for generation 2 at 20 m, for thermal, by day, behind his back, or for an animal.
        g_sent.clear();
        Detect::Update(SpecOf(Device::Gen2).emission);
        assert(Look() == 30);
        Detect::Update(SpecOf(Device::ThermalHigh).emission);
        assert(Look() == 30);
        Detect::Update(gen1);
        Field<float>(g_environment, 0x260) = 12;
        assert(Look() == 60);
        Field<float>(g_environment, 0x260) = 1;
        Field<float>(g_context, 0x2C) = 1;
        assert(Look() == 30);
        Field<float>(g_context, 0x2C) = -1;
        Field<void*>(g_soldier, 0x9F0) = g_animal;
        assert(Look() == 30);
        Field<void*>(g_soldier, 0x9F0) = g_hierarchy;
        assert(g_sent.empty());

        // The player's flashlight on: we send nothing. Off again: we do.
        Detect::Beam torch = {1, 1, {}, {}, 25, 0.8f};
        g_plugin("Flashlight", &torch, sizeof(torch), nullptr);
        assert(Look() == glow && g_sent.empty());
        // It is the more to the goggles the darker it is.
        for (const auto& [time, share] : {std::pair{1.0f, 1.0f}, {5.25f, 0.75f}, {12.0f, 0.0f}, {18.5f, 0.5f}, {23.0f, 1.0f}}) {
            Field<float>(g_environment, 0x260) = time;
            assert(Detect::Torch() == share);
        }
        Field<float>(g_environment, 0x260) = 1;
        torch.lit = 0;
        g_plugin("Flashlight", &torch, sizeof(torch), nullptr);
        assert(Look() == glow && g_sent.size() == messages && Detect::Torch() == 0.0f);
        g_sent.clear();
        Detect::Unload();
        assert(Look() == 30 && g_sent.empty());
        std::printf("detect: the engine's sight, %s Combat Overhaul: ok\n", g_overhaul ? "with" : "without");
    }
}
#endif

int main([[maybe_unused]] int argc, [[maybe_unused]] char** argv) {
    // Night, from the engine's own term: 1 by day, 0.5 at full night with the shipped loss of 0.5.
    assert(Detect::Night(1.0f, 0.5f) == 0.0f && Detect::Night(0.5f, 0.5f) == 1.0f);
    assert(Detect::Night(0.75f, 0.5f) == 0.5f && Detect::Night(1.0f, 0.0f) == 0.0f);

    int glowing = 0;
    for (const Spec& spec : kSpecs) {
        const Emission& e = spec.emission;
        const float reach = std::max(e.illuminator, e.eyeGlow);
        if (reach == 0.0f) {
            // Thermal: nothing, however near and dark.
            assert(!Has(Mode::NightVision) || !(spec.modes & Has(Mode::NightVision)));
            assert(!Seen(e, 0.5f) && !Seen(e, 0.0f));
            continue;
        }
        glowing++;
        // Its own distance and no farther, dead ahead.
        assert(Seen(e, reach * 0.99f) && !Seen(e, reach * 1.01f));
        // Half a night, half as far; by day not at all.
        assert(Seen(e, reach * 0.49f, 0, 0, 0.5f) && !Seen(e, reach * 0.51f, 0, 0, 0.5f));
        assert(!Seen(e, 0.5f, 0, 0, 0.0f));
        // The eyes' glow shows within 60 degrees either side of the face, never from behind.
        const float close = e.eyeGlow * 0.9f;
        assert(Seen(e, close, 59) && Seen(e, close, -59) && !Seen(e, close, 61) && !Seen(e, close, 180));
        // The lamp only inside its cone, past where the eyes show.
        if (e.illuminator > e.eyeGlow) {
            const float away = (e.illuminator + e.eyeGlow) / 2, half = e.illuminatorCone / 2 / kRadians;
            assert(Seen(e, away, half - 1) && Seen(e, away, 1 - half) && !Seen(e, away, half + 1));
        }
        // A soldier facing away sees nothing; at the edge of his sight he does.
        assert(!Seen(e, close, 0, 180) && !Seen(e, close, 0, 91) && Seen(e, close, 0, 89));
    }
    assert(glowing == 5);

    // Overhead of a player looking level: outside the lamp's cone and the face's.
    const float head[3] = {0, 0, 1.7f}, facing[3] = {0, 1, 0}, above[3] = {0, 0.1f, 4.7f}, down[3] = {0, 0, -1};
    assert(!Glows(SpecOf(Device::Gen1).emission, 1.0f, head, facing, above, down));

    // The channel, flashlight off: ours is lit for the look alone, and the channel left dark.
    Channel c;
    Overhaul o;
    assert(Look(c, o) == "ours" && !o.lit && Look(c, o) == "ours" && !o.lit);
    // The flashlight on, before, between and after looks: his lamp, and never put out by us.
    c.Heard(true);
    o = {true, "flashlight"};
    assert(Look(c, o) == "flashlight" && o.lit && o.from == "flashlight" && Look(c, o) == "flashlight" && o.lit);
    c.Heard(false);
    o = {false, "flashlight"};
    assert(Look(c, o) == "ours" && !o.lit);
    // Every message the flashlight can send in the middle of a look, from either state.
    for (const bool before : {false, true}) {
        for (const int during : {0, 1}) {
            c = {};
            c.Heard(before);
            o = {before, "flashlight"};
            assert(Look(c, o, during) == (before ? "flashlight" : "ours"));
            assert(o.lit == (during != 0) && c.flashlight == o.lit);
            // And the look after agrees with where that left him.
            assert(Look(c, o) == (during ? "flashlight" : "ours") && o.lit == (during != 0));
        }
    }
    std::puts("detect: ok");
#ifdef _WIN32
    assert(argc >= 2);
    g_overhaul = argc > 2;
    RunEngine(argv[1]);
#endif
}
