// How it works, and why this way: docs/heat.md.
#include "heat.h"

#include "engine.h"
#include "scope_frame.h"
#include "scope_rules.h"
#include "shaders/heat_ps.h"
#include "shaders/heat_quad_vs.h"
#include "shaders/heat_ripple_ps.h"
#include "shaders/heat_spot_ps.h"
#include "shaders/heat_view_ps.h"
#include "weather.h"

#include <windows.h>
#include <d3d9.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <utility>
#include <vector>

namespace {
    using namespace NightVision;

    // ---- What the game thread knows ----

    struct Vec {
        float x, y, z;
    };
    float Distance(const Vec& a, const Vec& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

    // A hot spot on whatever is drawn within `reach` of its `owner`: a capsule, in metres.
    struct Spot {
        Vec from, to;
        float radius, heat;
        Vec owner;
        float reach;
        Vec inward = {}; // the way in which it reaches less far: 1 + its length squared times
    };
    struct Body {
        Vec place;
        float warmth; // 1 alive, 0 as cold as the ground
        Spot trunk;   // which keeps its own longer, a share of what it had alive
    };
    // A particle system's, as the engine keeps it: by a number, which another has once it is gone, and by which of those it is.
    struct Emitter {
        uint32_t number, turn;
    };
    struct World {
        Weather weather;
        Levels levels;
        std::vector<Body> dead;
        std::vector<Spot> spots;
        std::vector<Emitter> smokes, waters, bloods, thrown;
    };
    std::mutex g_mutex; // over g_world alone
    World g_world;
    std::atomic<bool> g_wanted{false};
    DWORD g_gameThread = 0; // 0 before the first tick

    // An entity's proxy, counted: its entity is null once that is gone. One nobody refers to is unlisted, then freed.
    // The count is not atomic, so on the game thread only.
    using LockFn = void(__fastcall*)(uint8_t* entity);
    using UnlistFn = void(__fastcall*)(uint8_t* proxy);
    using FreeFn = void(__cdecl*)(void* memory);
    FCSE::Relocation<LockFn> g_lock{FCSE::Uplay(0x004DD4F0)};
    FCSE::Relocation<UnlistFn> g_unlist{FCSE::Uplay(0x0029B7F0)};
    FCSE::Relocation<FreeFn> g_free{FCSE::Uplay(0x00228AD0)};
    constexpr ptrdiff_t kComponentProxy = 0x08;
    constexpr ptrdiff_t kProxyReferences = 0x08;
    constexpr ptrdiff_t kProxyEntity = 0x0C;
    constexpr ptrdiff_t kEntityPlace = 0x60;

    class Entity {
    public:
        explicit Entity(const uint8_t* component) : m_proxy(Field<uint8_t*>(component, kComponentProxy)) {
            if (m_proxy != nullptr) {
                ++Field<int32_t>(m_proxy, kProxyReferences);
            }
        }
        Entity(Entity&& other) noexcept : m_proxy(std::exchange(other.m_proxy, nullptr)) {}
        Entity& operator=(Entity&& other) noexcept {
            std::swap(m_proxy, other.m_proxy);
            return *this;
        }
        ~Entity() {
            if (m_proxy != nullptr && --Field<int32_t>(m_proxy, kProxyReferences) == 0) {
                g_unlist(m_proxy);
                g_free(m_proxy);
            }
        }
        // Ready to be read, or null once it is gone.
        uint8_t* Get() const {
            uint8_t* entity = m_proxy != nullptr ? Field<uint8_t*>(m_proxy, kProxyEntity) : nullptr;
            if (entity != nullptr) {
                g_lock(entity);
            }
            return entity;
        }
        // Not gone, though whoever moves it may be at that.
        bool There() const { return m_proxy != nullptr && Field<uint8_t*>(m_proxy, kProxyEntity) != nullptr; }
        bool Is(const uint8_t* component) const { return m_proxy == Field<uint8_t*>(component, kComponentProxy); }

    private:
        uint8_t* m_proxy;
    };

    // One of flesh and blood.
    struct Life {
        Entity entity;
        const uint8_t* counters; // part of it, so there for as long as that is
        bool known = false;      // to have lived; one dead when first seen has long been
        float dead = -1.0f;      // for how many seconds by the game's clock, below nought while alive
    };
    struct Vehicle {
        Entity entity;
        bool running = true;
        float engine = 0.35f, exhaust = 0.0f;
        const uint8_t* effects = nullptr; // once it has smoked; part of the vehicle, so there for as long as that is
        bool Hot() const;
    };
    struct Gun {
        Entity entity;
        int32_t muzzle;
        float heat = 0.0f;
    };
    std::vector<Life> g_lives;
    std::vector<Vehicle> g_vehicles;
    std::vector<Gun> g_guns;
    constexpr size_t kMostTracked = 256;

    // How long each takes, in seconds, to come within a third of where it is going.
    // A body's by the game's clock, some 14 times as fast by day: hands, feet and face first, the trunk last.
    constexpr float kLimbsCool = 1800.0f, kTrunkCools = 7200.0f, kDay = 86400.0f, kLongDead = kDay;
    constexpr float kEngineWarms = 45.0f, kEngineCools = 300.0f;
    constexpr float kExhaustWarms = 5.0f, kExhaustCools = 45.0f;
    constexpr float kBarrelCools = 90.0f;
    constexpr float kShotHeats = 0.04f;

    // An entity's graphic component: its matrix in the world, its skeleton, and a bone's matrix in the world, which
    // the engine writes with aligned stores. A bone starts with its name's CRC-32.
    using GraphicFn = uint8_t*(__fastcall*)(uint8_t* entity);
    using BoneFn = void(__fastcall*)(uint8_t* graphic, void* unused, int32_t bone, float* matrix);
    FCSE::Relocation<GraphicFn> g_graphic{FCSE::Uplay(0x00060BA0)};
    FCSE::Relocation<BoneFn> g_bone{FCSE::Uplay(0x0051D2F0)};
    constexpr ptrdiff_t kGraphicMatrix = 0x170;
    constexpr ptrdiff_t kBones = 0xE0 + 0x20;
    constexpr ptrdiff_t kBoneCount = 0xE0 + 0x2C;
    constexpr ptrdiff_t kBoneSize = 0xA0;

    // CVehiclePhysComponent::OnMove, every frame for every vehicle, and whether its engine runs.
    using MoveFn = void(__fastcall*)(uint8_t* component, void* unused, float seconds);
    FCSE::Relocation<MoveFn> g_move{FCSE::Uplay(0x0006EE10)};
    MoveFn g_originalMove = nullptr;
    constexpr ptrdiff_t kEngineRunning = 0x100;

    // A vehicle's sounds and effects: what picks its engine's smoke, which one that is, below nought for none, and a component of
    // the vehicle's.
    using SmokeFn = void(__fastcall*)(uint8_t* effects, void* unused, int32_t which);
    FCSE::Relocation<SmokeFn> g_smoke{FCSE::Uplay(0x00105D60)};
    SmokeFn g_originalSmoke = nullptr;
    constexpr ptrdiff_t kEffectsComponent = 0x04;
    constexpr ptrdiff_t kEffectsSmoke = 0x118;

    // Whether its engine runs, smokes or burns.
    bool Vehicle::Hot() const { return running || (effects != nullptr && entity.Get() != nullptr && Field<int32_t>(effects, kEffectsSmoke) >= 0); }

    // The resources in memory, by their path's CRC-32: null for one that is not.
    using LoadedFn = uint8_t*(__fastcall*)(uint8_t* manager, void* unused, const uint32_t* path);
    FCSE::Relocation<uint8_t**> g_resources{FCSE::Uplay(0x01606294)};
    FCSE::Relocation<LoadedFn> g_loaded{FCSE::Uplay(0x00298DB0)};

    // Smoke shares its textures with dust and with the spray under a fall, so each goes by the system it is of: what a vehicle gives
    // off, what burns or has just gone off, and what a rocket leaves behind it. Not the puff of one's own gun, which would blind him.
    template <size_t Count>
    consteval std::array<uint32_t, Count> Named(const char* const (&names)[Count]) {
        std::array<uint32_t, Count> named = {};
        std::transform(names, names + Count, named.begin(), [](const char* name) { return FCSE::Crc32(name); });
        return named;
    }
    constexpr auto kSmokes = Named({
        "vehicles.motors.pickup_engine_smoke", "vehicles.motors.pickup_engine_fulldestroy", "vehicles.motors.pickup_engine_firehood",
        "vehicles.motors.pickup_engine_fire_nohood", "vehicles.motors.motor_smoke_nohood", "vehicles.motors.motor_fulldestroy_nohood",
        "vehicles.motors.datsun_smoke", "vehicles.motors.datsun_fulldestroy", "vehicles.motors.buggy_smoke", "vehicles.motors.buggy_fulldestroy",
        "vehicles.motors.wrangler_smoke", "vehicles.motors.wrangler_fulldestroy", "vehicles.motors.big_truck_smoke",
        "vehicles.motors.big_truck_fulldestroy", "vehicles.motors.jeep_liberty_smoke", "vehicles.motors.jeep_liberty_fulldestroy",
        "vehicles.motors.muffler_smoke", "vehicles.boats.boats_smoke", "vehicles.boats.boats_smoke_dark", "vehicles.boats.boats_fire_engine",
        "vehicles.air.exhaust_cessna",
        "fire_propagation.fire_propagation.fire_bush", "fire_propagation.fire_propagation.fire_foliage_a",
        "fire_propagation.fire_propagation.smok_ground_a", "fire_propagation.fire_propagation.smok_ground_b",
        "fire_propagation.fire_propagation.smok_object_a", "fire_propagation.fire_propagation.smok_object_b",
        "fire_propagation.fire_propagation.smok_object_b_black", "fire_propagation.fire_propagation.smok_object_c",
        "fire_propagation.fire_propagation.smok_object_c_black", "fires.active_fires.humantorch", "fires.active_fires.sticky_fire_molotov",
        "fires.active_fires.sticky_fire_small", "fires.active_fires.sticky_fire_smok_dense", "fires.active_fires.sticky_fire_smok_light",
        "fires.background_fires.camp_fire", "fires.background_fires.car_hull_fire", "environment.background.campfire_high_smoke",
        "environment.background.dark_smoke", "environment.background.dark_smoke_little", "environment.background.dark_smoke_medium",
        "environment.background.smoking_debris",
        "explosions.buildings.garage_dark_smoke", "explosions.buildings.garage_roof", "explosions.buildings.garage_windows",
        "explosions.explosives.ammopile", "explosions.explosives.barel_explosion", "explosions.explosives.barel_up_fire",
        "explosions.explosives.explosive_pile", "explosions.explosives.fuel_general", "explosions.explosives.fuel_pump_explo",
        "explosions.explosives.gas_pile", "explosions.explosives.generator", "explosions.explosives.ied_explo", "explosions.explosives.jerricane",
        "explosions.explosives.liquid_propan_tank_impact", "explosions.explosives.molotov_crate", "explosions.explosives.oil_tank_explo",
        "explosions.explosives.std_propan_tank_propeller", "explosions.explosives.thin_propan_tank_explosion",
        "explosions.explosives.thin_propan_tank_propeller", "explosions.explosives.train_fuel_explo", "explosions.explosives.vehicle_land",
        "explosions.objects.vehicle_land_explo",
        "weapons.cgustav.rocket_explosion", "weapons.cgustav.rocket_trail", "weapons.weapons.grenade", "weapons.weapons.molotov",
        "weapons.weapons.rpg_rocket_eject_loop", "weapons.weapons.rpg_rocket_impact", "weapons.weapons.mortar_shell_impact",
        "weapons.weapons.flare_gun_loop", "weapons.malfunction.mounted_overheat_low", "weapons.malfunction.mounted_overheat_medium",
        "weapons.malfunction.mounted_overheat_high"});
    // Falls and their spray, foam, wakes and splashes.
    constexpr auto kWaters = Named({
        "environment.waterfall_gen.waterfall_thin", "environment.waterfall_gen.waterfall_mid", "environment.waterfall_gen.waterfall_large",
        "environment.waterfall_gen.waterfall_crash_thin", "environment.waterfall_gen.waterfall_crash_mid",
        "environment.waterfall_gen.waterfall_crash_large", "environment.river.little_remous", "environment.river.medium_remous",
        "environment.river.big_remous", "environment.river.border_wave", "environment.weather.rain_splash",
        "environment.water_effects.object_water_hit", "vehicles.land.water_smash", "vehicles.wheel_track.wheel_mud_b",
        "vehicles.wheel_track.wheel_water_b", "vehicles.boats.surface_watertrail_side", "vehicles.boats.surface_watertrail_rear",
        "vehicles.boats.side_watersmash", "bullet_impact.bullet_impact.b_imp_water", "grenade_impact.grenade_impact.gre_imp_water",
        "misc_animation.swim.out_hand_mvt", "misc_animation.swim.out_hand_stand", "misc_animation.swim.out_chest_mvt",
        "misc_animation.swim.out_diving", "misc_animation.swim.in_diving", "destructibility.objects.waterpump_explo_loop"});
    // Dust, shards and splashes that a round, a blast or a blade throws up. Those of water are above too, for what of them shines.
    constexpr auto kThrown = Named({
        "bullet_impact.bullet_impact.b_imp_bulletproof_glass", "bullet_impact.bullet_impact.b_imp_bush",
        "bullet_impact.bullet_impact.b_imp_carpet", "bullet_impact.bullet_impact.b_imp_concrete",
        "bullet_impact.bullet_impact.b_imp_electronic_stuff", "bullet_impact.bullet_impact.b_imp_fruit",
        "bullet_impact.bullet_impact.b_imp_glass", "bullet_impact.bullet_impact.b_imp_grass",
        "bullet_impact.bullet_impact.b_imp_ground_hard", "bullet_impact.bullet_impact.b_imp_leather",
        "bullet_impact.bullet_impact.b_imp_metal", "bullet_impact.bullet_impact.b_imp_mud", "bullet_impact.bullet_impact.b_imp_peeble",
        "bullet_impact.bullet_impact.b_imp_plastic", "bullet_impact.bullet_impact.b_imp_plastic_sheet",
        "bullet_impact.bullet_impact.b_imp_sand", "bullet_impact.bullet_impact.b_imp_straw", "bullet_impact.bullet_impact.b_imp_tile",
        "bullet_impact.bullet_impact.b_imp_vegetation", "bullet_impact.bullet_impact.b_imp_water",
        "bullet_impact.bullet_impact.b_imp_wood_hard", "bullet_impact.bullet_impact.b_imp_wood_light",
        "grenade_impact.grenade_impact.gre_imp_carpet", "grenade_impact.grenade_impact.gre_imp_grass",
        "grenade_impact.grenade_impact.gre_imp_ground_hard", "grenade_impact.grenade_impact.gre_imp_mud",
        "grenade_impact.grenade_impact.gre_imp_peeble", "grenade_impact.grenade_impact.gre_imp_sand",
        "grenade_impact.grenade_impact.gre_imp_straw", "grenade_impact.grenade_impact.gre_imp_water",
        "grenade_impact.grenade_impact.gre_imp_wood", "bombshell_impact.bombshell_impact.bs_peeble",
        "machete_impact.bounce.bo_imp_carpet", "machete_impact.bounce.bo_imp_concrete", "machete_impact.bounce.bo_imp_electronic_stuff",
        "machete_impact.bounce.bo_imp_glass", "machete_impact.bounce.bo_imp_metal", "machete_impact.bounce.bo_imp_peeble",
        "machete_impact.bounce.bo_imp_plastic", "machete_impact.bounce.bo_imp_tile", "machete_impact.bounce.bo_imp_wood_hard",
        "machete_impact.slash.m_imp_bush", "machete_impact.slash.m_imp_carpet", "machete_impact.slash.m_imp_concrete",
        "machete_impact.slash.m_imp_default", "machete_impact.slash.m_imp_electronic_stuff", "machete_impact.slash.m_imp_fruit",
        "machete_impact.slash.m_imp_glass", "machete_impact.slash.m_imp_grass", "machete_impact.slash.m_imp_ground_hard",
        "machete_impact.slash.m_imp_leather", "machete_impact.slash.m_imp_metal", "machete_impact.slash.m_imp_mud",
        "machete_impact.slash.m_imp_peeble", "machete_impact.slash.m_imp_plastic", "machete_impact.slash.m_imp_sand",
        "machete_impact.slash.m_imp_straw", "machete_impact.slash.m_imp_tile", "machete_impact.slash.m_imp_vegetation",
        "machete_impact.slash.m_imp_water", "machete_impact.slash.m_imp_wood_hard", "destructibility.objects.bottle",
        "destructibility.objects.bottle_coca", "destructibility.objects.bottle_liquid", "destructibility.objects.bottle_liquid_brown",
        "destructibility.objects.bottle_liquid_trans", "destructibility.objects.cardboard_box",
        "destructibility.objects.electronic_stuff_big", "destructibility.objects.electronic_stuff_little",
        "destructibility.objects.electronic_stuff_med", "destructibility.objects.garbage_explo", "destructibility.objects.grains",
        "destructibility.objects.junction_box", "destructibility.objects.kiln_explo", "destructibility.objects.lightbulb_on",
        "destructibility.objects.mango_explo", "destructibility.objects.nitrous_valve_cut",
        "destructibility.objects.nitrous_valve_cut_short", "destructibility.objects.paper_box", "destructibility.objects.plant_pot",
        "destructibility.objects.platewood", "destructibility.objects.potery_bowl_explo", "destructibility.objects.potery_explo",
        "destructibility.objects.sheet_paper_pieces", "destructibility.objects.sorghumbasket", "destructibility.objects.straw_roof",
        "destructibility.objects.wall_pieces", "destructibility.objects.wall_pieces_low", "destructibility.objects.waterpump_filets",
        "destructibility.smash.fridge_smash", "destructibility.smash.large_window", "destructibility.smash.large_window_borders",
        "destructibility.smash.little_window", "destructibility.wood.barrier_heavy", "destructibility.wood.barrier_light",
        "destructibility.wood.buddy_table", "destructibility.wood.cover_wall", "destructibility.wood.cover_wall_up",
        "destructibility.wood.jungle_hut_3pieces_a", "destructibility.wood.jungle_hut_3pieces_b", "destructibility.wood.pallet_explo",
        "destructibility.wood.savanah_hut_3pieces_a", "destructibility.wood.shanty_explosion", "destructibility.wood.table_round",
        "destructibility.wood.watchtowerfence", "destructibility.wood.watchtowermarche", "destructibility.wood.watchtowerpallier",
        "destructibility.wood.watchtowerplancher", "destructibility.wood.wood_box", "destructibility.wood.wood_chair",
        "destructibility.wood.wood_door_a", "destructibility.wood.wood_door_b", "destructibility.wood.wood_door_blue_a",
        "destructibility.wood.wood_fishing_door_a", "destructibility.wood.wood_fishing_door_b", "destructibility.wood.wood_large_window",
        "destructibility.wood.wood_shutter_blue_a", "destructibility.wood.wood_shutter_red_a", "destructibility.wood.wood_small_window"});
    // Out of a wound, as the player tends his own or a round or a blade makes one.
    constexpr auto kBloods = Named({"healing_effects.heal.large_blood", "healing_effects.heal.medium_blood", "healing_effects.heal.blood_ribs",
                                    "misc_animation.scripted_event.large_blood_jack_greet", "bullet_impact.bullet_impact.b_imp_flesh",
                                    "machete_impact.slash.m_imp_flesh"});
    // In a system's resource its parameters, which begin with its emitters and how many; and in each of those a pointer to the number
    // the engine keeps it by.
    constexpr ptrdiff_t kSystemParameters = 0x38;
    constexpr ptrdiff_t kEmitterSize = 0x1C, kEmitterNumber = 0x08;
    constexpr uint32_t kMostEmitters = 32;

    template <size_t Count>
    std::vector<Emitter> EmittersOf(uint8_t* resources, const std::array<uint32_t, Count>& systems) {
        std::vector<Emitter> found;
        for (const uint32_t& system : systems) {
            const uint8_t* resource = g_loaded(resources, nullptr, &system);
            const uint8_t* parameters = resource != nullptr ? Field<const uint8_t*>(resource, kSystemParameters) : nullptr;
            const uint8_t* emitters = parameters != nullptr ? Field<const uint8_t*>(parameters, 0) : nullptr;
            const uint32_t count = emitters != nullptr ? (std::min)(Field<uint32_t>(parameters, 4), kMostEmitters) : 0;
            for (uint32_t i = 0; i < count; i++) {
                if (const auto* emitter = Field<const Emitter*>(emitters + i * kEmitterSize, kEmitterNumber); emitter != nullptr) {
                    found.push_back(*emitter);
                }
            }
        }
        return found;
    }

    // The damage a soldier's and an animal's counters component takes, and the health left, a float in a counter.
    using DamageFn = void(__fastcall*)(uint8_t* counters, void* unused, const void* stim);
    FCSE::Relocation<DamageFn> g_soldierDamage{FCSE::Uplay(0x0069C9C0)};
    FCSE::Relocation<DamageFn> g_animalDamage{FCSE::Uplay(0x00711FD0)};
    DamageFn g_originalSoldierDamage = nullptr;
    DamageFn g_originalAnimalDamage = nullptr;
    constexpr ptrdiff_t kHealthCounter = 0x44;
    constexpr ptrdiff_t kCounterValue = 0x10;
    // A counters component's Activate, as its entity comes into the world, out of a save too: the base class's, which the others call.
    // What names its class tells whose it is: a soldier's, a buddy's, an animal's.
    using ActivateFn = void(__fastcall*)(uint8_t* counters);
    FCSE::Relocation<ActivateFn> g_activate{FCSE::Uplay(0x00711110)};
    ActivateFn g_originalActivate = nullptr;
    FCSE::Relocation<const void*> g_flesh[] = {FCSE::Relocation<const void*>{FCSE::Uplay(0x00657D60)}, FCSE::Relocation<const void*>{FCSE::Uplay(0x00657D90)},
                                               FCSE::Relocation<const void*>{FCSE::Uplay(0x00657DC0)}};
    constexpr ptrdiff_t kClassSlot = 0x04;

    // CWeaponFireBulletStrategy::ApplyDelayBullet, for each round fired; its gun, and the muzzle's bone or below nought.
    using ShotFn = void(__fastcall*)(uint8_t* strategy, void* unused, const void* entry);
    FCSE::Relocation<ShotFn> g_shot{FCSE::Uplay(0x00115680)};
    ShotFn g_originalShot = nullptr;
    constexpr ptrdiff_t kGun = 0x40;
    constexpr ptrdiff_t kMuzzleBone = 0x54;

    // The sky and weather's manager: seconds since midnight, and a byte set while it rains.
    FCSE::Relocation<uint8_t**> g_environment{FCSE::Uplay(0x00FE4174)};
    constexpr ptrdiff_t kSecondsFromMidnight = 0x260;
    constexpr ptrdiff_t kRaining = 0x49C;

    // Says something the first time it happens: only a run in the game can tell whether it does.
    template <class... Args>
    void Once(bool& said, const char* format, Args... args) {
        if (!std::exchange(said, true)) {
            FCSE::Logf(format, args...);
        }
    }

    // Whether this is the thread the lists belong to.
    bool OnGameThread(const char* what) {
        if (GetCurrentThreadId() == g_gameThread) {
            return true;
        }
        static bool said = false;
        if (g_gameThread != 0) {
            Once(said, "heat: %s came from another thread and is left out", what);
        }
        return false;
    }

    template <class List>
    auto Find(List& list, const uint8_t* component) {
        return std::find_if(list.begin(), list.end(), [&](const auto& item) { return item.entity.Is(component); });
    }

    template <class List>
    void MakeRoom(List& list) {
        if (list.size() >= kMostTracked) {
            list.erase(list.begin());
        }
    }

    bool Dead(const uint8_t* counters) {
        const uint8_t* health = Field<const uint8_t*>(counters, kHealthCounter);
        return health != nullptr && Field<float>(health, kCounterValue) <= 0.0f;
    }

    Life& Watch(const uint8_t* counters) {
        const auto life = Find(g_lives, counters);
        if (life != g_lives.end()) {
            return *life;
        }
        MakeRoom(g_lives);
        return g_lives.emplace_back(Entity(counters), counters);
    }

    void __fastcall ActivateDetour(uint8_t* counters) {
        g_originalActivate(counters);
        const void* type = Field<const void*>(Field<const uint8_t*>(counters, 0), kClassSlot);
        if (std::any_of(std::begin(g_flesh), std::end(g_flesh), [&](const auto& kind) { return kind && kind.get() == type; }) &&
            OnGameThread("a life")) {
            Watch(counters);
        }
    }

    void Hurt(DamageFn original, uint8_t* counters, const void* stim, const char* who) {
        original(counters, nullptr, stim);
        if (Dead(counters) && OnGameThread("a death")) {
            static bool said = false;
            Once(said, "heat: the first death, of %s, whose body now cools", who);
            // Seen alive, as he was hurt.
            Watch(counters).known = true;
        }
    }
    void __fastcall SoldierDamageDetour(uint8_t* counters, void*, const void* stim) {
        Hurt(g_originalSoldierDamage, counters, stim, "a soldier");
    }
    void __fastcall AnimalDamageDetour(uint8_t* counters, void*, const void* stim) {
        Hurt(g_originalAnimalDamage, counters, stim, "an animal");
    }

    void __fastcall MoveDetour(uint8_t* component, void* unused, float seconds) {
        g_originalMove(component, unused, seconds);
        if (!OnGameThread("a vehicle")) {
            return;
        }
        const bool running = Field<uint8_t>(component, kEngineRunning) != 0;
        const auto vehicle = Find(g_vehicles, component);
        if (vehicle != g_vehicles.end()) {
            vehicle->running = running;
        } else if (running) {
            MakeRoom(g_vehicles);
            g_vehicles.push_back({Entity(component)});
        }
    }

    void __fastcall SmokeDetour(uint8_t* effects, void* unused, int32_t which) {
        g_originalSmoke(effects, unused, which);
        const uint8_t* component = Field<const uint8_t*>(effects, kEffectsComponent);
        if (which < 0 || component == nullptr || !OnGameThread("an engine's smoke")) {
            return;
        }
        auto vehicle = Find(g_vehicles, component);
        if (vehicle == g_vehicles.end()) {
            MakeRoom(g_vehicles);
            g_vehicles.push_back({Entity(component), false, 0.0f});
            vehicle = g_vehicles.end() - 1;
        }
        vehicle->effects = effects;
        vehicle->engine = (std::max)(vehicle->engine, 0.8f);
        static bool said = false;
        Once(said, "heat: the first engine smokes, and is hot");
    }

    void __fastcall ShotDetour(uint8_t* strategy, void* unused, const void* entry) {
        const uint8_t* component = Field<const uint8_t*>(strategy, kGun);
        const int32_t muzzle = Field<int32_t>(strategy, kMuzzleBone);
        if (component != nullptr && muzzle >= 0 && OnGameThread("a shot")) {
            auto gun = Find(g_guns, component);
            if (gun == g_guns.end()) {
                MakeRoom(g_guns);
                g_guns.push_back({Entity(component), muzzle});
                gun = g_guns.end() - 1;
            }
            gun->heat += (1.0f - gun->heat) * kShotHeats;
        }
        g_originalShot(strategy, unused, entry);
    }

    void Ease(float& value, float to, float seconds, float time) { value += (to - value) * (1.0f - std::exp(-seconds / time)); }

    // Off or on, as a body cools and an engine warms before the goggles come down. By the game's clock `passed` of its own seconds.
    void Age(float seconds, float passed) {
        std::erase_if(g_lives, [](const Life& life) { return !life.entity.There(); });
        for (Life& life : g_lives) {
            if (!Dead(life.counters)) {
                // Or alive again: the player is, whom a buddy has saved.
                life.known = true;
                life.dead = -1.0f;
            } else if (life.dead < 0.0f) {
                life.dead = life.known ? 0.0f : kLongDead;
                static bool said = false;
                if (!life.known) {
                    Once(said, "heat: the first body that was dead when first seen, and is cold");
                }
            } else {
                life.dead += passed;
            }
        }
        for (Vehicle& vehicle : g_vehicles) {
            const bool hot = vehicle.Hot();
            Ease(vehicle.engine, hot ? 1.0f : 0.0f, seconds, hot ? kEngineWarms : kEngineCools);
            Ease(vehicle.exhaust, vehicle.running ? 1.0f : 0.0f, seconds, vehicle.running ? kExhaustWarms : kExhaustCools);
        }
        for (Gun& gun : g_guns) {
            Ease(gun.heat, 0.0f, seconds, kBarrelCools);
        }
        std::erase_if(g_vehicles, [](const Vehicle& vehicle) {
            return (!vehicle.Hot() && vehicle.engine < 0.03f) || vehicle.entity.Get() == nullptr;
        });
        std::erase_if(g_guns, [](const Gun& gun) { return gun.heat < 0.03f || gun.entity.Get() == nullptr; });
    }

    // Sky Overhaul's weather, as its include/sky_overhaul_weather.h of version 3 lays it out for other plugins (jbebe/farcry-sdk).
    struct SkyWeather {
        int32_t live, row, next;
        float blend, secondsLeft;
        int32_t forced;
        float mist, wet, dust, storminess, coverage, cirrus, rain, windForce, windDegrees, fogEnd, fogWeight, cell, cellDistance,
            facingDegrees;
    };
    struct SkyApi {
        uint32_t version;
        void* rows[3];
        void (*read)(SkyWeather* out);
    };
    // Asked for from the first frame on, when every plugin is in. Null without it, or with one of another version.
    const SkyApi* Sky() {
        static const SkyApi* const api = [] {
            const HMODULE sky = GetModuleHandleA("SkyOverhaul.dll");
            const auto get = sky != nullptr ? reinterpret_cast<const SkyApi* (*)()>(reinterpret_cast<void*>(
                                                  GetProcAddress(sky, "SkyOverhaul_GetWeatherAPI")))
                                            : nullptr;
            const SkyApi* found = get != nullptr ? get() : nullptr;
            const bool known = found != nullptr && found->version == 3;
            FCSE::Logf("heat: %s", known ? "the weather is Sky Overhaul's" : sky != nullptr ? "Sky Overhaul's weather is of another version, so only the game's rain counts"
                                                                                            : "the weather is the game's, which is rain or none");
            return known ? found : nullptr;
        }();
        return api;
    }

    Weather WeatherNow(const uint8_t* environment) {
        SkyWeather sky = {};
        if (Sky() != nullptr) {
            Sky()->read(&sky);
        }
        if (sky.live == 0) {
            const float rain = Field<uint8_t>(environment, kRaining) != 0 ? 1.0f : 0.0f;
            return {rain, rain, rain, 0.0f, 0.0f};
        }
        const auto share = [](float value) { return std::clamp(value, 0.0f, 1.0f); };
        return {share(sky.coverage), share(sky.rain), share(sky.wet), sky.fogEnd, share(sky.fogWeight)};
    }

    Vec PlaceIn(const float* matrix) { return {matrix[12], matrix[13], matrix[14]}; }

    // The bone's place in the world; false where the graphic has none such.
    bool BonePlace(uint8_t* graphic, int32_t bone, Vec& place) {
        alignas(16) float matrix[16] = {};
        g_bone(graphic, nullptr, bone, matrix);
        place = PlaceIn(matrix);
        return matrix[15] != 0.0f;
    }

    // The trunk's warmth lies along the spine from the root of the neck, which all of them have, less and less to past the hips, and
    // draws in as it goes.
    void AddBody(const Life& life, std::vector<Body>& bodies) {
        uint8_t* entity = life.entity.Get();
        uint8_t* graphic = entity != nullptr ? g_graphic(entity) : nullptr;
        if (graphic == nullptr) {
            return;
        }
        const Vec owner = Field<Vec>(entity, kEntityPlace);
        bodies.push_back({owner, std::exp(-life.dead / kLimbsCool), {}});
        const float left = std::exp(-life.dead / kTrunkCools);
        const uint8_t* bones = Field<const uint8_t*>(graphic, kBones);
        const int32_t count = bones != nullptr ? Field<int32_t>(graphic, kBoneCount) : 0;
        Vec neck, hips;
        bool found[2] = {};
        for (int32_t i = 0; i < count; i++) {
            const uint32_t bone = Field<uint32_t>(bones, i * kBoneSize);
            if (bone == FCSE::Crc32("Neck")) {
                found[0] = BonePlace(graphic, i, neck);
            } else if (bone == FCSE::Crc32("Pelvis") || bone == FCSE::Crc32("Hips")) {
                found[1] = BonePlace(graphic, i, hips);
            }
        }
        static bool said = false;
        Once(said, "heat: the first body's neck is %sfound and its hips %sfound, of %d bones", found[0] ? "" : "not ", found[1] ? "" : "not ",
             static_cast<int>(count));
        if (found[0] && found[1]) {
            const Vec end = {std::lerp(neck.x, hips.x, 1.8f), std::lerp(neck.y, hips.y, 1.8f), std::lerp(neck.z, hips.z, 1.8f)};
            bodies.back().trunk = {neck, end, Distance(neck, hips) * std::lerp(0.5f, 0.9f, left), left, owner, 0.0f};
        }
    }

    void AddVehicle(const Vehicle& vehicle, std::vector<Spot>& spots) {
        uint8_t* entity = vehicle.entity.Get();
        uint8_t* graphic = entity != nullptr ? g_graphic(entity) : nullptr;
        if (graphic == nullptr) {
            return;
        }
        constexpr struct {
            uint32_t bone;
            bool engine;
        } kPlaces[] = {{FCSE::Crc32("EngineSmoke"), true}, {FCSE::Crc32("Exhaust"), false},
                       {FCSE::Crc32("Exhaust01"), false}, {FCSE::Crc32("Exhaust02"), false}};
        const uint8_t* bones = Field<const uint8_t*>(graphic, kBones);
        const int32_t count = bones != nullptr ? Field<int32_t>(graphic, kBoneCount) : 0;
        const float* matrix = &Field<float>(graphic, kGraphicMatrix);
        const Vec middle = PlaceIn(matrix);
        int found = 0;
        for (int32_t i = 0; i < count; i++) {
            for (const auto& [bone, engine] : kPlaces) {
                Vec place;
                if (Field<uint32_t>(bones, i * kBoneSize) == bone && BonePlace(graphic, i, place)) {
                    found++;
                    const Vec owner = Field<Vec>(entity, kEntityPlace);
                    if (!engine) {
                        spots.push_back({place, place, 0.16f, vehicle.exhaust, owner, 5.0f});
                        continue;
                    }
                    // It smokes where the bonnet meets the cabin: the engine is farther from the vehicle's middle and lower, and a
                    // wall keeps its heat from the dashboard.
                    const Vec from = {place.x - middle.x, place.y - middle.y, place.z - middle.z};
                    const float* up = matrix + 8;
                    const float height = from.x * up[0] + from.y * up[1] + from.z * up[2];
                    Vec out = {from.x - height * up[0], from.y - height * up[1], from.z - height * up[2]};
                    const float length = (std::max)(Distance(out, {}), 0.01f);
                    out = {out.x / length, out.y / length, out.z / length};
                    place = {place.x + 0.4f * out.x - 0.15f * up[0], place.y + 0.4f * out.y - 0.15f * up[1], place.z + 0.4f * out.z - 0.15f * up[2]};
                    spots.push_back({place, place, 0.6f, 0.8f * vehicle.engine, owner, 5.0f, {-1.3f * out.x, -1.3f * out.y, -1.3f * out.z}});
                }
            }
        }
        static bool said = false;
        Once(said, "heat: the first running vehicle has %d of its engine and exhaust bones, of %d bones in all", found,
             static_cast<int>(count));
    }

    // From the muzzle back. A gun's longest reach from its own origin to the muzzle is along its barrel, whichever
    // way its axes were laid out.
    void AddGun(const Gun& gun, std::vector<Spot>& spots) {
        uint8_t* entity = gun.entity.Get();
        uint8_t* graphic = entity != nullptr ? g_graphic(entity) : nullptr;
        Vec muzzle;
        if (graphic == nullptr || !BonePlace(graphic, gun.muzzle, muzzle)) {
            return;
        }
        const float* matrix = &Field<float>(graphic, kGraphicMatrix);
        const Vec origin = PlaceIn(matrix);
        const Vec reach = {muzzle.x - origin.x, muzzle.y - origin.y, muzzle.z - origin.z};
        float longest = 0.0f;
        const float* axis = matrix;
        for (int i = 0; i < 3; i++) {
            const float* row = matrix + 4 * i;
            const float along = reach.x * row[0] + reach.y * row[1] + reach.z * row[2];
            if (std::fabs(along) > std::fabs(longest)) {
                longest = along;
                axis = row;
            }
        }
        const float back = std::clamp(longest * 0.6f, -0.5f, 0.5f);
        spots.push_back({muzzle, {muzzle.x - axis[0] * back, muzzle.y - axis[1] * back, muzzle.z - axis[2] * back}, 0.05f,
                         gun.heat, origin, 1.0f});
        static bool said = false;
        Once(said, "heat: the first fired gun's muzzle is %.2f m from its origin", static_cast<double>(std::fabs(longest)));
    }

    // ---- What the render thread draws ----

    template <class T>
    class Ref {
    public:
        Ref() = default;
        Ref(Ref&& other) noexcept : m_object(std::exchange(other.m_object, nullptr)) {}
        Ref& operator=(Ref&& other) noexcept {
            std::swap(m_object, other.m_object);
            return *this;
        }
        ~Ref() { Clear(); }
        void Clear() {
            if (m_object != nullptr) {
                m_object->Release();
                m_object = nullptr;
            }
        }
        // For a call that hands back an object.
        T** Out() {
            Clear();
            return &m_object;
        }
        operator T*() const { return m_object; }
        T* operator->() const { return m_object; }

    private:
        T* m_object = nullptr;
    };

    enum class Kind : uint8_t {
        Skin,    // bare, or an animal's hide
        Clothes, // on someone, hair and hats too
        Skinned, // moved by bones, but whose is not known yet
        Thing,   // for the hot spots on it, or in the first person's hands
        Plant,
        Water,
        Clear, // held or lying about, and see-through to the eye alone
    };
    constexpr int kKinds = 7;

    // The vertex constants as a draw had them, four floats each.
    constexpr UINT kConstants = 256;
    constexpr UINT kStreams = 4;
    // shortcut: a stream past the fourth is not kept, none is known to be used by what is replayed.
    struct Draw {
        Kind kind;
        bool first;  // the first person's, squeezed against the eye
        bool exact;  // only where the scene kept this very surface: what an alpha test let through
        bool placed; // whether `place` is known
        Vec place;
        const IDirect3DSurface9* depth; // compared, never used
        D3DVIEWPORT9 viewport;
        DWORD cull, bias, slopeBias;
        bool indexed;
        D3DPRIMITIVETYPE type;
        INT base;
        UINT least, vertices, start, count;
        size_t constants; // where in g_constants
        BOOL bools[16];
        Ref<IDirect3DVertexShader9> shader;
        Ref<IDirect3DVertexDeclaration9> declaration;
        Ref<IDirect3DIndexBuffer9> indices;
        struct {
            Ref<IDirect3DVertexBuffer9> buffer;
            UINT offset, stride, frequency;
        } streams[kStreams];
        Ref<IDirect3DBaseTexture9> textures[4];
    };
    std::vector<Draw> g_draws;
    std::vector<float> g_constants;
    constexpr size_t kMostDraws = 6000;

    World g_seen; // the render thread's copy
    // What a particle is. Of the last four only how much they cover is known, and what that means is laid over at the pass's end.
    enum class Cloud : uint8_t { None, Flame, Water, Smoke, Blood, Thrown };
    // A view's heat, and what it is drawn with that has the view's shape.
    struct Canvas {
        D3DSURFACE_DESC shape = {};
        Ref<IDirect3DSurface9> target;
        Ref<IDirect3DTexture9> heat;
        Ref<IDirect3DTexture9> picture;
        // This frame's: against which depth it is drawn, null before it is, and whether it is not yet copied to the texture.
        const IDirect3DSurface9* depth = nullptr;
        bool changed = false;
        Cloud covered = Cloud::None; // what has taken from its alpha, which is 1 where there is none of it
    };
    // The world's; and what Aiming Overhaul shows past a scope, half as wide, drawn before the world and not magnified.
    Canvas g_main, g_around;
    bool g_scoped = false; // whether a scope was up when the heat was last asked for, so that the second is of use
    bool g_ended = false; // the frame, once the back buffer was drawn to
    bool g_seenOld = true; // whether g_seen is an earlier frame's
    // The widest view so far, and the last frame's: a scope's narrower one is not the picture's.
    UINT g_width = 0;
    UINT g_lastWidth = 0;
    // The depth last looked at, and whether it is a view of the world's.
    const IDirect3DSurface9* g_lookedAt = nullptr;
    bool g_isWorld = false;
    bool g_broken = false; // until the device's next reset

    Ref<IDirect3DVertexShader9> g_quadShader;
    Ref<IDirect3DPixelShader9> g_heatShader;
    Ref<IDirect3DPixelShader9> g_spotShader;
    Ref<IDirect3DPixelShader9> g_viewShader;
    Ref<IDirect3DPixelShader9> g_rippleShader;
    // The first person's things: their own depth, which shaders can read, null where the card has none; what heat each
    // has; and, once this frame has any, what the shader is told of them. They go over the world last, as nothing is nearer
    // and the scene does not always have their depth.
    Ref<IDirect3DTexture9> g_near, g_mask;
    bool g_held = false;
    float g_heldView[6][4] = {};
    // All of it together, made when it is first asked for.
    Ref<IDirect3DTexture9> g_shown;
    bool g_composed = false;
    Ref<IDirect3DStateBlock9> g_state;

    // The engine's device, and its two draw calls. A primitive's type is the engine's own number for it.
    using DrawIndexedFn = HRESULT(__fastcall*)(uint8_t* self, void* unused, uint32_t type, int32_t base, uint32_t least,
                                               uint32_t vertices, uint32_t start, uint32_t count);
    using DrawFn = HRESULT(__fastcall*)(uint8_t* self, void* unused, uint32_t type, uint32_t start, uint32_t count);
    FCSE::Relocation<DrawIndexedFn> g_drawIndexed{FCSE::Uplay(0x00423AF0)};
    FCSE::Relocation<DrawFn> g_draw{FCSE::Uplay(0x00423A70)};
    DrawIndexedFn g_originalDrawIndexed = nullptr;
    DrawFn g_originalDraw = nullptr;
    constexpr ptrdiff_t kDevice = 0x38;
    // Direct3D's own, below every hook on the engine's: Aiming Overhaul moves and widens the gun in its hook and puts the
    // engine's view back after, so only here is the view seen that the gun is drawn with.
    using PlacedFn = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, INT base, UINT least,
                                                 UINT vertices, UINT start, UINT count);
    constexpr size_t kDrawIndexedSlot = 82;
    PlacedFn g_originalPlaced = nullptr;
    bool g_placedTried = false;
    bool g_drawing = false; // whether the engine is in a draw
    bool g_viewKnown = false;
    float g_view[4][4] = {}; // the last draw's kViewProjection
    constexpr D3DPRIMITIVETYPE kTypes[] = {D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLESTRIP, D3DPT_LINELIST,
                                           D3DPT_LINESTRIP, D3DPT_TRIANGLEFAN, D3DPT_TRIANGLELIST};

