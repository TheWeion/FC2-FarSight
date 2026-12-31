// How each pair is taken out of the bag, put on, swung down and set before the eyes, after how the real ones are worn: with no engine
// in it. tools/make_sounds.py reads the seconds from here. Tested by tests/logic.cpp and tests/arm.cpp.
#pragma once

#include "arm_pose.h"
#include "devices.h"

namespace NightVision {

struct Handling {
    float latch;  // seconds a catch is worked before they swing; 0 where a hinge only holds by its stiffness
    float flip;   // seconds they swing
    float seat;   // seconds the hand sets them once they are down
    float stow;   // seconds between the bag and the brow
    float weight; // how much faster the housing goes at the bottom than at the top, 0 to 1
    float halt;   // how nearly a stiff hinge stops them half way, 0 to 1
    ArmPose::Manner manner;
};

inline constexpr Handling kHandling[kDevices] = {
    // PNV-57E: near a kilogram on leather straps. The whole hand is round it, it falls the last of the way, and a ring is turned to focus.
    {0.00f, 0.80f, 0.40f, 0.80f, 0.55f, 0.0f,
     {{0, 0, 0}, {0.34f, 0.52f, 0.78f}, {0.86f, -0.42f, -0.10f}, ArmPose::kGrip, 0.5f, 0.0f, {0, 0, 0}, 0.42f, {-0.02f, 0.12f, 0.27f}, {-3.00f, 0.04f, 0.43f}}},
    // AN/PVS-5: a face mask. Cupped from beneath, drawn down the forehead and pressed to the face.
    {0.00f, 0.68f, 0.34f, 0.75f, 0.0f, 0.0f,
     {{0.012f, 0.004f, -0.030f}, {0.56f, 0.44f, 0.70f}, {0.52f, -0.62f, 0.42f}, ArmPose::Mix(ArmPose::kOpen, ArmPose::kGrip, 0.55f), 0.8f, 0.0f,
      {0, -0.014f, 0.004f}, 0.0f, {-0.03f, 0.24f, 0.16f}, {-1.08f, 1.45f, 0.53f}}},
    // AN/PVS-7D: a finger lets go the catch on the mount at the brow, and it swings to its stop.
    {0.22f, 0.56f, 0.00f, 0.60f, 0.2f, 0.0f,
     {{0.012f, -0.012f, 0.030f}, {0.42f, 0.36f, 0.83f}, {0.84f, -0.50f, -0.16f}, ArmPose::kPoint, 0.6f, 0.16f, {0, 0, 0}, 0.0f, {-0.05f, 0.18f, 0.22f}, {-3.19f, -0.14f, 0.68f}}},
    // AN/PVS-15: the lever at its side is pinched, it drops at once, and the left tube is pushed over to the eye.
    {0.16f, 0.42f, 0.36f, 0.60f, 0.1f, 0.0f,
     {{-0.002f, 0.022f, 0.004f}, {0.50f, 0.22f, 0.84f}, {0.78f, -0.60f, -0.16f}, ArmPose::kPinch.shape, 0.5f, 0.24f, {0.012f, 0, 0}, 0.0f, {-0.04f, 0.13f, 0.17f}, {-2.84f, 0.86f, 1.05f}}},
    // Thermal-Eye X200xp: next to nothing in weight, flicked down with the fingers' ends.
    {0.00f, 0.34f, 0.00f, 0.45f, 0.0f, 0.0f,
     {{0.004f, 0.014f, -0.018f}, {0.62f, 0.26f, 0.74f}, {0.62f, -0.70f, 0.24f}, ArmPose::Mix(ArmPose::kOpen, ArmPose::kPinch.shape, 0.5f), 0.35f, 0.0f,
      {0, 0, 0}, 0.0f, {-0.10f, 0.18f, 0.16f}, {-1.61f, 1.32f, 0.98f}}},
    // Renegade-320: a stiff arm goes in two pushes, and it is slid back to the eye.
    {0.00f, 0.66f, 0.30f, 0.50f, 0.0f, 0.8f,
     {{0.002f, -0.006f, 0.014f}, {0.42f, 0.40f, 0.81f}, {0.86f, -0.42f, -0.10f}, ArmPose::kPoint, 0.5f, 0.0f, {0, -0.016f, 0}, 0.0f, {-0.08f, 0.20f, 0.18f}, {-2.86f, -0.10f, 0.70f}}},
    // AN/PSQ-20: over the right eye, so the hand comes across; a catch, the swing, and its ring turned to focus.
    {0.18f, 0.50f, 0.44f, 0.60f, 0.15f, 0.0f,
     {{0.000f, 0.022f, -0.008f}, {0.64f, 0.24f, 0.73f}, {0.68f, -0.72f, -0.08f}, ArmPose::kPinch.shape, 0.5f, 0.2f, {0, 0, 0}, 0.60f, {-0.05f, 0.13f, 0.18f}, {-2.34f, 0.95f, 1.19f}}},
};
constexpr const Handling& HandlingOf(Device device) { return kHandling[device == kNone ? 0 : static_cast<size_t>(device)]; }

// How fast they go at `lowered` of the way, 1 on the average, so that any swing takes `flip` seconds. It goes by where they are, so
// that one turned back half way has no jump in it.
inline float SwingRate(const Handling& on, float lowered) {
    const auto rate = [&](float at) {
        const float middle = (at - 0.5f) / 0.12f;
        return (1.0f + on.weight * (2.0f * at - 1.0f)) * (1.0f - on.halt * std::exp(-middle * middle));
    };
    constexpr int kParts = 32;
    float whole = 0.0f;
    for (int i = 0; i < kParts; i++) {
        whole += 1.0f / rate((static_cast<float>(i) + 0.5f) / kParts);
    }
    return rate(lowered) * whole / kParts;
}

}
