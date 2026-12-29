// What the player carries is a ledger on the player's own entity, so every save has its own. Each frame it is
// settled against the wallet's list of what was bought and Inventory Overhaul's Items. A dropped pair is a
// pickup entity made from an archetype of the layer (tools/make_layer.py), which the engine saves.
#include "gear.h"

#include "engine.h"
#include "ledger.h"

#include <cmath>
#include <cstring>
#include <iterator>
#include <optional>
#include <utility>

namespace NightVision::Gear {

namespace {
    constexpr const char* kLedgerKey = "NightVision.Gear";
    constexpr const char* kItemsKey = "InventoryOverhaul.Items";
    // On a pickup: which device it is, from its archetype, and whether it has been taken.
    constexpr const char* kDeviceKey = "NightVision.Device";
    constexpr const char* kTakenKey = "NightVision.Taken";

    // By Device: the archetypes tools/make_layer.py writes.
    constexpr const char* kArchetypes[] = {
        "OA_MissionPickups.MissionPickups.NightVision_pnv57e",     "OA_MissionPickups.MissionPickups.NightVision_pvs5",
        "OA_MissionPickups.MissionPickups.NightVision_pvs7",       "OA_MissionPickups.MissionPickups.NightVision_pvs15",
        "OA_MissionPickups.MissionPickups.NightVision_thermal160", "OA_MissionPickups.MissionPickups.NightVision_thermal320",
        "OA_MissionPickups.MissionPickups.NightVision_psq20"};
    static_assert(std::size(kArchetypes) == kDevices);

    struct Vec3 {
        float x, y, z;
    };

    // The engine's std::string: inline while the capacity is under 16.
    struct EngineString {
        void* allocator;
        union {
            char inlined[16];
            const char* text;
        };
        uint32_t length;
        uint32_t capacity;

        std::string_view View() const { return {capacity < sizeof inlined ? inlined : text, length}; }
    };
    static_assert(sizeof(EngineString) == 0x1C);

    // The local player's terminal; the entity is behind +4, +8 and the proxy's +0xC.
    FCSE::Relocation<uint8_t*(__cdecl*)()> g_terminal{FCSE::Uplay(0x00831870)};

    // CEntity: waiting for its pending job, which comes before any use of it, a component by class, placing it.
    FCSE::Relocation<void(__fastcall*)(void*)> g_lock{FCSE::Uplay(0x004DD4F0)};
    FCSE::Relocation<uint8_t*(__fastcall*)(void*, void*, const uint32_t*)> g_component{FCSE::Uplay(0x004E2CC0)};
    FCSE::Relocation<void(__fastcall*)(void*, void*, float, float, float)> g_setPlace{FCSE::Uplay(0x004E01B0)};
    FCSE::Relocation<void(__fastcall*)(void*, void*, float, float, float)> g_setAngles{FCSE::Uplay(0x004E01C0)};
    constexpr ptrdiff_t kAhead = 0x40;
    constexpr ptrdiff_t kPlace = 0x60;

    // A counted proxy of an entity: its count, its entity, and how the engine lets go of the last one.
    constexpr ptrdiff_t kReferences = 0x08;
    constexpr ptrdiff_t kEntity = 0x0C;
    FCSE::Relocation<void(__fastcall*)(void*)> g_destroyProxy{FCSE::Uplay(0x0029B7F0)};
    FCSE::Relocation<void(__cdecl*)(const void*)> g_free{FCSE::Uplay(0x00228AD0)};

    // CEntitySystem::SpawnEntityFromArchetype and CMissionComponent::DefaultLayer, as the game's Lua uses them.
    using SpawnFn = void(__fastcall*)(void*, void*, void**, const EngineString*, const uint32_t*);
    FCSE::Relocation<SpawnFn> g_spawn{FCSE::Uplay(0x004EAA80)};
    FCSE::Relocation<void**> g_entitySystem{FCSE::Uplay(0x01644E80)};
    FCSE::Relocation<void(__cdecl*)(uint32_t*)> g_defaultLayer{FCSE::Uplay(0x00580A60)};

    // CPhysWorld::RayCheck and its filter.
    struct Filter {
        void* vtable;
        uint32_t layers, group;
    };
    struct Hits {
        const Vec3* data;
        uint32_t size, capacity;
    };
    using RayFn = void(__fastcall*)(void*, void*, const Vec3*, const Vec3*, Hits*, const Filter*, const void*, uint32_t);
    FCSE::Relocation<RayFn> g_ray{FCSE::Uplay(0x0048DD30)};
    FCSE::Relocation<Filter*(__fastcall*)(Filter*, void*, uint32_t, uint32_t)> g_makeFilter{FCSE::Uplay(0x0048EC40)};
    FCSE::Relocation<void**> g_physics{FCSE::Uplay(0x01613D60)};
    constexpr uint32_t kSolid = 0x43B;          // what stops a wheel: the world and its objects, no characters
    constexpr uint32_t kClosestInWorld = 1 | 4;

