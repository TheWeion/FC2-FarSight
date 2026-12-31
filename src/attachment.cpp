// Entities the plugin makes and binds to another's bones, kept out of every save.
#include "attachment.h"

#include "engine.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace {
    using NightVision::Field;
    using NightVision::Attachment;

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

    // The graphic component: its skeleton, whose first bone is its root, each beginning with its name; and the viewports it is drawn close
    // to the eye in, as the gun in first person is.
    constexpr uint32_t kGraphic = FCSE::Crc32("CGraphicComponent");
    using SkeletonFn = uint8_t*(__fastcall*)(uint8_t* graphic);
    using SetNearFn = void(__fastcall*)(uint8_t* graphic, void* unused, uint32_t viewports, uint32_t on);
    constexpr size_t kSkeletonSlot = 0x78 / sizeof(uint32_t);
    constexpr size_t kSetNearSlot = 0x98 / sizeof(uint32_t);
    constexpr ptrdiff_t kNear = 0x12C;
    constexpr ptrdiff_t kBones = 0x20;
    constexpr ptrdiff_t kBoneCount = 0x2C;
    constexpr ptrdiff_t kBoneSize = 0xA0, kBonePosed = 0x50;

    // A place in the world is a float, half a millimetre coarse far from the origin. What its rounding leaves out the engine gives, for
    // drawing, to what hangs from a binding that asks for it, as the player's own body does and the gun in his hands does not: so what is
    // on the gun would shake against it. Asking for it, and a graphic component being given it.
    using AskRestFn = void(__fastcall*)(uint8_t* binding, void* unused, uint32_t on);
    using SetRestFn = void(__fastcall*)(uint8_t* graphic, void* unused, const float* rest);
    FCSE::Relocation<AskRestFn> g_askRest{FCSE::Uplay(0x00552BB0)};
    FCSE::Relocation<SetRestFn> g_setRest{FCSE::Uplay(0x00519110)};
    SetRestFn g_originalSetRest = nullptr;
    constexpr ptrdiff_t kRest = 0x1B0;

    // SBindingHierarchyEntry::BuildFrom: notes, for a save or another world, an entity and what is bound to it.
    using BuildFromFn = void(__fastcall*)(void* entry, void* unused, uint8_t* proxy, int mode, const void* layer,
                                          uint32_t changed);
    FCSE::Relocation<BuildFromFn> g_buildFrom{FCSE::Uplay(0x00598C30)};
    BuildFromFn g_originalBuildFrom = nullptr;

    constexpr ULONGLONG kLoadMilliseconds = 10000;

    bool g_ready = false;
    // Every one there is, each a static of the module it belongs to.
    std::vector<Attachment*>& All() {
        static std::vector<Attachment*> all;
        return all;
    }

    uint8_t* EntityIn(const uint8_t* proxy) { return proxy != nullptr ? Field<uint8_t*>(proxy, kEntity) : nullptr; }

    uint8_t* GraphicOf(uint8_t* entity) {
        g_wait(entity);
        return g_component(entity, nullptr, &kGraphic);
    }

    // The bone of that name, or the first; null where there is none.
    const uint8_t* BoneOf(uint8_t* entity, uint32_t name) {
        uint8_t* graphic = GraphicOf(entity);
        uint8_t* skeleton = graphic != nullptr ? Field<SkeletonFn*>(graphic, 0)[kSkeletonSlot](graphic) : nullptr;
        const int32_t count = skeleton != nullptr ? Field<int32_t>(skeleton, kBoneCount) : 0;
        for (int32_t i = 0; i < count; i++) {
            const uint8_t* bone = Field<const uint8_t*>(skeleton, kBones) + i * kBoneSize;
            if (name == Attachment::kRoot || Field<const uint32_t>(bone, 0) == name) {
                return bone;
            }
        }
        return nullptr;
    }

    // What is attached is the plugin's to make again, so it is left out: put last, behind the count, while its parent
    // is noted, and then back as it was.
    void __fastcall BuildFromDetour(void* entry, void* unused, uint8_t* proxy, int mode, const void* layer, uint32_t changed) {
        const uint8_t* entity = EntityIn(proxy);
        const uint8_t* binding = entity != nullptr ? Field<const uint8_t*>(entity, kBinding) : nullptr;
        if (binding != nullptr) {
            uint8_t** children = Field<uint8_t**>(binding, kChildren);
            uint32_t& count = Field<uint32_t>(binding, kChildCount);
            const auto ours = [](const uint8_t* child) {
                const uint8_t* bound = EntityIn(child);
                return bound != nullptr && std::any_of(All().begin(), All().end(), [&](const Attachment* one) { return one->Entity() == bound; });
            };
            if (std::any_of(children, children + count, ours)) {
                const std::vector<uint8_t*> before(children, children + count);
                const auto kept = std::stable_partition(children, children + count, [&](const uint8_t* child) { return !ours(child); });
                count = static_cast<uint32_t>(kept - children);
                g_originalBuildFrom(entry, unused, proxy, mode, layer, changed);
                count = static_cast<uint32_t>(before.size());
                std::copy(before.begin(), before.end(), children);
                return;
            }
        }
        g_originalBuildFrom(entry, unused, proxy, mode, layer, changed);
    }

    void __fastcall SetRestDetour(uint8_t* graphic, void* unused, const float* rest) {
        g_originalSetRest(graphic, unused, rest);
        for (Attachment* one : All()) {
            one->Settle(graphic);
        }
    }
}

