// The left hand reaching up to the goggles, swinging them down and working their button or knob, while the right one lowers what
// it holds, or reaching for the button or knob of what is on the gun, with no engine in it: bones as the game has just posed them are turned so that each wrist gets where it should.
// Tested by tests/arm.cpp.
//
// Body's axes throughout: x right, y ahead, z up, metres. A bone is a 4x4 as the engine keeps it: three axis rows,
// then its place.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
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
inline Turn Back(const Turn& a) { return {{a.x.x, a.y.x, a.z.x}, {a.x.y, a.y.y, a.z.y}, {a.x.z, a.y.z, a.z.z}}; }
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
enum class Limb : uint8_t { None, Upper, Elbow, Fore, Hand };

struct Arm {
    int upper = -1, fore = -1, hand = -1;
    int elbow = -1; // none on some
    int digits[5][3] = {{-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}, {-1, -1, -1}}; // the thumb's joints first
    bool Whole() const {
        return upper >= 0 && fore >= 0 && hand >= 0 &&
               std::all_of(&digits[0][0], &digits[0][0] + 15, [](int joint) { return joint >= 0; });
    }
};
// Its bones' names, after the side's "L " or "R ".
inline constexpr const char* kLimbNames[] = {"UpperArm", "Forearm", "Hand"};
inline constexpr const char* kDigitNames[] = {"Thumb", "Index", "Middle", "Ring", "Pinky"};
template <class Find>
Arm FindArm(char side, Find find) {
    const std::string start = {side, ' '};
    Arm arm = {find(start + kLimbNames[0]), find(start + kLimbNames[1]), find(start + kLimbNames[2]), find(start + "Elbow")};
    for (int d = 0; d < 5; d++) {
        for (int j = 0; j < 3; j++) {
            arm.digits[d][j] = find(start + kDigitNames[d] + '0' + static_cast<char>('1' + j));
        }
    }
    return arm;
}

// Each bone's, from the tree the bones hang in. The elbow's own, which carries the sleeve about it, hangs from the pelvis there.
template <class Parent>
std::vector<Limb> Limbs(const Arm& arm, int count, Parent parent) {
    std::vector<Limb> limbs(static_cast<size_t>(count), Limb::None);
    for (int i = 0; i < count; i++) {
        // shortcut: 64 deep, against a tree that is not one.
        for (int at = i, deep = 0; at >= 0 && at < count && deep < 64; at = parent(at), deep++) {
            if (at == arm.upper || at == arm.elbow || at == arm.fore || at == arm.hand) {
                limbs[static_cast<size_t>(i)] = at == arm.hand ? Limb::Hand : at == arm.fore ? Limb::Fore : at == arm.elbow ? Limb::Elbow : Limb::Upper;
                break;
            }
        }
    }
    return limbs;
}

inline Vec Row(const float* m, int i) { return {m[4 * i], m[4 * i + 1], m[4 * i + 2]}; }
inline void SetRow(float* m, int i, Vec v) {
    m[4 * i] = v.x;
    m[4 * i + 1] = v.y;
    m[4 * i + 2] = v.z;
}

// Where a wrist goes, how its hand has turned by then, and by `share` which way the elbow points.
struct Goal {
    Vec wrist;
    Turn hand;
    Vec elbow;
    float share = 0.0f;
    Vec brought{}; // how far what the right hand holds comes in to meet it
};

// An arm as the game has it, and where it bends to get to a goal.
struct Crook {
    Vec shoulder, elbow, wrist;
    float upper, fore;
    Vec straight, was;        // from the shoulder to the wrist, and off that line to the elbow
    Vec along, side, to, bend; // the same once it is there, then the wrist and the elbow
    bool Whole() const { return upper >= 0.01f && fore >= 0.01f; }
};
template <class Bone>
Crook CrookOf(const Arm& arm, const Goal& goal, Bone bone) {
    Crook c = {Row(bone(arm.upper), 3), Row(bone(arm.fore), 3), Row(bone(arm.hand), 3), 0.0f, 0.0f, {}, {}, {}, {}, {}, {}};
    c.upper = Length(c.elbow - c.shoulder);
    c.fore = Length(c.wrist - c.elbow);
    c.straight = Unit(c.wrist - c.shoulder, {0, 0, -1});
    // No farther than the arm is long nor nearer than it folds.
    c.along = Unit(goal.wrist - c.shoulder, c.straight);
    const float far = std::clamp(Length(goal.wrist - c.shoulder), std::fabs(c.upper - c.fore) + 0.02f, 0.995f * (c.upper + c.fore));
    c.to = c.shoulder + c.along * far;
    // The elbow, out to its side of the line.
    c.was = Unit((c.elbow - c.shoulder) - c.straight * Dot(c.elbow - c.shoulder, c.straight), Unit(goal.elbow, {0, 0, -1}));
    const Vec wants = Mix(c.was, Unit(goal.elbow, c.was), goal.share);
    c.side = Unit(wants - c.along * Dot(wants, c.along), c.was);
    const float cosine = std::clamp((c.upper * c.upper + far * far - c.fore * c.fore) / (2.0f * c.upper * far), -1.0f, 1.0f);
    c.bend = c.shoulder + (c.along * cosine + c.side * std::sqrt(1.0f - cosine * cosine)) * c.upper;
    return c;
}

