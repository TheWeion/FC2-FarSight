// What the player carries is a ledger on the player's own entity, so every save has its own. Each frame it is
// settled against the wallet's list of what was bought and Inventory Overhaul's Items. A dropped pair is a
// pickup entity made from an archetype of the layer (tools/make_layer.py), which the engine saves.
#include "gear.h"

#include "engine.h"
#include "ledger.h"
#include "player.h"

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
    // On one that waits in the crate, from its archetype.
    constexpr const char* kBoughtKey = "NightVision.Bought";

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

    using Player::Component;
    using Player::g_lock;

    // CEntity: placing it.
    FCSE::Relocation<void(__fastcall*)(void*, void*, float, float, float)> g_setPlace{FCSE::Uplay(0x004E01B0)};
    FCSE::Relocation<void(__fastcall*)(void*, void*, float, float, float)> g_setAngles{FCSE::Uplay(0x004E01C0)};
    constexpr ptrdiff_t kAhead = 0x40;
    constexpr ptrdiff_t kPlace = 0x60;

    // A counted proxy of an entity: its count, its entity, and how the engine lets go of the last one.
    constexpr ptrdiff_t kReferences = 0x08;
    constexpr ptrdiff_t kEntity = 0x0C;
    FCSE::Relocation<void(__fastcall*)(void*)> g_destroyProxy{FCSE::Uplay(0x0029B7F0)};
    FCSE::Relocation<void(__cdecl*)(const void*)> g_free{FCSE::Uplay(0x00228AD0)};

    void LetGo(void* proxy) {
        if (proxy != nullptr && --Field<int32_t>(proxy, kReferences) == 0) {
            g_destroyProxy(proxy);
            g_free(proxy);
        }
    }

    // CPawnInteractionMonitor: its class's hierarchy, which holds its id, and in it the entity the player could use now,
    // which the HUD draws its icon for. That is an id of 64 bits, turned into a counted proxy here.
    FCSE::Relocation<const uint8_t*(__cdecl*)()> g_monitorClass{FCSE::Uplay(0x00040D90)};
    FCSE::Relocation<void**(__fastcall*)(const void*, void*, void**)> g_proxyOf{FCSE::Uplay(0x0009D3C0)};
    constexpr ptrdiff_t kMonitorId = 0x10;
    constexpr ptrdiff_t kTarget = 0x18;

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

    // The wallet: the shop items bought, an array of names and how many.
    constexpr uint32_t kWalletClass = FCSE::Crc32("CEconomyComponent");
    constexpr ptrdiff_t kBoughtNames = 0x14;
    constexpr ptrdiff_t kBoughtCount = 0x18;
    // Room for so many more names at the array's end, and a name made there from another.
    FCSE::Relocation<EngineString*(__fastcall*)(void*, void*, EngineString*, uint32_t)> g_addNames{FCSE::Uplay(0x008A5250)};
    FCSE::Relocation<EngineString*(__fastcall*)(EngineString*, void*, const EngineString*)> g_copyName{FCSE::Uplay(0x00003050)};

    // Weapon Customization's optics, which our sights and modules go on. It looks in the wallet for them by itself, so all unlocked they are
    // lent there; and which were, a bit each, is in the player's own data, saved with the wallet, for them to be given back.
    constexpr const char* kOptics[] = {"nato holo sight", "soviet holo sight", "nato scope mount", "soviet scope mount"};
    constexpr const char* kLentKey = "NightVision.Lent";

    // CPickup::Pick, which every pickup's own Pick runs; RET 8, and it lets go of the picker's proxy. Hooked here
    // and not at CPickupMissionItem's, where Inventory Overhaul looks for its bytes.
    using PickFn = char(__fastcall*)(void* pickup, void* unused, void* picker, uint32_t flag);
    FCSE::Relocation<PickFn> g_pick{FCSE::Uplay(0x00147900)};
    PickFn g_originalPick = nullptr;

    bool g_installed = false;
    bool g_canDrop = false;
    bool g_all = false;
    bool g_ready = false; // whether the scope modules can be used at all
    bool g_crate = false;
    uint32_t g_carried = 0;
    uint32_t g_waiting = 0;
    bool g_modules[std::size(kModuleIds)] = {};

    const FCSE_EntityDataAPI& Data() { return *FCSE::ApiPointer()->EntityData; }

    void* EntityOf(const void* proxy) { return proxy != nullptr ? Field<void*>(proxy, kEntity) : nullptr; }

    void* PlayerNow() { return g_installed ? Player::Entity() : nullptr; }

    EngineString* FindBought(uint8_t* wallet, std::string_view name) {
        auto* names = Field<EngineString*>(wallet, kBoughtNames);
        for (uint32_t i = 0; i < Field<uint32_t>(wallet, kBoughtCount); i++) {
            if (names[i].View() == name) {
                return names + i;
            }
        }
        return nullptr;
    }

    // The last name takes its place. The engine writes its next one over the freed end without a look, and a name this short holds no
    // memory of its own.
    // shortcut: two of the optics' names are too long for that and lose some 20 bytes each time they are given back; free them if ever
    // that is more than the debug setting's.
    void Unbuy(uint8_t* wallet, std::string_view named) {
        if (EngineString* name = FindBought(wallet, named)) {
            std::swap(*name, Field<EngineString*>(wallet, kBoughtNames)[--Field<uint32_t>(wallet, kBoughtCount)]);
        }
    }

    void LendOptics(void* player, uint8_t* wallet) {
        int32_t lent = 0;
        Data().GetInt(player, kLentKey, &lent);
        const int32_t before = lent;
        for (int i = 0; wallet != nullptr && g_addNames && g_copyName && i < static_cast<int>(std::size(kOptics)); i++) {
            const int32_t bit = 1 << i;
            if (!g_all || !g_ready) {
                if ((lent & bit) != 0) {
                    Unbuy(wallet, kOptics[i]);
                }
                lent &= ~bit;
            } else if (FindBought(wallet, kOptics[i]) == nullptr) {
                EngineString name = {};
                name.text = kOptics[i];
                name.length = static_cast<uint32_t>(std::strlen(kOptics[i]));
                name.capacity = sizeof name.inlined + name.length; // so it is not taken for one inside
                EngineString* end = Field<EngineString*>(wallet, kBoughtNames) + Field<uint32_t>(wallet, kBoughtCount);
                if (EngineString* added = g_addNames(wallet + kBoughtNames, nullptr, end, 1)) {
                    g_copyName(added, nullptr, &name);
                    lent |= bit;
                }
            }
        }
        if (lent != before) {
            Data().SetInt(player, kLentKey, lent);
        }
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
        uint8_t* pawn = Player::Pawn(player);
        if (system == nullptr || pawn == nullptr || !Player::OnFoot(pawn)) {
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
        LetGo(proxy);
        return entity != nullptr;
    }

    struct Game final : Ledger::World {
        void* player;
        uint8_t* wallet;

        explicit Game(void* entity) : player(entity), wallet(Component(entity, kWalletClass)) {}

        bool Bought(Device device) override {
            return wallet != nullptr && FindBought(wallet, SpecOf(device).id) != nullptr;
        }
        bool Unbuy(Device device) override {
            if (wallet != nullptr) {
                Gear::Unbuy(wallet, SpecOf(device).id);
            }
            return wallet != nullptr;
        }
        bool Place(Device device) override { return g_canDrop && Spawn(device, player); }
        bool Keeps() override { return g_crate; }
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
        g_waiting = ledger.Waiting();
        for (size_t i = 1; i < std::size(kModuleIds); i++) {
            g_modules[i] = game.wallet != nullptr && FindBought(game.wallet, kModuleIds[i]) != nullptr;
        }
        return done;
    }

    char __fastcall PickDetour(void* pickup, void* unused, void* picker, uint32_t flag) {
        void* player = PlayerNow();
        void* entity = Data().EntityOf(pickup);
        int32_t device = -1;
        int32_t taken = 0;
        const bool ours = player != nullptr && EntityOf(picker) == player && entity != nullptr &&
                          Data().GetInt(entity, kDeviceKey, &device) && device >= 0 &&
                          device < static_cast<int32_t>(kDevices) && !Data().GetInt(entity, kTakenKey, &taken);
        if (ours) {
            // Saved with the pickup, should a save bring the taken one back.
            Data().SetInt(entity, kTakenKey, 1);
            int32_t bought = 0;
            const bool crate = Data().GetInt(entity, kBoughtKey, &bought);
            Settle(player, [&](Ledger& ledger, Game&) {
                crate ? ledger.Collect(static_cast<Device>(device)) : ledger.Take(static_cast<Device>(device));
                return true;
            });
        }
        return g_originalPick(pickup, unused, picker, flag);
    }
}

