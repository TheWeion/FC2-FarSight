#include "scope_model.h"

#include "engine.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace {
    using NightVision::Field;
    using NightVision::Module;

    // The entity system: an entity made from an archetype of the layer's, in the mission's default layer, given
    // as its counted proxy, which holds the entity once it has loaded; and one removed by its id.
    struct EngineString {
        void* allocator;
        const char* text;
        uint32_t unused[3];
        uint32_t length, capacity; // under 16, the text would be inside
    };
    static_assert(sizeof(void*) != 4 || sizeof(EngineString) == 0x1C);
    using SpawnFn = void(__fastcall*)(void* system, void* unused, uint8_t** proxy, const EngineString* archetype,
                                      const uint32_t* layer);
    using ByIdFn = void(__fastcall*)(void* owner, void* unused, uint32_t low, uint32_t high);
    using LayerFn = void(__cdecl*)(uint32_t* layer);
    FCSE::Relocation<void**> g_system{FCSE::Uplay(0x01644E80)};
    FCSE::Relocation<SpawnFn> g_spawn{FCSE::Uplay(0x004EAA80)};
    FCSE::Relocation<ByIdFn> g_remove{FCSE::Uplay(0x004EA390)};
    FCSE::Relocation<LayerFn> g_defaultLayer{FCSE::Uplay(0x00580A60)};

    // CEntity's: waiting for its job, before anything else is asked of it; binding a child, whose proxy it lets
    // go of, to a bone, and unbinding it; its matrix, in its parent's space once bound; and whether it is drawn.
    using EntityFn = void(__fastcall*)(uint8_t* entity);
    using ComponentFn = uint8_t*(__fastcall*)(uint8_t* entity, void* unused, const uint32_t* type);
    using BindFn = void(__fastcall*)(uint8_t* entity, void* unused, uint8_t* child, const uint32_t* bone, uint32_t, uint32_t);
    using SetMatrixFn = void(__fastcall*)(uint8_t* entity, void* unused, const float* matrix, void* component);
    using SetVisibleFn = void(__fastcall*)(uint8_t* entity, void* unused, uint32_t visible);
    FCSE::Relocation<EntityFn> g_wait{FCSE::Uplay(0x004DD4F0)};
    FCSE::Relocation<ComponentFn> g_component{FCSE::Uplay(0x004E2CC0)};
    FCSE::Relocation<BindFn> g_bind{FCSE::Uplay(0x004E11B0)};
    FCSE::Relocation<ByIdFn> g_unbind{FCSE::Uplay(0x004E01D0)};
    FCSE::Relocation<SetMatrixFn> g_setMatrix{FCSE::Uplay(0x004DF440)};
    FCSE::Relocation<SetVisibleFn> g_setVisible{FCSE::Uplay(0x004DDB20)};
    constexpr ptrdiff_t kId = 0x08;
    constexpr ptrdiff_t kFlags = 0x70;
    constexpr uint32_t kVisible = 0x100;
    constexpr uint32_t kBound = 0x400;
    // What binds it: its parent's proxy, and those of what is bound to it.
    constexpr ptrdiff_t kBinding = 0x78;
    constexpr ptrdiff_t kParent = 0x18;
    constexpr ptrdiff_t kChildren = 0x2C;
    constexpr ptrdiff_t kChildCount = 0x30;

    // A proxy: how many hold it, its entity, and what frees it with the last of them.
    constexpr ptrdiff_t kHolders = 0x08;
    constexpr ptrdiff_t kEntity = 0x0C;
    using FreeFn = void(__cdecl*)(void* memory);
    FCSE::Relocation<EntityFn> g_destroyProxy{FCSE::Uplay(0x0029B7F0)};
    FCSE::Relocation<FreeFn> g_free{FCSE::Uplay(0x00228AD0)};

    // The graphic component: its skeleton, whose first bone's name comes first, the viewports it is drawn close
    // to the eye in, as the gun in first person is, and its shadow.
    constexpr uint32_t kGraphic = FCSE::Crc32("CGraphicComponent");
    using SkeletonFn = uint8_t*(__fastcall*)(uint8_t* graphic);
    using SetNearFn = void(__fastcall*)(uint8_t* graphic, void* unused, uint32_t viewports, uint32_t on);
    constexpr size_t kSkeletonSlot = 0x78 / sizeof(uint32_t);
    constexpr size_t kSetNearSlot = 0x98 / sizeof(uint32_t);
    constexpr ptrdiff_t kNear = 0x12C;
    constexpr ptrdiff_t kBones = 0x20;
    constexpr ptrdiff_t kBoneCount = 0x2C;

    // SBindingHierarchyEntry::BuildFrom: notes, for a save or another world, an entity and what is bound to it.
    using BuildFromFn = void(__fastcall*)(void* entry, void* unused, uint8_t* proxy, int mode, const void* layer,
                                          uint32_t changed);
    FCSE::Relocation<BuildFromFn> g_buildFrom{FCSE::Uplay(0x00598C30)};
    BuildFromFn g_originalBuildFrom = nullptr;

    constexpr const char* kArchetypes[] = {"", "NightVision.ScopeModuleNV", "NightVision.ScopeModuleThermal"};
    constexpr ULONGLONG kLoadMilliseconds = 10000;

    bool g_ready = false;
    // The gun it is for, only ever compared, and the module's proxy.
    const uint8_t* g_gun = nullptr;
    Module g_module = Module::None;
    uint8_t* g_proxy = nullptr;
    ULONGLONG g_asked = 0;
    bool g_warned = false;

    uint8_t* EntityIn(const uint8_t* proxy) { return proxy != nullptr ? Field<uint8_t*>(proxy, kEntity) : nullptr; }

    uint8_t* GraphicOf(uint8_t* entity) {
        g_wait(entity);
        return g_component(entity, nullptr, &kGraphic);
    }

    void LetGo() {
        uint8_t* proxy = std::exchange(g_proxy, nullptr);
        if (proxy != nullptr && --Field<int32_t>(proxy, kHolders) == 0) {
            g_destroyProxy(proxy);
            g_free(proxy);
        }
        g_gun = nullptr;
        g_module = Module::None;
    }

    void TakeOff() {
        if (uint8_t* entity = EntityIn(g_proxy)) {
            g_wait(entity);
            const uint32_t low = Field<uint32_t>(entity, kId);
            const uint32_t high = Field<uint32_t>(entity, kId + 4);
            const auto* binding = Field<const uint8_t*>(entity, kBinding);
            uint8_t* parent = binding != nullptr ? EntityIn(Field<const uint8_t*>(binding, kParent)) : nullptr;
            if (parent != nullptr && (Field<uint32_t>(entity, kFlags) & kBound) != 0) {
                g_wait(parent);
                g_unbind(parent, nullptr, low, high);
            }
            if (void* system = *g_system.get()) {
                g_remove(system, nullptr, low, high);
            }
        }
        LetGo();
    }

    void Ask(Module module) {
        void* system = *g_system.get();
        if (system == nullptr) {
            return;
        }
        const char* name = kArchetypes[static_cast<size_t>(module)];
        EngineString text = {};
        text.text = name;
        text.length = text.capacity = static_cast<uint32_t>(std::strlen(name));
        uint32_t layer = 0;
        g_defaultLayer(&layer);
        g_spawn(system, nullptr, &g_proxy, &text, &layer);
        g_asked = GetTickCount64();
    }

    // To the gun's root bone, whose space its model's is.
    bool PutOn(uint8_t* gun, uint8_t* entity, const float (&at)[3]) {
        uint8_t* graphic = GraphicOf(gun);
        uint8_t* skeleton = graphic != nullptr ? Field<SkeletonFn*>(graphic, 0)[kSkeletonSlot](graphic) : nullptr;
        if (skeleton == nullptr || Field<int32_t>(skeleton, kBoneCount) < 1) {
            return false;
        }
        const uint32_t root = *Field<const uint32_t*>(skeleton, kBones);
        ++Field<int32_t>(g_proxy, kHolders);
        g_bind(gun, nullptr, g_proxy, &root, 0, 0);
        g_wait(entity);
        alignas(16) const float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1};
        g_setMatrix(entity, nullptr, matrix, nullptr);
        return true;
    }

    // Drawn when and as the gun is: hidden with it, and close to the eye in the same viewports.
    void DrawAs(uint8_t* gun, uint8_t* entity) {
        const uint8_t* from = GraphicOf(gun);
        uint8_t* to = GraphicOf(entity);
        if (from == nullptr || to == nullptr) {
            return;
        }
        const uint32_t want = Field<uint32_t>(from, kNear);
        const uint32_t have = Field<uint32_t>(to, kNear);
        if (want != have) {
            Field<SetNearFn*>(to, 0)[kSetNearSlot](to, nullptr, want != 0 ? want : have, want != 0);
        }
        const uint32_t visible = Field<uint32_t>(gun, kFlags) & kVisible;
        if (visible != (Field<uint32_t>(entity, kFlags) & kVisible)) {
            g_setVisible(entity, nullptr, visible != 0);
        }
    }

    // The module is the plugin's to make again, so it is left out: put last, behind the count, while its gun is noted.
    void __fastcall BuildFromDetour(void* entry, void* unused, uint8_t* proxy, int mode, const void* layer, uint32_t changed) {
        const uint8_t* entity = EntityIn(proxy);
        const uint8_t* binding = entity != nullptr && g_proxy != nullptr ? Field<const uint8_t*>(entity, kBinding) : nullptr;
        if (binding != nullptr) {
            uint8_t** children = Field<uint8_t**>(binding, kChildren);
            uint32_t& count = Field<uint32_t>(binding, kChildCount);
            uint8_t** end = children + count;
            const uint8_t* module = EntityIn(g_proxy);
            uint8_t** ours = std::find_if(children, end, [module](const uint8_t* child) {
                return module != nullptr && EntityIn(child) == module;
            });
            if (ours != end) {
                std::rotate(ours, ours + 1, end);
                --count;
                g_originalBuildFrom(entry, unused, proxy, mode, layer, changed);
                ++count;
                std::rotate(ours, end - 1, end);
                return;
            }
        }
        g_originalBuildFrom(entry, unused, proxy, mode, layer, changed);
    }
}