// Bends the arm. `limbs` says of each bone what it moves with, and `bone(i)` is its matrix.
template <class Bone>
void Bend(const Arm& arm, std::span<const Limb> limbs, const Goal& goal, Bone bone) {
    const Crook crook = CrookOf(arm, goal, bone);
    if (!crook.Whole()) {
        return;
    }
    const auto& [shoulder, elbow, wrist, upper, fore, straight, was, along, side, to, bend] = crook;

    // Both limbs turn with the plane they bend in.
    const Vec hinge = Cross(straight, was), hingeTo = Cross(along, side);
    const Turn turnUpper = Between(elbow - shoulder, hinge, bend - shoulder, hingeTo);
    const Turn turnFore = Between(wrist - elbow, hinge, to - bend, hingeTo);
    // What the hand twists about the forearm runs up it, as the two bones in it turn about each other.
    const Vec axis = Unit(to - bend, {0, 0, 1});
    const float twist = Dot(AxisAngle(Then(Back(turnFore), goal.hand)), axis);

    const auto move = [](float* m, const Turn& turn, Vec from, Vec now) {
        for (int i = 0; i < 3; i++) {
            SetRow(m, i, turn(Row(m, i)));
        }
        SetRow(m, 3, turn(Row(m, 3) - from) + now);
    };
    const Vec reach = wrist - elbow;
    // Half of what the joint bends, as the game has it.
    const Turn turnElbow = Then(turnUpper, Part(Then(Back(turnUpper), turnFore), 0.5f));
    for (size_t i = 0; i < limbs.size(); i++) {
        float* m = limbs[i] != Limb::None ? bone(static_cast<int>(i)) : nullptr;
        switch (limbs[i]) {
        case Limb::None: break;
        case Limb::Upper: move(m, turnUpper, shoulder, shoulder); break;
        case Limb::Elbow: move(m, turnElbow, elbow, bend); break;
        case Limb::Fore: {
            // The game's own shares: a quarter to each of its four bones, a sixth of the way apart, so that from two thirds on the
            // skin turns with the hand. Any less there, and a watch on the last of them cuts into the wrist.
            const float share = std::clamp(1.5f * Dot(Row(m, 3) - elbow, reach) / (fore * fore), 0.0f, 1.0f);
            move(m, Then(turnFore, About(axis, twist * share)), elbow, bend);
            break;
        }
        case Limb::Hand: move(m, goal.hand, wrist, to); break;
        }
    }
}

// How a hand is held: each joint's bend toward the palm, the fingers' spread toward the thumb, and the thumb's first joint, an
// axis times its angle in the hand's own axes. In radians, measured off the game's own poses.
struct Hand {
    float bend[5][3];
    float spread[5];
    Vec thumb;
};
// Open about something wider than the housing, and closed on it.
inline constexpr Hand kOpen = {{{0, 0.05f, 0.05f}, {0.10f, 0.32f, 0.18f}, {0.16f, 0.36f, 0.20f}, {0.24f, 0.40f, 0.22f}, {0.34f, 0.46f, 0.26f}},
                               {0, 0.12f, 0.02f, -0.08f, -0.18f}, {1.47f, 0.86f, -0.12f}};
inline constexpr Hand kGrip = {{{0, 0.38f, 0.48f}, {0.72f, 0.88f, 0.42f}, {0.80f, 0.92f, 0.44f}, {0.90f, 0.96f, 0.46f}, {1.02f, 1.00f, 0.48f}},
                               {0, 0.05f, 0.01f, -0.03f, -0.07f}, {1.46f, 0.50f, -0.12f}};

// The index finger over the top of a housing whose side the others lie along, and as it presses.
inline constexpr Hand kPoint = {{{0, 0.30f, 0.30f}, {0.42f, 0.86f, 0.62f}, {0.46f, 0.62f, 0.34f}, {0.52f, 0.66f, 0.36f}, {0.60f, 0.70f, 0.38f}},
                                {0, 0.10f, 0.02f, -0.05f, -0.12f}, {1.46f, 0.62f, -0.12f}};
inline constexpr Hand kPress = {{{0, 0.30f, 0.30f}, {0.60f, 0.96f, 0.74f}, {0.46f, 0.62f, 0.34f}, {0.52f, 0.66f, 0.36f}, {0.60f, 0.70f, 0.38f}},
                                {0, 0.10f, 0.02f, -0.05f, -0.12f}, {1.46f, 0.62f, -0.12f}};
