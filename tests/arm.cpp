// The arm that reaches for the goggles: tests/run.sh. With a skeleton's file it poses that one instead, for a picture:
// arm <in> <out> <reach> <lowered> <gun|paper|wheel> [button|knob <x> <y> <z> <across> <press>], the file a count, then each
// bone's name's length, name, parent and matrix.
#include "arm_pose.h"
#include "worn_pose.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace NightVision::ArmPose;

namespace {
    struct Bone {
        float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    };
    Bone At(float x, float y, float z) {
        Bone bone;
        SetRow(bone.m, 3, {x, y, z});
        return bone;
    }
    bool Near(Vec a, Vec b, float by = 1e-3f) { return Length(a - b) < by; }

    int Pose(int argc, char** argv) {
        std::ifstream in(argv[1], std::ios::binary);
        const auto read = [&]<class T>(T& to) { in.read(reinterpret_cast<char*>(&to), sizeof to); };
        int32_t count = 0;
        read(count);
        std::vector<std::string> names(count);
        std::vector<int32_t> parents(count);
        std::vector<Bone> bones(count);
        for (int i = 0; i < count; i++) {
            int32_t length = 0;
            read(length);
            names[i].resize(length);
            in.read(names[i].data(), length);
            read(parents[i]);
            read(bones[i].m);
        }
        assert(in);
        const auto find = [&](const std::string& name) {
            const auto at = std::find(names.begin(), names.end(), name);
            return at != names.end() ? static_cast<int>(at - names.begin()) : -1;
        };
        const Arm arms[] = {FindArm('L', find), FindArm('R', find)};
        assert(arms[0].Whole() && arms[1].Whole());
        const auto parent = [&](int i) { return parents[i]; };
        const Bone camera = bones[find("Camera")];
        const auto number = [&](int i) { return std::strtof(argv[i], nullptr); };
        Motion motion = {argv[5][0] == 'g' ? Held::Gun : argv[5][0] == 'p' ? Held::Paper : Held::Wheel, number(3), number(4)};
        if (argc > 11) {
            motion = {motion.held, motion.reach, motion.lowered, argv[6][0] == 'k', {number(7), number(8), number(9)}, number(10), number(11)};
        }
        Reach(arms, Limbs(arms[0], count, parent), Limbs(arms[1], count, parent), camera.m, motion, [&](int i) { return bones[i].m; });
        std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<const char*>(bones.data()), static_cast<std::streamsize>(count * sizeof(Bone)));
        return 0;
    }
}

