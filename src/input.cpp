#include "input.h"

#include "engine.h"
#include "pace.h"
#include "player.h"
#include "scope.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <utility>

namespace {
    using namespace NightVision;

    // The listener of the game's named input signals. Hooked where it begins, as Inventory Overhaul's notebook has it, and after
    // that one, so that a turn of the wheel is taken before it turns a page.
    // Contains code from Far Cry 2 Modding by Bálint Juhász - https://github.com/jbebe/farcry-sdk
    using DispatchFn = bool(__fastcall*)(void* listener, void* unused, uint32_t* signal, void* context);
    FCSE::Relocation<DispatchFn> g_dispatch{FCSE::Pattern(
        "?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 53 55 56 57 8B F9 75 ?? 83 C8 01 A3 ?? ?? ?? ?? C7 05 ?? ?? ?? "
        "?? ?? ?? ?? ?? A8 02 75 ?? 83 C8 02 A3 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? 78 D9 03 A7")};
    DispatchFn g_originalDispatch = nullptr;
    // In a signal: how far a wheel turned, and whether it did this frame.
    constexpr ptrdiff_t kTurned = 0x04, kFired = 0x10;

    constexpr uint32_t kNext = FCSE::Crc32("select_next_weapon");
    constexpr uint32_t kPrevious = FCSE::Crc32("select_previous_weapon");
    constexpr uint32_t kNumbers[] = {FCSE::Crc32("select_hand_to_hand_weapon"), FCSE::Crc32("select_secondary_weapon"),
                                     FCSE::Crc32("select_primary_weapon"), FCSE::Crc32("select_special_weapon")};
    // All that the wheel is bound to, by the game and by the mods: weapons, the notebook, a free camera, a conversation.
    constexpr uint32_t kWheels[] = {FCSE::Crc32("cycleweapon"), FCSE::Crc32("notebook_wheel"), FCSE::Crc32("camera_acceleration"),
                                    FCSE::Crc32("ds_wheel")};
    // What takes a hand, or a run. Letting go of a trigger, the sights or a sprint is not among them, so that nothing sticks.
    constexpr uint32_t kHanded[] = {
        kNext, kPrevious, kNumbers[0], kNumbers[1], kNumbers[2], kNumbers[3], kWheels[0], kWheels[1],
        FCSE::Crc32("startshooting"), FCSE::Crc32("startironsight"), FCSE::Crc32("reload"), FCSE::Crc32("change_ammo"),
        FCSE::Crc32("throw_grenade"), FCSE::Crc32("select_next_throw_gadget"), FCSE::Crc32("switch_ied_mode"), FCSE::Crc32("tryuseied"),
        FCSE::Crc32("plant_weapon"), FCSE::Crc32("unplant_weapon"), FCSE::Crc32("heal"), FCSE::Crc32("use"), FCSE::Crc32("usegadget"),
        FCSE::Crc32("map"), FCSE::Crc32("toggle_gadget"), FCSE::Crc32("draw_monocular"), FCSE::Crc32("flipside"),
        FCSE::Crc32("toggleicons"), FCSE::Crc32("sprint"), FCSE::Crc32("lock_sprint"), FCSE::Crc32("toggle_watch"),
        FCSE::Crc32("exitvehicle"), FCSE::Crc32("change_seat"), FCSE::Crc32("leave_mounted_weapon"),
        // Inventory Overhaul's
        FCSE::Crc32("toggle_notebook"), FCSE::Crc32("notebook_use"), FCSE::Crc32("notebook_drop"),
        FCSE::Crc32("drop_item"),
        // and what mods that have a key for looking a gun over call it
        FCSE::Crc32("cyclebreaker")};
    // The maps of the keys (inputactionmapsingle.xml) in which the player has his hands to himself, or will in a moment. A
    // pause, a message and the shop's computer each lay another over them, as do a scripted scene and a ladder.
    constexpr uint32_t kPlay[] = {
        FCSE::Crc32("default"), FCSE::Crc32("gameplay"), FCSE::Crc32("mapcompass"), FCSE::Crc32("ied"), FCSE::Crc32("mortar"),
        FCSE::Crc32("healPlayer"), FCSE::Crc32("in_vehicle"), FCSE::Crc32("driving"), FCSE::Crc32("map_driving"),
        FCSE::Crc32("passenger"), FCSE::Crc32("ied_in_vehicle"), FCSE::Crc32("using_mounted_weapon"),
        FCSE::Crc32("paragliderdriving"), FCSE::Crc32("vehicle_transitions")};
    // No listener knows it.
    constexpr uint32_t kTaken = FCSE::Crc32("night_vision_taken");

    std::atomic<bool> g_holding{false};
    std::atomic<bool> g_reaching{false};
    std::atomic<bool> g_closing{false};
    std::atomic<int> g_steps{0};

    template <size_t Count>
    bool IsOneOf(const uint32_t (&names)[Count], uint32_t name) { return std::find(std::begin(names), std::end(names), name) != std::end(names); }