// How far straight off a key the finger waits. It keeps its shape: bent on its own it would sweep over the next key, which is as near
// as a finger is wide.
inline constexpr float kOffKey = 0.007f;
inline constexpr float kRound = 0.08f;
// A knob between the thumb and two fingers. The hand lies about it in the knob's axes, which run out of what it is on, ahead and up: arched
// over it with the palm to that, so that nothing but the two tips is nearer than a second knob is high. Fitted to the game's own hand, for
// the goggles' knobs, of 10 mm, and for the one of what is on a gun, of 8.5.
struct Pinch {
    Hand shape;
    Vec fingers, palm, wrist;
};
inline constexpr Pinch kPinch = {{{{0, 0.186f, 0.117f}, {0.542f, 0.795f, 0.581f}, {0.610f, 0.921f, 0.625f}, {0.923f, 0.928f, 0.516f}, {1.10f, 1.017f, 0.545f}},
                                  {0, 0.053f, 0.02f, -0.02f, -0.05f}, {1.654f, 0.489f, 0.262f}},
                                 {-0.007f, 0.050f, 0.999f}, {-1.0f, 0.027f, -0.009f}, {0.0714f, -0.0428f, -0.1228f}};
inline constexpr Pinch kPinchSmall = {{{{0, 0.255f, 0.110f}, {0.582f, 0.778f, 0.585f}, {0.527f, 0.992f, 0.638f}, {0.836f, 1.033f, 0.512f}, {1.144f, 1.011f, 0.555f}},
                                       {0, 0.054f, 0.02f, -0.02f, -0.05f}, {1.661f, 0.506f, 0.270f}},
                                      {0.100f, 0.040f, 0.994f}, {-0.995f, 0.030f, 0.099f}, {0.0584f, -0.0377f, -0.1251f}};
constexpr Hand Mix(const Hand& a, const Hand& b, float t) {
    Hand hand = {};
    for (int d = 0; d < 5; d++) {
        for (int j = 0; j < 3; j++) {
            hand.bend[d][j] = a.bend[d][j] + (b.bend[d][j] - a.bend[d][j]) * t;
        }
        hand.spread[d] = a.spread[d] + (b.spread[d] - a.spread[d]) * t;
    }
    hand.thumb = {a.thumb.x + (b.thumb.x - a.thumb.x) * t, a.thumb.y + (b.thumb.y - a.thumb.y) * t, a.thumb.z + (b.thumb.z - a.thumb.z) * t};
    return hand;
}

// Bends the fingers, from as the game has them by `leave` to the open hand and by `close` to `shape`, the index finger first.
template <class Bone>
void Shape(const Arm& arm, float leave, float close, const Hand& shape, Bone bone) {
    for (int d = 0; d < 5; d++) {
        const float shut = Smooth(close * 1.3f - 0.075f * static_cast<float>(d));
        const float* parent = bone(arm.hand);
        Turn was = {Row(parent, 0), Row(parent, 1), Row(parent, 2)};
        Vec wasAt = Row(parent, 3);
        for (int j = 0; j < 3; j++) {
            float* m = bone(arm.digits[d][j]);
            const Turn before = {Row(m, 0), Row(m, 1), Row(m, 2)};
            const Vec beforeAt = Row(m, 3);
            const Turn on = {Row(parent, 0), Row(parent, 1), Row(parent, 2)};
            // In the axes of the bone before it.
            const Turn has = Then(before, Back(was));
            const float bend = kOpen.bend[d][j] + (shape.bend[d][j] - kOpen.bend[d][j]) * shut;
            Turn wants = About({0, 0, 1}, bend);
            if (j == 0) {
                const Vec thumb = Mix(kOpen.thumb, shape.thumb, shut);
                wants = d == 0 ? About(Unit(thumb, {1, 0, 0}), Length(thumb))
                               : Then(wants, About({0, 1, 0}, kOpen.spread[d] + (shape.spread[d] - kOpen.spread[d]) * shut));
            }
            const Turn now = Then(Then(has, Part(Then(Back(has), wants), leave)), on);
            const Vec at = Row(parent, 3) + on(Back(was)(beforeAt - wasAt));
            SetRow(m, 0, now.x);
            SetRow(m, 1, now.y);
            SetRow(m, 2, now.z);
            SetRow(m, 3, at);
            was = before;
            wasAt = beforeAt;
            parent = m;
        }
    }
}

// `a`, then `b`, each a rigid matrix.
inline void Times(const float* a, const float* b, float* out) {
    const Turn turn = {Row(b, 0), Row(b, 1), Row(b, 2)};
    for (int i = 0; i < 4; i++) {
        SetRow(out, i, turn(Row(a, i)) + (i == 3 ? Row(b, 3) : Vec{}));
        out[4 * i + 3] = i == 3 ? 1.0f : 0.0f;
    }
}
// Where `thing` has got to once what it is fast to has gone from `was` to `now`.
inline void Along(const float* thing, const float* was, const float* now, float* out) {
    const Turn back = Back({Row(was, 0), Row(was, 1), Row(was, 2)});
    float in[16] = {};
    for (int i = 0; i < 4; i++) {
        SetRow(in, i, back(Row(thing, i) - (i == 3 ? Row(was, 3) : Vec{})));
    }
    Times(in, now, out);
}

