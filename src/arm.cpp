// The game animates the arms as it likes; once it has posed the skeleton, their bones are turned (arm_pose.h), and
// before it poses again they are put back, so neither the game nor another plugin ever builds on what was turned.
#include "arm.h"

#include "arm_pose.h"
#include "player.h"
#include "worn.h"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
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
    // The inventory's gadget of a category.
    using GadgetOfFn = uint8_t*(__fastcall*)(uint8_t* inventory, void* unused, const uint32_t* category);
    FCSE::Relocation<GadgetOfFn> g_gadgetOf{FCSE::Uplay(0x00129DF0)};
    constexpr ptrdiff_t kInventory = 0x4F0;
    constexpr size_t kDriverSlot = 0x78 / sizeof(uint32_t);
    // The syringe's states, and the weapons' as weapons.gosm.xml groups them.
    constexpr uint32_t kBusy[] = {FCSE::Crc32("::Healing/Healing/HealingGroup"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/Reload"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/SwitchingWeapon"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/GroupThrowingGrenade"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/GroupMeleeCharging"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/Attacking")};
    // Held in both hands, and hung from the left one: the map, and Inventory Overhaul's notebook.
    constexpr uint32_t kPapers[] = {FCSE::Crc32("map"), FCSE::Crc32("unused1")};

    // In the pawn's data, what he means to do: down the sights is one of its flags.
    constexpr ptrdiff_t kDesiredFlags = 0x144;
    constexpr uint8_t kIronSights = 0x08;

    // CWeaponState::CanFire, whose weapon comes first in it, and the pawn that holds a weapon.
    using CanFireFn = bool(__fastcall*)(uint8_t* state, void* unused, float time);
    using WielderFn = uint8_t*(__fastcall*)(uint8_t* weapon);
    FCSE::Relocation<CanFireFn> g_canFire{FCSE::Uplay(0x0012EC50)};
    FCSE::Relocation<WielderFn> g_wielder{FCSE::Uplay(0x00156BA0)};
    CanFireFn g_originalCanFire = nullptr;

    // What hangs from a bone placed: the bone's posed matrix times the parent's, written to the child's binding. The parent
    // binding's skeleton, and the child's bone and that matrix.
    using PlaceChildFn = void(__fastcall*)(uint8_t* parent, void* unused, uint8_t* child, const float* matrix);
    FCSE::Relocation<PlaceChildFn> g_placeChild{FCSE::Uplay(0x005530F0)};
    PlaceChildFn g_originalPlaceChild = nullptr;
    constexpr ptrdiff_t kParentSkeleton = 0xC0, kChildBone = 0x1C, kChildMatrix = 0x40;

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
    ArmPose::Motion g_motion;
    const uint8_t* g_bones = nullptr;
    int g_count = 0;
    int g_camera = -1, g_head = -1;
    bool g_seen = false; // whether by others: the hand then goes to the goggles on his head, not to where he would see them
    float g_eyes[16];    // on the Head bone, meanwhile
    ArmPose::Arm g_arms[2]; // left and right
    std::vector<Limb> g_limbs[2];
    std::vector<Turned> g_turned;
    Matrix g_paper; // where the left hand would have the paper, now that the right one has it alone

    bool g_installed = false;
    bool g_placed = false; // whether paper can change hands
    // Whether this reach shows: settled as it starts.
    bool g_shown = false;
    const uint8_t* g_pawn = nullptr; // whose gun is down meanwhile, only ever compared
    bool g_said = false;

    uint8_t* BoneAt(const uint8_t* bones, int index) { return const_cast<uint8_t*>(bones) + index * kBoneSize; }
    Matrix& Posed(int index) { return Field<Matrix>(BoneAt(g_bones, index), kBonePosed); }

    void Forget() {
        g_bones = nullptr;
        g_count = 0;
        g_turned.clear();
    }

    bool Whole() { return g_arms[0].Whole() && g_arms[1].Whole() && g_camera >= 0; }

    // Finds the arms' bones, once for each skeleton.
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
            const auto find = [&](const std::string& text) {
                const uint32_t name = FCSE::Crc32(text.c_str());
                for (int i = 0; i < count; i++) {
                    if (Field<uint32_t>(BoneAt(bones, i), kBoneName) == name) {
                        return i;
                    }
                }
                return -1;
            };
            g_camera = find("Camera");
            g_head = find("Head");
            for (int side = 0; side < 2; side++) {
                g_arms[side] = ArmPose::FindArm("LR"[side], find);
                g_limbs[side] = ArmPose::Limbs(g_arms[side], count, [&](int i) { return Field<int32_t>(BoneAt(bones, i), kBoneParent); });
            }
            if (!std::exchange(g_said, true)) {
                FCSE::Logf("arm: %d bones, both arms %s", count, Whole() ? "among them" : "not found, so they stay put");
            }
        }
        return Whole();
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

    void TurnArms(const uint8_t* skeleton) {
        if (g_motion.reach <= 0.0f || !Know(skeleton)) {
            return;
        }
        for (int i = 0; i < g_count; i++) {
            const auto at = static_cast<size_t>(i);
            if (g_limbs[0][at] != Limb::None || g_limbs[1][at] != Limb::None) {
                g_turned.push_back({i, Posed(i), {}});
            }
        }
        const Matrix left = Posed(g_arms[0].hand), right = Posed(g_arms[1].hand);
        Matrix view = Posed(g_camera);
        if (g_seen && g_head >= 0) {
            ArmPose::Times(g_eyes, Posed(g_head).m, view.m);
        }
        ArmPose::Reach(g_arms, g_limbs[0], g_limbs[1], view.m, g_motion, [](int i) { return Posed(i).m; });
        ArmPose::Along(left.m, right.m, Posed(g_arms[1].hand).m, g_paper.m);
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
        TurnArms(skeleton);
    }

    void __fastcall PoseDetour(uint8_t* skeleton) {
        Around(skeleton, [&] { g_originalPose(skeleton); });
    }

    void __cdecl PoseJobDetour(uint32_t** context) {
        const uint32_t* job = *context;
        Around(reinterpret_cast<const uint8_t*>(job[5 + job[0] + job[1] + job[2]]), [&] { g_originalPoseJob(context); });
    }

    // The paper stays with the right hand while the left one is away.
    void __fastcall PlaceChildDetour(uint8_t* parent, void* unused, uint8_t* child, const float* matrix) {
        g_originalPlaceChild(parent, unused, child, matrix);
        const uint8_t* skeleton = Field<const uint8_t*>(parent, kParentSkeleton);
        if (skeleton == nullptr || skeleton != g_skeleton) {
            return;
        }
        const std::lock_guard lock(g_mutex);
        if (!g_turned.empty() && g_motion.held == ArmPose::Held::Paper && Field<int32_t>(child, kChildBone) == g_arms[0].hand) {
            ArmPose::Times(g_paper.m, matrix, &Field<float>(child, kChildMatrix));
        }
    }

    bool __fastcall CanFireDetour(uint8_t* state, void* unused, float time) {
        if (!g_originalCanFire(state, unused, time)) {
            return false;
        }
        uint8_t* weapon = g_pawn != nullptr ? Field<uint8_t*>(state, 0) : nullptr;
        return weapon == nullptr || g_wielder(weapon) != g_pawn;
    }

    // What the right hand has to hold on to; nothing where both hands have better to do, as with a phone.
    std::optional<ArmPose::Held> Holds(uint8_t* pawn) {
        using ArmPose::Held;
        const bool foot = Player::OnFoot(pawn);
        uint8_t* inventory = Player::Data(pawn) + kInventory;
        const uint8_t* gadget = g_gadget ? g_gadget(inventory) : nullptr;
        if (gadget == nullptr) {
            return foot ? Held::Gun : Held::Wheel;
        }
        const bool paper = std::any_of(std::begin(kPapers), std::end(kPapers),
                                       [&](const uint32_t& one) { return g_gadgetOf && g_gadgetOf(inventory, nullptr, &one) == gadget; });
        // Behind a wheel the map hangs before the eye by itself, from the camera's bone.
        return !paper ? std::nullopt : !foot ? std::optional(Held::Wheel) : g_placed ? std::optional(Held::Paper) : std::nullopt;
    }

    uint8_t* PawnNow() {
        uint8_t* entity = g_installed ? Player::Entity() : nullptr;
        return entity != nullptr ? Player::Pawn(entity) : nullptr;
    }
}