    // The vehicle a pawn sits in, or null, and the hierarchy that holds CPawn's class id.
    FCSE::Relocation<void*(__cdecl*)(void*)> g_vehicle{FCSE::Uplay(0x000E7330)};
    FCSE::Relocation<const uint8_t*(__cdecl*)()> g_pawnClass{FCSE::Uplay(0x00040A80)};
    constexpr ptrdiff_t kPawnId = 0x14;

    // The wallet: the shop items bought, an array of names and how many.
    constexpr uint32_t kWalletClass = FCSE::Crc32("CEconomyComponent");
    constexpr ptrdiff_t kBoughtNames = 0x14;
    constexpr ptrdiff_t kBoughtCount = 0x18;

    // CPickup::Pick, which every pickup's own Pick runs; RET 8, and it lets go of the picker's proxy. Hooked here
    // and not at CPickupMissionItem's, where Inventory Overhaul looks for its bytes.
    using PickFn = char(__fastcall*)(void* pickup, void* unused, void* picker, uint32_t flag);
    FCSE::Relocation<PickFn> g_pick{FCSE::Uplay(0x00147900)};
    PickFn g_originalPick = nullptr;

    bool g_installed = false;
    bool g_canDrop = false;
    bool g_all = false;
    uint32_t g_carried = 0;
    bool g_modules[std::size(kModuleIds)] = {};

    const FCSE_EntityDataAPI& Data() { return *FCSE::ApiPointer()->EntityData; }

    void* EntityOf(const void* proxy) { return proxy != nullptr ? Field<void*>(proxy, kEntity) : nullptr; }

    void* Player() {
        const uint8_t* terminal = g_installed ? g_terminal() : nullptr;
        const void* implementation = terminal != nullptr ? Field<const void*>(terminal, 4) : nullptr;
        return implementation != nullptr ? EntityOf(Field<const void*>(implementation, 8)) : nullptr;
    }

    uint8_t* Component(void* entity, uint32_t type) {
        g_lock(entity);
        return g_component(entity, nullptr, &type);
    }

    EngineString* FindBought(uint8_t* wallet, std::string_view name) {
        auto* names = Field<EngineString*>(wallet, kBoughtNames);
        for (uint32_t i = 0; i < Field<uint32_t>(wallet, kBoughtCount); i++) {
            if (names[i].View() == name) {
                return names + i;
            }
        }
        return nullptr;
    }

    // Where a ray from `from` first meets something solid.
    std::optional<Vec3> Meet(const Vec3& from, const Vec3& along) {
        void* physics = *g_physics.get();
        if (physics == nullptr) {
            return std::nullopt;
        }
        Filter filter = {};
        g_makeFilter(&filter, nullptr, kSolid, 0);
        Hits hits = {};
        g_ray(physics, nullptr, &from, &along, &hits, &filter, nullptr, kClosestInWorld);
        const std::optional<Vec3> met = hits.size > 0 ? std::optional(hits.data[0]) : std::nullopt;
        // Bit 0 says the storage is not ours to free.
        if (hits.data != nullptr && (hits.capacity & 1) == 0) {
            g_free(hits.data);
        }
        return met;
    }

    // On the ground a step ahead, or at the feet when a wall or a drop is there.
    Vec3 Spot(const Vec3& feet, const Vec3& ahead) {
        constexpr float kStep = 0.6f, kWaist = 1.0f, kDown = 2.0f;
        const Vec3 waist{feet.x, feet.y, feet.z + kWaist};
        if (Meet(waist, {ahead.x * kStep, ahead.y * kStep, 0.0f})) {
            return feet;
        }
        return Meet({waist.x + ahead.x * kStep, waist.y + ahead.y * kStep, waist.z}, {0.0f, 0.0f, -kDown}).value_or(feet);
    }

    bool Spawn(Device device, void* player) {
        const char* name = kArchetypes[static_cast<size_t>(device)];
        void* system = *g_entitySystem.get();
        uint8_t* pawn = Component(player, Field<uint32_t>(g_pawnClass(), kPawnId));
        if (system == nullptr || pawn == nullptr || g_vehicle(pawn) != nullptr) {
            return false;
        }
        EngineString archetype = {};
        archetype.text = name;
        archetype.length = archetype.capacity = static_cast<uint32_t>(std::strlen(name));
        uint32_t layer = 0;
        g_defaultLayer(&layer);
        void* proxy = nullptr;
        g_spawn(system, nullptr, &proxy, &archetype, &layer);
        void* entity = EntityOf(proxy);
        if (entity != nullptr) {
            const Vec3 ahead = Field<Vec3>(player, kAhead);
            const Vec3 spot = Spot(Field<Vec3>(player, kPlace), ahead);
            g_lock(entity);
            g_setPlace(entity, nullptr, spot.x, spot.y, spot.z);
            g_lock(entity);
            g_setAngles(entity, nullptr, 0.0f, 0.0f, std::atan2(-ahead.x, ahead.y));
        } else {
            FCSE::Logf("gear: %s is not in the game's files, so nothing was dropped. Is the mod's layer installed?", name);
        }
        if (proxy != nullptr && --Field<int32_t>(proxy, kReferences) == 0) {
            g_destroyProxy(proxy);
            g_free(proxy);
        }
        return entity != nullptr;
    }

