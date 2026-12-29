// Who can see the goggles, with no engine in it. Tested by tests/detect.cpp; explained in docs/detection.md.
#pragma once

#include "devices.h"

#include <algorithm>
#include <cmath>

namespace NightVision::Detect {

// 0 by day to 1 at full night: the engine gives a soldier's sight as 1 - night * loss.
inline float Night(float sight, float loss) {
    return loss > 0.0f ? std::clamp((1.0f - sight) / loss, 0.0f, 1.0f) : 0.0f;
}

// The eyepieces light the face, which is seen from this far round to either side: 60 degrees.
inline constexpr float kCosFace = 0.5f;

// Whether a soldier with his eye at `eye`, looking along `view`, has the glow before him. `facing` is the
// unit vector the player looks along. Walls and grass are left to the soldier's own checks.
inline bool Glows(const Emission& emission, float night, const float head[3], const float facing[3],
                  const float eye[3], const float view[3]) {
    float squared = 0.0f, ahead = 0.0f, looking = 0.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float to = eye[axis] - head[axis];
        squared += to * to;
        ahead += to * facing[axis];
        looking -= to * view[axis];
    }
    const float distance = std::sqrt(squared);
    if (night <= 0.0f || looking <= 0.0f) {
        return false;
    }
    const bool lamp = emission.illuminator > 0.0f && distance <= emission.illuminator * night &&
                      ahead >= std::cos(emission.illuminatorCone / 2.0f) * distance;
    const bool eyes = emission.eyeGlow > 0.0f && distance <= emission.eyeGlow * night && ahead >= kCosFace * distance;
    return lamp || eyes;
}

// FCSE's "flashlight.beam" message, as the Flashlight mod documents it.
struct Beam {
    uint32_t version;
    uint32_t lit;
    float position[3];
    float direction[3];
    float range;
    float coneAngle;
};
static_assert(sizeof(Beam) == 40);

// Shares that channel with the player's flashlight, which always wins: ours is lit only while his is
// off, and put out only if his has not come on since.
struct Channel {
    bool flashlight = false;
    bool ours = false;

    void Heard(bool lit) { flashlight = lit; }
    // Whether to send our lit message, and then whether to send our off one.
    bool Light() { return ours = !flashlight; }
    bool Dark() {
        const bool off = ours && !flashlight;
        ours = false;
        return off;
    }
};

}