    // The shader manager, and in it the permutation being drawn: the shader's number, then a bit for each option.
    FCSE::Relocation<uint8_t**> g_shaders{FCSE::Uplay(0x01609834)};
    constexpr ptrdiff_t kPermutation = 0x30;
    enum : uint32_t { kAaa = 1, kAaaLeaf = 2, kBigLeaf = 46, kCloth = 47, kGrass = 49, kHair = 50, kSkin = 53,
                      kUnlit = 54, kVehicle = 55, kWeapon = 56, kParticle = 57, kTrunk = 71, kWater = 83, kRiver = 85 };
    constexpr uint64_t Bit(int bit) { return 1ull << bit; }
    constexpr uint64_t kShadowPass = Bit(8), kDepthPass = Bit(15), kSkinning = Bit(20);
    constexpr uint64_t kEyes = Bit(40);
    constexpr uint64_t kAdditive = Bit(32) | Bit(35), kDistortion = Bit(40); // a particle's
    // How much warmer smoke makes what is seen through it, where it is thickest. Our own: it is soot in hot gas, thin to a long wave.
    constexpr float kSmokeAdds = 0.42f;
    constexpr float kThrownAdds = 0.25f; // our own guess too: warmed by the blow, and seen in life
    constexpr float kBlood = 1.0f; // from within the body, so warmer than skin; heat_view_ps.hlsl has it too
    // shortcut: a frame's flames past these are left out, as so many are white hot already; raise it if a big fire looks thin.
    constexpr int kMostGlows = 128;
    int g_glows = 0;

