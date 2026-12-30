// The scope modules' logic, with no engine in it. Tested by tests/scope.cpp.
#pragma once

#include "devices.h"

#include <cmath>

namespace NightVision::Scope {

// What a gun saved with `saved` shows: nothing once the module is no longer the player's.
constexpr Module Fitted(int32_t saved, bool nightVision, bool thermal) {
    if (saved == static_cast<int32_t>(Module::NightVision) && nightVision) {
        return Module::NightVision;
    }
    return saved == static_cast<int32_t>(Module::Thermal) && thermal ? Module::Thermal : Module::None;
}

// The key's next: none, night vision, thermal and round again, through what is owned.
constexpr Module Step(Module now, bool nightVision, bool thermal) {
    if (now == Module::None && nightVision) {
        return Module::NightVision;
    }
    return now != Module::Thermal && thermal ? Module::Thermal : Module::None;
}

// A lens on the screen, in pixels, and where in the magnified picture its middle looks.
struct Circle {
    float x = 0, y = 0, radius = 0;
    float lookX = 0, lookY = 0;
};

// A corner of Aiming Overhaul's screen quads.
struct Corner {
    float x, y, z, rhw, u, v;
};

// And one of its marks, whose last two say where in the lens or on the screen it is.
struct MarkCorner {
    float x, y, z, rhw, u, v, s, t;
};

// Aiming Overhaul's reticle, a scope's or a holographic sight's: a square of two triangles with the whole of an image on it.
inline bool IsReticle(const MarkCorner (&corners)[6]) {
    constexpr float kImage[6][2] = {{0, 0}, {1, 0}, {1, 1}, {1, 1}, {0, 1}, {0, 0}};
    const float side = corners[2].x - corners[0].x;
    for (int i = 0; i < 6; i++) {
        const MarkCorner& at = corners[i];
        if (at.u != kImage[i][0] || at.v != kImage[i][1] || !(std::fabs(at.x - corners[0].x - at.u * side) <= 0.01f * side) ||
            !(std::fabs(at.y - corners[0].y - at.v * side) <= 0.01f * side)) {
            return false;
        }
    }
    return side > 0.0f;
}

// Aiming Overhaul's glass: a square of the screen round the lens and two pixels past it, mapped as part of the
// whole screen, with the second register of `constants` holding the screen's shape and the lens's centre, off
// the middle, and radius in screen heights, and the fourth where in the picture its centre looks, off that one's middle in
// shares of its size. False for any other draw: square and constants have to agree.
inline bool ReadLens(const Corner (&quad)[4], const float (&constants)[16], Circle& lens) {
    const float across = quad[3].u - quad[0].u;
    const float down = quad[3].v - quad[0].v;
    if (!(across > 0.0f) || !(down > 0.0f)) {
        return false;
    }
    const float side = quad[3].x - quad[0].x;
    const float width = side / across;
    const float height = (quad[3].y - quad[0].y) / down;
    const Circle told = {0.5f * width + constants[5] * height, 0.5f * height + constants[6] * height,
                         constants[7] * height, (0.5f + constants[12]) * width, (0.5f + constants[13]) * height};
    const auto near = [](float a, float b, float by) { return std::fabs(a - b) <= by; };
    if (!(told.radius > 0.0f) || !near(constants[4], width / height, 0.01f) ||
        !near(0.5f * side, told.radius + 2.0f, 1.0f) || !near(0.5f * (quad[0].x + quad[3].x) + 0.5f, told.x, 1.0f) ||
        !near(0.5f * (quad[0].y + quad[3].y) + 0.5f, told.y, 1.0f)) {
        return false;
    }
    lens = told;
    return true;
}

// How far a scope reaches ahead of its ocular, metres, told by the ocular's radius, which every gun it is on
// gives alike: the AR-16's, the M1903's and the Dragunov's. 0 for a scope not measured.
inline float Length(float ocularRadius) {
    constexpr float kScopes[][2] = {{0.0121f, 0.0925f}, {0.0156f, 0.2674f}, {0.0184f, 0.3272f}};
    for (const auto& [radius, length] : kScopes) {
        if (std::fabs(ocularRadius - radius) < 0.0005f) {
            return length;
        }
    }
    return 0.0f;
}

}