// Something on a gun that a hand can run into: a bar along it, by its middle right and up of the gun's own origin, its ends and how thick.
struct Bar {
    float x, z, back, front, radius;
};
// How thick an arm is about its bones, metres: the hand, the fingers from the knuckle to the tip, and the forearm at the wrist and halfway
// up, sleeve or watch and all.
inline constexpr float kPalm = 0.024f, kFinger[] = {0.013f, 0.011f, 0.010f, 0.008f}, kWrist = 0.030f, kSleeve = 0.043f;
// From how near on it begins to give way, so that it does so gently.
inline constexpr float kShy = 0.006f;
// How far under a bar the wrist is of a hand that holds the gun from below, and at most of one that is over it.
inline constexpr float kUnderGun = 0.095f, kOverGun = 0.060f;

// How far a wrist is led out of the way, and its hand turned for it, an axis times its angle: in the gun's axes.
struct Led {
    Vec by{}, turn{};
};

// Keeps an arm out of what is on the gun, whose animations know nothing of it. The hand goes round by no more than it takes and turns
// about its fingers as it does, so that they keep their hold on what is beyond. `gun` is the gun's matrix, `led` how the arm was led
// `seconds` ago. False, and nothing is moved, where it is clear by itself.
template <class Bone>
bool KeepClear(const Arm& arm, std::span<const Limb> limbs, const float* gun, std::span<const Bar> bars, float seconds, Led& led, Bone bone) {
    const Turn turn = {Row(gun, 0), Row(gun, 1), Row(gun, 2)};
    const auto place = [&](int i) { return Back(turn)(Row(bone(i), 3) - Row(gun, 3)); };
    const auto turned = [](Vec by) { return About(Unit(by, {0, 0, 1}), Length(by)); };
    // Balls all along it: of the hand from the wrist, of the forearm by how much goes along with the wrist.
    struct Ball {
        Vec at;
        float radius, share;
        bool hand;
    };
    std::vector<Ball> balls;
    const Vec wrist = place(arm.hand), elbow = place(arm.fore), grip = place(arm.digits[2][2]) - wrist;
    for (const float up : {0.12f, 0.24f, 0.36f, 0.5f}) {
        balls.push_back({Mix(wrist, elbow, up), kWrist + (kSleeve - kWrist) * 2.0f * up, 1.0f - up, false});
    }
    balls.push_back({{}, kWrist, 1.0f, true});
    for (const auto& digit : arm.digits) {
        const Vec joints[] = {place(digit[0]) - wrist, place(digit[1]) - wrist, place(digit[2]) - wrist};
        balls.push_back({joints[0] * 0.55f, kPalm, 1.0f, true});
        for (int j = 0; j < 3; j++) {
            balls.push_back({joints[j], kFinger[j], 1.0f, true});
        }
        balls.push_back({joints[2] + (joints[2] - joints[1]) * 0.8f, kFinger[3], 1.0f, true});
    }
    // How readily the hand turns instead of moving: as if it were a rod so long.
    constexpr float kLever = 0.08f * 0.08f;
    // And how far at most either goes: past that he would rather touch it than look broken.
    constexpr float kMostBy = 0.12f, kMostTurn = 0.6f;
    Led to;
    for (int round = 0; round < 12; round++) {
        to.by = to.by * (kMostBy / (std::max)(Length(to.by), kMostBy));
        to.turn = to.turn * (kMostTurn / (std::max)(Length(to.turn), kMostTurn));
        if (round < 9) {
            const Vec now = turned(to.turn)(grip);
            to.turn = to.turn + Cross(now, grip - now - to.by) * (0.5f / (std::max)(Dot(grip, grip), 1e-6f));
        }
        for (const Ball& ball : balls) {
            const Vec arms = ball.hand ? turned(to.turn)(ball.at) : Vec{};
            const Vec at = ball.hand ? wrist + to.by + arms : ball.at + to.by * ball.share;
            for (const Bar& bar : bars) {
                const Vec off = at - Vec{bar.x, std::clamp(at.y, bar.back, bar.front), bar.z};
                const float all = bar.radius + ball.radius;
                if (all - Length(off) <= -kShy) {
                    continue;
                }
                // Out of it, and over the top, or under it with the whole hand, rather than through to the other side.
                const float side = 2.0f * Smooth((wrist.z - bar.z + kUnderGun) / (kUnderGun - kOverGun)) - 1.0f;
                const Vec over = Unit({off.x, 0.0f, off.z + all * side}, {0, 0, 1});
                const float along = Dot(off, over), wide = all + kShy;
                const float in = std::sqrt((std::max)(along * along + wide * wide - Dot(off, off), 0.0f)) - along;
                const float by = in < 2.0f * kShy ? in * in / (4.0f * kShy) : in - kShy;
                const Vec about = Cross(arms, over);
                const float moves = by / (ball.share * ball.share + Dot(about, about) / kLever);
                to.by = to.by + over * (moves * ball.share);
                to.turn = to.turn + about * (moves / kLever);
            }
        }
    }
    to.by = to.by * (kMostBy / (std::max)(Length(to.by), kMostBy));
    to.turn = to.turn * (kMostTurn / (std::max)(Length(to.turn), kMostTurn));
    // Out of the way at once and back at leisure, however the animation jumps.
    const float share = 1.0f - std::exp(-seconds / (Length(to.by) > Length(led.by) ? 0.015f : 0.07f));
    led = {Mix(led.by, to.by, share), Mix(led.turn, to.turn, share)};
    if (Length(led.by) < 2e-4f && Length(led.turn) < 2e-3f) {
        return false;
    }
    Bend(arm, limbs, {turn(wrist + led.by) + Row(gun, 3), Then(Then(Back(turn), turned(led.turn)), turn), {}, 0.0f}, bone);
    return true;
}

