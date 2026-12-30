#include "input.h"

#include "engine.h"
#include "pace.h"
#include "player.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <iterator>

namespace {
    using namespace NightVision;

    // The listener of the game's named input signals, past the bytes other plugins' hooks overwrite; the hook goes
    // on its second instruction, where every mod that listens has it and the signal is still at [esp+4].
    // Contains code from Far Cry 2 Modding by Bálint Juhász - https://github.com/jbebe/farcry-sdk
    FCSE::Relocation<void*> g_dispatch{FCSE::Pattern(
        "?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 53 55 56 57 8B F9 75 ?? 83 C8 01 A3 ?? ?? ?? ?? C7 05 ?? ?? ?? "
        "?? ?? ?? ?? ?? A8 02 75 ?? 83 C8 02 A3 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? 78 D9 03 A7")};
    constexpr ptrdiff_t kSecondInstruction = 5;

    constexpr uint32_t kNext = FCSE::Crc32("select_next_weapon");
    constexpr uint32_t kPrevious = FCSE::Crc32("select_previous_weapon");
    constexpr uint32_t kNumbers[] = {FCSE::Crc32("select_hand_to_hand_weapon"), FCSE::Crc32("select_secondary_weapon"),
                                     FCSE::Crc32("select_primary_weapon"), FCSE::Crc32("select_special_weapon")};
    // What takes a hand, or a run. Letting go of a trigger, the sights or a sprint is not among them, so that nothing sticks.
    constexpr uint32_t kHanded[] = {
        kNext, kPrevious, kNumbers[0], kNumbers[1], kNumbers[2], kNumbers[3], FCSE::Crc32("cycleweapon"),
        FCSE::Crc32("startshooting"), FCSE::Crc32("startironsight"), FCSE::Crc32("reload"), FCSE::Crc32("change_ammo"),
        FCSE::Crc32("throw_grenade"), FCSE::Crc32("select_next_throw_gadget"), FCSE::Crc32("switch_ied_mode"), FCSE::Crc32("tryuseied"),
        FCSE::Crc32("plant_weapon"), FCSE::Crc32("unplant_weapon"), FCSE::Crc32("heal"), FCSE::Crc32("use"), FCSE::Crc32("usegadget"),
        FCSE::Crc32("map"), FCSE::Crc32("toggle_gadget"), FCSE::Crc32("draw_monocular"), FCSE::Crc32("flipside"),
        FCSE::Crc32("toggleicons"), FCSE::Crc32("sprint"), FCSE::Crc32("lock_sprint"), FCSE::Crc32("toggle_watch"),
        FCSE::Crc32("exitvehicle"), FCSE::Crc32("change_seat"), FCSE::Crc32("leave_mounted_weapon"),
        // Inventory Overhaul's
        FCSE::Crc32("toggle_notebook"), FCSE::Crc32("notebook_wheel"), FCSE::Crc32("notebook_use"), FCSE::Crc32("notebook_drop"),
        FCSE::Crc32("drop_item")};
    // The maps of the keys (inputactionmapsingle.xml) in which the player has his hands to himself, or will in a moment. A
    // pause, a message and the shop's computer each lay another over them, as do a scripted scene and a ladder.
    constexpr uint32_t kPlay[] = {
        FCSE::Crc32("default"), FCSE::Crc32("gameplay"), FCSE::Crc32("mapcompass"), FCSE::Crc32("ied"), FCSE::Crc32("mortar"),
        FCSE::Crc32("healPlayer"), FCSE::Crc32("in_vehicle"), FCSE::Crc32("driving"), FCSE::Crc32("map_driving"),
        FCSE::Crc32("passenger"), FCSE::Crc32("ied_in_vehicle"), FCSE::Crc32("using_mounted_weapon"),
        FCSE::Crc32("paragliderdriving"), FCSE::Crc32("vehicle_transitions")};
    // No listener knows it.
    constexpr uint32_t kTaken = FCSE::Crc32("night_vision_taken");

    std::atomic<bool> g_picking{false};
    std::atomic<bool> g_reaching{false};
    std::atomic<int> g_steps{0};

    void OnSignal(FCSE_MidHookContext* ctx) {
        auto* signal = *reinterpret_cast<uint32_t* const*>(ctx->esp + 4);
        if (signal == nullptr) {
            return;
        }
        if (!g_picking) {
            if (g_reaching && std::find(std::begin(kHanded), std::end(kHanded), *signal) != std::end(kHanded)) {
                *signal = kTaken;
            }
            return;
        }
        if (*signal == kNext || *signal == kPrevious) {
            g_steps += *signal == kNext ? 1 : -1;
            *signal = kTaken;
            return;
        }
        for (const uint32_t number : kNumbers) {
            if (*signal == number) {
                *signal = kTaken;
            }
        }
    }

    struct Key {
        int code;
        bool down = false;
        // Whether it went down since last asked.
        bool Pressed(bool front) {
            const bool now = front && (GetAsyncKeyState(code) & 0x8000) != 0;
            const bool pressed = now && !down;
            down = now;
            return pressed;
        }
    };
    Key g_goggles{'N'}, g_palette{VK_OEM_6}, g_drop{VK_BACK};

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
    const uintptr_t entry = g_dispatch.address();
    if (entry == 0 || !FCSE::ApiPointer()->MidHook(reinterpret_cast<void*>(entry + kSecondInstruction), &OnSignal)) {
        FCSE::Logf("input: the game's signals cannot be hooked, so the wheel does not move the picker");
        return false;
    }
    return true;
}

void NightVision::Input::SetKeys(int goggles, int palette, int drop) {
    g_goggles.code = goggles;
    g_palette.code = palette;
    g_drop.code = drop;
}

NightVision::Keys NightVision::Input::Read(bool picking, bool reaching) {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    const bool front = process == GetCurrentProcessId();
    g_goggles.Pressed(front);
    Keys keys;
    keys.playing = Playing();
    // Looked at all the same, so that one pressed at a menu does not count as pressed when that closes.
    const bool palette = g_palette.Pressed(front), drop = g_drop.Pressed(front);
    const int steps = g_steps.exchange(0);
    g_picking = picking && keys.playing;
    g_reaching = reaching;
    if (!keys.playing) {
        return keys;
    }
    keys.goggles = g_goggles.down;
    keys.palette = palette;
    keys.drop = drop;
    // The palette key moves the picker too, for hands that have no wheel.
    keys.step = steps != 0 ? (steps > 0 ? 1 : -1) : (picking && keys.palette ? 1 : 0);
    return keys;
}
