// The game animates the arm as it likes; once it has posed the skeleton, the arm's bones are turned (arm_pose.h), and
// before it poses again they are put back, so neither the game nor another plugin ever builds on what was turned.
#include "arm.h"

#include "arm_pose.h"
#include "player.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <utility>
#include <vector>

namespace {
    using namespace NightVision;
    using ArmPose::Limb;

    // A skeleton posed: at once while it is marked changed, and as its job, on any thread, whose context begins with
    // its declaration: four counts of buffers, then the buffers, the bones first and then the skeleton.
    using PoseFn = void(__fastcall*)(uint8_t* skeleton);
    using PoseJobFn = void(__cdecl*)(uint32_t** context);
    FCSE::Relocation<PoseFn> g_pose{FCSE::Uplay(0x003322C0)};
    FCSE::Relocation<PoseJobFn> g_poseJob{FCSE::Uplay(0x0064EC50)};
    PoseFn g_originalPose = nullptr;
    PoseJobFn g_originalPoseJob = nullptr;

    // The skeleton: its bones and how many; a bone's name, posed matrix and parent.
    constexpr ptrdiff_t kBones = 0x20, kBoneCount = 0x2C;
    constexpr ptrdiff_t kBoneSize = 0xA0, kBoneName = 0x00, kBonePosed = 0x50, kBoneParent = 0x90;
    constexpr int kMostBones = 512;
    // The graphic component's skeleton, marked changed so that it is posed and skinned anew.
    using SkeletonFn = uint8_t*(__fastcall*)(uint8_t* graphic);
    constexpr size_t kChangeSkeletonSlot = 0x7C / sizeof(uint32_t);

    // The gadget in hand, as a map or a phone, from the pawn's inventory; and whether a state of its machine, at its
    // vtable's +0x78, belongs to a group.
    using GadgetFn = uint8_t*(__fastcall*)(uint8_t* inventory);
    using BelongsFn = bool(__fastcall*)(uint8_t* driver, void* unused, const uint32_t* group);
    FCSE::Relocation<GadgetFn> g_gadget{FCSE::Uplay(0x00129E20)};
    FCSE::Relocation<BelongsFn> g_belongs{FCSE::Uplay(0x0029DBA0)};
    constexpr ptrdiff_t kInventory = 0x4F0;
    constexpr size_t kDriverSlot = 0x78 / sizeof(uint32_t);
    constexpr uint32_t kHealing = FCSE::Crc32("::Healing/Healing/HealingGroup");

    struct Matrix {
        float m[16];
        bool operator==(const Matrix&) const = default;
    };
    // A bone turned: how it was, and how it was left.
    struct Turned {
        int bone;
        Matrix was, left;
    };

    std::atomic<const uint8_t*> g_skeleton = nullptr; // his, once the arm has been turned
    std::recursive_mutex g_mutex; // over all that follows, as skeletons are posed on the engine's own threads
    float g_reach = 0.0f, g_lowered = 0.0f;
    const uint8_t* g_bones = nullptr;
    int g_count = 0;
    int g_camera = -1;
    ArmPose::Arm g_arm;
    std::vector<Limb> g_limbs;
    std::vector<Turned> g_turned;

    bool g_installed = false;
    // Whether this reach shows: settled as it starts.
    bool g_shown = false;
    bool g_said = false;

    uint8_t* BoneAt(const uint8_t* bones, int index) { return const_cast<uint8_t*>(bones) + index * kBoneSize; }
    Matrix& Posed(int index) { return Field<Matrix>(BoneAt(g_bones, index), kBonePosed); }

    void Forget() {
        g_bones = nullptr;
        g_count = 0;
        g_turned.clear();
    }

    // Finds the arm's bones, once for each skeleton.
    bool Know(const uint8_t* skeleton) {
        const auto* bones = Field<const uint8_t*>(skeleton, kBones);
        const int count = Field<int32_t>(skeleton, kBoneCount);
        if (bones == nullptr || count <= 0 || count > kMostBones) {
            return false;
        }
        if (bones != g_bones || count != g_count) {
            Forget();
            g_bones = bones;
            g_count = count;
            const auto find = [&](uint32_t name) {
                for (int i = 0; i < count; i++) {
                    if (Field<uint32_t>(BoneAt(bones, i), kBoneName) == name) {
                        return i;
                    }
                }
                return -1;
            };
            g_camera = find(FCSE::Crc32("Camera"));
            g_arm = {find(FCSE::Crc32("L UpperArm")), find(FCSE::Crc32("L Forearm")), find(FCSE::Crc32("L Hand")),
                     find(FCSE::Crc32("L Middle01")), find(FCSE::Crc32("L Index01")), find(FCSE::Crc32("L Pinky01"))};
            g_limbs = ArmPose::Limbs(g_arm, count, [&](int i) { return Field<int32_t>(BoneAt(bones, i), kBoneParent); });
            if (!std::exchange(g_said, true)) {
                FCSE::Logf("arm: %d bones, the left arm %s", count, g_arm.Whole() && g_camera >= 0 ? "among them" : "not found, so it stays put");
            }
        }
        return g_arm.Whole() && g_camera >= 0;
    }

