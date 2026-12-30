#include "input.h"

#include "engine.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <iterator>

namespace {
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
        FCSE::Crc32("toggleicons"), FCSE::Crc32("sprint"), FCSE::Crc32("lock_sprint"),
        // Inventory Overhaul's
        FCSE::Crc32("toggle_notebook"), FCSE::Crc32("notebook_wheel"), FCSE::Crc32("notebook_use"), FCSE::Crc32("notebook_drop"),
        FCSE::Crc32("drop_item")};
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
    keys.goggles = g_goggles.down;
    keys.palette = g_palette.Pressed(front);
    keys.drop = g_drop.Pressed(front);
    const int steps = g_steps.exchange(0);
    // The palette key moves the picker too, for hands that have no wheel.
    keys.step = steps != 0 ? (steps > 0 ? 1 : -1) : (picking && keys.palette ? 1 : 0);
    g_picking = picking;
    g_reaching = reaching;
    return keys;
}