// What the right hand holds meanwhile. At a wheel or a mounted gun it stays where it is, as it does with a gun whose sight the other
// one works.
enum class Held : uint8_t { Gun, Paper, Wheel, Sight };
constexpr bool Stays(Held held) { return held >= Held::Wheel; }

// The housing as the hand has it, from between the eyes: what it turns about, its left side once it is down, and how far up it is
// stowed, in radians. By itself as the wearer sees it, where Goggles draws one that is much the same for all.
struct Housing {
    Vec hinge{0.0f, 0.07f, 0.075f}, side{-0.078f, 0.10f, -0.01f};
    float up = 1.25f;
};

// How a pair is taken hold of and what is done with it. Vectors are right, ahead and up, for a housing that is down.
struct Manner {
    Vec at{};                                                  // where on it, from the middle of its left side
    Vec fingers{0.34f, 0.52f, 0.78f}, palm{0.86f, -0.42f, -0.10f}; // which way they point and face
    Hand shape = kGrip;
    float gives = 0.5f; // how much of the housing's turn the hand makes
    float twist = 0.0f; // the hand's own, in radians, to work the catch
    Vec seat{};         // how far it is moved to set it before the eyes, and turned about the way he looks
    float turn = 0.0f;
    Vec over{0.0f, 0.12f, 0.24f}; // off the head, on its way to the bag
    Vec rolls{-1.6f, 0.0f, 0.0f}; // how it has turned by then: an axis times its angle
};
// The bag on his left hip, from between the eyes, and what the way there bends round.
inline constexpr Vec kBag{-0.24f, 0.08f, -0.60f}, kBeside{-0.27f, 0.32f, -0.16f};

// One turn of the knob, a tenth of the whole so that its grips end where they began; done by this much of a press, the rest is
// the hand going back for the next.
inline constexpr float kDetent = 0.62831853f, kTurned = 0.6f;

// How far everything has got: Controls has the same.
struct Motion {
    Held held = Held::Gun;
    float reach = 0.0f, lowered = 0.0f;
    // The button or knob, from between the eyes: right, ahead, up; how far the hand is over to it from the housing, and through one press.
    bool knob = false;
    Vec control{};
    float across = 0.0f, press = 0.0f;
    Vec turned{}; // it and the hand at it, from how it is on the housing: an axis times its angle
    Housing housing{};
    Manner manner{};
    // Through working the catch and setting them before the eyes, and 0 on the head to 1 in the bag; past that the hand is down in it.
    float latched = 0.0f, seated = 0.0f, stow = 0.0f;
    bool loose = false; // a gun not before the eye, which can be brought nearer
    Vec out{};          // which way the button stands out, as it is turned
    // Whether the control is the right hand's, which leaves a wheel or a mounted gun for it as well as the left one. Where it is and how
    // the hand lies there are then told as in a mirror.
    bool right = false;
    float round = 1.0f; // which way the hand turns with a knob
    float wide = 0.0f;  // of Stretched
};
inline const Pinch& PinchOf(const Motion& motion) { return motion.held == Held::Sight ? kPinchSmall : kPinch; }
// How far a wrist bends, in radians, and how much of its length an arm reaches out to at ease.
inline constexpr float kWristBends = 0.45f, kAtEase = 0.97f;