    // Any bone still as it was left gets its own pose back; one written since has a newer one.
    void PutBack(const uint8_t* skeleton) {
        if (!g_turned.empty() && Field<const uint8_t*>(skeleton, kBones) == g_bones && Field<int32_t>(skeleton, kBoneCount) == g_count) {
            for (const Turned& turned : g_turned) {
                if (Posed(turned.bone) == turned.left) {
                    Posed(turned.bone) = turned.was;
                }
            }
        }
        g_turned.clear();
    }

    void TurnArm(const uint8_t* skeleton) {
        if (g_reach <= 0.0f || !Know(skeleton)) {
            return;
        }
        for (int i = 0; i < g_count; i++) {
            if (g_limbs[static_cast<size_t>(i)] != Limb::None) {
                g_turned.push_back({i, Posed(i), {}});
            }
        }
        const ArmPose::Goal goal = ArmPose::ToGoggles(Posed(g_camera).m, g_reach, g_lowered);
        ArmPose::Reach(g_arm, g_limbs, goal, [](int i) { return Posed(i).m; });
        for (Turned& turned : g_turned) {
            turned.left = Posed(turned.bone);
        }
    }

    template <class Fn>
    void Around(const uint8_t* skeleton, Fn pose) {
        // Everyone else's, and his while the arm is the game's, are posed side by side as ever.
        if (skeleton == nullptr || skeleton != g_skeleton) {
            pose();
            return;
        }
        const std::lock_guard lock(g_mutex);
        PutBack(skeleton);
        pose();
        TurnArm(skeleton);
    }

    void __fastcall PoseDetour(uint8_t* skeleton) {
        Around(skeleton, [&] { g_originalPose(skeleton); });
    }

    void __cdecl PoseJobDetour(uint32_t** context) {
        const uint32_t* job = *context;
        Around(reinterpret_cast<const uint8_t*>(job[5 + job[0] + job[1] + job[2]]), [&] { g_originalPoseJob(context); });
    }

    // A hand on a wheel, a map or a syringe has better to do.
    bool Free(uint8_t* pawn) {
        if (!Player::OnFoot(pawn) || (g_gadget && g_gadget(Player::Data(pawn) + kInventory) != nullptr)) {
            return false;
        }
        uint8_t* driver = Field<SkeletonFn*>(pawn, 0)[kDriverSlot](pawn);
        return driver == nullptr || !g_belongs || !g_belongs(driver, nullptr, &kHealing);
    }
}

bool NightVision::Arm::Install() {
    g_installed = g_pose && g_poseJob && Hook(g_pose, &PoseDetour, &g_originalPose) &&
                  Hook(g_poseJob, &PoseJobDetour, &g_originalPoseJob);
    if (!g_installed) {
        FCSE::Logf("arm: posing cannot be hooked, so the goggles move by themselves");
    }
    return g_installed;
}

void NightVision::Arm::Update(float reach, float lowered) {
    if (!g_installed) {
        return;
    }
    uint8_t* entity = Player::Entity();
    uint8_t* pawn = entity != nullptr ? Player::Pawn(entity) : nullptr;
    uint8_t* graphic = pawn != nullptr ? Field<uint8_t*>(Player::Data(pawn), Player::kGraphic) : nullptr;
    if (reach <= 0.0f) {
        g_shown = false;
    } else if (g_reach <= 0.0f && !g_shown) {
        g_shown = pawn != nullptr && Free(pawn);
    }
    const float shown = g_shown && graphic != nullptr ? reach : 0.0f;
    if (shown <= 0.0f && g_reach <= 0.0f) {
        return;
    }
    // Asked for once more after the last, so that the arm is seen back in its place.
    const uint8_t* skeleton = graphic != nullptr ? Field<SkeletonFn*>(graphic, 0)[kChangeSkeletonSlot](graphic) : nullptr;
    const std::lock_guard lock(g_mutex);
    if (skeleton != g_skeleton) {
        Forget();
        g_skeleton = skeleton;
    }
    g_reach = shown;
    g_lowered = lowered;
}

void NightVision::Arm::Unload() {
    const std::lock_guard lock(g_mutex);
    Forget();
    g_skeleton = nullptr;
    g_reach = 0.0f;
    g_shown = false;
}
