// pace.exe <Dunia.dll>: the player's pace, and whether he is playing, on the game's real image. Steam build only.
#include "../src/input.cpp"
#include "../src/pace.cpp"

#include <windows.h>

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>

bool NightVision::Scope::Selecting() { return false; }

namespace {
    uint8_t* g_base = nullptr;
    std::map<uint32_t, AnimateFn> g_detours;
    float g_given = 0.0f;
    void __fastcall Fake(uint8_t*, void*, float seconds) { g_given = seconds; }

    alignas(16) uint8_t g_entity[0x20], g_terminal[0x10], g_implementation[0x140], g_proxy[0x10], g_playerPawn[0x20], g_other[0x20], g_clock[0x60], g_classes[0x20];
    uint8_t* g_clockAt = g_clock;
    uint8_t* __cdecl Terminal() { return g_terminal; }
    void __fastcall Lock(void*) {}
    uint8_t* __fastcall Component(void* entity, void*, const uint32_t* type) { return entity == g_entity && *type == 0xCAFE ? g_playerPawn : nullptr; }
    const uint8_t* __cdecl Classes() { return g_classes; }

    void Animate(uint32_t rva, uint8_t* pawn, float seconds) {
        uint8_t beautifier[0x20] = {};
        Field<uint8_t*>(beautifier, 0x10) = pawn;
        g_given = -1.0f;
        g_detours.at(rva)(beautifier, nullptr, seconds);
        assert(g_given == seconds);
    }
    bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
}

