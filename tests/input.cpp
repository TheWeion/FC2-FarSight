// The game's signals, which the goggles' key and the hand keep to themselves: tests/run.sh.
#include <windows.h>
namespace {
    bool g_isDown[256] = {};
    short KeyState(int code) { return static_cast<short>(g_isDown[code] ? 0x8000 : 0); }
}
#define GetAsyncKeyState KeyState
#include "../src/input.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

namespace {
    bool g_selecting = false;
    // What the game was sent, and as Weapon Customization's is, a selector that a change of weapon closes.
    uint32_t g_got = 0;
    int g_calls = 0;
    bool __fastcall FakeDispatch(void*, void*, uint32_t* signal, void*) {
        g_calls++;
        g_got = g_selecting && *signal == kNext ? kTaken : *signal;
        g_selecting = g_selecting && *signal != kNext;
        return true;
    }
    uint32_t Send(uint32_t name, float turned = 0.0f, uint32_t fired = 1) {
        uint32_t signal[5] = {name};
        Field<float>(signal, kTurned) = turned;
        signal[kFired / 4] = fired;
        DispatchDetour(nullptr, nullptr, signal, nullptr);
        return g_got;
    }
}
bool NightVision::Scope::Selecting() { return g_selecting; }
float NightVision::Pace::Now() { return 1.0f; }
bool NightVision::Pace::Paused() { return false; }

int main() {
    g_originalDispatch = &FakeDispatch;
    constexpr uint32_t kReload = FCSE::Crc32("reload"), kInspect = FCSE::Crc32("cyclebreaker");
    // The game's own while the key is up.
    for (const uint32_t name : {kWheels[0], kWheels[1], kNext, kNumbers[2], kReload, kInspect}) {
        assert(Send(name, 1.0f) == name);
    }
    assert(g_steps == 0);
    // The key down, every wheel's is the picker's, toward him down the list; and firing goes on.
    g_holding = true;
    for (const uint32_t name : kWheels) {
        assert(Send(name, -1.0f) == kTaken);
    }
    assert(g_steps == 4 && Send(kWheels[0], 1.0f) == kTaken && g_steps == 3);
    // Not turned this frame it is still kept from the game, and moves nothing.
    assert(Send(kWheels[0], 1.0f, 0) == kTaken && Send(kWheels[0]) == kTaken && g_steps == 3);
    assert(Send(kNext) == kTaken && Send(kPrevious) == kTaken && g_steps == 3 && Send(kNumbers[0]) == kTaken);
    assert(Send(FCSE::Crc32("startshooting")) == FCSE::Crc32("startshooting"));
    // The hand up, nothing that needs one, and no looking the gun over.
    g_holding = false;
    g_reaching = true;
    for (const uint32_t name : {kWheels[0], kWheels[1], kReload, kInspect}) {
        assert(Send(name) == kTaken);
    }
    for (const char* const name : {"stopshooting", "unplant_weapon"}) {
        assert(Send(FCSE::Crc32(name)) == FCSE::Crc32(name));
    }
    // The selector is closed once, by a change of weapon the game never sees; closed by itself meanwhile, the game is left alone.
    g_reaching = false;
    g_selecting = true;
    NightVision::Input::CloseSelector();
    g_calls = 0;
    assert(Send(kReload) == kReload && !g_selecting && g_calls == 2);
    NightVision::Input::CloseSelector();
    assert(Send(kReload) == kReload && g_calls == 3);
    // Shift counts as it was when the key went down, however long either is held after.
    Key key{VK_OEM_6};
    const auto press = [&](bool shift, bool down) {
        g_isDown[VK_SHIFT] = shift;
        g_isDown[VK_OEM_6] = down;
        return key.Pressed(true);
    };
    assert(!press(true, false) && press(true, true) && key.scale == NightVision::kBright);
    assert(!press(false, true) && key.down && key.scale == NightVision::kBright);
    assert(!press(false, false) && press(false, true) && key.scale == 1);
    assert(!press(true, true) && key.scale == 1);
    std::puts("signals: ok");
}
