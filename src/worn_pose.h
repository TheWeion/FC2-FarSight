// Where the worn goggles' housing stands on the head, with no engine in it. Tested by tests/arm.cpp.
#pragma once

#include "arm_pose.h"
#include "devices.h"
#include "worn_data.h"

namespace NightVision::Worn {

// `head` for a man whose brow is `shift` from the models', in their axes.
inline void Shifted(const float (&head)[16], const float (&shift)[3], float (&out)[16]) {
    using namespace ArmPose;
    std::copy_n(head, 16, out);
    SetRow(out, 3, Row(head, 3) + Row(head, 0) * shift[0] + Row(head, 1) * shift[1] + Row(head, 2) * shift[2]);
}

// Between a man's eyes on his Head bone, as the arms want his view; and the housing on his head from there.
inline void Eyes(const float (&shift)[3], float (&out)[16]) {
    const float eyes[3] = {kEyes[0] + shift[0], kEyes[1] + shift[1], kEyes[2] + shift[2]};
    Shifted(kHead, eyes, out);
}
inline ArmPose::Housing HousingOf(const Hinge& hinge) {
    const auto from = [](const float (&at)[3]) { return ArmPose::Vec{at[0] - kEyes[0], at[1] - kEyes[1], at[2] - kEyes[2]}; };
    return {from(hinge.place), from(hinge.side), hinge.up};
}

// The housing's matrix in the Head bone's space, `lowered` of the way down: turned up about its hinge and shifted, in
// the model's axes, and then as `head` puts the model on the bone.
inline void OpticMatrix(const float (&place)[3], float up, const float (&lift)[3], const float (&head)[16], float lowered, float (&out)[16]) {
    using namespace ArmPose;
    const float raised = 1.0f - Smooth(lowered);
    const Turn turn = About({1, 0, 0}, up * raised);
    const Vec hinge = {place[0], place[1], place[2]};
    const auto onHead = [&](Vec v) { return Row(head, 0) * v.x + Row(head, 1) * v.y + Row(head, 2) * v.z; };
    SetRow(out, 0, onHead(turn.x));
    SetRow(out, 1, onHead(turn.y));
    SetRow(out, 2, onHead(turn.z));
    SetRow(out, 3, onHead(hinge - turn(hinge) + Vec{lift[0], lift[1], lift[2]} * raised) + Row(head, 3));
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// Where a pair's button or knob is on its housing once `turns` presses are done and another has got so far.
inline void Pressed(const Control& control, unsigned turns, float press, float (&out)[16]) {
    using namespace ArmPose;
    const Vec way = {control.out[0], control.out[1], control.out[2]};
    const Vec at = {control.at[0] + kEyes[0], control.at[1] + kEyes[1], control.at[2] + kEyes[2]};
    const Turn turn = control.knob ? About(way, kDetent * (static_cast<float>(turns % 10) + Smooth(press / kTurned))) : Turn{};
    const float in = control.knob ? 0.0f : 0.002f * std::sin(3.1415927f * press);
    const Vec rows[] = {turn.x, turn.y, turn.z, at - turn(at) - way * in};
    for (int i = 0; i < 4; i++) {
        SetRow(out, i, rows[i]);
        out[4 * i + 3] = i == 3 ? 1.0f : 0.0f;
    }
}

// The piece of housing it is on as the wearer sees it, in his view's axes.
inline void Own(const Control& control, float (&out)[16]) {
    using namespace ArmPose;
    const Vec turned = {control.turned[0], control.turned[1], control.turned[2]};
    const Turn turn = About(Unit(turned, {1, 0, 0}), Length(turned));
    const Vec at = {control.at[0] + kEyes[0], control.at[1] + kEyes[1], control.at[2] + kEyes[2]};
    const Vec rows[] = {turn.x, turn.y, turn.z, Vec{control.own[0], control.own[1], control.own[2]} - turn(at)};
    for (int i = 0; i < 4; i++) {
        SetRow(out, i, rows[i]);
        out[4 * i + 3] = i == 3 ? 1.0f : 0.0f;
    }
}

}