int main(int argc, char** argv) {
    if (argc > 5) {
        return Pose(argc, argv);
    }
    // A turn and its parts.
    const Turn quarter = About({0, 0, 1}, 1.5707963f);
    assert(Near(quarter({1, 0, 0}), {0, 1, 0}) && Near(Part(Then(quarter, quarter), 0.5f)({1, 0, 0}), {0, quarter({1, 0, 0}).y, 0}));
    assert(Near(AxisAngle(About({0, 1, 0}, -2.0f)), {0, -2, 0}));
    assert(Near(Between({0, 0, 2}, {1, 0, 0}, {0, 3, 0}, {1, 0, 0})({0, 0, 1}), {0, 1, 0}));

    // Two arms on a chest: each a shoulder, an elbow, a twist bone half way, a wrist and fifteen finger joints.
    std::vector<std::string> names = {"Spine2"};
    std::vector<int> parents = {-1};
    std::vector<Bone> posed = {At(0, 0, 1.3f)};
    const auto add = [&](const std::string& name, int parent, Vec at) {
        names.push_back(name);
        parents.push_back(parent);
        posed.push_back(At(at.x, at.y, at.z));
        return static_cast<int>(names.size()) - 1;
    };
    for (const char side : {'L', 'R'}) {
        const std::string start = {side, ' '};
        const float out = side == 'L' ? -1.0f : 1.0f;
        const int upper = add(start + "UpperArm", 0, {0.2f * out, 0, 1.4f});
        const Vec elbow = side == 'L' ? Vec{-0.18f, 0.20f, 1.24f} : Vec{0.30f, 0.0f, 1.16f};
        const Vec wrist = side == 'L' ? Vec{-0.02f, 0.40f, 1.36f} : Vec{0.12f, 0.14f, 1.33f};
        const int fore = add(start + "Forearm", upper, elbow);
        add(start + "D Forearm twist U", fore, Mix(elbow, wrist, 0.5f));
        const int hand = add(start + "Hand", fore, wrist);
        // The palm up under the gun, as the game's axes have it: along the fingers, off the palm.
        const auto lie = [&](int bone) {
            SetRow(posed[bone].m, 0, {0, 1, 0});
            SetRow(posed[bone].m, 1, {0, 0, 1});
            SetRow(posed[bone].m, 2, {1, 0, 0});
        };
        lie(hand);
        for (int d = 0; d < 5; d++) {
            for (int j = 0, on = hand; j < 3; j++) {
                on = add(start + kDigitNames[d] + '0' + static_cast<char>('1' + j), on,
                         wrist + Vec{0.02f * static_cast<float>(2 - d) * -out, (d == 0 ? 0.02f : 0.09f) + 0.03f * static_cast<float>(j), 0});
                lie(on);
            }
        }
    }
    const int count = static_cast<int>(names.size());
    const auto find = [&](const std::string& name) {
        const auto at = std::find(names.begin(), names.end(), name);
        return at != names.end() ? static_cast<int>(at - names.begin()) : -1;
    };
    const Arm arms[] = {FindArm('L', find), FindArm('R', find)};
    assert(arms[0].Whole() && arms[1].Whole() && !FindArm('X', find).Whole());
    const std::vector<Limb> left = Limbs(arms[0], count, [&](int i) { return parents[i]; });
    const std::vector<Limb> right = Limbs(arms[1], count, [&](int i) { return parents[i]; });
    assert(left[find("L UpperArm")] == Limb::Upper && left[find("L D Forearm twist U")] == Limb::Fore && left[find("L Pinky03")] == Limb::Hand);
    assert(left[0] == Limb::None && left[find("R Hand")] == Limb::None && right[find("R Hand")] == Limb::Hand);

    for (const Held held : {Held::Gun, Held::Paper, Held::Wheel}) {
        for (const float pitch : {-1.2f, 0.0f, 1.2f}) {
            Bone camera = At(0, 0.1f, 1.6f);
            SetRow(camera.m, 1, {0, std::cos(pitch), std::sin(pitch)});
            SetRow(camera.m, 2, {0, -std::sin(pitch), std::cos(pitch)});
            std::vector<Bone> last = posed, before;
            float mostOpen = 9.0f, clear = 9.0f;
            // Up to the goggles, with them down before the eyes, over to what changes the picture, and a press of it and another begun.
            const bool knob = pitch == 0.0f && held != Held::Paper;
            const Vec control = knob ? Vec{0.072f, 0.078f, 0.006f} : Vec{0.004f, 0.046f, 0.032f};
            for (int step = 0; step <= 360; step++) {
                const auto part = [&](int from) { return std::clamp(static_cast<float>(step - from) / 80.0f, 0.0f, 1.0f); };
                std::vector<Bone> now = posed;
                Reach(arms, left, right, camera.m, {held, part(0), part(80), knob, control, part(160), step <= 320 ? part(240) : part(320)},
                      [&](int i) { return now[i].m; });
                const auto place = [&](int i) { return Row(now[i].m, 3); };
                if (step == 0) {
                    assert(std::equal(now.begin(), now.end(), posed.begin(), [](const Bone& a, const Bone& b) { return std::equal(a.m, a.m + 16, b.m); }));
                }
                for (int i = 0; i < count; i++) {
                    // The bones keep their lengths and stay turns, the shoulders and the chest their places.
                    if (parents[i] > 0) {
                        assert(std::fabs(Length(place(i) - place(parents[i])) - Length(Row(posed[i].m, 3) - Row(posed[parents[i]].m, 3))) < 2e-3f);
                    } else {
                        assert(Near(place(i), Row(posed[i].m, 3)));
                    }
                    assert(Near(Cross(Row(now[i].m, 0), Row(now[i].m, 1)), Row(now[i].m, 2), 3e-3f));
                    // Nothing jumps from one frame to the next.
                    assert(Near(place(i), Row(last[i].m, 3), 0.05f));
                }
                last = now;
                const int hand = arms[0].hand, other = arms[1].hand;
                // From the fingertip to the thumb's: wide on the way, shut at the end.
                const float open = -Length(place(arms[0].digits[1][2]) - place(arms[0].digits[0][2]));
                mostOpen = std::min(mostOpen, open);
                // The barrel, out of the right hand: the left one never comes nearer to it than where it held it.
                const Vec barrel = Unit(Row(now[other].m, 0), {}), off = place(hand) - place(other);
                if (held == Held::Gun && step <= 160) {
                    clear = std::min(clear, Length(off - barrel * Dot(off, barrel)));
                }
                if (step == 80 || step == 160) {
                    assert(open > mostOpen + 0.01f);
                    // What the right hand holds is down, and a gun's muzzle with it; but it stays on a wheel.
                    const Vec down = place(other) - Row(posed[other].m, 3);
                    const float by = Dot(down, Row(camera.m, 2));
                    assert(held == Held::Wheel ? std::equal(now[other].m, now[other].m + 16, posed[other].m) : by < (held == Held::Gun ? -0.12f : -0.03f));
                    assert(held != Held::Gun || pitch != 0.0f || barrel.z < -0.5f);
                    // The hand is beside the face, on its own side; with the head far back or down the arm may be too short.
                    const Vec eye = place(hand) - Row(camera.m, 3);
                    assert(pitch != 0.0f || (Length(eye) < 0.30f && eye.x < -0.08f));
                }
                if (step == 240) {
                    // The button is on the hand's own side, the knob on the other.
                    const float over = place(hand).x - Row(camera.m, 3).x;
                    assert(pitch != 0.0f || (knob ? over > 0.05f : over < -0.05f));
                    before = now;
                }
                if (step == 280) {
                    // The hand goes round with a knob; at a button it stays, and a finger bends.
                    const auto turned = [&](int bone) {
                        return Length(AxisAngle(Between(Row(before[bone].m, 0), Row(before[bone].m, 1), Row(now[bone].m, 0), Row(now[bone].m, 1))));
                    };
                    assert(knob ? turned(hand) > 0.4f : turned(hand) < 1e-3f && turned(arms[0].digits[1][2]) > 0.2f);
                }
            }
            const Vec held0 = Row(posed[arms[0].hand].m, 3) - Row(posed[arms[1].hand].m, 3);
            assert(clear > 0.95f * Length({held0.x, 0, held0.z}));
        }
    }
    // The housing on the head: lowered it stands as the harness does; raised it has turned about its hinge.
    const float head[16] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0.1f, 0.2f, 0.3f, 1};
    const float place[3] = {0, 0.1f, 0.05f}, lift[3] = {0, 0, 0.02f};
    float optic[16];
    NightVision::Worn::OpticMatrix(place, 1.5707963f, lift, head, 1.0f, optic);
    assert(std::equal(optic, optic + 16, head, [](float a, float b) { return std::fabs(a - b) < 1e-6f; }));
    NightVision::Worn::OpticMatrix(place, 1.5707963f, lift, head, 0.0f, optic);
    // 5 cm ahead of the hinge comes to stand 5 cm over it, and 2 more for the shift.
    const auto on = [](const float* m, Vec v) { return Row(m, 0) * v.x + Row(m, 1) * v.y + Row(m, 2) * v.z + Row(m, 3); };
    assert(Near(on(optic, {0, 0.15f, 0.05f}), on(head, {0, 0.1f, 0.12f})));
    // Another man's brow, 1 cm ahead and 2 up.
    const float shift[3] = {0, 0.01f, 0.02f};
    NightVision::Worn::Shifted(head, shift, optic);
    assert(Near(on(optic, {0, 0.1f, 0.1f}), on(head, {0, 0.11f, 0.12f})));
    std::puts("arm: ok");
}