    struct Game final : Ledger::World {
        void* player;
        uint8_t* wallet;

        explicit Game(void* entity) : player(entity), wallet(Component(entity, kWalletClass)) {}

        bool Bought(Device device) override {
            return wallet != nullptr && FindBought(wallet, SpecOf(device).id) != nullptr;
        }
        // The last name takes its place. The engine writes its next one over the freed end without a look, and
        // a name this short holds no memory of its own.
        bool Unbuy(Device device) override {
            EngineString* name = wallet != nullptr ? FindBought(wallet, SpecOf(device).id) : nullptr;
            if (name == nullptr) {
                return wallet != nullptr;
            }
            uint32_t& count = Field<uint32_t>(wallet, kBoughtCount);
            std::swap(*name, Field<EngineString*>(wallet, kBoughtNames)[--count]);
            return true;
        }
        bool Place(Device device) override { return g_canDrop && Spawn(device, player); }
    };

    // Reads the ledger, lets `change` at it, settles it and writes back what is new.
    template <class Fn>
    bool Settle(void* player, Fn&& change) {
        static char buffer[Items::kMost];
        const bool had = Data().GetString(player, kItemsKey, buffer, sizeof buffer);
        const std::string before = had ? buffer : "";
        // Cut short: written back it would lose what was cut.
        if (before.size() == sizeof buffer - 1) {
            return false;
        }
        const Ledger old = Ledger::Parse(Data().GetString(player, kLedgerKey, buffer, sizeof buffer) ? buffer : "");
        Game game(player);
        Ledger ledger = old;
        std::string items = before;
        const bool done = change(ledger, game);
        ledger.Settle(items, game);
        if (ledger != old) {
            Data().SetString(player, kLedgerKey, ledger.Text().c_str());
        }
        if (items != before) {
            Data().SetString(player, kItemsKey, items.c_str());
        }
        g_carried = ledger.Carried();
        for (size_t i = 1; i < std::size(kModuleIds); i++) {
            g_modules[i] = game.wallet != nullptr && FindBought(game.wallet, kModuleIds[i]) != nullptr;
        }
        return done;
    }

    char __fastcall PickDetour(void* pickup, void* unused, void* picker, uint32_t flag) {
        void* player = Player();
        void* entity = Data().EntityOf(pickup);
        int32_t device = -1;
        int32_t taken = 0;
        const bool ours = player != nullptr && EntityOf(picker) == player && entity != nullptr &&
                          Data().GetInt(entity, kDeviceKey, &device) && device >= 0 &&
                          device < static_cast<int32_t>(kDevices) && !Data().GetInt(entity, kTakenKey, &taken);
        if (ours) {
            // Saved with the pickup, should a save bring the taken one back.
            Data().SetInt(entity, kTakenKey, 1);
            Settle(player, [&](Ledger& ledger, Game&) {
                ledger.Take(static_cast<Device>(device));
                return true;
            });
        }
        return g_originalPick(pickup, unused, picker, flag);
    }
}

bool Install() {
    g_installed = g_terminal && g_lock && g_component;
    if (!g_installed) {
        FCSE::Logf("gear: the player was not found in this build, so nothing can be bought");
        return false;
    }
    // Nothing is dropped that could not be picked up again.
    g_canDrop = g_setPlace && g_setAngles && g_destroyProxy && g_free && g_spawn && g_entitySystem && g_defaultLayer &&
                g_ray && g_makeFilter && g_physics && g_vehicle && g_pawnClass && Hook(g_pick, &PickDetour, &g_originalPick);
    if (!g_canDrop) {
        FCSE::Logf("gear: the game's pickups were not found in this build, so nothing can be dropped");
    }
    return g_canDrop;
}

void Tick() {
    if (void* player = Player()) {
        Settle(player, [](Ledger&, Game&) { return true; });
    } else {
        Unload();
    }
}

void Unload() {
    g_carried = 0;
    for (bool& module : g_modules) {
        module = false;
    }
}

uint32_t Carried() { return g_all ? (1u << kDevices) - 1 : g_carried; }

bool Owns(Module module) { return module != Module::None && (g_all || g_modules[static_cast<size_t>(module)]); }

bool Drop(Device device) {
    void* player = Player();
    return player != nullptr && device != kNone &&
           Settle(player, [&](Ledger& ledger, Game& game) { return ledger.Drop(device, game); });
}

void SetUnlockAll(bool on) { g_all = on; }

}