int main(int argc, char** argv) {
    assert(argc >= 2);
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES));
    assert(g_base != nullptr);
    // The first is the start of an update, reached through its class's table alone; the other is called by the third person's with
    // the seconds that one is given.
    constexpr uint8_t kFirst[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0xB8, 0x54}, kThird[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC};
    assert(Field<uint8_t*>(g_base, 0xE16A9C) == g_base + 0x0A0D40 && std::equal(std::begin(kFirst), std::end(kFirst), g_base + 0x0A0D40));
    // fld [esp+8], push ecx, mov ecx, esi, fstp [esp], call.
    constexpr uint8_t kCall[] = {0xD9, 0x44, 0x24, 0x08, 0x51, 0x8B, 0xCE, 0xD9, 0x1C, 0x24, 0xE8};
    assert(Field<uint8_t*>(g_base, 0xE17364) == g_base + 0x0ACCA0 && std::equal(std::begin(kThird), std::end(kThird), g_base + 0x0AC190));
    assert(std::equal(std::begin(kCall), std::end(kCall), g_base + 0x0ACCE8) && g_base + 0x0ACCF7 + Field<int32_t>(g_base, 0x0ACCF3) == g_base + 0x0AC190);

    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Log = [](const char* line) { std::printf("  log: %s\n", line); };
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; };
    api.ResolveFrom = [](FCSE_GameBuild, uint32_t rva) -> uintptr_t {
        switch (rva) {
        case 0x831870: return reinterpret_cast<uintptr_t>(&Terminal);
        case 0x4DD4F0: return reinterpret_cast<uintptr_t>(&Lock);
        case 0x4E2CC0: return reinterpret_cast<uintptr_t>(&Component);
        case 0x040A80: return reinterpret_cast<uintptr_t>(&Classes);
        case 0x1606360: return reinterpret_cast<uintptr_t>(&g_clockAt);
        default: return reinterpret_cast<uintptr_t>(g_base + rva);
        }
    };
    api.Hook = [](void* target, void* detour, void** original) {
        g_detours[static_cast<uint32_t>(static_cast<uint8_t*>(target) - g_base)] = reinterpret_cast<AnimateFn>(detour);
        *original = reinterpret_cast<void*>(&Fake);
        return true;
    };
    assert(FCSE::Bind(&api) && Pace::Install() && g_detours.size() == 2);
    Field<void*>(g_terminal, 4) = g_implementation;
    Field<void*>(g_proxy, 0xC) = g_entity;
    Field<uint32_t>(g_classes, 0x14) = 0xCAFE;
    double& real = Field<double>(g_clock, 0x40);
    double& scale = Field<double>(g_clock, 0x50);
    real = 0.02;
    scale = 1.0;

    // A menu: no player, and the clock's own speed.
    assert(Near(Pace::Now(), 1.0f));
    Field<void*>(g_implementation, 8) = g_proxy;
    assert(Near(Pace::Now(), 1.0f));
    Animate(0x0A0D40, g_playerPawn, 0.02f);
    assert(Near(Pace::Now(), 1.0f));
    // The world at 30%, the player at 60%: his own, in first person and out of it, and nobody else's.
    scale = 0.3;
    for (const uint32_t rva : {0x0A0D40u, 0x0AC190u}) {
        Animate(rva, g_playerPawn, 0.012f);
        Animate(0x0AC190, g_other, 0.006f);
        assert(Near(Pace::Now(), 0.6f));
    }
    // Both of them at once, and a frame in two halves.
    for (int half = 0; half < 2; half++) {
        Animate(0x0A0D40, g_playerPawn, 0.006f);
        Animate(0x0AC190, g_playerPawn, 0.006f);
    }
    assert(Near(Pace::Now(), 0.6f));
    // Not animated, he is as slow as the world; and what is no speed is none that is used.
    assert(Near(Pace::Now(), 0.3f));
    scale = 0.0;
    assert(Pace::Now() > 0.0f);
    real = 0.0;
    scale = 1.0;
    Animate(0x0A0D40, g_playerPawn, 0.012f);
    assert(Near(Pace::Now(), 1.0f));
    // Paused, everything stands still.
    Field<uint8_t>(g_clock, 0x48) = 1;
    assert(Pace::Now() == 0.0f && Pace::Paused());
    Field<uint8_t>(g_clock, 0x48) = 0;

    // The keys' map now in use is read as the engine does it: mov eax, [ecx+4]; add eax, 0xE4; ret, and in the shop's own code then
    // [eax+0x28], or else [eax+0x4C], and of that +0x68.
    constexpr uint8_t kKeysOf[] = {0x8B, 0x41, 0x04, 0x05, 0xE4, 0x00, 0x00, 0x00, 0xC3};
    assert(std::equal(std::begin(kKeysOf), std::end(kKeysOf), g_base + 0x4FE590));
    const auto has = [&](uint32_t from, uint32_t to, std::initializer_list<uint8_t> code) {
        return std::search(g_base + from, g_base + to, code.begin(), code.end()) != g_base + to;
    };
    assert(has(0x730A70, 0x730A9E, {0x8B, 0x48, 0x28}) && has(0x730A9E, 0x730AA4, {0x8B, 0x40, 0x4C, 0x8B, 0x48, 0x68}));
    alignas(4) uint8_t map[0x70] = {}, over[0x70] = {};
    uint32_t& name = Field<uint32_t>(map, 0x68);
    Field<void*>(g_implementation, 0xE4 + 0x4C) = map;
    name = FCSE::Crc32("default");
    assert(Playing() && Input::Read(false, false).playing);
    name = FCSE::Crc32("driving");
    assert(Playing());
    // The shop's computer, a message and the pause menu lay these over it.
    for (const uint32_t rva : {0xF9B7CCu, 0xF9CBB4u, 0xF9D594u}) {
        name = Field<uint32_t>(g_base, rva);
        assert(name != 0 && !Playing() && !Input::Read(false, false).playing);
    }
    name = FCSE::Crc32("default");
    Field<void*>(g_implementation, 0xE4 + 0x28) = over;
    Field<uint32_t>(over, 0x68) = FCSE::Crc32("pausemenu");
    assert(!Playing());
    Field<void*>(g_implementation, 0xE4 + 0x28) = nullptr;
    Field<uint8_t>(g_clock, 0x48) = 1;
    assert(!Playing());
    Field<uint8_t>(g_clock, 0x48) = 0;
    // The main menu has no player.
    Field<void*>(g_implementation, 8) = nullptr;
    assert(!Playing());
    g_clockAt = nullptr;
    assert(Near(Pace::Now(), 1.0f));
    std::puts("pace: ok");
}
