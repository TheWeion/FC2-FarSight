// The player's entity and pawn, and how he is seen. Game thread.
#pragma once

#include "engine.h"

namespace NightVision::Player {

// The local player's terminal; the entity is behind +4, +8 and the proxy's +0xC.
inline FCSE::Relocation<uint8_t*(__cdecl*)()> g_terminal{FCSE::Uplay(0x00831870)};
// CEntity: waiting for its pending job, which comes before any use of it, and a component by class.
inline FCSE::Relocation<void(__fastcall*)(void*)> g_lock{FCSE::Uplay(0x004DD4F0)};
inline FCSE::Relocation<uint8_t*(__fastcall*)(void*, void*, const uint32_t*)> g_component{FCSE::Uplay(0x004E2CC0)};
// The hierarchy that holds CPawn's class id, and the vehicle a pawn sits in, or null.
inline FCSE::Relocation<const uint8_t*(__cdecl*)()> g_pawnClass{FCSE::Uplay(0x00040A80)};
inline FCSE::Relocation<void*(__cdecl*)(void*)> g_vehicle{FCSE::Uplay(0x000E7330)};
constexpr ptrdiff_t kPawnId = 0x14;
// CPawn's data, and in it the body's graphic component and its effective flags.
constexpr ptrdiff_t kData = 0x10;
constexpr ptrdiff_t kGraphic = 0x0C;
constexpr ptrdiff_t kEffectiveFlags = 0x2D4;
constexpr uint8_t kFirstPerson = 0x80;

// Which map of the keys is in use, by its name: on top of a stack in the terminal's implementation, or one laid over it.
constexpr ptrdiff_t kKeysOver = 0xE4 + 0x28, kKeysOnTop = 0xE4 + 0x4C, kKeysName = 0x68;
inline uint32_t KeysNow() {
    const uint8_t* terminal = g_terminal ? g_terminal() : nullptr;
    const uint8_t* implementation = terminal != nullptr ? Field<const uint8_t*>(terminal, 4) : nullptr;
    if (implementation == nullptr) {
        return 0;
    }
    const uint8_t* over = Field<const uint8_t*>(implementation, kKeysOver);
    const uint8_t* keys = over != nullptr ? over : Field<const uint8_t*>(implementation, kKeysOnTop);
    return keys != nullptr ? Field<uint32_t>(keys, kKeysName) : 0;
}

inline uint8_t* Entity() {
    const uint8_t* terminal = g_terminal && g_lock && g_component ? g_terminal() : nullptr;
    const void* implementation = terminal != nullptr ? Field<const void*>(terminal, 4) : nullptr;
    const void* proxy = implementation != nullptr ? Field<const void*>(implementation, 8) : nullptr;
    return proxy != nullptr ? Field<uint8_t*>(proxy, 0x0C) : nullptr;
}

// The camera he looks through, the active one of those his terminal's implementation has, and the scene camera of it; null outside a session.
using CameraFn = uint8_t*(__fastcall*)(void* object, void* unused);
inline FCSE::Relocation<CameraFn> g_activeCamera{FCSE::Uplay(0x0057C1B0)}, g_sceneCamera{FCSE::Uplay(0x00504CE0)};
constexpr ptrdiff_t kCameras = 0xB8;
inline uint8_t* Camera() {
    uint8_t* implementation = Entity() != nullptr && g_activeCamera ? Field<uint8_t*>(g_terminal(), 4) : nullptr;
    return implementation != nullptr ? g_activeCamera(implementation + kCameras, nullptr) : nullptr;
}
inline const uint8_t* SceneCamera() {
    uint8_t* camera = g_sceneCamera ? Camera() : nullptr;
    return camera != nullptr ? g_sceneCamera(camera, nullptr) : nullptr;
}

inline uint8_t* Component(void* entity, uint32_t type) {
    g_lock(entity);
    return g_component(entity, nullptr, &type);
}

inline uint8_t* Pawn(void* entity) { return g_pawnClass ? Component(entity, Field<uint32_t>(g_pawnClass(), kPawnId)) : nullptr; }
inline uint8_t* Data(const uint8_t* pawn) { return Field<uint8_t*>(pawn, kData); }
inline bool OnFoot(uint8_t* pawn) { return g_vehicle && g_vehicle(pawn) == nullptr; }
inline bool FirstPerson(const uint8_t* pawn) { return (Field<uint8_t>(Data(pawn), kEffectiveFlags) & kFirstPerson) != 0; }

}