    // A D3D9 shader's SetParameters, once before each draw, with the draw's parameter providers. The one whose type is
    // the transform's holds the world matrix by columns, and what is left of the place past the whole metres.
    using ParametersFn = void(__fastcall*)(void* self, void* unused, const uint8_t* const* providers, uint32_t count);
    FCSE::Relocation<ParametersFn> g_parameters{FCSE::Uplay(0x0041B130)};
    FCSE::Relocation<const uint32_t*> g_transformType{FCSE::Uplay(0x016080B4)};
    ParametersFn g_originalParameters = nullptr;
    constexpr ptrdiff_t kWorld = 0x28, kWorldX = 0x34, kWorldY = 0x44, kWorldZ = 0x54;
    constexpr ptrdiff_t kFraction = 0x78;
    bool g_placed = false;
    Vec g_place = {};
    const uint8_t* g_transform = nullptr; // that provider, for as long as the draw lasts

    // All of them, as a particle is told by the one that is its emitter's, which is of this type.
    const uint8_t* g_providers[8] = {};
    uint32_t g_providerCount = 0;
    FCSE::Relocation<const uint32_t*> g_emitterType{FCSE::Uplay(0x01608104)};
    // The emitters by their numbers, and whose turn each number is, in tables that hang from this; each begins with its materials, one
    // for each of the engine's passes, of which it says here which it is at; and in a material what it gives a draw.
    FCSE::Relocation<uint8_t*> g_emitters{FCSE::Uplay(0x00F974F8)};
    FCSE::Relocation<uint32_t*> g_pass{FCSE::Uplay(0x016090EC)};
    constexpr ptrdiff_t kEmitterTable = 0x0C, kNumbers = 0x04, kTurns = 0x0C, kMaterials = 0x04, kMaterialProvider = 0x10;
    std::vector<const uint8_t*> g_smokes, g_waters, g_bloods, g_thrown; // that, of this frame's
    // Whether they are an earlier frame's. Between two frames emitters come and go, and one has the memory of another.
    bool g_emittersOld = true;

