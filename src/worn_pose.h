// Where the worn goggles' housing stands on the head, with no engine in it. Tested by tests/arm.cpp.
#pragma once

#include "arm_pose.h"

namespace NightVision::Worn {

// `head` for a man whose brow is `shift` from the models', in their axes.
inline void Shifted(const float (&head)[16], const float (&shift)[3], float (&out)[16]) {
    using namespace ArmPose;
    std::copy_n(head, 16, out);
    SetRow(out, 3, Row(head, 3) + Row(head, 0) * shift[0] + Row(head, 1) * shift[1] + Row(head, 2) * shift[2]);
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

}
