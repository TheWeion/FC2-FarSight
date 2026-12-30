// How it works, and why this way: docs/heat.md.
#include "heat.h"

#include "engine.h"
#include "shaders/heat_near_ps.h"
#include "shaders/heat_ps.h"
#include "shaders/heat_quad_vs.h"
#include "shaders/heat_spot_ps.h"

#include <windows.h>
#include <d3d9.h>

#include <algorithm>
#include <atomic>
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
    };
    struct Body {
        Vec place;
        float warmth; // 1 alive, 0 as cold as the ground
    };
    // The level of each kind of thing, by the time of day.
    struct Levels {
        float sky = 0.03f, ground = 0.32f, plant = 0.29f, water = 0.30f;
    };
    struct World {
        Levels levels;
        std::vector<Body> dead;
        std::vector<Spot> spots;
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
        bool Is(const uint8_t* component) const { return m_proxy == Field<uint8_t*>(component, kComponentProxy); }

    private:
        uint8_t* m_proxy;
    };

    struct Dead {
        Entity entity;
        float seconds = 0.0f;
    };
    struct Vehicle {
        Entity entity;
        bool running = true;
        float engine = 0.35f, exhaust = 0.0f;
    };
    struct Gun {
        Entity entity;
        int32_t muzzle;
        float heat = 0.0f;
    };
    std::vector<Dead> g_dead;
    std::vector<Vehicle> g_vehicles;
    std::vector<Gun> g_guns;
    constexpr size_t kMostTracked = 64;

    // How long each takes, in seconds, to come within a third of where it is going.
    constexpr float kBodyCools = 200.0f;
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

    // The damage a soldier's and an animal's counters component takes, and the health left, a float in a counter.
    using DamageFn = void(__fastcall*)(uint8_t* counters, void* unused, const void* stim);
    FCSE::Relocation<DamageFn> g_soldierDamage{FCSE::Uplay(0x0069C9C0)};
    FCSE::Relocation<DamageFn> g_animalDamage{FCSE::Uplay(0x00711FD0)};
    DamageFn g_originalSoldierDamage = nullptr;
    DamageFn g_originalAnimalDamage = nullptr;
    constexpr ptrdiff_t kHealthCounter = 0x44;
    constexpr ptrdiff_t kCounterValue = 0x10;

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

    void Hurt(DamageFn original, uint8_t* counters, const void* stim, const char* who) {
        original(counters, nullptr, stim);
        const uint8_t* health = Field<const uint8_t*>(counters, kHealthCounter);
        if (health == nullptr || Field<float>(health, kCounterValue) > 0.0f || !OnGameThread("a death") ||
            Find(g_dead, counters) != g_dead.end()) {
            return;
        }
        static bool said = false;
        Once(said, "heat: the first death, of %s, whose body now cools", who);
        MakeRoom(g_dead);
        g_dead.push_back({Entity(counters)});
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

    // Off or on, as a body cools and an engine warms before the goggles come down.
    void Age(float seconds) {
        for (Dead& body : g_dead) {
            body.seconds += seconds;
        }
        for (Vehicle& vehicle : g_vehicles) {
            Ease(vehicle.engine, vehicle.running ? 1.0f : 0.0f, seconds, vehicle.running ? kEngineWarms : kEngineCools);
            Ease(vehicle.exhaust, vehicle.running ? 1.0f : 0.0f, seconds, vehicle.running ? kExhaustWarms : kExhaustCools);
        }
        for (Gun& gun : g_guns) {
            Ease(gun.heat, 0.0f, seconds, kBarrelCools);
        }
        std::erase_if(g_dead, [](const Dead& body) { return body.entity.Get() == nullptr; });
        std::erase_if(g_vehicles, [](const Vehicle& vehicle) {
            return (!vehicle.running && vehicle.engine < 0.03f) || vehicle.entity.Get() == nullptr;
        });
        std::erase_if(g_guns, [](const Gun& gun) { return gun.heat < 0.03f || gun.entity.Get() == nullptr; });
    }

    // The ground follows the sun by some hours, and swings more than plants do; water hardly changes. Rain evens it all out.
    Levels LevelsNow() {
        const uint8_t* environment = g_environment ? *g_environment.get() : nullptr;
        if (environment == nullptr) {
            return {};
        }
        const float hour = Field<float>(environment, kSecondsFromMidnight) / 3600.0f;
        const float day = 0.5f + 0.5f * std::cos((hour - 14.5f) * 3.14159f / 12.0f);
        if (Field<uint8_t>(environment, kRaining) != 0) {
            return {0.14f, 0.26f + 0.06f * day, 0.25f + 0.05f * day, 0.29f};
        }
        return {0.02f + 0.05f * day, 0.22f + 0.22f * day, 0.25f + 0.09f * day, 0.34f - 0.08f * day};
    }

    Vec PlaceIn(const float* matrix) { return {matrix[12], matrix[13], matrix[14]}; }

    // The bone's place in the world; false where the graphic has none such.
    bool BonePlace(uint8_t* graphic, int32_t bone, Vec& place) {
        alignas(16) float matrix[16] = {};
        g_bone(graphic, nullptr, bone, matrix);
        place = PlaceIn(matrix);
        return matrix[15] != 0.0f;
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
        int found = 0;
        for (int32_t i = 0; i < count; i++) {
            for (const auto& [bone, engine] : kPlaces) {
                Vec place;
                if (Field<uint32_t>(bones, i * kBoneSize) == bone && BonePlace(graphic, i, place)) {
                    found++;
                    spots.push_back({place, place, engine ? 0.7f : 0.16f, engine ? 0.8f * vehicle.engine : vehicle.exhaust,
                                     Field<Vec>(entity, kEntityPlace), 5.0f});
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
    };
    constexpr int kKinds = 6;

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
    // This frame's: whether its heat is drawn and against which depth, how wide its view, and whether it is not yet
    // copied to the texture. The frame has ended once the back buffer was drawn to.
    bool g_fresh = false;
    bool g_ended = false;
    bool g_changed = false;
    bool g_seenOld = true; // whether g_seen is an earlier frame's
    const IDirect3DSurface9* g_depth = nullptr;
    // The widest view so far, and the last frame's: a scope's narrower one is not the picture's.
    UINT g_width = 0;
    UINT g_lastWidth = 0;
    // The depth last looked at, and whether it is a view of the world's.
    const IDirect3DSurface9* g_lookedAt = nullptr;
    bool g_isWorld = false;
    bool g_broken = false; // until the device's next reset

    D3DSURFACE_DESC g_shape = {};
    Ref<IDirect3DSurface9> g_target;
    Ref<IDirect3DTexture9> g_heat;
    Ref<IDirect3DTexture9> g_picture;
    Ref<IDirect3DVertexShader9> g_quadShader;
    Ref<IDirect3DPixelShader9> g_heatShader;
    Ref<IDirect3DPixelShader9> g_spotShader;
    Ref<IDirect3DPixelShader9> g_nearShader;
    Ref<IDirect3DTexture9> g_near; // the first person's own depth, which shaders can read; null where the card has none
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
    constexpr D3DPRIMITIVETYPE kTypes[] = {D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLESTRIP, D3DPT_LINELIST,
                                           D3DPT_LINESTRIP, D3DPT_TRIANGLEFAN, D3DPT_TRIANGLELIST};

    // The shader manager, and in it the permutation being drawn: the shader's number, then a bit for each option.
    FCSE::Relocation<uint8_t**> g_shaders{FCSE::Uplay(0x01609834)};
    constexpr ptrdiff_t kPermutation = 0x30;
    enum : uint32_t { kAaa = 1, kAaaLeaf = 2, kBigLeaf = 46, kCloth = 47, kGrass = 49, kHair = 50, kSkin = 53,
                      kVehicle = 55, kWeapon = 56, kParticle = 57, kTrunk = 71, kWater = 83, kRiver = 85 };
    constexpr uint64_t Bit(int bit) { return 1ull << bit; }
    constexpr uint64_t kShadowPass = Bit(8), kDepthPass = Bit(15), kSkinning = Bit(20);
    constexpr uint64_t kEyes = Bit(40);
    constexpr uint64_t kAdditive = Bit(32) | Bit(35), kDistortion = Bit(40); // a particle's

    // A D3D9 shader's SetParameters, once before each draw, with the draw's parameter providers. The one whose type is
    // the transform's holds the world matrix by columns, and what is left of the place past the whole metres.
    using ParametersFn = void(__fastcall*)(void* self, void* unused, const uint8_t* const* providers, uint32_t count);
    FCSE::Relocation<ParametersFn> g_parameters{FCSE::Uplay(0x0041B130)};
    FCSE::Relocation<const uint32_t*> g_transformType{FCSE::Uplay(0x016080B4)};
    ParametersFn g_originalParameters = nullptr;
    constexpr ptrdiff_t kWorldX = 0x34, kWorldY = 0x44, kWorldZ = 0x54;
    constexpr ptrdiff_t kFraction = 0x78;
    bool g_placed = false;
    Vec g_place = {};

    // Registers every vertex shader has: the view and projection from the camera, by rows, and the camera's place in two parts.
    constexpr size_t kViewProjection = 0, kCamera = 45, kCameraFraction = 59;

    // The first person's arms and gun are drawn in the nearest thousandth of the depth.
    constexpr float kSqueezed = 0.5f;
    // The sky's pass is the one drawn at the far end, once all that is solid has its depth.
    constexpr float kSkyNearest = 0.9f;

    void __fastcall ParametersDetour(void* self, void* unused, const uint8_t* const* providers, uint32_t count) {
        if (g_wanted.load(std::memory_order_relaxed)) {
            g_placed = false;
            for (uint32_t i = 0; i < count && !g_placed; i++) {
                const uint8_t* provider = providers[i];
                if (Field<uint32_t>(provider, 0) == *g_transformType) {
                    const Vec part = Field<Vec>(provider, kFraction);
                    g_place = {Field<float>(provider, kWorldX) + part.x, Field<float>(provider, kWorldY) + part.y,
                               Field<float>(provider, kWorldZ) + part.z};
                    g_placed = true;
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

    // Draws a flame, flash or spark again as it is, into the heat: its light adds up there as in the picture. At once,
    // as it needs all of its own state; the depth is complete by now.
    template <class Again>
    void AddGlow(IDirect3DDevice9* device, Again again) {
        Ref<IDirect3DSurface9> targets[4];
        for (DWORD i = 0; i < 4; i++) {
            device->GetRenderTarget(i, targets[i].Out());
        }
        D3DVIEWPORT9 viewport;
        RECT scissor;
        device->GetViewport(&viewport);
        device->GetScissorRect(&scissor);
        const DWORD writes = State(device, D3DRS_COLORWRITEENABLE);
        for (DWORD i = 1; i < 4; i++) {
            if (targets[i] != nullptr) {
                device->SetRenderTarget(i, nullptr);
            }
        }
        if (SUCCEEDED(device->SetRenderTarget(0, g_target))) {
            device->SetViewport(&viewport);
            device->SetScissorRect(&scissor);
            device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED);
            again();
            device->SetRenderState(D3DRS_COLORWRITEENABLE, writes);
            g_changed = true;
            static bool said = false;
            Once(said, "heat: the first flame or flash is drawn");
        }
        for (DWORD i = 0; i < 4; i++) {
            if (targets[i] != nullptr) {
                device->SetRenderTarget(i, targets[i]);
            }
        }
        device->SetViewport(&viewport);
        device->SetScissorRect(&scissor);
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
            if (g_fresh && !g_ended && (permutation & kAdditive) != 0 && (permutation & kDistortion) == 0 &&
                State(device, D3DRS_ALPHABLENDENABLE) != FALSE && WorldDepth(device) == g_depth) {
                AddGlow(device, again);
            }
            return;
        }
        if (std::exchange(g_seenOld, false)) {
            std::scoped_lock lock(g_mutex);
            g_seen = g_world;
        }
        Kind kind;
        if (!KindOf(permutation, kind) || (g_fresh && !g_ended && kind != Kind::Water) || g_draws.size() >= kMostDraws) {
            return;
        }
        D3DVIEWPORT9 viewport;
        device->GetViewport(&viewport);
        const bool first = viewport.MaxZ < kSqueezed;
        if (kind == Kind::Thing && !first && !(g_placed && NearSpot(g_place))) {
            return;
        }
        // The first person's colour is drawn too late, after the sky, so that is taken from the pass that lays its depth.
        if (((permutation & kDepthPass) != 0) != first ||
            (kind != Kind::Water && State(device, D3DRS_ALPHABLENDENABLE) != FALSE)) {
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
        g_draws.push_back(std::move(draw));
    }

    HRESULT __fastcall DrawIndexedDetour(uint8_t* self, void* unused, uint32_t type, int32_t base, uint32_t least,
                                         uint32_t vertices, uint32_t start, uint32_t count) {
        const HRESULT result = g_originalDrawIndexed(self, unused, type, base, least, vertices, start, count);
        if (g_wanted.load(std::memory_order_relaxed)) {
            Look(self, true, type, base, least, vertices, start, count,
                 [&] { g_originalDrawIndexed(self, unused, type, base, least, vertices, start, count); });
        }
        return result;
    }

    HRESULT __fastcall DrawDetour(uint8_t* self, void* unused, uint32_t type, uint32_t start, uint32_t count) {
        const HRESULT result = g_originalDraw(self, unused, type, start, count);
        if (g_wanted.load(std::memory_order_relaxed)) {
            Look(self, false, type, 0, 0, 0, start, count, [&] { g_originalDraw(self, unused, type, start, count); });
        }
        return result;
    }

    // The heat's own surface has the scene's samples, so that the scene's depth goes with it.
    bool Make(IDirect3DDevice9* device, const D3DSURFACE_DESC& shape) {
        if (g_target != nullptr && shape.Width == g_shape.Width && shape.Height == g_shape.Height &&
            shape.Format == g_shape.Format && shape.MultiSampleType == g_shape.MultiSampleType &&
            shape.MultiSampleQuality == g_shape.MultiSampleQuality) {
            return true;
        }
        g_shape = shape;
        const auto create = [](const uint32_t* code) { return reinterpret_cast<const DWORD*>(code); };
        const bool made =
            SUCCEEDED(device->CreateRenderTarget(shape.Width, shape.Height, D3DFMT_A8R8G8B8, shape.MultiSampleType,
                                                 shape.MultiSampleQuality, FALSE, g_target.Out(), nullptr)) &&
            SUCCEEDED(device->CreateTexture(shape.Width, shape.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                            D3DPOOL_DEFAULT, g_heat.Out(), nullptr)) &&
            SUCCEEDED(device->CreateTexture(shape.Width, shape.Height, 1, D3DUSAGE_RENDERTARGET, shape.Format, D3DPOOL_DEFAULT,
                                            g_picture.Out(), nullptr)) &&
            SUCCEEDED(device->CreateVertexShader(create(kHeatQuadVsShader), g_quadShader.Out())) &&
            SUCCEEDED(device->CreatePixelShader(create(kHeatPsShader), g_heatShader.Out())) &&
            SUCCEEDED(device->CreatePixelShader(create(kHeatSpotPsShader), g_spotShader.Out())) &&
            SUCCEEDED(device->CreatePixelShader(create(kHeatNearPsShader), g_nearShader.Out()));
        // Without it the first person's things are flat.
        if (made && FAILED(device->CreateTexture(shape.Width, shape.Height, 1, D3DUSAGE_DEPTHSTENCIL,
                                                 static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), D3DPOOL_DEFAULT,
                                                 g_near.Out(), nullptr))) {
            FCSE::Logf("heat: the card has no depth that shaders can read, so the gun in hand shows no detail");
        }
        FCSE::Logf("heat: %s for a %ux%u picture, format %u, multisampling %u", made ? "ready" : "its surfaces cannot be made",
                   shape.Width, shape.Height, static_cast<unsigned>(shape.Format), static_cast<unsigned>(shape.MultiSampleType));
        g_broken = !made;
        return made;
    }

    bool Resolve(IDirect3DDevice9* device, IDirect3DSurface9* from, IDirect3DTexture9* to) {
        Ref<IDirect3DSurface9> surface;
        return SUCCEEDED(to->GetSurfaceLevel(0, surface.Out())) &&
               SUCCEEDED(device->StretchRect(from, nullptr, surface, nullptr, D3DTEXF_NONE));
    }

    // `over` is how much warmer than the ground.
    void SetHeat(IDirect3DDevice9* device, float level, float relief, float over = 0.0f) {
        const float width = static_cast<float>(g_shape.Width), height = static_cast<float>(g_shape.Height);
        const float constants[2][4] = {{1.0f / width, 1.0f / height, height / 90.0f, 0.0f}, {level, relief, over, 0.0f}};
        device->SetPixelShader(g_heatShader);
        device->SetPixelShaderConstantF(0, constants[0], 2);
    }

    void DrawQuad(IDirect3DDevice9* device, D3DCMPFUNC depth, float level, float relief) {
        // Past the edges, which a pixel's half that Direct3D 9 is off by would leave bare.
        const float corners[] = {-2.0f, 2.0f, 0.0f, 1.0f, 2.0f, 2.0f, 0.0f, 1.0f, -2.0f, -2.0f, 0.0f, 1.0f, 2.0f, -2.0f, 0.0f, 1.0f};
        device->SetRenderState(D3DRS_ZFUNC, depth);
        SetHeat(device, level, relief);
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

    // Over the draw just issued, whose surfaces near the spot take its heat; none where the spot is behind the eye.
    void DrawSpot(IDirect3DDevice9* device, const Draw& draw, const Spot& spot) {
        const float* registers = &g_constants[draw.constants];
        const auto row = [&](size_t i) { return registers + 4 * i; };
        const float* depth = row(kViewProjection + 2);
        const float* ahead = row(kViewProjection + 3);
        const float scale = std::hypot(row(kViewProjection + 1)[0], row(kViewProjection + 1)[1], row(kViewProjection + 1)[2]);
        const auto dot = [](const float* a, const Vec& b) { return a[0] * b.x + a[1] * b.y + a[2] * b.z + a[3]; };
        float ends[4], radii[2], w[2];
        const Vec* points[] = {&spot.from, &spot.to};
        for (int i = 0; i < 2; i++) {
            const float* camera = row(kCamera);
            const float* part = row(kCameraFraction);
            const Vec from = {points[i]->x - camera[0] - part[0], points[i]->y - camera[1] - part[1],
                              points[i]->z - camera[2] - part[2]};
            w[i] = dot(ahead, from);
            if (!(w[i] > 0.02f)) {
                return;
            }
            const float width = static_cast<float>(draw.viewport.Width), height = static_cast<float>(draw.viewport.Height);
            ends[2 * i] = static_cast<float>(draw.viewport.X) + (0.5f + 0.5f * dot(row(kViewProjection), from) / w[i]) * width;
            ends[2 * i + 1] = static_cast<float>(draw.viewport.Y) + (0.5f - 0.5f * dot(row(kViewProjection + 1), from) / w[i]) * height;
            radii[i] = spot.radius * scale / w[i] * 0.5f * height;
        }
        // Clip space's z is a * w + b, so a distance ahead can be put as a plane through all four of its coordinates.
        const float a = (depth[0] * ahead[0] + depth[1] * ahead[1] + depth[2] * ahead[2]) /
                        (ahead[0] * ahead[0] + ahead[1] * ahead[1] + ahead[2] * ahead[2]);
        const float b = depth[3];
        if (!(std::fabs(b) > 1e-6f)) {
            return;
        }
        const float reach = 1.5f * spot.radius;
        const float nearest = (std::min)(w[0], w[1]) - reach, farthest = (std::max)(w[0], w[1]) + reach;
        const float planes[2][4] = {{0.0f, 0.0f, -nearest / b, 1.0f + nearest * a / b},
                                    {0.0f, 0.0f, farthest / b, -1.0f - farthest * a / b}};
        device->SetClipPlane(0, planes[0]);
        device->SetClipPlane(1, planes[1]);
        const float constants[2][4] = {{ends[0], ends[1], ends[2], ends[3]}, {radii[0], radii[1], spot.heat, g_seen.levels.ground}};
        device->SetPixelShaderConstantF(0, constants[0], 2);
        Issue(device, draw);
        static bool said = false;
        Once(said, "heat: the first hot spot is drawn, %.1f m ahead", static_cast<double>(w[0]));
    }

    // Lays the depth of all that is in the first person's hands, by itself and at the depth's full reach.
    void LayNear(IDirect3DDevice9* device, const IDirect3DSurface9* depth) {
        Ref<IDirect3DSurface9> target, scene, own, unused;
        if (g_near == nullptr || FAILED(device->GetRenderTarget(0, target.Out())) || FAILED(device->GetDepthStencilSurface(scene.Out())) ||
            FAILED(g_near->GetSurfaceLevel(0, own.Out())) || FAILED(g_heat->GetSurfaceLevel(0, unused.Out()))) {
            return;
        }
        // A target has to be there, though nothing is written to it.
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderTarget(0, unused);
        device->SetDepthStencilSurface(own);
        device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        device->SetPixelShader(g_spotShader);
        for (const Draw& draw : g_draws) {
            if (draw.first && draw.depth == depth) {
                SetDraw(device, draw);
                D3DVIEWPORT9 whole = draw.viewport;
                whole.MinZ = 0.0f;
                whole.MaxZ = 1.0f;
                device->SetViewport(&whole);
                device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
                Issue(device, draw);
            }
        }
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        device->SetDepthStencilSurface(nullptr);
        device->SetRenderTarget(0, target);
        device->SetDepthStencilSurface(scene);
    }

    // One of the first person's things, its relief from that depth and its barrel's heat where it is, not where it is seen.
    void DrawNear(IDirect3DDevice9* device, const Draw& draw, float level, float over) {
        const float* registers = &g_constants[draw.constants];
        const auto row = [&](size_t i) { return registers + 4 * i; };
        const float* rows[] = {row(kViewProjection), row(kViewProjection + 1), row(kViewProjection + 3)};
        const float* depth = row(kViewProjection + 2);
        float size[3];
        for (int i = 0; i < 3; i++) {
            size[i] = std::hypot(rows[i][0], rows[i][1], rows[i][2]);
        }
        // Clip space's z is a * w + b.
        const float a = (depth[0] * rows[2][0] + depth[1] * rows[2][1] + depth[2] * rows[2][2]) / (size[2] * size[2]);
        const float width = static_cast<float>(draw.viewport.Width), height = static_cast<float>(draw.viewport.Height);
        float constants[6][4] = {
            {2.0f / width, -2.0f / height, -1.0f - 2.0f * static_cast<float>(draw.viewport.X) / width,
             1.0f + 2.0f * static_cast<float>(draw.viewport.Y) / height},
            {a, depth[3], 1.0f / size[0], 1.0f / size[1]},
            {rows[0][2] / size[0], rows[1][2] / size[1], rows[2][2] / size[2], level},
            {0.0f, 0.0f, 0.0f, 1.0f},
            {0.0f, 0.0f, 1.0f, 0.0f},
            {1.0f / static_cast<float>(g_shape.Width), 1.0f / static_cast<float>(g_shape.Height), (std::max)(1.0f, std::round(height / 700.0f)), over}};
        const Spot* hottest = nullptr;
        for (const Spot& spot : g_seen.spots) {
            if (over <= 0.0f && draw.placed && Distance(draw.place, spot.owner) < spot.reach &&
                (hottest == nullptr || spot.heat > hottest->heat)) {
                hottest = &spot;
            }
        }
        if (hottest != nullptr) {
            const Vec* ends[] = {&hottest->from, &hottest->to};
            for (int i = 0; i < 2; i++) {
                const float* camera = row(kCamera);
                const float* part = row(kCameraFraction);
                const Vec at = {ends[i]->x - camera[0] - part[0], ends[i]->y - camera[1] - part[1], ends[i]->z - camera[2] - part[2]};
                for (int k = 0; k < 3; k++) {
                    constants[3 + i][k] = (rows[k][0] * at.x + rows[k][1] * at.y + rows[k][2] * at.z + rows[k][3]) / size[k];
                }
            }
            constants[3][3] = 0.6f * hottest->radius;
            constants[4][3] = hottest->heat;
        }
        device->SetTexture(0, g_near);
        device->SetPixelShader(g_nearShader);
        device->SetPixelShaderConstantF(0, constants[0], std::size(constants));
        Issue(device, draw);
        device->SetTexture(0, g_picture);
    }

    // How warm a body still is, by the nearest of the dead.
    float WarmthOf(const Draw& draw) {
        // An entity's own place and its body's are the same, but for a frame's fall.
        constexpr float kSame = 0.25f;
        const Body* nearest = nullptr;
        for (const Body& body : g_seen.dead) {
            if (draw.placed && Distance(body.place, draw.place) < (nearest != nullptr ? Distance(nearest->place, draw.place) : kSame)) {
                nearest = &body;
            }
        }
        if (nearest == nullptr) {
            return 1.0f;
        }
        static bool said = false;
        Once(said, "heat: the first of the dead is drawn, %.0f%% as warm as alive", static_cast<double>(100.0f * nearest->warmth));
        return nearest->warmth;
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

    // Draws what was kept of the view with this depth over the heat, and lets go of it.
    void Replay(IDirect3DDevice9* device, const IDirect3DSurface9* depth, int (&drawn)[kKinds], int& placed, int& first) {
        const Levels& levels = g_seen.levels;
        const bool shaped = g_near != nullptr && std::any_of(g_draws.begin(), g_draws.end(), [&](const Draw& draw) { return draw.first && draw.depth == depth; });
        if (shaped) {
            LayNear(device, depth);
        }
        // Water last: it covers what is under it.
        for (const bool water : {false, true}) {
            for (const Draw& draw : g_draws) {
                if (draw.depth != depth || (draw.kind == Kind::Water) != water) {
                    continue;
                }
                const Kind kind = Resolved(draw);
                drawn[static_cast<int>(kind)]++;
                placed += draw.placed;
                first += draw.first;
                SetDraw(device, draw);
                float level = 0.0f, relief = 0.05f, over = 0.0f;
                switch (kind) {
                case Kind::Skin:
                case Kind::Clothes: {
                    const float alive = kind == Kind::Skin ? 0.94f : 0.45f + 0.7f * levels.ground;
                    over = (alive - levels.ground) * WarmthOf(draw);
                    level = levels.ground + over;
                    break;
                }
                case Kind::Plant: level = levels.plant; break;
                case Kind::Water: level = levels.water; relief = 0.02f; break;
                case Kind::Thing:
                case Kind::Skinned: break;
                }
                if (draw.first && shaped) {
                    // What is carried is a little warmer than what lies about.
                    DrawNear(device, draw, kind == Kind::Thing ? levels.ground + 0.05f : level, over);
                    continue;
                }
                if (kind != Kind::Thing) {
                    SetHeat(device, level, relief, over);
                    Issue(device, draw);
                    continue;
                }
                device->SetPixelShader(g_spotShader);
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                device->SetRenderState(D3DRS_CLIPPLANEENABLE, D3DCLIPPLANE0 | D3DCLIPPLANE1);
                for (const Spot& spot : g_seen.spots) {
                    if (draw.placed && Distance(draw.place, spot.owner) < spot.reach) {
                        DrawSpot(device, draw, spot);
                    }
                }
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
                device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
            }
        }
        std::erase_if(g_draws, [&](const Draw& draw) { return draw.depth == depth; });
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

    // Draws the heat of what was kept, over a new sky and ground when `whole`. All of the device's state is as it was after.
    void Render(IDirect3DDevice9* device, IDirect3DSurface9* scene, const IDirect3DSurface9* depth, bool whole) {
        if (g_state != nullptr ? FAILED(g_state->Capture()) : FAILED(device->CreateStateBlock(D3DSBT_ALL, g_state.Out()))) {
            return;
        }
        Ref<IDirect3DSurface9> others[3];
        for (DWORD i = 0; i < std::size(others); i++) {
            device->GetRenderTarget(i + 1, others[i].Out());
        }
        // Without it there is no relief, and nothing else is missing.
        if (whole) {
            Resolve(device, scene, g_picture);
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
            {D3DRS_COLORWRITEENABLE, 0xF}, {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID},
            {D3DRS_FOGENABLE, FALSE}, {D3DRS_SRGBWRITEENABLE, FALSE}, {D3DRS_SCISSORTESTENABLE, FALSE},
            {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_CLIPPING, TRUE}, {D3DRS_DEPTHBIAS, 0}, {D3DRS_SLOPESCALEDEPTHBIAS, 0},
            {D3DRS_MULTISAMPLEANTIALIAS, TRUE}, {D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF},
            // Nvidia's alpha to coverage is switched on here.
            {D3DRS_ADAPTIVETESS_Y, 0}};
        if (SUCCEEDED(device->SetRenderTarget(0, g_target))) {
            for (const auto& [name, value] : states) {
                device->SetRenderState(name, value);
            }
            device->SetTexture(0, g_picture);
            const std::pair<D3DSAMPLERSTATETYPE, DWORD> samplers[] = {
                {D3DSAMP_MINFILTER, D3DTEXF_POINT}, {D3DSAMP_MAGFILTER, D3DTEXF_POINT}, {D3DSAMP_MIPFILTER, D3DTEXF_NONE},
                {D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP}, {D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP}, {D3DSAMP_SRGBTEXTURE, FALSE}};
            for (const auto& [name, value] : samplers) {
                device->SetSamplerState(0, name, value);
            }
            if (whole) {
                device->SetVertexShader(g_quadShader);
                for (UINT i = 0; i < kStreams; i++) {
                    device->SetStreamSourceFreq(i, 1);
                }
                device->SetFVF(D3DFVF_XYZW);
                DrawQuad(device, D3DCMP_ALWAYS, g_seen.levels.sky, 0.02f);
                DrawQuad(device, D3DCMP_GREATER, g_seen.levels.ground, 0.06f);
            }
            int drawn[kKinds] = {}, placed = 0, first = 0;
            Replay(device, depth, drawn, placed, first);
            Report(drawn, placed, first);
            g_changed = true;
        }
        device->SetRenderTarget(0, scene);
        for (DWORD i = 0; i < std::size(others); i++) {
            if (others[i] != nullptr) {
                device->SetRenderTarget(i + 1, others[i]);
            }
        }
        // Last, as a new target takes the viewport and the scissors with it.
        g_state->Apply();
    }

    void Forget() {
        g_draws.clear();
        g_constants.clear();
        g_fresh = false;
        g_changed = false;
        g_depth = nullptr;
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
    if (!Hook(g_move, &MoveDetour, &g_originalMove)) {
        FCSE::Logf("heat: vehicles cannot be hooked, so engines stay cold");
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
    Age(seconds);
    if (on) {
        World world;
        world.levels = LevelsNow();
        for (const Dead& body : g_dead) {
            if (const uint8_t* entity = body.entity.Get()) {
                world.dead.push_back({Field<Vec>(entity, kEntityPlace), std::exp(-body.seconds / kBodyCools)});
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
        if (g_fresh || !g_draws.empty()) {
            Forget();
        }
        return;
    }
    Ref<IDirect3DSurface9> scene, back;
    device->GetRenderTarget(0, scene.Out());
    device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.Out());
    if (scene == nullptr || back == nullptr) {
        return;
    }
    if (scene != back) {
        if (std::exchange(g_ended, false)) {
            g_fresh = false;
            g_lastWidth = std::exchange(g_width, 0);
        }
        const IDirect3DSurface9* depth = WorldDepth(device);
        D3DVIEWPORT9 viewport = {};
        D3DSURFACE_DESC shape = {};
        device->GetViewport(&viewport);
        scene->GetDesc(&shape);
        if (depth != nullptr && viewport.MinZ >= kSkyNearest) {
            // The world's comes first. With water in sight one as wide follows it, which has none of the world in it.
            const bool widest = viewport.Width >= g_lastWidth && (!g_fresh || viewport.Width > g_width);
            g_width = (std::max)(g_width, static_cast<UINT>(viewport.Width));
            if (widest && Make(device, shape)) {
                g_depth = depth;
                Render(device, scene, depth, true);
                g_fresh = true;
            } else if (depth != g_depth) {
                std::erase_if(g_draws, [&](const Draw& draw) { return draw.depth == depth; });
            }
        } else if (g_fresh && depth == g_depth && !g_draws.empty()) {
            Render(device, scene, depth, false);
        }
    }
    if (g_fresh && std::exchange(g_changed, false)) {
        Resolve(device, g_target, g_heat);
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
    g_target.Clear();
    g_heat.Clear();
    g_picture.Clear();
    g_quadShader.Clear();
    g_heatShader.Clear();
    g_spotShader.Clear();
    g_nearShader.Clear();
    g_near.Clear();
    g_state.Clear();
}

IDirect3DTexture9* NightVision::Heat::Texture() { return g_fresh && g_wanted ? static_cast<IDirect3DTexture9*>(g_heat) : nullptr; }
