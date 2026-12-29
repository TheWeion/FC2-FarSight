// The left arm reaching up to the goggles and drawing them down, with no engine in it: bones as the game has just posed
// them are turned so that the wrist gets where it should. Tested by tests/arm.cpp.
//
// Body's axes throughout: x right, y ahead, z up, metres. A bone is a 4x4 as the engine keeps it: three axis rows,
// then its place.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace NightVision::ArmPose {

struct Vec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec Cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(Vec a) { return std::sqrt(Dot(a, a)); }
inline Vec Unit(Vec a, Vec otherwise) {
    const float length = Length(a);
    return length > 1e-5f ? a * (1.0f / length) : otherwise;
}
inline Vec Mix(Vec a, Vec b, float t) { return a + (b - a) * t; }
inline float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A turn, as what becomes of the three axes.
struct Turn {
    Vec x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    Vec operator()(Vec v) const { return x * v.x + y * v.y + z * v.z; }
};
// First `a`, then `b`.
inline Turn Then(const Turn& a, const Turn& b) { return {b(a.x), b(a.y), b(a.z)}; }
inline Turn About(Vec axis, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    const auto turned = [&](Vec v) { return v * c + Cross(axis, v) * s + axis * (Dot(axis, v) * (1.0f - c)); };
    return {turned({1, 0, 0}), turned({0, 1, 0}), turned({0, 0, 1})};
}
// The turn that takes the direction `from`, and beside it `fromSide`, to `to` and `toSide`.
inline Turn Between(Vec from, Vec fromSide, Vec to, Vec toSide) {
    const auto axes = [](Vec along, Vec side, Vec (&out)[3]) {
        const Vec any = std::fabs(along.z) < 0.9f ? Vec{0, 0, 1} : Vec{1, 0, 0};
        out[0] = Unit(along, {0, 0, 1});
        const Vec spare = any - out[0] * Dot(any, out[0]);
        out[1] = Unit(side - out[0] * Dot(side, out[0]), Unit(spare, {1, 0, 0}));
        out[2] = Cross(out[0], out[1]);
    };
    Vec f[3], t[3];
    axes(from, fromSide, f);
    axes(to, toSide, t);
    const auto becomes = [&](Vec v) { return t[0] * Dot(v, f[0]) + t[1] * Dot(v, f[1]) + t[2] * Dot(v, f[2]); };
    return {becomes({1, 0, 0}), becomes({0, 1, 0}), becomes({0, 0, 1})};
}
// The same turn as an axis times its angle.
inline Vec AxisAngle(const Turn& turn) {
    const Vec twice = {turn.y.z - turn.z.y, turn.z.x - turn.x.z, turn.x.y - turn.y.x};
    const float cosine = std::clamp(0.5f * (turn.x.x + turn.y.y + turn.z.z - 1.0f), -1.0f, 1.0f);
    const float angle = std::acos(cosine);
    if (angle < 1e-4f) {
        return {};
    }
    if (angle > 3.1f) {
        // Half a turn has no sine to read the axis from: its axis is what stays put.
        const Vec sums[] = {turn.x + Vec{1, 0, 0}, turn.y + Vec{0, 1, 0}, turn.z + Vec{0, 0, 1}};
        const Vec* most = std::max_element(sums, sums + 3, [](Vec a, Vec b) { return Dot(a, a) < Dot(b, b); });
        const Vec axis = Unit(*most, {0, 0, 1});
        return axis * (Dot(axis, twice) < 0.0f ? -angle : angle);
    }
    return Unit(twice, {0, 0, 1}) * angle;
}
inline Turn Part(const Turn& turn, float share) {
    const Vec axis = AxisAngle(turn);
    const float angle = Length(axis);
    return angle > 0.0f ? About(axis * (1.0f / angle), angle * share) : Turn{};
}

// Which part of the arm a bone moves with.
enum class Limb : uint8_t { None, Upper, Fore, Hand };

struct Arm {
    int upper = -1, fore = -1, hand = -1, middle = -1, index = -1, pinky = -1;
    bool Whole() const { return upper >= 0 && fore >= 0 && hand >= 0 && middle >= 0 && index >= 0 && pinky >= 0; }
};

// Each bone's, from the tree the bones hang in.
template <class Parent>
std::vector<Limb> Limbs(const Arm& arm, int count, Parent parent) {
    std::vector<Limb> limbs(static_cast<size_t>(count), Limb::None);
    for (int i = 0; i < count; i++) {
        // shortcut: 64 deep, against a tree that is not one.
        for (int at = i, deep = 0; at >= 0 && at < count && deep < 64; at = parent(at), deep++) {
            if (at == arm.upper || at == arm.fore || at == arm.hand) {
                limbs[static_cast<size_t>(i)] = at == arm.hand ? Limb::Hand : at == arm.fore ? Limb::Fore : Limb::Upper;
                break;
            }
        }
    }
    return limbs;
}

struct Goal {
    float weight = 0.0f; // 0 the arm as posed, 1 at the goal
    Vec wrist, elbow;    // where the wrist goes, and which way the elbow points
    Vec fingers, thumb;  // which way the fingers point, and the thumb's side of the hand
};