namespace NightVision {

bool Attachment::Install() {
    // Without the save's hook a save would keep what nothing takes off again.
    static const bool ready = g_system && g_spawn && g_remove && g_defaultLayer && g_wait && g_component && g_bind && g_unbind &&
                              g_setMatrix && g_setVisible && g_destroyProxy && g_free &&
                              Hook(g_buildFrom, &BuildFromDetour, &g_originalBuildFrom);
    if (!ready) {
        FCSE::Logf("attachment: entities cannot be made or kept out of saves, so nothing is seen on the gun or the head");
    }
    static const bool steady = ready && g_askRest && Hook(g_setRest, &SetRestDetour, &g_originalSetRest);
    if (ready && !steady) {
        FCSE::Logf("attachment: what the world's places are rounded by is not to be had, so what is on the gun shakes a little");
    }
    g_ready = ready;
    return ready;
}

Attachment::Attachment() { All().push_back(this); }

uint8_t* Attachment::Entity() const { return EntityIn(m_proxy); }

const uint8_t* Attachment::Binding() const {
    const uint8_t* entity = Entity();
    return entity != nullptr ? Field<const uint8_t*>(entity, kBinding) : nullptr;
}

void Attachment::Forget() {
    uint8_t* proxy = std::exchange(m_proxy, nullptr);
    if (proxy != nullptr && --Field<int32_t>(proxy, kHolders) == 0) {
        g_destroyProxy(proxy);
        g_free(proxy);
    }
    m_parent = nullptr;
    m_archetype = nullptr;
    m_set = false;
    m_graphic = nullptr;
    m_parentGraphic = nullptr;
}

// The engine has it off its parent's rounded place, and tells either of the two first.
void Attachment::Settle(const uint8_t* graphic) {
    if (m_graphic == nullptr || (graphic != m_graphic && graphic != m_parentGraphic) || Entity() == nullptr) {
        return;
    }
    const float* parents = &Field<const float>(m_parentGraphic, kRest);
    if (graphic == m_graphic) {
        std::copy_n(&Field<const float>(m_graphic, kRest), 3, m_rest);
    }
    const float whole[3] = {m_rest[0] + parents[0], m_rest[1] + parents[1], m_rest[2] + parents[2]};
    g_originalSetRest(m_graphic, nullptr, whole);
}

void Attachment::TakeOff() {
    if (uint8_t* entity = Entity()) {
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
    Forget();
}

void Attachment::Ask() {
    void* system = *g_system.get();
    if (system == nullptr) {
        return;
    }
    EngineString text = {};
    text.text = m_archetype;
    text.length = text.capacity = static_cast<uint32_t>(std::strlen(m_archetype));
    uint32_t layer = 0;
    g_defaultLayer(&layer);
    g_spawn(system, nullptr, &m_proxy, &text, &layer);
    m_asked = GetTickCount64();
}

// The entity, asked for when it is not the one there is; null until it is there.
uint8_t* Attachment::Keep(const uint8_t* parent, const char* archetype) {
    if (!g_ready) {
        return nullptr;
    }
    if (parent != m_parent || archetype != m_archetype) {
        TakeOff();
        m_parent = parent;
        m_archetype = archetype;
        if (archetype != nullptr) {
            Ask();
        }
    }
    uint8_t* entity = Entity();
    if (entity == nullptr) {
        if (m_proxy != nullptr && !m_warned && GetTickCount64() - m_asked > kLoadMilliseconds) {
            m_warned = true;
            FCSE::Logf("attachment: %s has not loaded, so it is not seen", m_archetype);
        }
        return nullptr;
    }
    g_wait(entity);
    return entity;
}

void Attachment::SetMatrix(uint8_t* entity, const float (&matrix)[16]) {
    if (std::exchange(m_set, true) && std::equal(matrix, matrix + 16, m_matrix)) {
        return;
    }
    // The engine reads it with aligned loads.
    alignas(16) float aligned[16];
    std::copy_n(matrix, 16, aligned);
    std::copy_n(matrix, 16, m_matrix);
    g_setMatrix(entity, nullptr, aligned, nullptr);
}

uint8_t* Attachment::Put(const char* archetype, const float (&matrix)[16]) {
    uint8_t* entity = Keep(nullptr, archetype);
    if (entity != nullptr) {
        SetMatrix(entity, matrix);
    }
    return entity;
}

uint8_t* Attachment::Show(uint8_t* parent, const char* archetype, uint32_t bone, const float (&matrix)[16], bool onGun) {
    if (parent == nullptr || archetype == nullptr) {
        parent = nullptr;
        archetype = nullptr;
    }
    uint8_t* entity = Keep(parent, archetype);
    if (entity == nullptr) {
        return nullptr;
    }
    const bool bound = (Field<uint32_t>(entity, kFlags) & kBound) != 0;
    if (!bound) {
        if (bone == kRoot) {
            const uint8_t* root = BoneOf(parent, kRoot);
            if (root == nullptr) {
                return nullptr;
            }
            bone = Field<const uint32_t>(root, 0);
        }
        g_wait(parent);
        ++Field<int32_t>(m_proxy, kHolders);
        g_bind(parent, nullptr, m_proxy, &bone, 0, 0);
        g_wait(entity);
        m_set = false;
        if (onGun && g_originalSetRest != nullptr) {
            m_graphic = GraphicOf(entity);
            m_parentGraphic = GraphicOf(parent);
            std::fill_n(m_rest, 3, 0.0f);
            g_askRest(Field<uint8_t*>(parent, kBinding), nullptr, 1);
        }
    }
    SetMatrix(entity, matrix);
    return entity;
}

bool Attachment::Pose(uint8_t* entity, uint32_t bone, float (&matrix)[16]) {
    const uint8_t* at = BoneOf(entity, bone);
    if (at != nullptr) {
        std::copy_n(&Field<const float>(at, kBonePosed), 16, matrix);
    }
    return at != nullptr;
}

void Attachment::SetVisible(uint8_t* entity, bool visible) {
    g_wait(entity);
    if (visible != ((Field<uint32_t>(entity, kFlags) & kVisible) != 0)) {
        g_setVisible(entity, nullptr, visible);
    }
}

bool Attachment::Near(uint8_t* entity) {
    const uint8_t* graphic = GraphicOf(entity);
    return graphic == nullptr || Field<uint32_t>(graphic, kNear) != 0;
}

void Attachment::DrawAs(uint8_t* parent, uint8_t* entity) {
    const uint8_t* from = GraphicOf(parent);
    uint8_t* to = GraphicOf(entity);
    if (from == nullptr || to == nullptr) {
        return;
    }
    const uint32_t want = Field<uint32_t>(from, kNear);
    const uint32_t have = Field<uint32_t>(to, kNear);
    if (want != have) {
        Field<SetNearFn*>(to, 0)[kSetNearSlot](to, nullptr, want != 0 ? want : have, want != 0);
    }
    SetVisible(entity, (Field<uint32_t>(parent, kFlags) & kVisible) != 0);
}

}