    // Registers every vertex shader has: the view and projection from the camera, by rows, the projection by itself, and the camera's
    // place in two parts.
    constexpr size_t kViewProjection = 0, kProjection = 8, kCamera = 45, kCameraFraction = 59;

    // The depth of the first person's arms and gun is laid in the nearest thousandth. Their colour is not, but is projected from 1 cm on,
    // where the world is from 10.
    constexpr float kSqueezed = 0.5f, kGunNearest = 0.05f;
    // The sky's pass is the one drawn at the far end, once all that is solid has its depth.
    constexpr float kSkyNearest = 0.9f;

    void __fastcall ParametersDetour(void* self, void* unused, const uint8_t* const* providers, uint32_t count) {
        if (g_wanted.load(std::memory_order_relaxed)) {
            g_providerCount = (std::min)(count, static_cast<uint32_t>(std::size(g_providers)));
            std::copy_n(providers, g_providerCount, g_providers);
            g_placed = false;
            for (uint32_t i = 0; i < count && !g_placed; i++) {
                const uint8_t* provider = providers[i];
                if (Field<uint32_t>(provider, 0) == *g_transformType) {
                    const Vec part = Field<Vec>(provider, kFraction);
                    g_place = {Field<float>(provider, kWorldX) + part.x, Field<float>(provider, kWorldY) + part.y,
                               Field<float>(provider, kWorldZ) + part.z};
                    g_placed = true;
                    g_transform = provider;
                }
            }
        }
        g_originalParameters(self, unused, providers, count);
    }

    bool SameShape(const D3DSURFACE_DESC& a, const D3DSURFACE_DESC& b) {
        return std::fabs(static_cast<float>(a.Width) * static_cast<float>(b.Height) /
                             (static_cast<float>(a.Height) * static_cast<float>(b.Width)) - 1.0f) < 0.01f;
    }