bool NightVision::Scope::InstallModel() {
    // Without the save's hook a save would keep a module nothing takes off again.
    g_ready = g_system && g_spawn && g_remove && g_defaultLayer && g_wait && g_component && g_bind && g_unbind &&
              g_setMatrix && g_setVisible && g_destroyProxy && g_free &&
              Hook(g_buildFrom, &BuildFromDetour, &g_originalBuildFrom);
    if (!g_ready) {
        FCSE::Logf("scope: entities cannot be made or kept out of saves, so the modules are not seen on the gun");
    }
    return g_ready;
}

void NightVision::Scope::ShowModel(uint8_t* gun, Module module, const float (&at)[3]) {
    if (!g_ready) {
        return;
    }
    if (gun == nullptr || module == Module::None) {
        gun = nullptr;
        module = Module::None;
    }
    if (gun != g_gun || module != g_module) {
        TakeOff();
        g_gun = gun;
        g_module = module;
        if (module != Module::None) {
            Ask(module);
        }
    }
    uint8_t* entity = EntityIn(g_proxy);
    if (entity == nullptr) {
        if (g_proxy != nullptr && !g_warned && GetTickCount64() - g_asked > kLoadMilliseconds) {
            g_warned = true;
            FCSE::Logf("scope: %s has not loaded, so the module is not seen on the gun", kArchetypes[static_cast<size_t>(module)]);
        }
        return;
    }
    g_wait(entity);
    if ((Field<uint32_t>(entity, kFlags) & kBound) == 0 && !PutOn(gun, entity, at)) {
        return;
    }
    DrawAs(gun, entity);
}

void NightVision::Scope::ForgetModel() { LetGo(); }
