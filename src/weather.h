// What the weather does to heat, with no engine in it. The figures' sources are in docs/heat.md. Tested by tests/logic.cpp.
#pragma once

#include <algorithm>
#include <cmath>

namespace NightVision {

struct Weather {
    float cloud = 0, rain = 0, wet = 0; // 0 to 1
    float fogEnd = 0, fog = 0;          // metres one sees through it, and how much of it there is
};

// The level of each kind of thing.
struct Levels {
    float sky = 0.03f, ground = 0.32f, plant = 0.29f, water = 0.30f;
};

// The ground follows the sun by some hours, and swings more than plants do; water hardly changes. Cloud is warmer than a clear
// sky, and keeps the sun off by day and the warmth in by night; rain evens it all out, and what it wetted stays so.
inline Levels LevelsAt(float hour, const Weather& weather) {
    const float day = 0.5f + 0.5f * std::cos((hour - 14.5f) * 3.14159f / 12.0f);
    const float swing = (day - 0.5f) * (1.0f - 0.5f * weather.cloud);
    const float wet = (std::max)(weather.rain, weather.wet);
    return {std::lerp(0.02f + 0.05f * day, 0.14f, (std::max)(weather.cloud, weather.rain)),
            std::lerp(0.33f + 0.22f * swing, 0.26f + 0.06f * day, wet),
            std::lerp(0.295f + 0.09f * swing, 0.25f + 0.05f * day, wet), std::lerp(0.30f - 0.08f * swing, 0.29f, wet)};
}

// The share of a warm thing's contrast left after so many metres of air. Through fog a camera of this kind sees four times as
// far as the eye while that still sees 600 m, and no farther than it once that sees 300.
inline float Through(float metres, const Weather& weather) {
    constexpr float kGone = 4.0f; // to a fiftieth, where it is lost
    constexpr float kRainReach = 500.0f;
    const float farther = 1.0f + 3.0f * std::clamp((weather.fogEnd - 300.0f) / 300.0f, 0.0f, 1.0f);
    const float fog = weather.fogEnd > 0.0f ? weather.fog / (weather.fogEnd * farther) : 0.0f;
    return std::exp(-kGone * metres * (fog + weather.rain / kRainReach));
}

}