    // The depth in use, if it is a view of the world's, not a shadow map's or a reflection's.
    const IDirect3DSurface9* WorldDepth(IDirect3DDevice9* device) {
        Ref<IDirect3DSurface9> depth, back;
        device->GetDepthStencilSurface(depth.Out());
        if (depth != g_lookedAt) {
            g_lookedAt = depth;
            D3DSURFACE_DESC shape = {}, screen = {};
            g_isWorld = depth != nullptr && SUCCEEDED(depth->GetDesc(&shape)) &&
                        SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.Out())) &&
                        SUCCEEDED(back->GetDesc(&screen)) && SameShape(shape, screen);
        }
        return g_isWorld ? g_lookedAt : nullptr;
    }

    DWORD State(IDirect3DDevice9* device, D3DRENDERSTATETYPE state) {
        DWORD value = 0;
        device->GetRenderState(state, &value);
        return value;
    }

    bool NearSpot(const Vec& place) {
        return std::any_of(g_seen.spots.begin(), g_seen.spots.end(),
                           [&](const Spot& spot) { return Distance(place, spot.owner) < spot.reach; });
    }

    // What a draw is, or false when it is of no use here. The shader's number says it, whichever mod wrote the shader.
    bool KindOf(uint64_t permutation, Kind& kind) {
        const bool skinned = (permutation & kSkinning) != 0;
        switch (permutation & 0xFF) {
        case kSkin: kind = Kind::Skin; return true;
        case kCloth: kind = Kind::Clothes; return skinned;
        case kHair: kind = Kind::Clothes; return true;
        case kAaaLeaf:
        case kBigLeaf:
        case kGrass:
        case kTrunk: kind = Kind::Plant; return true;
        case kWater:
        case kRiver: kind = Kind::Water; return true;
        case kAaa:
            if (skinned) {
                kind = (permutation & kEyes) != 0 ? Kind::Skin : Kind::Skinned;
                return true;
            }
            [[fallthrough]];
        case kVehicle:
        case kWeapon: kind = Kind::Thing; return true;
        default: return false;
        }
    }

    // The one this frame draws against that depth, or null.
    Canvas* CanvasOf(const IDirect3DSurface9* depth) {
        return depth == nullptr ? nullptr : depth == g_main.depth ? &g_main : depth == g_around.depth ? &g_around : nullptr;
    }

    // Whether this very draw is an emitter's. The engine tells each draw of its queue once what it is made of, and what it draws past
    // that queue nothing: then the shader and all are still the last puff's.
    bool IsPuff() {
        return g_emitterType && std::any_of(g_providers, g_providers + g_providerCount,
                                            [](const uint8_t* provider) { return Field<uint32_t>(provider, 0) == *g_emitterType; });
    }

    // Whether the game shows what it draws. Flat sheets as big as a hill, which its own picture never has, covered the sky here: it also
    // draws only to learn what is in sight, or into pictures of its own. A puff is always drawn by index, in colour, into the scene.
    bool Shows(IDirect3DDevice9* device, const Canvas& canvas, bool indexed) {
        Ref<IDirect3DSurface9> target;
        D3DSURFACE_DESC shape = {};
        D3DVIEWPORT9 viewport = {};
        device->GetRenderTarget(0, target.Out());
        device->GetViewport(&viewport);
        const char* why = !IsPuff()                                                 ? "no emitter gave it"
                          : !indexed                                                ? "it is not drawn as puffs are"
                          : viewport.MinZ >= kSkyNearest                            ? "it is as far as the sky"
                          : (State(device, D3DRS_COLORWRITEENABLE) & 7) == 0        ? "it has no colour"
                          : target == nullptr || FAILED(target->GetDesc(&shape)) || shape.Width != canvas.shape.Width ||
                                  shape.Height != canvas.shape.Height || shape.Format != canvas.shape.Format ? "it goes into another picture"
                                                                                                             : nullptr;
        static const char* said[5] = {};
        if (const auto free = std::find_if(std::begin(said), std::end(said), [&](const char* one) { return one == why || one == nullptr; });
            why != nullptr && free != std::end(said) && *free == nullptr) {
            *free = why;
            FCSE::Logf("heat: passed over what has a particle's shader, as %s", why);
        }
        return why == nullptr;
    }

    std::vector<const uint8_t*> ProvidersOf(const std::vector<Emitter>& emitters) {
        std::vector<const uint8_t*> providers;
        const uint8_t* held = g_emitters && g_pass ? Field<const uint8_t*>(g_emitters.get(), kEmitterTable) : nullptr;
        for (size_t i = 0; held != nullptr && *g_pass.get() < 8 && i < emitters.size(); i++) {
            const auto [number, turn] = emitters[i];
            if (number >= Field<uint32_t>(held, kNumbers) || Field<const uint32_t*>(held, kTurns)[number] != turn) {
                continue;
            }
            const uint8_t* emitter = Field<const uint8_t* const*>(held, 0)[number];
            const uint8_t* materials = emitter != nullptr ? Field<const uint8_t*>(emitter, 0) : nullptr;
            const uint8_t* material = materials != nullptr ? Field<const uint8_t*>(materials, kMaterials + 4 * static_cast<ptrdiff_t>(*g_pass.get())) : nullptr;
            if (material != nullptr) {
                providers.push_back(material + kMaterialProvider);
            }
        }
        return providers;
    }

    // What a particle is. Dust that no blow threw up is no warmer than the ground it is of, and left out; so is water that shines.
    Cloud CloudOf(IDirect3DDevice9* device, bool adds) {
        const auto given = [](const std::vector<const uint8_t*>& ones) {
            return std::find_first_of(g_providers, g_providers + g_providerCount, ones.begin(), ones.end()) != g_providers + g_providerCount;
        };
        const bool water = given(g_waters);
        if (adds) {
            return water ? Cloud::None : Cloud::Flame;
        }
        return State(device, D3DRS_DESTBLEND) != D3DBLEND_INVSRCALPHA ? Cloud::None
               : given(g_thrown)                                      ? Cloud::Thrown
               : water                                                ? Cloud::Water
               : given(g_smokes)                                      ? Cloud::Smoke
               : given(g_bloods)                                      ? Cloud::Blood
                                                                      : Cloud::None;
    }

    void Render(IDirect3DDevice9* device, Canvas& canvas, IDirect3DSurface9* scene, bool whole);

    // Whether what is drawn is the first person's, whose projection begins nearer the eye than the world's. Every particle's shader is given it.
    bool FirstPersons(IDirect3DDevice9* device) {
        float rows[2][4] = {};
        device->GetVertexShaderConstantF(kProjection + 2, rows[0], 2);
        const float nearest = -rows[0][3] / (rows[0][2] * rows[1][2]);
        return std::fabs(rows[1][2]) == 1.0f && nearest > 0.0f && nearest < kGunNearest;
    }

    // The gun's own flash comes after its colour, with which the scene has the gun's depth again, and that cut the front sight's shape out
    // of it. A sight on the gun sees none of that, so through one the flash is over all there is.
    template <class Again>
    void PastGun(IDirect3DDevice9* device, Again again) {
        if (!IsSight(Scope::FittedNow()) || !FirstPersons(device)) {
            again();
            return;
        }
        const DWORD compare = State(device, D3DRS_ZFUNC), stencil = State(device, D3DRS_STENCILENABLE);
        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
        device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        again();
        device->SetRenderState(D3DRS_ZFUNC, compare);
        device->SetRenderState(D3DRS_STENCILENABLE, stencil);
    }

    template <class Fn>
    bool Aside(IDirect3DDevice9* device, Fn draw);

    // What the first person holds is shown over all of the world's heat, so a flame or blood before his hands is drawn on them too, against
    // their own depth. That is projected as the world's is, and his colour, which this goes with, from nearer the eye: it is told theirs.
    template <class Again>
    void BeforeHands(IDirect3DDevice9* device, const D3DVIEWPORT9& viewport, Again again) {
        constexpr UINT kTold[] = {kViewProjection + 2, kProjection + 2}; // what makes the depth, and after it how far ahead that is
        float had[std::size(kTold)][2][4];
        Ref<IDirect3DBaseTexture9> second;
        device->GetTexture(1, second.Out());
        const std::pair<D3DRENDERSTATETYPE, DWORD> states[] = {{D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_ZFUNC, D3DCMP_LESSEQUAL}, {D3DRS_STENCILENABLE, FALSE}};
        DWORD before[std::size(states)];
        for (size_t i = 0; i < std::size(states); i++) {
            before[i] = State(device, states[i].first);
        }
        Aside(device, [&] {
            D3DVIEWPORT9 whole = viewport;
            whole.MinZ = 0.0f;
            whole.MaxZ = 1.0f;
            device->SetViewport(&whole);
            device->SetTexture(1, second);
            for (const auto& [name, value] : states) {
                device->SetRenderState(name, value);
            }
            for (size_t i = 0; i < std::size(kTold); i++) {
                device->GetVertexShaderConstantF(kTold[i], had[i][0], 2);
                float told[4];
                for (int k = 0; k < 4; k++) {
                    told[k] = g_heldView[1][0] * had[i][1][k] + (k == 3 ? g_heldView[1][1] : 0.0f);
                }
                device->SetVertexShaderConstantF(kTold[i], told, 1);
            }
            again();
            for (size_t i = 0; i < std::size(kTold); i++) {
                device->SetVertexShaderConstantF(kTold[i], had[i][0], 1);
            }
        });
        for (size_t i = 0; i < std::size(states); i++) {
            device->SetRenderState(states[i].first, before[i]);
        }
        device->SetTexture(1, second);
        g_composed = false;
        static bool said = false;
        Once(said, "heat: the first flame or blood before the player's own hands is drawn on them");
    }

    // Draws a flame, flash or spark again as it is, into the heat: its light adds up there as in the picture. Of water, smoke and blood
    // only how much it covers is wanted, whatever its colour. At once, as it needs all of its own state; the depth is complete by now.
    template <class Again>
    void AddParticle(IDirect3DDevice9* device, Canvas& canvas, Cloud cloud, Again again) {
        const bool covers = cloud != Cloud::Flame;
        Ref<IDirect3DSurface9> targets[4];
        for (DWORD i = 0; i < 4; i++) {
            device->GetRenderTarget(i, targets[i].Out());
        }
        if (covers && canvas.covered != Cloud::None && canvas.covered != cloud) {
            Render(device, canvas, targets[0], false);
        }
        D3DVIEWPORT9 viewport;
        RECT scissor;
        device->GetViewport(&viewport);
        device->GetScissorRect(&scissor);
        const std::pair<D3DRENDERSTATETYPE, DWORD> alphas[] = {{D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA}, {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                                                               {D3DRS_BLENDOP, D3DBLENDOP_ADD}, {D3DRS_SRCBLEND, D3DBLEND_ZERO}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA}};
        DWORD had[std::size(alphas)];
        for (size_t i = 0; i < std::size(alphas); i++) {
            had[i] = State(device, alphas[i].first);
        }
        for (DWORD i = 1; i < 4; i++) {
            if (targets[i] != nullptr) {
                device->SetRenderTarget(i, nullptr);
            }
        }
        if (SUCCEEDED(device->SetRenderTarget(0, canvas.target))) {
            device->SetViewport(&viewport);
            device->SetScissorRect(&scissor);
            if (covers) {
                for (const auto& [name, value] : alphas) {
                    device->SetRenderState(name, value);
                }
            } else {
                device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
            }
            PastGun(device, again);
            if (g_held && &canvas == &g_main && (cloud == Cloud::Flame || cloud == Cloud::Blood) && FirstPersons(device)) {
                BeforeHands(device, viewport, again);
            }
            for (size_t i = 0; i < std::size(alphas); i++) {
                device->SetRenderState(alphas[i].first, had[i]);
            }
            canvas.changed = true;
            canvas.covered = covers ? cloud : canvas.covered;
            static bool said[6] = {};
            Once(said[static_cast<int>(cloud)], cloud == Cloud::Water   ? "heat: the first falling water is drawn"
                                                : cloud == Cloud::Blood ? "heat: the first blood is drawn"
                                                : cloud == Cloud::Smoke ? "heat: the first smoke is drawn"
                                                : cloud == Cloud::Thrown ? "heat: the first dust or splash of a hit is drawn"
                                                                        : "heat: the first flame or flash is drawn");
        }
        for (DWORD i = 0; i < 4; i++) {
            if (targets[i] != nullptr) {
                device->SetRenderTarget(i, targets[i]);
            }
        }
        device->SetViewport(&viewport);
        device->SetScissorRect(&scissor);
    }

    // The case of a watch on his wrist, Wristwatch's or the game's own, by its triangles; where it is, and the view it was laid with. Its
    // glass, dial and strap are blended, so that they come with the colour, after the sky: without them the wrist shows through it.
    constexpr uint32_t kWatchCases[] = {1234, 1654};
    constexpr float kWatchReach = 0.05f;
    Vec g_watch = {};
    float g_watchView[16] = {};

    // What the engine blends of what is held and is no glass of a gun's, which one must see through: a syrette and its cap, a syringe, a
    // shard out of a wound, a pill and the bottle they come in. By their triangles, as the watch's case.
    constexpr uint32_t kClear[] = {264, 48, 756, 56, 64, 208};
    float g_handView[16] = {}; // the view the first person's things were laid with

    // How far ahead what is drawn begins to be seen, by the view's last two rows.
    float NearestOf(const float (*rows)[4]) {
        const auto along = [&](const float (&row)[4]) { return row[0] * rows[1][0] + row[1] * rows[1][1] + row[2] * rows[1][2]; };
        const float a = along(rows[0]) / along(rows[1]);
        return rows[1][3] - rows[0][3] / a;
    }

    // The sight on the gun looks past its own housing and the gun's irons, where the gun's depth would keep the world from being
    // drawn. So before the first of the world's draws against that depth it is cleared, all of it, as a kick moves the gun from one
    // frame to the next: the gun's colour comes later and needs none of it.
    const IDirect3DSurface9* g_behind = nullptr;
    float g_scale[2] = {1.0f, 1.0f}; // how much the world's view enlarges, across and down, for where that sight points

    void WorldSeen(IDirect3DDevice9* device) {
        if (IsSight(Scope::FittedNow()) && g_viewKnown && WorldDepth(device) != nullptr && NearestOf(g_view + 2) >= kGunNearest) {
            for (int i = 0; i < 2; i++) {
                g_scale[i] = std::hypot(g_view[i][0], g_view[i][1], g_view[i][2]);
            }
        }
    }

    void SightLaid(const Draw& draw) {
        float view[4][4], model[3][4];
        const float* registers = &g_constants[draw.constants];
        std::copy_n(registers + 4 * kViewProjection, 16, view[0]);
        std::copy_n(&Field<float>(g_transform, kWorld), 12, model[0]);
        for (int k = 0; k < 3; k++) {
            model[k][3] = model[k][3] - registers[4 * kCamera + k] - registers[4 * kCameraFraction + k] + (&Field<float>(g_transform, kFraction))[k];
        }
        const float width = static_cast<float>(draw.viewport.Width), height = static_cast<float>(draw.viewport.Height);
        if (Scope::SightDrawn(view, model, g_scale, width, height)) {
            g_behind = draw.depth;
            static bool said = false;
            Once(said, "heat: the sight on the gun is drawn, so its screen has its place");
        }
    }

    void ClearBehind(IDirect3DDevice9* device) {
        D3DVIEWPORT9 viewport;
        if (g_behind != nullptr && SUCCEEDED(device->GetViewport(&viewport)) && viewport.MaxZ >= kSqueezed && WorldDepth(device) == g_behind) {
            device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
            g_behind = nullptr;
        }
    }

    bool Resolve(IDirect3DDevice9* device, IDirect3DSurface9* from, IDirect3DTexture9* to) {
        Ref<IDirect3DSurface9> surface;
        return SUCCEEDED(to->GetSurfaceLevel(0, surface.Out())) &&
               SUCCEEDED(device->StretchRect(from, nullptr, surface, nullptr, D3DTEXF_NONE));
    }

    // A night vision sight sees the light of the world behind the gun, which the scene has, sky, flames and water and all, until the first
    // draw of the gun's colour: the first after the sky that begins so near the eye.
    bool g_lit = false; // whether g_main.picture has it

    void KeepLight(IDirect3DDevice9* device) {
        if (g_lit || g_main.depth == nullptr || !g_viewKnown || !IsNight(Scope::FittedNow()) || NearestOf(g_view + 2) >= kGunNearest ||
            WorldDepth(device) != g_main.depth) {
            return;
        }
        Ref<IDirect3DSurface9> scene;
        g_lit = SUCCEEDED(device->GetRenderTarget(0, scene.Out())) && scene != nullptr && Resolve(device, scene, g_main.picture);
        static bool said = false;
        if (g_lit) {
            Once(said, "heat: the first light behind the gun is kept for a night vision sight");
        }
    }

    // After a draw, while the device still has all that it was made of: keeps it, if it is of something whose heat differs.
    template <class Again>
    void Look(uint8_t* self, bool indexed, uint32_t type, int32_t base, uint32_t least, uint32_t vertices, uint32_t start,
              uint32_t count, Again again) {
        const uint8_t* shaders = *g_shaders.get();
        IDirect3DDevice9* device = Field<IDirect3DDevice9*>(self, kDevice);
        if (shaders == nullptr || device == nullptr || g_broken || type >= std::size(kTypes)) {
            return;
        }
        const uint64_t permutation = Field<uint64_t>(shaders, kPermutation);
        const uint32_t shader = permutation & 0xFF;
        if ((permutation & kShadowPass) != 0) {
            return;
        }
        if (shader == kParticle) {
            if ((g_main.depth != nullptr || g_around.depth != nullptr) && !g_ended && (permutation & kDistortion) == 0 &&
                State(device, D3DRS_ALPHABLENDENABLE) != FALSE) {
                if (std::exchange(g_emittersOld, false)) {
                    g_smokes = ProvidersOf(g_seen.smokes);
                    g_waters = ProvidersOf(g_seen.waters);
                    g_bloods = ProvidersOf(g_seen.bloods);
                    g_thrown = ProvidersOf(g_seen.thrown);
                }
                const Cloud cloud = CloudOf(device, (permutation & kAdditive) != 0);
                Canvas* canvas = cloud != Cloud::None ? CanvasOf(WorldDepth(device)) : nullptr;
                if (canvas != nullptr && Shows(device, *canvas, indexed) && g_glows++ < kMostGlows) {
                    AddParticle(device, *canvas, cloud, again);
                    // Should something still lie over the sky that is not there, this tells what.
                    static uint64_t said[24] = {};
                    const auto free = std::find_if(std::begin(said), std::end(said), [&](uint64_t one) { return one == permutation || one == 0; });
                    if (free != std::end(said) && *free == 0) {
                        *free = permutation;
                        FCSE::Logf("heat: %s by shader %08X%08X, %u triangles, blended %u to %u",
                                   cloud == Cloud::Smoke ? "smoke" : cloud == Cloud::Blood ? "blood" : cloud == Cloud::Water ? "falling water" :
                                   cloud == Cloud::Thrown ? "a hit's dust or splash" : "a flame",
                                   static_cast<unsigned>(permutation >> 32), static_cast<unsigned>(permutation), static_cast<unsigned>(count),
                                   static_cast<unsigned>(State(device, D3DRS_SRCBLEND)), static_cast<unsigned>(State(device, D3DRS_DESTBLEND)));
                    }
                }
            }
            g_providerCount = 0;
            return;
        }
        if (std::exchange(g_seenOld, false)) {
            std::scoped_lock lock(g_mutex);
            g_seen = g_world;
        }
        WorldSeen(device);
        const bool onWatch = g_held && g_placed && (shader == kAaa || shader == kUnlit) && Distance(g_place, g_watch) < kWatchReach &&
                             State(device, D3DRS_ALPHABLENDENABLE) != FALSE;
        const bool clear = !onWatch && shader == kAaa && g_placed && (permutation & (kSkinning | kDepthPass)) == 0 &&
                           std::find(std::begin(kClear), std::end(kClear), count) != std::end(kClear) &&
                           State(device, D3DRS_ALPHABLENDENABLE) != FALSE;
        Kind kind = clear ? Kind::Clear : Kind::Thing;
        if ((!onWatch && !clear && (!KindOf(permutation, kind) || (g_main.depth != nullptr && !g_ended && kind != Kind::Water))) || g_draws.size() >= kMostDraws) {
            return;
        }
        D3DVIEWPORT9 viewport;
        device->GetViewport(&viewport);
        float rows[2][4] = {};
        device->GetVertexShaderConstantF(kViewProjection + 2, rows[0], 2);
        const bool inHand = clear && NearestOf(rows) < kGunNearest;
        const bool first = onWatch || inHand || viewport.MaxZ < kSqueezed;
        if (inHand && !g_held) {
            return;
        }
        if (kind == Kind::Thing && !first && !(g_placed && NearSpot(g_place))) {
            return;
        }
        // The first person's colour is drawn too late, after the sky, so that is taken from the pass that lays its depth.
        if (!onWatch && !clear && (((permutation & kDepthPass) != 0) != first || (kind != Kind::Water && State(device, D3DRS_ALPHABLENDENABLE) != FALSE))) {
            return;
        }
        const IDirect3DSurface9* depth = WorldDepth(device);
        if (depth == nullptr) {
            return;
        }
        Draw draw = {};
        draw.kind = kind;
        draw.first = first;
        draw.exact = kind == Kind::Plant || State(device, D3DRS_ALPHATESTENABLE) != FALSE;
        draw.placed = g_placed;
        draw.place = g_place;
        draw.depth = depth;
        draw.viewport = viewport;
        draw.cull = State(device, D3DRS_CULLMODE);
        draw.bias = State(device, D3DRS_DEPTHBIAS);
        draw.slopeBias = State(device, D3DRS_SLOPESCALEDEPTHBIAS);
        draw.indexed = indexed;
        draw.type = kTypes[type];
        draw.base = base;
        draw.least = least;
        draw.vertices = vertices;
        draw.start = start;
        draw.count = count;
        device->GetVertexShader(draw.shader.Out());
        device->GetVertexDeclaration(draw.declaration.Out());
        device->GetIndices(draw.indices.Out());
        for (UINT i = 0; i < kStreams; i++) {
            auto& stream = draw.streams[i];
            device->GetStreamSource(i, stream.buffer.Out(), &stream.offset, &stream.stride);
            device->GetStreamSourceFreq(i, &stream.frequency);
        }
        for (DWORD i = 0; i < std::size(draw.textures); i++) {
            device->GetTexture(D3DVERTEXTEXTURESAMPLER0 + i, draw.textures[i].Out());
        }
        device->GetVertexShaderConstantB(0, draw.bools, std::size(draw.bools));
        draw.constants = g_constants.size();
        g_constants.resize(draw.constants + kConstants * 4);
        if (draw.shader == nullptr || draw.declaration == nullptr || (indexed && draw.indices == nullptr) ||
            FAILED(device->GetVertexShaderConstantF(0, &g_constants[draw.constants], kConstants))) {
            g_constants.resize(draw.constants);
            return;
        }
        if (first && (onWatch || inHand || g_viewKnown)) {
            std::copy_n(onWatch ? g_watchView : inHand ? g_handView : g_view[0], 16, &g_constants[draw.constants + kViewProjection * 4]);
        }
        if (first && kind == Kind::Skin) {
            std::copy_n(&g_constants[draw.constants + kViewProjection * 4], 16, g_handView);
        }
        if (clear) {
            static bool said[2] = {};
            Once(said[inHand], inHand ? "heat: the first see-through thing in the player's hand is drawn" : "heat: the first see-through thing in the world is drawn");
        }
        if (first && std::find(std::begin(kWatchCases), std::end(kWatchCases), count) != std::end(kWatchCases)) {
            g_watch = g_place;
            std::copy_n(&g_constants[draw.constants + kViewProjection * 4], 16, g_watchView);
        }
        if (const Module sight = Scope::FittedNow(); first && IsSight(sight) && g_placed) {
            const SightSpec& spec = SightOf(sight);
            // The engine may draw both of its materials as one.
            if (count == spec.body || count == spec.body + spec.glass) {
                SightLaid(draw);
            }
        }
        g_draws.push_back(std::move(draw));
    }

    HRESULT __fastcall DrawIndexedDetour(uint8_t* self, void* unused, uint32_t type, int32_t base, uint32_t least,
                                         uint32_t vertices, uint32_t start, uint32_t count) {
        const bool wanted = g_wanted.load(std::memory_order_relaxed);
        g_viewKnown = false;
        g_drawing = wanted;
        if (wanted) {
            ClearBehind(Field<IDirect3DDevice9*>(self, kDevice));
        }
        const HRESULT result = g_originalDrawIndexed(self, unused, type, base, least, vertices, start, count);
        g_drawing = false;
        if (wanted) {
            Look(self, true, type, base, least, vertices, start, count,
                 [&] { g_originalDrawIndexed(self, unused, type, base, least, vertices, start, count); });
        }
        return result;
    }

    HRESULT STDMETHODCALLTYPE PlacedDetour(IDirect3DDevice9* device, D3DPRIMITIVETYPE type, INT base, UINT least, UINT vertices,
                                           UINT start, UINT count) {
        if (g_drawing) {
            g_viewKnown = SUCCEEDED(device->GetVertexShaderConstantF(kViewProjection, g_view[0], 4));
            KeepLight(device);
        }
        return g_originalPlaced(device, type, base, least, vertices, start, count);
    }

    HRESULT __fastcall DrawDetour(uint8_t* self, void* unused, uint32_t type, uint32_t start, uint32_t count) {
        const bool wanted = g_wanted.load(std::memory_order_relaxed);
        if (wanted) {
            ClearBehind(Field<IDirect3DDevice9*>(self, kDevice));
        }
        const HRESULT result = g_originalDraw(self, unused, type, start, count);
        if (wanted) {
            Look(self, false, type, 0, 0, 0, start, count, [&] { g_originalDraw(self, unused, type, start, count); });
        }
        return result;
    }

    HRESULT MakeTarget(IDirect3DDevice9* device, const D3DSURFACE_DESC& shape, D3DFORMAT format, Ref<IDirect3DTexture9>& texture,
                       DWORD usage = D3DUSAGE_RENDERTARGET) {
        return device->CreateTexture(shape.Width, shape.Height, 1, usage, format, D3DPOOL_DEFAULT, texture.Out(), nullptr);
    }

    // The heat's own surface has the scene's samples, so that the scene's depth goes with it.
    bool Make(IDirect3DDevice9* device, Canvas& canvas, const D3DSURFACE_DESC& shape) {
        const D3DSURFACE_DESC& had = canvas.shape;
        if (canvas.target != nullptr && shape.Width == had.Width && shape.Height == had.Height && shape.Format == had.Format &&
            shape.MultiSampleType == had.MultiSampleType && shape.MultiSampleQuality == had.MultiSampleQuality) {
            return true;
        }
        canvas.shape = shape;
        const auto create = [](const uint32_t* code) { return reinterpret_cast<const DWORD*>(code); };
        const bool main = &canvas == &g_main;
        const bool made =
            (g_viewShader != nullptr ||
             (SUCCEEDED(device->CreateVertexShader(create(kHeatQuadVsShader), g_quadShader.Out())) &&
              SUCCEEDED(device->CreatePixelShader(create(kHeatPsShader), g_heatShader.Out())) &&
              SUCCEEDED(device->CreatePixelShader(create(kHeatSpotPsShader), g_spotShader.Out())) &&
              SUCCEEDED(device->CreatePixelShader(create(kHeatRipplePsShader), g_rippleShader.Out())) &&
              SUCCEEDED(device->CreatePixelShader(create(kHeatViewPsShader), g_viewShader.Out())))) &&
            SUCCEEDED(device->CreateRenderTarget(shape.Width, shape.Height, D3DFMT_A8R8G8B8, shape.MultiSampleType,
                                                 shape.MultiSampleQuality, FALSE, canvas.target.Out(), nullptr)) &&
            SUCCEEDED(MakeTarget(device, shape, D3DFMT_A8R8G8B8, canvas.heat)) &&
            SUCCEEDED(MakeTarget(device, shape, shape.Format, canvas.picture)) &&
            (!main || (SUCCEEDED(MakeTarget(device, shape, D3DFMT_A8R8G8B8, g_mask)) &&
                       SUCCEEDED(MakeTarget(device, shape, D3DFMT_A8R8G8B8, g_shown))));
        // Without it the first person's things are flat, and drawn only where the scene has their depth.
        if (made && main && FAILED(MakeTarget(device, shape, static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), g_near, D3DUSAGE_DEPTHSTENCIL))) {
            FCSE::Logf("heat: the card has no depth that shaders can read, so the gun in hand shows no detail");
        }
        FCSE::Logf("heat: %s for %s %ux%u picture, format %u, multisampling %u", made ? "ready" : "its surfaces cannot be made",
                   main ? "a" : "what is past a scope, a", shape.Width, shape.Height, static_cast<unsigned>(shape.Format),
                   static_cast<unsigned>(shape.MultiSampleType));
        g_broken = !made;
        return made;
    }

    constexpr float kRelief = 0.05f; // of things, for each time a spot is twice as bright as what is round it

    // `over` is how much warmer than the ground; `hot` marks the gun whose barrel is.
    void SetHeat(IDirect3DDevice9* device, const Canvas& canvas, float level, float relief, float over = 0.0f, bool hot = false) {
        const float width = static_cast<float>(canvas.shape.Width), height = static_cast<float>(canvas.shape.Height);
        // What keeps the dark from being all noise, and a flashlight in it from adding any: next to nothing where the picture has the depth.
        const float damping = canvas.shape.Format == D3DFMT_A16B16G16R16F ? 0.0002f : 0.004f;
        const float constants[2][4] = {{1.0f / width, 1.0f / height, height / 90.0f, damping}, {level, relief, over, hot ? 1.0f : 0.0f}};
        device->SetPixelShader(g_heatShader);
        device->SetPixelShaderConstantF(0, constants[0], 2);
    }

    void SetQuad(IDirect3DDevice9* device) {
        device->SetVertexShader(g_quadShader);
        for (UINT i = 0; i < kStreams; i++) {
            device->SetStreamSourceFreq(i, 1);
        }
        device->SetFVF(D3DFVF_XYZW);
    }

    void DrawQuad(IDirect3DDevice9* device, const Canvas& canvas, D3DCMPFUNC depth, float level, float relief, float over = 0.0f, float at = 1.0f) {
        // Past the edges, which a pixel's half that Direct3D 9 is off by would leave bare.
        const float corners[] = {-2.0f, 2.0f, at, 1.0f, 2.0f, 2.0f, at, 1.0f, -2.0f, -2.0f, at, 1.0f, 2.0f, -2.0f, at, 1.0f};
        device->SetRenderState(D3DRS_ZFUNC, depth);
        SetHeat(device, canvas, level, relief, over);
        device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, corners, 4 * sizeof(float));
    }

    void SetDraw(IDirect3DDevice9* device, const Draw& draw) {
        device->SetVertexShader(draw.shader);
        device->SetVertexDeclaration(draw.declaration);
        device->SetIndices(draw.indices);
        for (UINT i = 0; i < kStreams; i++) {
            const auto& stream = draw.streams[i];
            device->SetStreamSource(i, stream.buffer, stream.offset, stream.stride);
            device->SetStreamSourceFreq(i, stream.frequency);
        }
        for (DWORD i = 0; i < std::size(draw.textures); i++) {
            device->SetTexture(D3DVERTEXTEXTURESAMPLER0 + i, draw.textures[i]);
        }
        device->SetVertexShaderConstantB(0, draw.bools, std::size(draw.bools));
        device->SetVertexShaderConstantF(0, &g_constants[draw.constants], kConstants);
        device->SetViewport(&draw.viewport);
        device->SetRenderState(D3DRS_CULLMODE, draw.cull);
        device->SetRenderState(D3DRS_DEPTHBIAS, draw.bias);
        device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, draw.slopeBias);
        device->SetRenderState(D3DRS_ZFUNC, draw.exact ? D3DCMP_EQUAL : D3DCMP_LESSEQUAL);
    }

    void Issue(IDirect3DDevice9* device, const Draw& draw) {
        if (draw.indexed) {
            device->DrawIndexedPrimitive(draw.type, draw.base, draw.least, draw.vertices, draw.start, draw.count);
        } else {
            device->DrawPrimitive(draw.type, draw.start, draw.count);
        }
    }

    // How a draw's registers have the eye see: its three ways, by rows with each one's scale, and its place.
    struct Eye {
        const float* rows[3];
        float size[3];
        float a, b; // clip space's z is a * the distance ahead + b
        const float *camera, *part;
        explicit Eye(const Draw& draw) {
            const auto row = [&](size_t i) { return &g_constants[draw.constants + 4 * i]; };
            const float* depth = row(kViewProjection + 2);
            for (size_t i = 0; i < 3; i++) {
                rows[i] = row(kViewProjection + (i < 2 ? i : 3));
                size[i] = std::hypot(rows[i][0], rows[i][1], rows[i][2]);
            }
            a = (depth[0] * rows[2][0] + depth[1] * rows[2][1] + depth[2] * rows[2][2]) / (size[2] * size[2]);
            b = depth[3] - a * rows[2][3];
            camera = row(kCamera);
            part = row(kCameraFraction);
        }
        // Metres to the right, up and ahead: of a way, and of a place in the world.
        void Way(const Vec& way, float (&out)[3]) const {
            for (int k = 0; k < 3; k++) {
                out[k] = (rows[k][0] * way.x + rows[k][1] * way.y + rows[k][2] * way.z) / size[k];
            }
        }
        void See(const Vec& place, float (&out)[3]) const {
            Way({place.x - camera[0] - part[0], place.y - camera[1] - part[1], place.z - camera[2] - part[2]}, out);
            for (int k = 0; k < 3; k++) {
                out[k] += rows[k][3] / size[k];
            }
        }
        // What the shaders are told of it to find the place before the eye of a pixel of that viewport.
        void Describe(const D3DVIEWPORT9& viewport, float (&constants)[2][4]) const {
            const float width = static_cast<float>(viewport.Width), height = static_cast<float>(viewport.Height);
            const float told[2][4] = {{2.0f / width, -2.0f / height, -1.0f - 2.0f * static_cast<float>(viewport.X) / width,
                                       1.0f + 2.0f * static_cast<float>(viewport.Y) / height},
                                      {a, b, 1.0f / size[0], 1.0f / size[1]}};
            std::copy_n(told[0], 8, constants[0]);
        }
    };

    // Over the draw just issued, whose surfaces near the spot take its heat, as far off as g_near has them.
    void DrawSpot(IDirect3DDevice9* device, const Draw& draw, const Spot& spot) {
        const Eye eye(draw);
        float constants[6][4] = {};
        float from[3], to[3], inward[3];
        eye.Describe(draw.viewport, reinterpret_cast<float(&)[2][4]>(constants));
        eye.See(spot.from, from);
        eye.See(spot.to, to);
        eye.Way(spot.inward, inward);
        for (int k = 0; k < 3; k++) {
            constants[2][k] = from[k];
            constants[3][k] = to[k];
            constants[4][k] = inward[k];
        }
        constants[2][3] = spot.radius;
        constants[3][3] = spot.heat * Through(std::hypot(from[0], from[1], from[2]), g_seen.weather);
        constants[4][3] = g_seen.levels.ground;
        constants[5][0] = 1.0f / static_cast<float>(g_main.shape.Width);
        constants[5][1] = 1.0f / static_cast<float>(g_main.shape.Height);
        device->SetPixelShaderConstantF(0, constants[0], std::size(constants));
        Issue(device, draw);
        static bool said = false;
        Once(said, "heat: the first hot spot is drawn, %.1f m ahead", static_cast<double>(from[2]));
    }

    // The nearest of the dead, if this is of one.
    const Body* BodyOf(const Draw& draw) {
        // An entity's own place and its body's are the same, but for a frame's fall.
        constexpr float kSame = 0.25f;
        const Body* nearest = nullptr;
        for (const Body& body : g_seen.dead) {
            if (draw.placed && Distance(body.place, draw.place) < (nearest != nullptr ? Distance(nearest->place, draw.place) : kSame)) {
                nearest = &body;
            }
        }
        static bool said = false;
        if (nearest != nullptr) {
            Once(said, "heat: the first of the dead is drawn, %.0f%% as warm as alive and his trunk %.0f%%",
                 static_cast<double>(100.0f * nearest->warmth), static_cast<double>(100.0f * nearest->trunk.heat));
        }
        return nearest;
    }

    // Skinned, but with a shader that anything may have: worn by someone when it stands exactly where a body does, else
    // a bird or a chicken, unless it is held, or part of something hot.
    Kind Resolved(const Draw& draw) {
        if (draw.kind != Kind::Skinned) {
            return draw.kind;
        }
        for (const Draw& other : g_draws) {
            if ((other.kind == Kind::Skin || other.kind == Kind::Clothes) && other.depth == draw.depth && other.placed &&
                draw.placed && Distance(other.place, draw.place) < 0.05f) {
                return Kind::Clothes;
            }
        }
        return draw.first || !draw.placed || NearSpot(draw.place) ? Kind::Thing : Kind::Clothes;
    }

    // How much of its heat comes through the air to the eye.
    float Reaching(const Draw& draw) {
        const float* camera = &g_constants[draw.constants + kCamera * 4];
        const float* part = &g_constants[draw.constants + kCameraFraction * 4];
        return draw.placed ? Through(Distance(draw.place, {camera[0] + part[0], camera[1] + part[1], camera[2] + part[2]}), g_seen.weather) : 1.0f;
    }

    // How much warmer than the ground the living are.
    float Alive(Kind kind) { return (kind == Kind::Skin ? 0.94f : 0.45f + 0.7f * g_seen.levels.ground) - g_seen.levels.ground; }

    // How warm a thing is, and how much of that is over the ground's.
    std::pair<float, float> LevelOf(const Draw& draw, Kind kind) {
        const Levels& levels = g_seen.levels;
        switch (kind) {
        case Kind::Skin:
        case Kind::Clothes: {
            const Body* body = BodyOf(draw);
            const float over = Alive(kind) * (body != nullptr ? body->warmth : 1.0f) * Reaching(draw);
            return {levels.ground + over, over};
        }
        case Kind::Plant: return {levels.plant, 0.0f};
        case Kind::Water: return {levels.water, 0.0f};
        case Kind::Thing:
        case Kind::Clear:
        case Kind::Skinned: break;
        }
        // What is carried is a little warmer than what lies about.
        return {levels.ground + 0.05f, 0.0f};
    }

    bool OnSpot(const Draw& draw, const Spot& spot) { return draw.placed && Distance(draw.place, spot.owner) < spot.reach; }

    // What the shader is told of the first person's view, by one of its draws: its shape, and where the barrel's heat is.
    void DescribeNear(const Draw& draw, const Spot* hottest) {
        const Eye eye(draw);
        float constants[6][4] = {{}, {}, {0.0f, 0.0f, 0.0f, g_seen.levels.ground}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f, 0.0f},
                                 {static_cast<float>(g_main.shape.Width), static_cast<float>(g_main.shape.Height),
                                  (std::max)(1.0f, std::round(static_cast<float>(draw.viewport.Height) / 700.0f)), 1.0f}};
        eye.Describe(draw.viewport, reinterpret_cast<float(&)[2][4]>(constants));
        eye.Way({0.0f, 0.0f, 1.0f}, reinterpret_cast<float(&)[3]>(constants[2]));
        if (hottest != nullptr) {
            eye.See(hottest->from, reinterpret_cast<float(&)[3]>(constants[3]));
            eye.See(hottest->to, reinterpret_cast<float(&)[3]>(constants[4]));
            constants[3][3] = 0.6f * hottest->radius;
            constants[4][3] = hottest->heat;
        }
        std::copy_n(constants[0], std::size(constants) * 4, g_heldView[0]);
    }

    // Draws to g_mask against g_near, which nothing is in yet unless g_held: neither is the scene's. False where the card has none.
    template <class Fn>
    bool Aside(IDirect3DDevice9* device, Fn draw) {
        Ref<IDirect3DSurface9> target, scene, own, mask;
        if (g_near == nullptr || FAILED(device->GetRenderTarget(0, target.Out())) || FAILED(device->GetDepthStencilSurface(scene.Out())) ||
            FAILED(g_near->GetSurfaceLevel(0, own.Out())) || FAILED(g_mask->GetSurfaceLevel(0, mask.Out()))) {
            return false;
        }
        device->SetTexture(1, nullptr);
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderTarget(0, mask);
        device->SetDepthStencilSurface(own);
        if (!g_held) {
            device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
        }
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        draw();
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderTarget(0, target);
        device->SetDepthStencilSurface(scene);
        return true;
    }

    // As SetDraw, for Aside: at the depth's full reach.
    void SetAside(IDirect3DDevice9* device, const Draw& draw) {
        SetDraw(device, draw);
        D3DVIEWPORT9 whole = draw.viewport;
        whole.MinZ = 0.0f;
        whole.MaxZ = 1.0f;
        device->SetViewport(&whole);
        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    }

    // Lays all that is in the first person's hands by itself: its depth, and what heat each thing has. Then what comes late of a watch.
    void LayNear(IDirect3DDevice9* device) {
        const Draw* told = nullptr;
        const Spot* hottest = nullptr;
        for (const Draw& draw : g_draws) {
            if (!draw.first || draw.depth != g_main.depth) {
                continue;
            }
            told = told != nullptr ? told : &draw;
            for (const Spot& spot : g_seen.spots) {
                if (OnSpot(draw, spot) && Resolved(draw) == Kind::Thing && (hottest == nullptr || spot.heat > hottest->heat)) {
                    hottest = &spot;
                    told = &draw;
                }
            }
        }
        if (told == nullptr) {
            return;
        }
        if (!g_held) {
            DescribeNear(*told, hottest);
        }
        g_composed = false;
        const DWORD writes = State(device, D3DRS_COLORWRITEENABLE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF); // alpha too, from which blood on it takes
        g_held = Aside(device, [&] {
            for (const Draw& draw : g_draws) {
                if (draw.first && draw.depth == g_main.depth) {
                    const Kind kind = Resolved(draw);
                    const auto [level, over] = LevelOf(draw, kind);
                    SetAside(device, draw);
                    SetHeat(device, g_main, level, 0.0f, over, kind == Kind::Thing && hottest != nullptr && OnSpot(draw, *hottest));
                    Issue(device, draw);
                }
            }
        });
        device->SetRenderState(D3DRS_COLORWRITEENABLE, writes);
    }

    // The heat of what is on a hot spot, over that of what it is made of; and of the dead's trunks, over that of their limbs.
    void DrawSpots(IDirect3DDevice9* device, const Canvas& canvas) {
        std::vector<const Draw*> hot;
        std::vector<Spot> trunks; // of each of those, no heat for what is not a body
        for (const Draw& draw : g_draws) {
            if (draw.depth != canvas.depth || draw.first || !draw.placed) {
                continue;
            }
            const Kind kind = Resolved(draw);
            const Body* body = kind == Kind::Skin || kind == Kind::Clothes ? BodyOf(draw) : nullptr;
            if (body != nullptr ? body->trunk.heat > 0.01f : kind == Kind::Thing && NearSpot(draw.place)) {
                hot.push_back(&draw);
                trunks.push_back(body != nullptr ? body->trunk : Spot{});
                trunks.back().heat *= Alive(kind) / (1.0f - g_seen.levels.ground);
            }
        }
        const bool laid = !hot.empty() && Aside(device, [&] {
            device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
            for (const Draw* draw : hot) {
                SetAside(device, *draw);
                SetHeat(device, canvas, 0.0f, 0.0f);
                Issue(device, *draw);
            }
        });
        if (!laid) {
            return;
        }
        device->SetTexture(1, g_near);
        for (const D3DSAMPLERSTATETYPE filter : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER}) {
            device->SetSamplerState(1, filter, D3DTEXF_POINT);
        }
        device->SetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        device->SetPixelShader(g_spotShader);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        for (size_t i = 0; i < hot.size(); i++) {
            SetDraw(device, *hot[i]);
            if (trunks[i].heat > 0.0f) {
                DrawSpot(device, *hot[i], trunks[i]);
                continue;
            }
            for (const Spot& spot : g_seen.spots) {
                if (OnSpot(*hot[i], spot)) {
                    DrawSpot(device, *hot[i], spot);
                }
            }
        }
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device->SetTexture(1, nullptr);
    }

    // For what covers the whole view, after draws that had states of their own.
    void SetWhole(IDirect3DDevice9* device, const Canvas& canvas) {
        const D3DVIEWPORT9 whole = {0, 0, canvas.shape.Width, canvas.shape.Height, 0.0f, 1.0f};
        device->SetViewport(&whole);
        for (const auto& [name, value] : {std::pair{D3DRS_CULLMODE, DWORD{D3DCULL_NONE}}, {D3DRS_DEPTHBIAS, 0}, {D3DRS_SLOPESCALEDEPTHBIAS, 0}}) {
            device->SetRenderState(name, value);
        }
        SetQuad(device);
    }

    // The farther, the less cold plants are than the ground: a leaf as small as a pixel of the core is seen with what is behind it.
    // Told apart they would go from black to grey with every breath of wind.
    void MergeFar(IDirect3DDevice9* device, const Canvas& canvas, const Draw& plant) {
        constexpr int kSteps = 8;
        constexpr float kLeaf = 0.08f, kApart = 10.0f, kMerged = 3.0f; // metres, and as how many of the view's pixels it is seen
        const float coldest = g_seen.levels.plant - 1.5f * kRelief, merged = g_seen.levels.ground - 0.02f;
        if (g_seen.levels.plant >= merged) {
            return;
        }
        const Eye eye(plant);
        const float pixels = kLeaf * eye.size[1] * 0.5f * static_cast<float>(plant.viewport.Height); // a metre ahead
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE); // the warmer of the two
        for (int i = 1; i <= kSteps; i++) {
            const float share = static_cast<float>(i) / kSteps, ahead = std::lerp(pixels / kApart, pixels / kMerged, share);
            DrawQuad(device, canvas, D3DCMP_LESS, std::lerp(coldest, merged, share * (2.0f - share)), 0.0f, 0.0f, eye.a + eye.b / ahead);
        }
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    }

    // Draws what was kept of the view over its heat, a new ground and sky when `whole`, and lets go of it.
    void Replay(IDirect3DDevice9* device, const Canvas& canvas, bool whole, int (&drawn)[kKinds], int& placed, int& first) {
        const auto lay = [&](auto&& wanted) {
            const Draw* last = nullptr;
            for (const Draw& draw : g_draws) {
                if (draw.depth != canvas.depth || !wanted(draw)) {
                    continue;
                }
                const Kind kind = Resolved(draw);
                drawn[static_cast<int>(kind)]++;
                placed += draw.placed;
                first += draw.first;
                if (kind == Kind::Thing || (draw.first && g_held)) {
                    continue;
                }
                const auto [level, over] = LevelOf(draw, kind);
                SetDraw(device, draw);
                SetHeat(device, canvas, level, kind == Kind::Water ? 0.02f : kRelief, over);
                Issue(device, draw);
                last = &draw;
            }
            return last;
        };
        if (whole) {
            SetWhole(device, canvas);
            DrawQuad(device, canvas, D3DCMP_ALWAYS, g_seen.levels.ground, 0.06f);
        }
        const Draw* plant = lay([](const Draw& draw) { return draw.kind == Kind::Plant; });
        if (whole) {
            SetWhole(device, canvas);
            if (plant != nullptr) {
                MergeFar(device, canvas, *plant);
            }
            DrawQuad(device, canvas, D3DCMP_EQUAL, g_seen.levels.sky, 0.02f);
        }
        const auto late = [](const Draw& draw) { return draw.kind == Kind::Water || draw.kind == Kind::Clear; };
        const auto rest = [&](const Draw& draw) { return draw.kind != Kind::Plant && !late(draw); };
        lay([&](const Draw& draw) { return rest(draw) && !draw.first; });
        if (!g_held) {
            DrawSpots(device, canvas);
        }
        if (&canvas == &g_main) {
            LayNear(device);
        }
        lay([&](const Draw& draw) { return rest(draw) && draw.first; });
        lay(late); // covers what is under it
        std::erase_if(g_draws, [&](const Draw& draw) { return draw.depth == canvas.depth; });
        if (g_draws.empty()) {
            g_constants.clear();
        }
    }

    // One line for the first frame that has any of each kind of thing.
    void Report(const int (&drawn)[kKinds], int placed, int first) {
        static uint32_t said = 0;
        uint32_t seen = 1u << 31 | (first > 0 ? 1u << 30 : 0);
        for (int i = 0; i < kKinds; i++) {
            seen |= drawn[i] > 0 ? 1u << i : 0;
        }
        if ((seen & ~said) == 0) {
            return;
        }
        said |= seen;
        FCSE::Logf("heat: a frame of %d skin, %d clothing, %d hot things, %d plants, %d water; %d know their place, %d in "
                   "first person, %u dead, %u hot spots",
                   drawn[0], drawn[1], drawn[3], drawn[4], drawn[5], placed, first, static_cast<unsigned>(g_seen.dead.size()),
                   static_cast<unsigned>(g_seen.spots.size()));
    }

    // Lays the water's level, or blood's, over the heat as far as it covers that, or adds the smoke's or dust's own to what is seen
    // through it, and marks it as uncovered again.
    void Cover(IDirect3DDevice9* device, const Canvas& canvas, Cloud cloud) {
        const float adds = cloud == Cloud::Smoke ? kSmokeAdds : cloud == Cloud::Thrown ? kThrownAdds : 0.0f;
        const std::pair<D3DRENDERSTATETYPE, DWORD> states[] = {
            {D3DRS_ALPHABLENDENABLE, TRUE}, {D3DRS_BLENDOP, D3DBLENDOP_ADD}, {D3DRS_SRCBLEND, D3DBLEND_INVDESTALPHA}, {D3DRS_DESTBLEND, adds > 0.0f ? D3DBLEND_ONE : D3DBLEND_DESTALPHA},
            {D3DRS_SEPARATEALPHABLENDENABLE, TRUE}, {D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD}, {D3DRS_SRCBLENDALPHA, D3DBLEND_ONE}, {D3DRS_DESTBLENDALPHA, D3DBLEND_ZERO},
            {D3DRS_COLORWRITEENABLE, 0xF}};
        for (const auto& [name, value] : states) {
            device->SetRenderState(name, value);
        }
        SetWhole(device, canvas);
        const bool blood = cloud == Cloud::Blood;
        DrawQuad(device, canvas, D3DCMP_ALWAYS, adds > 0.0f ? adds : blood ? kBlood : g_seen.levels.water, 0.0f,
                 adds > 0.0f ? 0.4f * adds : blood ? kBlood - g_seen.levels.ground : 0.0f);
    }

    // Draws the heat of what was kept, over a new sky and ground when `whole`, and falling water or smoke over that. All of the device's state is as it was after.
    void Render(IDirect3DDevice9* device, Canvas& canvas, IDirect3DSurface9* scene, bool whole) {
        if (g_state != nullptr ? FAILED(g_state->Capture()) : FAILED(device->CreateStateBlock(D3DSBT_ALL, g_state.Out()))) {
            return;
        }
        // A state block doesn't hold where in its buffer a stream starts, and the particle that is drawn after this needs that.
        struct {
            Ref<IDirect3DVertexBuffer9> buffer;
            UINT offset, stride;
        } streams[kStreams] = {};
        for (UINT i = 0; i < kStreams; i++) {
            device->GetStreamSource(i, streams[i].buffer.Out(), &streams[i].offset, &streams[i].stride);
        }
        Ref<IDirect3DSurface9> others[3];
        for (DWORD i = 0; i < std::size(others); i++) {
            device->GetRenderTarget(i + 1, others[i].Out());
        }
        // Without it there is no relief, and nothing else is missing.
        if (whole) {
            Resolve(device, scene, canvas.picture);
        }
        for (DWORD i = 0; i < std::size(others); i++) {
            if (others[i] != nullptr) {
                device->SetRenderTarget(i + 1, nullptr);
            }
        }
        const std::pair<D3DRENDERSTATETYPE, DWORD> states[] = {
            {D3DRS_ZENABLE, D3DZB_TRUE}, {D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_STENCILENABLE, FALSE},
            {D3DRS_ALPHATESTENABLE, FALSE}, {D3DRS_ALPHABLENDENABLE, FALSE}, {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
            {D3DRS_BLENDOP, D3DBLENDOP_MAX}, {D3DRS_SRCBLEND, D3DBLEND_ONE}, {D3DRS_DESTBLEND, D3DBLEND_ONE},
            {D3DRS_COLORWRITEENABLE, whole ? 0xFu : 0x7u}, {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID},
            {D3DRS_FOGENABLE, FALSE}, {D3DRS_SRGBWRITEENABLE, FALSE}, {D3DRS_SCISSORTESTENABLE, FALSE},
            {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_CLIPPING, TRUE}, {D3DRS_DEPTHBIAS, 0}, {D3DRS_SLOPESCALEDEPTHBIAS, 0},
            {D3DRS_MULTISAMPLEANTIALIAS, TRUE}, {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            // Nvidia's alpha to coverage is switched on here.
            {D3DRS_ADAPTIVETESS_Y, 0}};
        if (SUCCEEDED(device->SetRenderTarget(0, canvas.target))) {
            for (const auto& [name, value] : states) {
                device->SetRenderState(name, value);
            }
            device->SetTexture(0, canvas.picture);
            const std::pair<D3DSAMPLERSTATETYPE, DWORD> samplers[] = {
                {D3DSAMP_MINFILTER, D3DTEXF_POINT}, {D3DSAMP_MAGFILTER, D3DTEXF_POINT}, {D3DSAMP_MIPFILTER, D3DTEXF_NONE},
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP}, {D3DSAMP_SRGBTEXTURE, FALSE}};
            for (const auto& [name, value] : samplers) {
                device->SetSamplerState(0, name, value);
            }
            int drawn[kKinds] = {}, placed = 0, first = 0;
            Replay(device, canvas, whole, drawn, placed, first);
            Report(drawn, placed, first);
            if (const Cloud cloud = std::exchange(canvas.covered, Cloud::None); cloud != Cloud::None) {
                Cover(device, canvas, cloud);
            }
            canvas.changed = true;
        }
        device->SetRenderTarget(0, scene);
        for (DWORD i = 0; i < std::size(others); i++) {
            if (others[i] != nullptr) {
                device->SetRenderTarget(i + 1, others[i]);
            }
        }
        // Last, as a new target takes the viewport and the scissors with it.
        g_state->Apply();
        for (UINT i = 0; i < kStreams; i++) {
            device->SetStreamSource(i, streams[i].buffer, streams[i].offset, streams[i].stride);
        }
    }

    // How long the plugin's own drawing has kept the game waiting, since that was last asked.
    std::chrono::steady_clock::duration g_spent{};
    struct Spending {
        std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
        ~Spending() { g_spent += std::chrono::steady_clock::now() - from; }
    };

    // A hitch cannot be seen from a test, so the log tells what its frame had to draw. A load is one too. And of a slow second it tells how
    // much was the plugin's: the processor's share, as the card's is not to be had without waiting for it.
    void ReportSlow() {
        static ULONGLONG last = 0;
        static int said = 0;
        const ULONGLONG now = GetTickCount64(), took = now - std::exchange(last, now);
        if (took > 250 && took < 10000 && said < 40) {
            said++;
            FCSE::Logf("heat: a frame took %u ms, with %d flames and flashes", static_cast<unsigned>(took), g_glows);
        }
        static ULONGLONG since = 0;
        static int frames = 0, slow = 0;
        frames++;
        if (now - since >= 1000) {
            if (now - since < 1250 && frames < 45 && slow < 20) {
                slow++;
                FCSE::Logf("heat: %d frames in a second, %d ms of it for the heat, with %d flames and flashes", frames,
                           static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(g_spent).count()), g_glows);
            }
            since = now;
            frames = 0;
            g_spent = {};
        }
    }

    void NewFrame() {
        for (Canvas* canvas : {&g_main, &g_around}) {
            canvas->depth = nullptr;
            canvas->changed = false;
            canvas->covered = Cloud::None;
        }
        g_held = g_composed = g_lit = false;
        g_emittersOld = true;
        g_glows = 0;
    }

    void Forget() {
        g_draws.clear();
        g_constants.clear();
        NewFrame();
        g_seenOld = true;
    }
}

