// No mod is asked: what slows the player hands his animation fewer seconds, and what slows the world changes the game's clock.
#include "pace.h"

#include "engine.h"
#include "player.h"

#include <algorithm>
#include <utility>

namespace {
    using namespace NightVision;

    // CPawnBeautifierFirst's Update, and what CPawnBeautifierThird's calls with its seconds, as FCSE does not know that one
    // itself. Each pawn's own task calls them with the seconds it is given; the player's calls both, in first person too.
    using AnimateFn = void(__fastcall*)(uint8_t* beautifier, void* unused, float seconds);
    FCSE::Relocation<AnimateFn> g_first{FCSE::Uplay(0x000A0D40)};
    FCSE::Relocation<AnimateFn> g_third{FCSE::Uplay(0x000AC190)};
    AnimateFn g_originalFirst = nullptr;
    AnimateFn g_originalThird = nullptr;
    constexpr ptrdiff_t kPawn = 0x10;

    // The game's one CTimer: the frame's real seconds, a byte set while the game is paused, and how fast the world goes.
    FCSE::Relocation<uint8_t**> g_timer{FCSE::Uplay(0x01606360)};
    constexpr ptrdiff_t kRealSeconds = 0x40;
    constexpr ptrdiff_t kPaused = 0x48;
    constexpr ptrdiff_t kScale = 0x50;

    const uint8_t* g_pawn = nullptr; // the player's, only compared
    float g_seconds[2] = {}; // what each gave his animation since the last frame

    template <AnimateFn& Original, int Which>
    void __fastcall AnimateDetour(uint8_t* beautifier, void* unused, float seconds) {
        if (g_pawn != nullptr && Field<const uint8_t*>(beautifier, kPawn) == g_pawn) {
            g_seconds[Which] += seconds;
        }
        Original(beautifier, unused, seconds);
    }
}

bool NightVision::Pace::Install() {
    if (!Hook(g_first, &AnimateDetour<g_originalFirst, 0>, &g_originalFirst) ||
        !Hook(g_third, &AnimateDetour<g_originalThird, 1>, &g_originalThird)) {
        FCSE::Logf("pace: the player's animation cannot be hooked, so slow motion slows the goggles as much as the world");
        return false;
    }
    return true;
}

bool NightVision::Pace::Paused() {
    const uint8_t* timer = g_timer ? *g_timer.get() : nullptr;
    return timer != nullptr && Field<uint8_t>(timer, kPaused) != 0;
}

float NightVision::Pace::Now() {
    void* player = Player::Entity();
    g_pawn = player != nullptr ? Player::Pawn(player) : nullptr;
    const double seconds = (std::max)(std::exchange(g_seconds[0], 0.0f), std::exchange(g_seconds[1], 0.0f));
    const uint8_t* timer = g_timer ? *g_timer.get() : nullptr;
    if (timer == nullptr) {
        return 1.0f;
    }
    if (Paused()) {
        return 0.0f;
    }
    const double real = Field<double>(timer, kRealSeconds);
    // At the wheel or in a menu he may not be animated at all.
    const double pace = seconds > 0.0 && real > 0.0 ? seconds / real : Field<double>(timer, kScale);
    return static_cast<float>(std::clamp(pace, 0.05, 1.0));
}
