// The arm over the game's own posing, and beside another plugin that turns the same bones: tests/run.sh.
#include "../src/arm.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

namespace {
    constexpr const char* kNames[] = {"Spine2", "Camera", "L UpperArm", "L Forearm", "L Hand", "L Middle01", "L Index01", "L Pinky01", "R Hand"};
    constexpr int kParents[] = {-1, 0, 0, 2, 3, 4, 4, 4, 0};
    constexpr float kPlaces[][3] = {{0, 0, 1.3f}, {0, 0.1f, 1.6f}, {-0.2f, 0, 1.4f}, {-0.25f, 0.1f, 1.15f}, {-0.15f, 0.35f, 1.15f},
                                    {-0.14f, 0.45f, 1.15f}, {-0.12f, 0.44f, 1.17f}, {-0.15f, 0.44f, 1.11f}, {0.1f, 0.3f, 1.2f}};
    constexpr int kCount = std::size(kNames);
    alignas(16) uint8_t g_fakeBones[kCount * kBoneSize];
    alignas(4) uint8_t g_fakeSkeleton[0x40];
    bool g_animates = true; // whether the game writes the bones anew
    int g_poses = 0;

    Matrix& At(int i) { return Field<Matrix>(g_fakeBones + i * kBoneSize, kBonePosed); }
    Matrix Animated(int i) {
        const float* p = kPlaces[i];
        return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, p[0], p[1], p[2], 1}};
    }
    void Animate() {
        ++g_poses;
        for (int i = 0; i < kCount; i++) {
            if (g_animates) {
                At(i) = Animated(i);
            }
            // Whatever the game or another plugin builds on is never what was turned here.
            assert(At(i) == Animated(i) || i == 8);
        }
    }
    void __fastcall FakePose(uint8_t*) { Animate(); }
    void __cdecl FakePoseJob(uint32_t**) { Animate(); }
}

int main() {
    for (int i = 0; i < kCount; i++) {
        Field<uint32_t>(g_fakeBones + i * kBoneSize, kBoneName) = FCSE::Crc32(kNames[i]);
        Field<int32_t>(g_fakeBones + i * kBoneSize, kBoneParent) = kParents[i];
    }
    Field<const void*>(g_fakeSkeleton, kBones) = g_fakeBones;
    Field<int32_t>(g_fakeSkeleton, kBoneCount) = kCount;
    g_originalPose = &FakePose;
    g_originalPoseJob = &FakePoseJob;
    g_said = true; // no FCSE to log to

    // Another man's skeleton is not touched.
    g_reach = 1.0f;
    PoseDetour(g_fakeSkeleton);
    assert(g_poses == 1 && At(4) == Animated(4));

    // His is, by both ways in; and it is as good as untouched when it is posed again, animated anew or not.
    g_skeleton = g_fakeSkeleton;
    uint32_t job[] = {1, 1, 0, 0, 0, 0, 0, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeSkeleton))};
    uint32_t* context = job;
    for (const bool animates : {true, false, true, false}) {
        g_animates = animates;
        PoseDetour(g_fakeSkeleton);
        assert(!(At(4) == Animated(4)) && At(8) == Animated(8) && At(1) == Animated(1));
        PoseJobDetour(&context);
        assert(!(At(4) == Animated(4)));
        assert(ArmPose::Length(ArmPose::Row(At(4).m, 3) - ArmPose::ToGoggles(At(1).m, 1, 0).wrist) < 0.35f);
    }
    // The hand let go of, the arm is the game's again.
    g_reach = 0.0f;
    PoseDetour(g_fakeSkeleton);
    assert(At(4) == Animated(4) && g_turned.empty());
    // A body that is not a man's stays as it is.
    g_reach = 1.0f;
    Field<uint32_t>(g_fakeBones + 4 * kBoneSize, kBoneName) = 1;
    Forget();
    PoseDetour(g_fakeSkeleton);
    assert(At(3) == Animated(3));
    std::puts("arm over the game's pose: ok");
}