bool NightVision::Heat::Install() {
    if (!g_lock || !g_unlist || !g_free || !g_graphic || !g_bone || !g_shaders || !g_transformType || !g_draw || !g_drawIndexed ||
        !Hook(g_parameters, &ParametersDetour, &g_originalParameters) ||
        !Hook(g_drawIndexed, &DrawIndexedDetour, &g_originalDrawIndexed) || !Hook(g_draw, &DrawDetour, &g_originalDraw)) {
        FCSE::Logf("heat: the game's drawing cannot be hooked, so thermal pictures guess heat from colour");
        g_broken = true;
        return false;
    }
    if (!Hook(g_soldierDamage, &SoldierDamageDetour, &g_originalSoldierDamage) ||
        !Hook(g_animalDamage, &AnimalDamageDetour, &g_originalAnimalDamage)) {
        FCSE::Logf("heat: deaths cannot be hooked, so the dead stay warm");
    }
    if (!Hook(g_activate, &ActivateDetour, &g_originalActivate)) {
        FCSE::Logf("heat: who comes into the world cannot be hooked, so whoever damage did not kill stays warm");
    }
    if (!Hook(g_move, &MoveDetour, &g_originalMove)) {
        FCSE::Logf("heat: vehicles cannot be hooked, so engines stay cold");
    }
    if (!Hook(g_smoke, &SmokeDetour, &g_originalSmoke)) {
        FCSE::Logf("heat: engines' smoke cannot be hooked, so a broken engine is as cold as the rest");
    }
    if (!Hook(g_shot, &ShotDetour, &g_originalShot)) {
        FCSE::Logf("heat: shots cannot be hooked, so barrels stay cold");
    }
    return true;
}