bool Install(bool crate) {
    g_installed = Player::g_terminal && g_lock && Player::g_component;
    if (!g_installed) {
        FCSE::Logf("gear: the player was not found in this build, so nothing can be bought");
        return false;
    }
    // Nothing is dropped that could not be picked up again.
    g_canDrop = g_setPlace && g_setAngles && g_destroyProxy && g_free && g_spawn && g_entitySystem && g_defaultLayer &&
                g_ray && g_makeFilter && g_physics && Player::g_vehicle && Player::g_pawnClass && Hook(g_pick, &PickDetour, &g_originalPick);
    if (!g_canDrop) {
        FCSE::Logf("gear: the game's pickups were not found in this build, so nothing can be dropped");
    }
    g_crate = crate && g_canDrop;
    return g_canDrop;
}

void Tick(bool modules) {
    g_ready = modules;
    if (void* player = PlayerNow()) {
        Settle(player, [&](Ledger&, Game& game) {
            LendOptics(player, game.wallet);
            return true;
        });
    } else {
        Unload();
    }
}

void Unload() {
    g_carried = 0;
    g_waiting = 0;
    for (bool& module : g_modules) {
        module = false;
    }
}

uint32_t Carried() { return g_all ? (1u << kDevices) - 1 : g_carried; }

uint32_t Waiting() { return g_waiting; }

bool Owns(Module module) { return module != Module::None && ((g_all && g_ready) || g_modules[static_cast<size_t>(module)]); }

bool Drop(Device device) {
    void* player = PlayerNow();
    return player != nullptr && device != kNone &&
           Settle(player, [&](Ledger& ledger, Game& game) { return ledger.Drop(device, game); });
}

Device Aimed() {
    void* player = g_canDrop && g_monitorClass && g_proxyOf ? PlayerNow() : nullptr;
    const uint8_t* monitor = player != nullptr ? Component(player, Field<uint32_t>(g_monitorClass(), kMonitorId)) : nullptr;
    if (monitor == nullptr) {
        return kNone;
    }
    void* proxy = nullptr;
    g_proxyOf(monitor + kTarget, nullptr, &proxy);
    void* entity = EntityOf(proxy);
    int32_t device = -1;
    const bool ours = entity != nullptr && Data().GetInt(entity, kDeviceKey, &device) && device >= 0 && device < static_cast<int32_t>(kDevices);
    LetGo(proxy);
    return ours ? static_cast<Device>(device) : kNone;
}

void SetUnlockAll(bool on) { g_all = on; }

}