    // Whether a signal goes no further.
    bool Takes(const uint32_t* signal) {
        if (!g_holding) {
            return g_reaching && IsOneOf(kHanded, *signal);
        }
        if (IsOneOf(kWheels, *signal)) {
            // It comes every frame, turned or not. Down the list as it is turned toward him.
            const float turned = Field<uint32_t>(signal, kFired) > 0 ? Field<float>(signal, kTurned) : 0.0f;
            g_steps += turned > 0.0f ? -1 : turned < 0.0f ? 1 : 0;
            return true;
        }
        if (*signal == kNext || *signal == kPrevious) {
            g_steps += *signal == kNext ? 1 : -1;
            return true;
        }
        return IsOneOf(kNumbers, *signal);
    }

    bool __fastcall DispatchDetour(void* listener, void* unused, uint32_t* signal, void* context) {
        if (signal != nullptr && g_closing.exchange(false) && Scope::Selecting()) {
            // Weapon Customization's selector closes for a change of weapon, and lets it go no further.
            const uint32_t was = std::exchange(*signal, kNext);
            g_originalDispatch(listener, unused, signal, context);
            *signal = was;
        }
        if (signal != nullptr && Takes(signal)) {
            *signal = kTaken;
        }
        return g_originalDispatch(listener, unused, signal, context);
    }

    struct Key {
        int code;
        bool down = false;
        int scale = 1; // of the way it stands for, by whether Shift was down as it went down
        // Whether it went down since last asked.
        bool Pressed(bool front) {
            const bool now = front && (GetAsyncKeyState(code) & 0x8000) != 0;
            const bool pressed = now && !down;
            down = now;
            scale = !pressed ? scale : (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 ? kBright : 1;
            return pressed;
        }
    };
    Key g_goggles{'N'}, g_next{VK_OEM_6}, g_previous{VK_OEM_4}, g_drop{VK_BACK}, g_sightNext{VK_OEM_PERIOD}, g_sightPrevious{VK_OEM_COMMA};

    bool Playing() {
        const uint32_t now = Player::Entity() != nullptr ? Player::KeysNow() : 0;
        const bool playing = std::find(std::begin(kPlay), std::end(kPlay), now) != std::end(kPlay);
        // One that is missing above would leave the goggles dead, so the log names each that does, once.
        static uint32_t said[12] = {};
        const auto free = std::find_if(std::begin(said), std::end(said), [&](uint32_t one) { return one == now || one == 0; });
        if (now != 0 && !playing && free != std::end(said) && *free == 0) {
            *free = now;
            FCSE::Logf("input: the goggles' keys rest while the game's keys are map %08X", static_cast<unsigned>(now));
        }
        return playing && !Pace::Paused();
    }
}

bool NightVision::Input::Install() {
    if (!Hook(g_dispatch, &DispatchDetour, &g_originalDispatch)) {
        FCSE::Logf("input: the game's signals cannot be hooked, so the wheel does not move the picker");
        return false;
    }
    return true;
}

void NightVision::Input::SetKeys(int goggles, int next, int previous, int drop, int sightNext, int sightPrevious) {
    g_goggles.code = goggles;
    g_next.code = next;
    g_previous.code = previous;
    g_drop.code = drop;
    g_sightNext.code = sightNext;
    g_sightPrevious.code = sightPrevious;
}

void NightVision::Input::CloseSelector() { g_closing = true; }

NightVision::Keys NightVision::Input::Read(bool picking, bool reaching) {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    const bool front = process == GetCurrentProcessId();
    g_goggles.Pressed(front);
    Keys keys;
    keys.playing = Playing();
    // Looked at all the same, so that one pressed at a menu does not count as pressed when that closes.
    const bool next = g_next.Pressed(front), previous = g_previous.Pressed(front), drop = g_drop.Pressed(front);
    const bool sightNext = g_sightNext.Pressed(front), sightPrevious = g_sightPrevious.Pressed(front);
    g_holding = g_goggles.down && keys.playing;
    g_reaching = reaching;
    if (!g_holding) {
        g_steps = 0;
    }
    if (!keys.playing) {
        return keys;
    }
    keys.goggles = g_goggles.down;
    keys.palette = next ? g_next.scale : previous ? -g_previous.scale : 0;
    keys.holding = g_next.down ? g_next.scale : g_previous.down ? -g_previous.scale : 0;
    keys.sightMode = sightNext ? g_sightNext.scale : sightPrevious ? -g_sightPrevious.scale : 0;
    keys.sightHolding = g_sightNext.down ? g_sightNext.scale : g_sightPrevious.down ? -g_sightPrevious.scale : 0;
    keys.drop = drop;
    // The mode keys move the picker too, for hands that have no wheel.
    const int steps = g_steps, step = steps != 0 ? steps : picking ? keys.palette : 0;
    keys.step = (step > 0) - (step < 0);
    g_steps -= steps != 0 ? keys.step : 0;
    return keys;
}