void NightVision::Heat::Want(bool on) {
    static ULONGLONG last = GetTickCount64();
    const ULONGLONG now = GetTickCount64();
    const float seconds = static_cast<float>((std::min)(now - last, ULONGLONG{100})) / 1000.0f;
    last = now;
    g_gameThread = GetCurrentThreadId();
    if (!g_lock || !g_unlist || !g_free || !g_graphic || !g_bone) {
        return;
    }
    const uint8_t* environment = g_environment ? *g_environment.get() : nullptr;
    static float clock = 0.0f;
    const float time = environment != nullptr ? Field<float>(environment, kSecondsFromMidnight) : clock;
    const float passed = std::fmod(time - std::exchange(clock, time) + kDay, kDay);
    // Set back by a little, it has not gone nearly round. Nights slept through count.
    Age(seconds, passed < 0.97f * kDay ? passed : 0.0f);
    if (on) {
        World world;
        if (environment != nullptr) {
            world.weather = WeatherNow(environment);
            world.levels = LevelsAt(time / 3600.0f, world.weather);
        }
        uint8_t* resources = g_resources && g_loaded ? *g_resources.get() : nullptr;
        if (resources != nullptr) {
            world.smokes = EmittersOf(resources, kSmokes);
            world.waters = EmittersOf(resources, kWaters);
            world.bloods = EmittersOf(resources, kBloods);
            world.thrown = EmittersOf(resources, kThrown);
        }
        for (const Life& life : g_lives) {
            if (life.dead >= 0.0f) {
                AddBody(life, world.dead);
            }
        }
        for (const Vehicle& vehicle : g_vehicles) {
            AddVehicle(vehicle, world.spots);
        }
        for (const Gun& gun : g_guns) {
            AddGun(gun, world.spots);
        }
        std::scoped_lock lock(g_mutex);
        std::swap(g_world, world);
    }
    g_wanted = on;
}