// The right hand's turn about its wrist and the wrist's way. `camera` is the wearer's view: right, ahead and up, then between his eyes.
struct Carry {
    Turn turn;
    Vec shift;
};
inline Carry Lower(const float* camera, Held held, float reach, float lowered) {
    const auto view = [&](float x, float y, float z) { return Row(camera, 0) * x + Row(camera, 1) * y + Row(camera, 2) * z; };
    const auto turned = [&](float pitch, float roll, float yaw) {
        return Then(Then(About(Row(camera, 1), roll), About(Row(camera, 0), pitch)), About(Row(camera, 2), yaw));
    };
    constexpr float kPi = 3.1415927f;
    // Down before the other hand is far, back up as it returns; and a nod as the goggles swing over.
    const float down = Smooth(reach / 0.75f) + 0.06f * std::sin(2.0f * kPi * std::clamp(lowered, 0.0f, 1.0f)) * Smooth(reach);
    if (Stays(held)) {
        return {};
    }
    if (held == Held::Gun) {
        return {turned(-0.58f * down, 0.12f * down, -0.16f * down), view(0.03f, -0.05f, -0.13f) * down};
    }
    // One hand is not enough for it: its loose side sags past where it comes to rest.
    const float sag = down + 0.28f * std::sin(kPi * std::clamp((reach - 0.4f) / 0.6f, 0.0f, 1.0f));
    return {turned(-0.10f * sag, -0.20f * sag, 0.10f * down), view(0.025f, 0.0f, -0.045f) * down};
}

// The way of a pair, straps and all, from the head to the bag, for whoever's eyes `view` are, in its axes: about the point between them.
inline Carry ToBag(const float* view, const Manner& how, float stow) {
    const auto along = [&](Vec v) { return Row(view, 0) * v.x + Row(view, 1) * v.y + Row(view, 2) * v.z; };
    const float way = Smooth(stow), left = 1.0f - way, dip = std::sin(3.1415927f * std::clamp((stow - 1.0f) * 2.0f, 0.0f, 1.0f));
    const Vec shift = how.over * (3.0f * left * left * way) + kBeside * (3.0f * left * way * way) + kBag * (way * way * way) + Vec{0, 0, -0.05f} * dip;
    // Off the head before it turns.
    const float turned = Smooth((stow - 0.25f) / 0.75f);
    return {About(Unit(along(how.rolls), {1, 0, 0}), Length(how.rolls) * turned), along(shift)};
}