bool NightVision::Arm::Install() {
    g_installed = g_pose && g_poseJob && Hook(g_pose, &PoseDetour, &g_originalPose) &&
                  Hook(g_poseJob, &PoseJobDetour, &g_originalPoseJob);
    if (!g_installed) {
        FCSE::Logf("arm: posing cannot be hooked, so the goggles move by themselves");
        return false;
    }
    g_placed = g_gadgetOf && Hook(g_placeChild, &PlaceChildDetour, &g_originalPlaceChild);
    if (!g_placed) {
        FCSE::Logf("arm: the notebook cannot be kept in one hand, so the goggles move by themselves while it is out");
    }
    if (!g_wielder || !Hook(g_canFire, &CanFireDetour, &g_originalCanFire)) {
        FCSE::Logf("arm: the fire check cannot be hooked, so a held trigger still fires a lowered gun");
    }
    return true;
}

void NightVision::Arm::Update(const Controls& controls) {
    if (!g_installed) {
        return;
    }
    uint8_t* pawn = PawnNow();
    uint8_t* graphic = pawn != nullptr ? Field<uint8_t*>(Player::Data(pawn), Player::kGraphic) : nullptr;
    if (controls.reach <= 0.0f) {
        g_shown = false;
    } else if (g_motion.reach <= 0.0f && !g_shown) {
        const std::optional<ArmPose::Held> held = pawn != nullptr ? Holds(pawn) : std::nullopt;
        g_shown = held.has_value();
        const std::lock_guard lock(g_mutex);
        g_motion.held = held.value_or(ArmPose::Held::Gun);
    }
    const float shown = g_shown && graphic != nullptr ? controls.reach : 0.0f;
    g_pawn = shown > 0.0f ? pawn : nullptr;
    if (g_pawn != nullptr) {
        Field<uint8_t>(Player::Data(pawn), kDesiredFlags) &= static_cast<uint8_t>(~kIronSights);
    }
    if (shown <= 0.0f && g_motion.reach <= 0.0f) {
        return;
    }
    const Control control = ControlOf(controls.wearing);
    float eyes[16] = {};
    ArmPose::Housing housing;
    const bool seen = pawn != nullptr && !Player::FirstPerson(pawn) && Worn::Eyes(pawn, controls.wearing, eyes, housing);
    const float (&at)[3] = seen ? control.at : control.own;
    const ArmPose::Vec turned = seen ? ArmPose::Vec{} : ArmPose::Vec{control.turned[0], control.turned[1], control.turned[2]};
    // Asked for once more after the last, so that the arm is seen back in its place.
    const uint8_t* skeleton = graphic != nullptr ? Field<SkeletonFn*>(graphic, 0)[kChangeSkeletonSlot](graphic) : nullptr;
    const std::lock_guard lock(g_mutex);
    if (skeleton != g_skeleton) {
        Forget();
        g_skeleton = skeleton;
    }
    g_seen = seen;
    std::copy_n(eyes, 16, g_eyes);
    g_motion = {g_motion.held, shown, controls.lowered, control.knob, {at[0], at[1], at[2]}, controls.across, controls.press, turned, housing};
}

void NightVision::Arm::Unload() {
    const std::lock_guard lock(g_mutex);
    Forget();
    g_skeleton = nullptr;
    g_motion = {};
    g_shown = false;
    g_pawn = nullptr;
}

bool NightVision::Arm::Busy() {
    uint8_t* pawn = PawnNow();
    if (pawn == nullptr || !g_belongs) {
        return false;
    }
    if (Player::KeysNow() == FCSE::Crc32("vehicle_transitions")) {
        return true;
    }
    uint8_t* driver = Field<SkeletonFn*>(pawn, 0)[kDriverSlot](pawn);
    return driver != nullptr && std::any_of(std::begin(kBusy), std::end(kBusy), [&](const uint32_t& group) { return g_belongs(driver, nullptr, &group); });
}

bool NightVision::Arm::Reaching() { return g_pawn != nullptr; }