inline Vec Row(const float* m, int i) { return {m[4 * i], m[4 * i + 1], m[4 * i + 2]}; }
inline void SetRow(float* m, int i, Vec v) {
    m[4 * i] = v.x;
    m[4 * i + 1] = v.y;
    m[4 * i + 2] = v.z;
}

// Where the hand goes, for goggles `lowered` of the way. `camera` is the view's own bone: right, ahead and up, then the eye.
inline Goal ToGoggles(const float* camera, float reach, float lowered) {
    const auto view = [&](float x, float y, float z) { return Row(camera, 0) * x + Row(camera, 1) * y + Row(camera, 2) * z; };
    const Vec eye = Row(camera, 3);
    const float down = Smooth(lowered);
    Goal goal;
    goal.weight = Smooth(reach);
    // The housing's left side, first over the brow and then before the eyes.
    goal.wrist = eye + Mix(view(-0.105f, 0.115f, 0.075f), view(-0.115f, 0.135f, -0.055f), down);
    goal.elbow = view(-0.65f, 0.05f, -0.90f);
    goal.fingers = Mix(view(0.62f, 0.10f, 0.78f), view(0.86f, 0.12f, 0.50f), down);
    goal.thumb = Mix(view(-0.70f, -0.15f, 0.70f), view(-0.45f, -0.10f, 0.88f), down);
    return goal;
}

// Turns the arm. `limbs` says of each bone what it moves with, and `bone(i)` is its matrix.
template <class Bone>
void Reach(const Arm& arm, std::span<const Limb> limbs, const Goal& goal, Bone bone) {
    if (goal.weight <= 0.0f || !arm.Whole()) {
        return;
    }
    const Vec shoulder = Row(bone(arm.upper), 3), elbow = Row(bone(arm.fore), 3), wrist = Row(bone(arm.hand), 3);
    const float upper = Length(elbow - shoulder), fore = Length(wrist - elbow);
    const Vec straight = Unit(wrist - shoulder, {0, 0, -1});
    if (upper < 0.01f || fore < 0.01f) {
        return;
    }

    // The wrist on its way, no farther than the arm is long nor nearer than it folds.
    Vec to = Mix(wrist, goal.wrist, goal.weight);
    const Vec along = Unit(to - shoulder, straight);
    const float far = std::clamp(Length(to - shoulder), std::fabs(upper - fore) + 0.02f, 0.995f * (upper + fore));
    to = shoulder + along * far;
    // The elbow, out to its side of the line.
    const Vec was = Unit((elbow - shoulder) - straight * Dot(elbow - shoulder, straight), Unit(goal.elbow, {0, 0, -1}));
    const Vec wants = Mix(was, Unit(goal.elbow, was), goal.weight);
    const Vec side = Unit(wants - along * Dot(wants, along), was);
    const float cosine = std::clamp((upper * upper + far * far - fore * fore) / (2.0f * upper * far), -1.0f, 1.0f);
    const Vec bend = shoulder + (along * cosine + side * std::sqrt(1.0f - cosine * cosine)) * upper;

    // Both limbs turn with the plane they bend in.
    const Vec hinge = Cross(straight, was), hingeTo = Cross(along, side);
    const Turn turnUpper = Between(elbow - shoulder, hinge, bend - shoulder, hingeTo);
    const Turn turnFore = Between(wrist - elbow, hinge, to - bend, hingeTo);
    // The hand goes along with the forearm, and by the goal's share to how it should lie.
    const Vec fingers = Row(bone(arm.middle), 3) - wrist, thumb = Row(bone(arm.index), 3) - Row(bone(arm.pinky), 3);
    const Turn lie = Between(turnFore(fingers), turnFore(thumb), goal.fingers, goal.thumb);
    const Turn bent = Part(lie, goal.weight);
    const Turn turnHand = Then(turnFore, bent);
    // What of that is a twist about the forearm runs up it, as the two bones in it turn about each other.
    const Vec axis = Unit(to - bend, {0, 0, 1});
    const float twist = Dot(AxisAngle(bent), axis);

    const auto move = [](float* m, const Turn& turn, Vec from, Vec now) {
        for (int i = 0; i < 3; i++) {
            SetRow(m, i, turn(Row(m, i)));
        }
        SetRow(m, 3, turn(Row(m, 3) - from) + now);
    };
    const Vec reach = wrist - elbow;
    for (size_t i = 0; i < limbs.size(); i++) {
        float* m = limbs[i] != Limb::None ? bone(static_cast<int>(i)) : nullptr;
        switch (limbs[i]) {
        case Limb::None: break;
        case Limb::Upper: move(m, turnUpper, shoulder, shoulder); break;
        case Limb::Fore: {
            const float share = std::clamp(Dot(Row(m, 3) - elbow, reach) / (fore * fore), 0.0f, 1.0f);
            move(m, Then(turnFore, About(axis, twist * share)), elbow, bend);
            break;
        }
        case Limb::Hand: move(m, turnHand, wrist, to); break;
        }
    }
}

}