// Where the left `arm`'s wrist goes, and how its hand lies. `wrist` is where it is, already `carried` along with what the right hand holds.
template <class Bone>
Goal ToGoggles(const Arm& arm, const float* camera, const Motion& motion, Vec wrist, const Turn& carried, Bone bone) {
    const Vec fingers = Row(bone(arm.hand), 0), palm = Row(bone(arm.hand), 1);
    const auto view = [&](float x, float y, float z) { return Row(camera, 0) * x + Row(camera, 1) * y + Row(camera, 2) * z; };
    const auto turned = [](Turn turn, Vec v, Vec about) { return about + turn(v - about); };
    const float way = Smooth(motion.reach), over = Smooth(motion.across);
    // The housing's left side, which swings about the hinge at the brow; the hand gives half way.
    const Housing& on = motion.housing;
    const Manner& how = motion.manner;
    const auto as = [&](Vec v) { return view(v.x, v.y, v.z); };
    const float up = on.up * (1.0f - Smooth(motion.lowered));
    const Turn swing = About(Row(camera, 0), up), give = About(Row(camera, 0), how.gives * up);
    const Vec side = on.side + how.at - on.hinge;
    const Vec housing = Row(camera, 3) + view(on.hinge.x, on.hinge.y, on.hinge.z) + swing(view(side.x, side.y, side.z));
    // At the button the hand lies along the housing's left side with a finger over the top. A knob it has
    // between thumb and finger.
    const Vec control = Row(camera, 3) + view(motion.control.x, motion.control.y, motion.control.z);
    const Turn lies = About(Unit(view(motion.turned.x, motion.turned.y, motion.turned.z), {1, 0, 0}), Length(motion.turned));
    const Pinch& pinch = PinchOf(motion);
    Vec fingersTo = Unit(Mix(give(as(how.fingers)), lies(motion.knob ? as(pinch.fingers) : view(0.42f, 0.40f, 0.81f)), over), {0, 0, 1});
    const Vec facing = Mix(give(as(how.palm)), lies(motion.knob ? as(pinch.palm) : view(0.86f, -0.42f, -0.10f)), over);
    Vec palmTo = Unit(facing - fingersTo * Dot(facing, fingersTo), {1, 0, 0});
    // From the wrist, what is gripped lies along the fingers and off the palm; a fingertip's place is measured off the hand so laid.
    const Vec atHousing = housing - fingersTo * 0.095f - palmTo * 0.040f;
    const Vec atControl = control + lies(motion.knob ? as(pinch.wrist) : view(-0.092f, 0.011f, -0.104f));
    // On the way over to a knob it goes round the housing and comes to it from outside.
    Vec grip = Mix(atHousing, atControl, over) + as(motion.out) * (motion.knob ? 4.0f * kRound * over * (1.0f - over) : 0.0f);
    // The catch is worked by a twist of the wrist, and what is down is set before the eyes and let be.
    const float kept = 1.0f - over, set = std::sin(3.1415927f * std::clamp(motion.seated, 0.0f, 1.0f)) * kept;
    const float caught = std::sin(3.1415927f * std::clamp(motion.latched, 0.0f, 1.0f)) * kept;
    const Turn works = Then(About(fingersTo, how.twist * caught), About(Row(camera, 1), how.turn * set));
    grip = turned(works, grip, housing) + as(how.seat) * set;
    // Off the head with it, or with the hand empty to the bag for it.
    const Carry bag = ToBag(camera, how, motion.stow);
    const Turn all = Then(works, bag.turn);
    grip = turned(bag.turn, grip, Row(camera, 3)) + bag.shift;
    const Vec touch = turned(bag.turn, Mix(housing + as(how.seat) * set, control, over), Row(camera, 3)) + bag.shift;
    fingersTo = all(fingersTo);
    palmTo = all(palmTo);
    Goal goal;
    goal.elbow = Row(camera, 0) * -0.62f + Vec{0, 0, -0.78f} + Row(camera, 1) * 0.10f;
    // A knob is round, and taken hold of from the side the arm comes from.
    for (int i = 0; motion.knob && i < 4; i++) {
        const Vec axis = lies(Row(camera, 0));
        const Crook crook = CrookOf(arm, {grip, {}, goal.elbow, 1.0f}, bone);
        const Vec fore = Unit(crook.to - crook.bend, fingersTo);
        const Turn round = About(axis, std::atan2(Dot(axis, Cross(fingersTo, fore)), Dot(fingersTo, fore) - Dot(fingersTo, axis) * Dot(fore, axis)) * over);
        fingersTo = round(fingersTo);
        palmTo = round(palmTo);
        grip = turned(round, grip, touch);
    }
    // The hand turns about what it touches until its wrist is not bent too far: past that the skin is dragged through a watch, and how
    // far a control lies ahead differs with each gun.
    const Crook at = CrookOf(arm, {grip, {}, goal.elbow, 1.0f}, bone);
    for (int i = 0; i < 16; i++) {
        const Crook crook = CrookOf(arm, {grip, {}, goal.elbow, 1.0f}, bone);
        const Vec fore = Unit(crook.to - crook.bend, fingersTo);
        const float over = std::acos(std::clamp(Dot(fingersTo, fore), -1.0f, 1.0f)) - kWristBends;
        if (over <= 0.01f) {
            break;
        }
        // By halves, as the forearm follows and would take it past.
        const Turn eased = About(Unit(Cross(fingersTo, fore), fingersTo), 0.5f * over);
        fingersTo = eased(fingersTo);
        palmTo = eased(palmTo);
        grip = turned(eased, grip, touch);
    }
    if (motion.knob) {
        // Round with the knob, from half a turn short of that to half past it, and back with the fingers loose.
        const float turn = Smooth(motion.press / kTurned) - Smooth((motion.press - kTurned) / (1.0f - kTurned));
        const Turn round = About(lies(Row(camera, 0)), motion.round * kDetent * (turn - 0.5f) * over);
        fingersTo = round(fingersTo);
        palmTo = round(palmTo);
        grip = turned(round, grip, touch);
    }
    if (!motion.knob) {
        grip = grip + as(motion.out) * (kOffKey * (1.0f - std::sin(3.1415927f * std::clamp(motion.press, 0.0f, 1.0f))) * over);
    }
    // And a gun whose control is still too far is brought in.
    const float lacks = Length(grip - at.shoulder) - kAtEase * (at.upper + at.fore);
    goal.brought = Unit(at.shoulder - grip, {}) * (motion.loose ? std::max(lacks, 0.0f) : 0.0f);
    grip = grip + goal.brought;
    // First clear of what the right hand holds, down from under a gun or out past a page's edge, then up from the outside.
    const Vec off = wrist + (motion.held == Held::Paper   ? view(-0.24f, -0.02f, -0.03f)
                             : motion.held == Held::Wheel ? view(-0.05f, -0.10f, 0.05f)
                                                          : view(-0.12f, 0.0f, -0.20f));
    const Vec under = grip + view(-0.13f, 0.08f, -0.17f) * (1.0f - Smooth(motion.stow));
    const float left = 1.0f - way;
    goal.wrist = wrist * (left * left * left) + off * (3.0f * left * left * way) + under * (3.0f * left * way * way) + grip * (way * way * way);
    // Each turn on its own: together they can pass half a turn, where the short way round flips over.
    goal.hand = Then(Part(Between(fingers, palm, fingersTo, palmTo), way), Part(carried, 1.0f - way));
    goal.share = way;
    goal.brought = goal.brought * way;
    return goal;
}