void NightVision::Heat::PassEnded(IDirect3DDevice9* device) {
    if (g_broken || !g_wanted) {
        if (g_main.depth != nullptr || !g_draws.empty()) {
            Forget();
        }
        return;
    }
    const Spending spending;
    Ref<IDirect3DSurface9> scene, back;
    device->GetRenderTarget(0, scene.Out());
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.Out());
    if (scene == nullptr || back == nullptr) {
        return;
    }
    if (!std::exchange(g_placedTried, true) &&
        !FCSE::ApiPointer()->Hook(Field<void**>(device, 0)[kDrawIndexedSlot], reinterpret_cast<void*>(&PlacedDetour),
                                  reinterpret_cast<void**>(&g_originalPlaced))) {
        FCSE::Logf("heat: Direct3D's draws cannot be watched, so a gun that Aiming Overhaul moves is seen where it was");
    }
    if (scene != back) {
        if (std::exchange(g_ended, false)) {
            ReportSlow();
            NewFrame();
            g_lastWidth = std::exchange(g_width, 0);
        }
        const IDirect3DSurface9* depth = WorldDepth(device);
        D3DVIEWPORT9 viewport = {};
        D3DSURFACE_DESC shape = {};
        device->GetViewport(&viewport);
        scene->GetDesc(&shape);
        if (depth != nullptr && viewport.MinZ >= kSkyNearest) {
            // The world's comes first. With water in sight one as wide follows it, which has none of the world in it.
            const bool widest = viewport.Width >= g_lastWidth && (g_main.depth == nullptr || viewport.Width > g_width);
            g_width = (std::max)(g_width, static_cast<UINT>(viewport.Width));
            Canvas* canvas = widest ? &g_main : g_scoped && g_main.depth == nullptr && 2 * viewport.Width + 2 >= g_lastWidth ? &g_around : nullptr;
            if (canvas != nullptr && Make(device, *canvas, shape)) {
                canvas->depth = depth;
                Render(device, *canvas, scene, true);
            } else if (depth != g_main.depth) {
                std::erase_if(g_draws, [&](const Draw& draw) { return draw.depth == depth; });
            }
        } else if (Canvas* canvas = CanvasOf(depth); canvas != nullptr && (!g_draws.empty() || canvas->covered != Cloud::None)) {
            Render(device, *canvas, scene, false);
        }
    }
    for (Canvas* canvas : {&g_main, &g_around}) {
        if (canvas->depth != nullptr && std::exchange(canvas->changed, false)) {
            Resolve(device, canvas->target, canvas->heat);
        }
    }
    if (scene == back) {
        g_ended = g_seenOld = true;
        // What was kept of a view that had no sky, or came after it.
        g_draws.clear();
        g_constants.clear();
    }
}

void NightVision::Heat::Reset() {
    Forget();
    g_lookedAt = nullptr;
    g_width = g_lastWidth = 0;
    g_broken = !g_originalDraw;
    for (Canvas* canvas : {&g_main, &g_around}) {
        *canvas = {};
    }
    g_quadShader.Clear();
    g_heatShader.Clear();
    g_spotShader.Clear();
    g_viewShader.Clear();
    g_rippleShader.Clear();
    g_near.Clear();
    g_mask.Clear();
    g_shown.Clear();
    g_state.Clear();
}

IDirect3DTexture9* NightVision::Heat::Texture(IDirect3DDevice9* device, const Screen::Lens& lens) {
    g_scoped = lens.radius > 0.0f;
    if (g_main.depth == nullptr || !g_wanted) {
        return nullptr;
    }
    if (!g_held && !(lens.radius > 0.0f)) {
        return g_main.heat;
    }
    Ref<IDirect3DSurface9> shown;
    if (std::exchange(g_composed, true) || FAILED(g_shown->GetSurfaceLevel(0, shown.Out()))) {
        return g_shown;
    }
    const float width = static_cast<float>(g_main.shape.Width), height = static_cast<float>(g_main.shape.Height);
    float constants[8][4] = {};
    std::copy_n(g_heldView[0], std::size(g_heldView) * 4, constants[0]);
    const float grain[4] = {width, height, g_heldView[5][2], g_held ? 1.0f : 0.0f};
    std::copy_n(grain, 4, constants[5]);
    // Aiming Overhaul's pincushion. With no lens the circle is too small to have a pixel in it.
    constexpr float kPincushion = 0.12f;
    const float glass[2][4] = {{lens.x / width, lens.y / height, (std::max)(lens.radius / height, 1e-5f), width / height},
                               {lens.lookX / width, lens.lookY / height, kPincushion, g_around.depth != nullptr && lens.radius > 0.0f ? 1.0f : 0.0f}};
    std::copy_n(glass[0], 8, constants[6]);
    IDirect3DTexture9* const textures[] = {g_main.heat, g_near, g_mask, g_around.heat};
    for (DWORD i = 0; i < std::size(textures); i++) {
        device->SetTexture(i, textures[i]);
        // The gun's depth and what is on it are read pixel by pixel.
        const DWORD filter = i == 1 || i == 2 ? D3DTEXF_POINT : D3DTEXF_LINEAR;
        device->SetSamplerState(i, D3DSAMP_MINFILTER, filter);
        device->SetSamplerState(i, D3DSAMP_MAGFILTER, filter);
    }
    device->SetRenderTarget(0, shown);
    device->SetPixelShader(g_viewShader);
    device->SetPixelShaderConstantF(0, constants[0], std::size(constants));
    device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    const float quad[4][6] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {width - 0.5f, -0.5f, 0, 1, 1, 0},
                              {-0.5f, height - 0.5f, 0, 1, 0, 1}, {width - 0.5f, height - 0.5f, 0, 1, 1, 1}};
    device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
    for (DWORD i = 0; i < std::size(textures); i++) {
        device->SetTexture(i, nullptr);
        device->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    }
    return g_shown;
}

IDirect3DTexture9* NightVision::Heat::WithoutGun() { return g_main.depth != nullptr && g_wanted ? static_cast<IDirect3DTexture9*>(g_main.heat) : nullptr; }

IDirect3DTexture9* NightVision::Heat::LightWithoutGun() { return g_wanted && g_lit ? static_cast<IDirect3DTexture9*>(g_main.picture) : nullptr; }

IDirect3DTexture9* NightVision::Heat::Near() { return g_main.depth != nullptr && g_wanted && g_held ? static_cast<IDirect3DTexture9*>(g_near) : nullptr; }

void NightVision::Heat::Ripple(IDirect3DDevice9* device, const void* vertices, unsigned triangles, unsigned stride) {
    Ref<IDirect3DSurface9> depth, scene;
    device->GetDepthStencilSurface(depth.Out());
    Canvas* const canvas = CanvasOf(depth);
    if (canvas == nullptr || FAILED(device->GetRenderTarget(0, scene.Out()))) {
        return;
    }
    Ref<IDirect3DBaseTexture9> picture, second;
    Ref<IDirect3DPixelShader9> shader;
    D3DVIEWPORT9 viewport = {};
    RECT scissor;
    device->GetTexture(0, picture.Out());
    device->GetTexture(1, second.Out());
    device->GetPixelShader(shader.Out());
    device->GetViewport(&viewport);
    device->GetScissorRect(&scissor);
    const DWORD writes = State(device, D3DRS_COLORWRITEENABLE);
    if (SUCCEEDED(device->SetRenderTarget(0, canvas->target))) {
        device->SetViewport(&viewport);
        device->SetScissorRect(&scissor);
        device->SetTexture(0, canvas->heat);
        // A sight sees the world behind the gun too.
        device->SetTexture(1, canvas == &g_main && g_held && !IsSight(Scope::FittedNow()) ? static_cast<IDirect3DTexture9*>(g_near) : nullptr);
        device->SetPixelShader(g_rippleShader);
        // Not alpha, by which smoke and falling water know what they cover.
        device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN);
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, triangles, vertices, stride);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, writes);
        device->SetPixelShader(shader);
        canvas->changed = true;
    }
    device->SetTexture(0, picture);
    device->SetTexture(1, second);
    device->SetRenderTarget(0, scene);
    device->SetViewport(&viewport);
    device->SetScissorRect(&scissor);
}
