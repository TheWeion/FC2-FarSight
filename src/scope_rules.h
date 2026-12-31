// The scope modules' logic, with no engine in it. Tested by tests/scope.cpp.
#pragma once

#include "devices.h"

#include <algorithm>
#include <cmath>
#include <string_view>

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

// Whether it is a holographic sight's, whose corners say where on the screen they are and not where in a lens.
inline bool IsDot(const MarkCorner (&corners)[6]) {
    return std::all_of(corners, corners + 6, [](const MarkCorner& at) { return std::fabs(at.s - at.x - 0.5f) < 0.1f && std::fabs(at.t - at.y - 0.5f) < 0.1f; });
}

// The thermal sight that takes a holographic one's place, and by it the night vision one: which side's gun it is on is told by the dot that Weapon Customization
// gives it, red for NATO's and green for the Soviet ones.
constexpr Module SightFor(std::string_view dot) {
    return dot.ends_with("red-dot.png") ? Module::NatoSight : dot.ends_with("green-dot.png") ? Module::SovietSight : Module::None;
}

// What stands there for a gun saved with `saved`, 0 the holographic sight, 1 its side's thermal one and 2 the night vision one, of
// those that are the player's; and the key's next of them.
constexpr Module SightOn(Module thermal, int32_t saved) {
    return saved == 1 ? thermal : saved != 2 ? Module::None : thermal == Module::NatoSight ? Module::NatoNight : Module::SovietNight;
}
constexpr int32_t StepSight(int32_t now, bool thermal, bool night) { return now == 0 && thermal ? 1 : now != 2 && night ? 2 : 0; }

// How worn a sight looks by how much of its gun's reliability is left, 0 to 1: 0 looked after to 3 about to fall apart.
constexpr int WearOf(float left) { return left >= 0.75f ? 0 : left >= 0.5f ? 1 : left >= 0.25f ? 2 : 3; }

// What a NATO sight or a module stands on, by its gun's archetype: 0 the rail it brings along, or the gun's own, which lies 1 lower or
// 2 higher under the holographic sight's window; or, a module alone, 3 astride the wood or 4 round the gas tube. How far on from
// there a sight goes, metres, as the M16's is nearer to the eye than any other's. Whether that rail is on the gun's cover, which opens as
// it is loaded. And how far back the scope goes to leave a module room on the rail, four of its slots.
struct Foot {
    int kind;
    float on = 0.0f;
    bool cover = false;
    float back = 0.0f;
};
constexpr Foot FootOn(std::string_view gun) {
    return gun.starts_with("weapons.Primary.M16")        ? Foot{1, 0.025f}
           : gun.starts_with("weapons.Special.M249")     ? Foot{2, 0.0f, true, 0.060f}
           : gun.starts_with("weapons.Special.M1903")    ? Foot{3}
           : gun.starts_with("weapons.Primary.Dragunov") ? Foot{4}
                                                         : Foot{0};
}

// The round screen in its eyepiece, from the middle of the holographic sight's window, in the gun's model space: so much nearer to the
// eye, and its radius. art/devices.py has the same figures. Metres.
inline constexpr float kSightNearer = 0.074f, kSightRadius = 0.0185f;

// That screen in the picture, by the square round it from its top left clockwise as the shooter sees it, and where it looks: pixels.
struct Window {
    float corners[4][2] = {};
    float aim[2] = {};
    float gun[2] = {}, astray = 0; // where the gun points, and how far that counts instead of where the shots go, 0 to 1
    float depth[4] = {}; // each corner's, at the depth's full reach, a little nearer than its glass: a hand before it is nearer still
    int worn = 0;        // WearOf its gun
    // How large it is: seen aslant only one of the two shrinks.
    float Size() const {
        const auto side = [&](int a, int b) { return std::hypot(corners[a][0] - corners[b][0], corners[a][1] - corners[b][1]); };
        return 0.5f * (std::max)(side(0, 3) + side(1, 2), side(0, 1) + side(3, 2));
    }
};

// Where the sight's model puts it: `model` takes the model's places to ones from the camera, and `view` those to the picture, both by
// rows. False behind the camera, and from its front.
inline bool PlaceScreen(const float (&view)[4][4], const float (&model)[3][4], float width, float height, Window& window) {
    constexpr float kClear = 0.004f;
    constexpr float kSides[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    const auto times = [](const float (&row)[4], const float (&at)[3]) { return row[0] * at[0] + row[1] * at[1] + row[2] * at[2] + row[3]; };
    for (int i = 0; i < 4; i++) {
        const float at[3] = {kSides[i][0] * kSightRadius, -kSightNearer, kSides[i][1] * kSightRadius};
        const float before[3] = {at[0], at[1] - kClear, at[2]};
        const float from[3] = {times(model[0], at), times(model[1], at), times(model[2], at)};
        const float nearer[3] = {times(model[0], before), times(model[1], before), times(model[2], before)};
        const float ahead = times(view[3], from), closer = times(view[3], nearer);
        if (!(ahead > 0.01f) || !(closer > 0.01f)) {
            return false;
        }
        window.corners[i][0] = (0.5f + 0.5f * times(view[0], from) / ahead) * width;
        window.corners[i][1] = (0.5f - 0.5f * times(view[1], from) / ahead) * height;
        window.depth[i] = times(view[2], nearer) / closer;
    }
    const auto& at = window.corners;
    return (at[1][0] - at[0][0]) * (at[3][1] - at[0][1]) - (at[1][1] - at[0][1]) * (at[3][0] - at[0][0]) > 100.0f;
}

// Where the gun points, once that is something else than where the shots go, as with a gun held low after a sprint: raised or at the hip
// it is but a degree or two off. `view` and `model` are as above, and `scale` how much the world is enlarged across and down, by its own
// view's rows, the gun's being drawn with another. It stays in the picture with all that the screen shows, as there is nothing beyond:
// a gun held far aside sees that edge.
inline void PointWithGun(const float (&view)[4][4], const float (&model)[3][4], const float (&scale)[2], float width, float height, Window& window) {
    constexpr float kSame = 0.05f, kOther = 0.12f; // radians
    const auto along = [&](const float (&row)[4]) {
        const float size = std::hypot(row[0], row[1], row[2]), gun = std::hypot(model[0][1], model[1][1], model[2][1]);
        return (row[0] * model[0][1] + row[1] * model[1][1] + row[2] * model[2][1]) / (size * gun);
    };
    const float ahead = along(view[3]);
    const float off = std::clamp((std::acos(std::clamp(ahead, -1.0f, 1.0f)) - kSame) / (kOther - kSame), 0.0f, 1.0f);
    window.astray = off * off * (3.0f - 2.0f * off);
    const float size[2] = {width, height}, shows[2] = {window.Size() * 2.0f / 3.0f, window.Size() * 0.5f};
    for (int i = 0; i < 2; i++) {
        const float at = (0.5f + (i == 0 ? 0.5f : -0.5f) * scale[i] * along(view[i]) / (std::max)(ahead, 0.05f)) * size[i];
        const float edge = (std::min)(shows[i], 0.5f * size[i]);
        window.gun[i] = std::clamp(at, edge, size[i] - edge);
    }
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
    const auto close = [](float a, float b, float by) { return std::fabs(a - b) <= by; };
    if (!(told.radius > 0.0f) || !close(constants[4], width / height, 0.01f) ||
        !close(0.5f * side, told.radius + 2.0f, 1.0f) || !close(0.5f * (quad[0].x + quad[3].x) + 0.5f, told.x, 1.0f) ||
        !close(0.5f * (quad[0].y + quad[3].y) + 0.5f, told.y, 1.0f)) {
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
