// The arm that reaches for the goggles: tests/run.sh. With a skeleton's file it poses that one instead, for a picture:
// arm <in> <out> <reach> <lowered>, the file a count, then each bone's name's length, name, parent and matrix.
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

    int Pose(char** argv) {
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
        const auto find = [&](const char* name) { return static_cast<int>(std::find(names.begin(), names.end(), name) - names.begin()); };
        const Arm arm = {find("L UpperArm"), find("L Forearm"), find("L Hand"), find("L Middle01"), find("L Index01"), find("L Pinky01")};
        const std::vector<Limb> limbs = Limbs(arm, count, [&](int i) { return parents[i]; });
        const Goal goal = ToGoggles(bones[find("Camera")].m, std::strtof(argv[3], nullptr), std::strtof(argv[4], nullptr));
        Reach(arm, limbs, goal, [&](int i) { return bones[i].m; });
        std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<const char*>(bones.data()), static_cast<std::streamsize>(count * sizeof(Bone)));
        std::printf("wrist %.3f from its goal\n", static_cast<double>(Length(Row(bones[arm.hand].m, 3) - goal.wrist)));
        return 0;
    }
}

int main(int argc, char** argv) {
    if (argc > 4) {
        return Pose(argv);
    }
    // A turn and its parts.
    const Turn quarter = About({0, 0, 1}, 1.5707963f);
    assert(Near(quarter({1, 0, 0}), {0, 1, 0}) && Near(Part(Then(quarter, quarter), 0.5f)({1, 0, 0}), {0, quarter({1, 0, 0}).y, 0}));
    assert(Near(AxisAngle(About({0, 1, 0}, -2.0f)), {0, -2, 0}));
    assert(Near(Between({0, 0, 2}, {1, 0, 0}, {0, 3, 0}, {1, 0, 0})({0, 0, 1}), {0, 1, 0}));

    // Shoulder, elbow, a twist bone half way, wrist, three knuckles, a finger's end, and a bone that is not the arm's.
    const std::vector<Bone> posed = {At(-0.2f, 0, 1.4f), At(-0.25f, 0.1f, 1.15f), At(-0.2f, 0.225f, 1.15f), At(-0.15f, 0.35f, 1.15f),
                                     At(-0.14f, 0.45f, 1.15f), At(-0.12f, 0.44f, 1.17f), At(-0.15f, 0.44f, 1.11f), At(-0.1f, 0.5f, 1.2f), At(0, 0, 1)};
    const int parents[] = {8, 0, 1, 1, 3, 3, 3, 4, -1};
    const Arm arm = {0, 1, 3, 4, 5, 6};
    const std::vector<Limb> limbs = Limbs(arm, 9, [&](int i) { return parents[i]; });
    assert(limbs[0] == Limb::Upper && limbs[2] == Limb::Fore && limbs[7] == Limb::Hand && limbs[8] == Limb::None);
    for (const float pitch : {-1.2f, 0.0f, 1.2f}) {
        std::vector<Bone> last = posed;
        Bone camera = At(0, 0.1f, 1.6f);
        SetRow(camera.m, 1, {0, std::cos(pitch), std::sin(pitch)});
        SetRow(camera.m, 2, {0, -std::sin(pitch), std::cos(pitch)});
        for (int step = 0; step <= 50; step++) {
            const float reach = static_cast<float>(step) / 50.0f;
            std::vector<Bone> now = posed;
            const Goal goal = ToGoggles(camera.m, reach, 0.5f);
            Reach(arm, limbs, goal, [&](int i) { return now[i].m; });
            const auto place = [&](int i) { return Row(now[i].m, 3); };
            if (step == 0) {
                assert(std::equal(now[3].m, now[3].m + 16, posed[3].m));
            }
            // The bones keep their lengths and stay turns, the shoulder and the rest of the body their places.
            for (const auto& [a, b] : {std::pair{0, 1}, {1, 3}, {3, 4}, {4, 7}}) {
                assert(std::fabs(Length(place(a) - place(b)) - Length(Row(posed[a].m, 3) - Row(posed[b].m, 3))) < 1e-3f);
            }
            assert(Near(Cross(Row(now[3].m, 0), Row(now[3].m, 1)), Row(now[3].m, 2)));
            assert(Near(place(0), Row(posed[0].m, 3)) && Near(place(8), {0, 0, 1}));
            // Nothing jumps from one frame to the next.
            for (int i = 0; i < 9; i++) {
                assert(Near(place(i), Row(last[i].m, 3), 0.06f));
            }
            last = now;
            if (step == 50) {
                assert(Length(place(3) - Row(posed[0].m, 3)) > 0.5f || Near(place(3), goal.wrist, 2e-3f));
                assert(Dot(Unit(place(4) - place(3), {}), Unit(goal.fingers, {})) > 0.99f);
            }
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