// At a wheel or a mounted gun his arms are drawn with the world: in its view, `wide` times as wide as the one for a gun in his hands, and
// nothing of them that is nearer the eye than 10 cm. So they are posed as if they were not and then, by `share`, drawn out from the eye,
// farther than those 10 cm and as much wider: he sees the same. This is `view`, so drawn out. `wide` is 0 where there is no need.
inline constexpr float kOff = 1.5f;
inline void Stretched(const float* view, float wide, float share, float (&out)[16]) {
    std::copy_n(view, 16, out);
    for (int i = 0; wide > 0.0f && i < 3; i++) {
        SetRow(out, i, Row(view, i) * (1.0f + ((i == 1 ? 1.0f : wide) * kOff - 1.0f) * share));
    }
}

// A bone as in a mirror before his eyes that has right for left. The right arm's, so turned, are a left arm's: the game's have their
// third axis the other way round.
inline void Mirror(const float* view, float* m) {
    const Vec across = Row(view, 0), eye = Row(view, 3);
    const auto flip = [&](Vec v) { return v - across * (2.0f * Dot(v, across)); };
    SetRow(m, 0, flip(Row(m, 0)));
    SetRow(m, 1, flip(Row(m, 1)));
    SetRow(m, 2, flip(Row(m, 2)) * -1.0f);
    SetRow(m, 3, flip(Row(m, 3) - eye) + eye);
}
// What is on his right is for that hand, unless it has a gun to hold.
inline void ToRight(Motion& motion) {
    if (motion.held != Held::Wheel || motion.control.x < 0.01f) {
        return;
    }
    motion.right = true;
    motion.control.x = -motion.control.x;
    motion.out.x = -motion.out.x;
    // How it lies at a knob is told from one that faces right, and this one now faces left.
    motion.turned = {motion.turned.x, -motion.turned.y, (motion.knob ? 3.1415927f : 0.0f) - motion.turned.z};
}

// Both arms.
template <class Bone>
void Reach(const Arm (&arms)[2], std::span<const Limb> left, std::span<const Limb> right, const float* camera, const Motion& motion, Bone bone) {
    const float reach = motion.reach;
    if (reach <= 0.0f) {
        return;
    }
    if (motion.right) {
        // The one is back on what it held as the other gets to the control.
        Motion one = motion, other = motion;
        one.right = other.right = false;
        one.reach = reach * (1.0f - motion.across);
        one.across = 0.0f;
        other.reach = reach * motion.across;
        other.across = 1.0f;
        other.round = -motion.round;
        const auto mirror = [&] {
            for (size_t i = 0; i < right.size(); i++) {
                if (right[i] != Limb::None) {
                    Mirror(camera, bone(static_cast<int>(i)));
                }
            }
        };
        Reach(arms, left, right, camera, one, bone);
        mirror();
        Reach({arms[1], arms[0]}, right, left, camera, other, bone);
        mirror();
        return;
    }
    const Vec wrist = Row(bone(arms[0].hand), 3), from = Row(bone(arms[1].hand), 3);
    const Carry carry = Lower(camera, motion.held, reach, motion.lowered);
    // The left hand starts on what it held, wherever that has got to.
    const Vec at = from + carry.shift + carry.turn(wrist - from);
    const Goal goal = ToGoggles(arms[0], camera, motion, at, carry.turn, bone);
    if (!Stays(motion.held) || Length(goal.brought) > 0.0f) {
        Bend(arms[1], right, {from + carry.shift + goal.brought, carry.turn, {}, 0.0f}, bone);
    }
    Bend(arms[0], left, goal, bone);
    // The fingers let go at once, open widest on the way and close as they arrive.
    const float press = std::clamp(motion.press, 0.0f, 1.0f);
    const Hand control = motion.knob ? Mix(PinchOf(motion).shape, kOpen, 0.35f * std::sin(3.1415927f * std::clamp((press - kTurned) / (1.0f - kTurned), 0.0f, 1.0f)))
                                     : kPress;
    // A finger goes down on the catch, and the hand opens in the bag.
    const Hand held = Mix(Mix(motion.manner.shape, kPress, 0.6f * std::sin(3.1415927f * std::clamp(motion.latched, 0.0f, 1.0f))), kOpen,
                          0.8f * std::clamp((motion.stow - 1.0f) * 6.0f, 0.0f, 1.0f));
    Shape(arms[0], Smooth(reach / 0.18f), std::clamp((reach - 0.70f) / 0.30f, 0.0f, 1.0f), Mix(held, control, Smooth(motion.across)), bone);
    float out[16];
    Stretched(camera, motion.wide, Smooth(reach), out);
    for (size_t i = 0; motion.wide > 0.0f && i < left.size(); i++) {
        if (left[i] != Limb::None) {
            float* m = bone(static_cast<int>(i));
            Along(m, camera, out, m);
        }
    }
}

}
