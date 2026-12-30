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

// The one its wearer sees over his view, `drawn` there, as he takes the pair off or puts it on: in his hand it is the real one.
inline ArmPose::Housing InHand(const ArmPose::Housing& drawn, Device device, float stow) {
    const ArmPose::Housing real = HousingOf(kHinges[static_cast<size_t>(device)]);
    const float share = ArmPose::Smooth(stow / 0.2f);
    return {ArmPose::Mix(drawn.hinge, real.hinge, share), ArmPose::Mix(drawn.side, real.side, share), drawn.up + (real.up - drawn.up) * share};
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

// A worn model as its wearer would see it, in his view's axes.
inline void Seen(float (&out)[16]) {
    for (int i = 0; i < 16; i++) {
        out[i] = i % 5 == 0 ? 1.0f : 0.0f;
    }
    ArmPose::SetRow(out, 3, {-kEyes[0], -kEyes[1], -kEyes[2]});
}

// Moves a pair, or a part of it, as far as it is on its way to the bag, by the eyes of its wearer in the same space.
inline void Carried(const float (&eyes)[16], const ArmPose::Manner& how, float stow, float (&at)[16]) {
    using namespace ArmPose;
    if (stow <= 0.0f) {
        return;
    }
    const Carry bag = ToBag(eyes, how, stow);
    for (int i = 0; i < 3; i++) {
        SetRow(at, i, bag.turn(Row(at, i)));
    }
    SetRow(at, 3, bag.turn(Row(at, 3) - Row(eyes, 3)) + Row(eyes, 3) + bag.shift);
}

// Where a pair's button or knob is on its housing once `turns` presses are done and another has got so far. Its place is counted from
// `middle` in its model.
inline void Pressed(const Control& control, int turns, float press, float (&out)[16], const float (&middle)[3] = kEyes) {
    using namespace ArmPose;
    const Vec way = {control.out[0], control.out[1], control.out[2]};
    const Vec at = {control.at[0] + middle[0], control.at[1] + middle[1], control.at[2] + middle[2]};
    const Turn turn = control.knob ? About(way, kDetent * (static_cast<float>(turns % 10) + Smooth(press / kTurned))) : Turn{};
    const float in = control.knob ? 0.0f : 0.002f * std::sin(3.1415927f * press);
    const Vec rows[] = {turn.x, turn.y, turn.z, at - turn(at) - way * in};
    for (int i = 0; i < 4; i++) {
        SetRow(out, i, rows[i]);
        out[4 * i + 3] = i == 3 ? 1.0f : 0.0f;
    }
}

// How the hand that has it lies, as an axis times its angle: turned as what he sees is, and for a knob from one that faces right.
// On his head a knob that faces back to him is taken from the side: his cheek is behind it.
inline ArmPose::Vec Lying(const Control& control, bool own) {
    const float round = control.knob ? std::atan2(control.out[1], control.out[0]) : 0.0f;
    return own ? ArmPose::Vec{control.turned[0], control.turned[1], control.turned[2] + round} : ArmPose::Vec{0, 0, std::max(round, 0.0f)};
}

// Which way it stands out, on the housing or as he sees it himself.
inline ArmPose::Vec Out(const Control& control, bool own) {
    using namespace ArmPose;
    const Vec out = {control.out[0], control.out[1], control.out[2]}, turned = {control.turned[0], control.turned[1], control.turned[2]};
    return own ? About(Unit(turned, {1, 0, 0}), Length(turned))(out) : out;
}

// At a wheel or a mounted gun his arms are drawn with the world: in its view, `wide` times as wide as the one for a gun in his hands, and
// nothing of them that is nearer the eye than 10 cm. What he sees beside the picture is as much further out there and further off, to be
// whole and still beside it. `wide` is 0 where that is not so.
inline constexpr float kOff = 1.5f;
inline ArmPose::Vec Beside(ArmPose::Vec at, float wide) { return wide > 0.0f ? ArmPose::Vec{at.x * wide, at.y, at.z * wide} * kOff : at; }
inline ArmPose::Housing Beside(const ArmPose::Housing& housing, float wide) { return {Beside(housing.hinge, wide), Beside(housing.side, wide), housing.up}; }

// The piece of housing it is on as the wearer sees it, in his view's axes.
inline void Own(const Control& control, float wide, float (&out)[16]) {
    using namespace ArmPose;
    const Vec turned = {control.turned[0], control.turned[1], control.turned[2]};
    const Turn turn = About(Unit(turned, {1, 0, 0}), Length(turned));
    const Vec at = {control.at[0] + kEyes[0], control.at[1] + kEyes[1], control.at[2] + kEyes[2]};
    const Vec rows[] = {turn.x, turn.y, turn.z, Beside(Vec{control.own[0], control.own[1], control.own[2]}, wide) - turn(at)};
    for (int i = 0; i < 4; i++) {
        SetRow(out, i, rows[i]);
        out[4 * i + 3] = i == 3 ? 1.0f : 0.0f;
    }
}

}
