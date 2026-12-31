// The game animates the arms as it likes; once it has posed the skeleton, their bones are turned (arm_pose.h), and
// before it poses again they are put back, so neither the game nor another plugin ever builds on what was turned.
#include "arm.h"

#include "arm_pose.h"
#include "handling.h"
#include "player.h"
#include "worn.h"
#include "worn_data.h"
#include "worn_pose.h"

#include <algorithm>
#include <atomic>
#include <chrono>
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
    // Looking the gun over, which begins once he has stood idle for so many seconds: the group it plays in, the signal that ends
    // it, and in the pawn's data what the seconds start from and those left, none for one that never does.
    // Contains code from Far Cry 2 Modding by Bálint Juhász - https://github.com/jbebe/farcry-sdk
    using SignalFn = void(__fastcall*)(uint8_t* driver, void* unused, uint32_t signal);
    FCSE::Relocation<SignalFn> g_signal{FCSE::Uplay(0x0029DA10)};
    constexpr uint32_t kInspecting = FCSE::Crc32("IdleCycleBreaker");
    constexpr ptrdiff_t kIdleSeconds = 0x4B8, kIdleLeft = 0x4BC;
    // The syringe's states, and the weapons' as weapons.gosm.xml groups them.
    constexpr uint32_t kBusy[] = {kInspecting,
                                  FCSE::Crc32("::Healing/Healing/HealingGroup"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/Reload"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/SwitchingWeapon"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/GroupThrowingGrenade"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/GroupMeleeCharging"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/Attacking"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/Mounted weapons/Transitions"),
                                  FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/PlantedWeapon/Allow Unplant Weapon")};
    // The mortar stands on the ground, and the hands are on it as on a gun that is mounted there.
    constexpr uint32_t kPlanted = FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/PlantedWeapon/PlantNoJump");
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
    // The player's camera, and an entity's binding.
    using CameraFn = uint8_t*(__cdecl*)();
    FCSE::Relocation<CameraFn> g_playerCamera{FCSE::Uplay(0x0070C210)};
    constexpr ptrdiff_t kEntityBinding = 0x78;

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
    // Aiming Overhaul moves the camera off its bone as he leans, and all else on that bone with the arms besides, as when the gun
    // is low after a sprint. So the view is where the camera was put: the bone then, the camera, and how many frames ago.
    std::atomic<const uint8_t*> g_cameraBinding = nullptr;
    std::atomic<const uint8_t*> g_own[8] = {}; // the pieces of housing he sees and what he has in his hand, which belong to the view and not to the arms
    Matrix g_viewBone, g_viewCamera;
    int g_viewAge = 100;
    Matrix g_paper; // where the left hand would have the paper, now that the right one has it alone

    bool g_installed = false;
    bool g_placed = false; // whether paper can change hands
    // While the hand is for what is on the gun: the bone it hangs from, his hand's or down the sights the camera's, and its own space.
    int g_gun = -1;
    Matrix g_gunSpace;
    // While the hand is the game's: what is on the gun in it, the bone that hangs from and its own space, and how the hand is led round it.
    struct {
        std::vector<ArmPose::Bar> bars;
        int bone = -1;
        Matrix space;
        ArmPose::Led led;
        std::chrono::steady_clock::time_point last;
    } g_clear;
    // Whether this reach shows: settled as it starts.
    bool g_shown = false;
    bool g_planted = false; // the same, whether by the mortar
    const uint8_t* g_pawn = nullptr; // whose gun is down meanwhile, only ever compared
    bool g_said = false;

    uint8_t* BoneAt(const uint8_t* bones, int index) { return const_cast<uint8_t*>(bones) + index * kBoneSize; }
    Matrix& Posed(int index) { return Field<Matrix>(BoneAt(g_bones, index), kBonePosed); }

    Matrix View() {
        Matrix view = Posed(g_camera);
        if (g_viewAge <= 2) {
            ArmPose::Along(Posed(g_camera).m, g_viewBone.m, g_viewCamera.m, view.m);
        }
        return view;
    }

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

    // How much room what is on a gun takes, from where its model is: art/devices.py. A module has the scope behind it.
    std::vector<ArmPose::Bar> BarsOf(const Scope::Mount& mount) {
        const float x = mount.at[0], y = mount.at[1], z = mount.at[2];
        switch (mount.module) {
        case Module::None: return {};
        case Module::NightVision: return {{x, z + 0.0025f, y - 0.014f, y + 0.063f, 0.0215f}, {x, z, y - 0.100f, y, 0.020f}};
        case Module::Thermal: return {{x, z + 0.0025f, y - 0.014f, y + 0.067f, 0.0215f}, {x, z, y - 0.100f, y, 0.020f}};
        default: break;
        }
        // A sight and its foot.
        const float back = y - (IsNight(mount.module) ? 0.092f : 0.080f), front = y + (IsNight(mount.module) ? 0.024f : 0.010f);
        return {{x, z, back, front, 0.0235f}, {x, z - 0.026f, back, front, 0.017f}};
    }

    // The game's own animations, as a reload, know nothing of what is on the gun.
    void KeepClear() {
        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::clamp(std::chrono::duration<float>(now - std::exchange(g_clear.last, now)).count(), 0.0f, 1.0f);
        for (int i = 0; i < g_count; i++) {
            if (g_limbs[0][static_cast<size_t>(i)] != Limb::None) {
                g_turned.push_back({i, Posed(i), {}});
            }
        }
        float gun[16];
        ArmPose::Times(g_clear.space.m, Posed(g_clear.bone).m, gun);
        if (!ArmPose::KeepClear(g_arms[0], g_limbs[0], gun, g_clear.bars, seconds, g_clear.led, [](int i) { return Posed(i).m; })) {
            g_turned.clear();
        }
        for (Turned& turned : g_turned) {
            turned.left = Posed(turned.bone);
        }
    }

    void TurnArms(const uint8_t* skeleton) {
        if (!Know(skeleton)) {
            return;
        }
        if (g_motion.reach <= 0.0f && !g_clear.bars.empty() && g_clear.bone >= 0 && g_clear.bone < g_count) {
            KeepClear();
        }
        if (g_motion.reach <= 0.0f || g_gun >= g_count) {
            return;
        }
        for (int i = 0; i < g_count; i++) {
            const auto at = static_cast<size_t>(i);
            if (g_limbs[0][at] != Limb::None || g_limbs[1][at] != Limb::None) {
                g_turned.push_back({i, Posed(i), {}});
            }
        }
        const Matrix left = Posed(g_arms[0].hand), right = Posed(g_arms[1].hand);
        Matrix view = View();
        if (g_gun >= 0) {
            // The button or knob is told in the gun's axes, and all that the hand does there with it.
            ArmPose::Times(g_gunSpace.m, Posed(g_gun).m, view.m);
            g_motion.loose = g_gun == g_arms[1].hand;
        } else if (g_seen && g_head >= 0) {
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

    // The paper stays with the right hand while the left one is away, a planted mortar where it stands, and the housing he sees with his view.
    void __fastcall PlaceChildDetour(uint8_t* parent, void* unused, uint8_t* child, const float* matrix) {
        g_originalPlaceChild(parent, unused, child, matrix);
        const uint8_t* skeleton = Field<const uint8_t*>(parent, kParentSkeleton);
        if (skeleton == nullptr || skeleton != g_skeleton) {
            return;
        }
        const std::lock_guard lock(g_mutex);
        const int bone = Field<int32_t>(child, kChildBone);
        float* placed = &Field<float>(child, kChildMatrix);
        if (!g_turned.empty() && g_motion.reach > 0.0f && g_motion.held == ArmPose::Held::Paper && bone == g_arms[0].hand) {
            ArmPose::Times(g_paper.m, matrix, placed);
        } else if (g_planted && g_motion.reach > 0.0f && bone >= 0 && bone < g_count && g_limbs[1][static_cast<size_t>(bone)] != Limb::None) {
            const auto turned = std::find_if(g_turned.begin(), g_turned.end(), [&](const Turned& one) { return one.bone == bone; });
            if (turned != g_turned.end()) {
                ArmPose::Times(turned->was.m, matrix, placed);
            }
        } else if (g_bones != nullptr && bone == g_camera && child == g_cameraBinding) {
            constexpr float kNowhere[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            g_viewBone = Posed(g_camera);
            ArmPose::Along(placed, matrix, kNowhere, g_viewCamera.m);
            g_viewAge = 0;
        } else if (g_bones != nullptr && bone == g_camera && std::find(std::begin(g_own), std::end(g_own), child) != std::end(g_own)) {
            float view[16];
        ArmPose::Stretched(View().m, g_motion.wide, 1.0f, view);
        ArmPose::Times(view, matrix, placed);
        }
    }

    bool __fastcall CanFireDetour(uint8_t* state, void* unused, float time) {
        if (!g_originalCanFire(state, unused, time)) {
            return false;
        }
        uint8_t* weapon = g_pawn != nullptr ? Field<uint8_t*>(state, 0) : nullptr;
        return weapon == nullptr || g_wielder(weapon) != g_pawn;
    }

    // Whether what he does is in that group.
    bool Does(uint8_t* pawn, uint32_t group) {
        uint8_t* driver = g_belongs ? Field<SkeletonFn*>(pawn, 0)[kDriverSlot](pawn) : nullptr;
        return driver != nullptr && g_belongs(driver, nullptr, &group);
    }

    // What the right hand has to hold on to; nothing where both hands have better to do, as with a phone.
    std::optional<ArmPose::Held> Holds(uint8_t* pawn) {
        using ArmPose::Held;
        const bool foot = Player::OnFoot(pawn);
        uint8_t* inventory = Player::Data(pawn) + kInventory;
        const uint8_t* gadget = g_gadget ? g_gadget(inventory) : nullptr;
        if (gadget == nullptr) {
            const bool stands = Player::KeysNow() == FCSE::Crc32("using_mounted_weapon") || Does(pawn, kPlanted);
            return foot && !stands ? Held::Gun : Held::Wheel;
        }
        const bool paper = std::any_of(std::begin(kPapers), std::end(kPapers),
                                       [&](const uint32_t& one) { return g_gadgetOf && g_gadgetOf(inventory, nullptr, &one) == gadget; });
        // Behind a wheel the map hangs before the eye by itself, from the camera's bone.
        return !paper ? std::nullopt : !foot ? std::optional(Held::Wheel) : g_placed ? std::optional(Held::Paper) : std::nullopt;
    }

    // He stops looking the gun over, and does not begin to.
    void EndInspection(uint8_t* pawn) {
        float& left = Field<float>(Player::Data(pawn), kIdleLeft);
        left = left != 0.0f ? Field<float>(Player::Data(pawn), kIdleSeconds) : left;
        if (g_signal && Does(pawn, kInspecting)) {
            g_signal(Field<SkeletonFn*>(pawn, 0)[kDriverSlot](pawn), nullptr, FCSE::Crc32("abort"));
        }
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

void NightVision::Arm::Update(const Controls& controls, const SightControls& sight, const Scope::Mount& mount) {
    if (!g_installed) {
        return;
    }
    uint8_t* pawn = PawnNow();
    uint8_t* graphic = pawn != nullptr ? Field<uint8_t*>(Player::Data(pawn), Player::kGraphic) : nullptr;
    if (pawn != nullptr && (controls.waited > 0.0f || controls.reach > 0.0f || sight.waited > 0.0f || sight.reach > 0.0f)) {
        EndInspection(pawn);
    }
    const uint8_t* binding = mount.gun != nullptr ? Field<const uint8_t*>(mount.gun, kEntityBinding) : nullptr;
    const int bone = binding != nullptr ? Field<int32_t>(binding, kChildBone) : -1;
    Matrix space; // the gun's own, as what is on it has it
    std::copy_n(mount.space, 16, space.m);
    const bool atGun = controls.reach <= 0.0f && sight.reach > 0.0f;
    const float reach = atGun ? sight.reach : controls.reach;
    if (reach <= 0.0f) {
        g_shown = false;
    } else if (g_motion.reach <= 0.0f && !g_shown) {
        const std::optional<ArmPose::Held> held = pawn != nullptr ? Holds(pawn) : std::nullopt;
        g_shown = held.has_value() && (!atGun || (held == ArmPose::Held::Gun && bone >= 0));
        const std::lock_guard lock(g_mutex);
        g_motion.held = held.value_or(ArmPose::Held::Gun);
        g_planted = pawn != nullptr && Does(pawn, kPlanted);
    }
    const float shown = g_shown && graphic != nullptr ? reach : 0.0f;
    g_pawn = shown > 0.0f ? pawn : nullptr;
    // Down the sights he sees the picture change, and the gun stays where it is.
    if (g_pawn != nullptr && !atGun) {
        Field<uint8_t>(Player::Data(pawn), kDesiredFlags) &= static_cast<uint8_t>(~kIronSights);
    }
    std::vector<ArmPose::Bar> bars;
    if (shown <= 0.0f && bone >= 0 && graphic != nullptr && Holds(pawn) == ArmPose::Held::Gun) {
        bars = BarsOf(mount);
    }
    if (shown <= 0.0f && g_motion.reach <= 0.0f && bars.empty() && g_clear.bars.empty()) {
        return;
    }
    const Control control = ControlOf(controls.wearing, controls.part);
    float eyes[16] = {};
    ArmPose::Housing housing;
    const bool seen = pawn != nullptr && !Player::FirstPerson(pawn) && Worn::Eyes(pawn, controls.wearing, eyes, housing);
    if (!seen && controls.wearing != kNone && controls.stow > 0.0f) {
        housing = Worn::InHand(housing, controls.wearing, controls.stow);
    }
    // On its way from one key to the next.
    const float slid = ArmPose::Smooth(controls.slid);
    const Control from = ControlOf(controls.wearing, controls.slid < 1.0f ? controls.from : controls.part);
    const auto placeOf = [&](const Control& c) { return seen ? ArmPose::Vec{c.at[0], c.at[1], c.at[2]} : ArmPose::Vec{c.own[0], c.own[1], c.own[2]}; };
    const ArmPose::Vec at = ArmPose::Mix(placeOf(from), placeOf(control), slid);
    const ArmPose::Vec turned = Worn::Lying(control, !seen);
    uint8_t* camera = g_playerCamera ? g_playerCamera() : nullptr;
    const void* cameraEntity = camera != nullptr ? FCSE::ApiPointer()->EntityData->EntityOf(camera) : nullptr;
    g_cameraBinding = cameraEntity != nullptr ? Field<const uint8_t*>(cameraEntity, kEntityBinding) : nullptr;
    const auto own = Worn::OwnBindings();
    std::copy(own.begin(), own.end(), g_own);
    // Asked for once more after the last, so that the arm is seen back in its place.
    const uint8_t* skeleton = graphic != nullptr ? Field<SkeletonFn*>(graphic, 0)[kChangeSkeletonSlot](graphic) : nullptr;
    const std::lock_guard lock(g_mutex);
    if (skeleton != g_skeleton) {
        Forget();
        g_skeleton = skeleton;
    }
    g_viewAge++;
    if (bars.empty()) {
        g_clear.led = {};
    } else {
        g_clear.bone = bone;
        g_clear.space = space;
    }
    g_clear.bars = std::move(bars);
    if (atGun && bone >= 0) {
        const Control on = ControlOf(mount.module, sight.part), from = ControlOf(mount.module, sight.from);
        const auto at = [&](int i) { return std::lerp(from.at[i], on.at[i], ArmPose::Smooth(sight.slid)) + mount.at[i]; };
        g_gun = bone;
        g_gunSpace = space;
        g_motion = {ArmPose::Held::Sight, shown, 0.0f, on.knob, {at(0), at(1), at(2)}, 1.0f, sight.Seen(sight.part).press,
                    {on.turned[0], on.turned[1], on.turned[2]}};
        g_motion.out = {on.out[0], on.out[1], on.out[2]};
        return;
    }
    if (atGun || (shown <= 0.0f && g_gun >= 0)) {
        // Back from there, though the gun may be gone meanwhile.
        g_motion.reach = shown;
        g_motion.press = 0.0f;
        g_gun = shown > 0.0f ? g_gun : -1;
        return;
    }
    g_gun = -1;
    g_seen = seen;
    std::copy_n(eyes, 16, g_eyes);
    g_motion = {g_motion.held, shown, controls.lowered, control.knob, at, controls.across, controls.Seen(controls.part).press, turned, housing,
                HandlingOf(controls.wearing).manner, controls.latched, controls.seated < 1.0f ? controls.seated : 0.0f, controls.stow};
    g_motion.out = Worn::Out(control, !seen);
    g_motion.wide = seen ? 0.0f : Worn::Wide();
    ArmPose::ToRight(g_motion);
}

void NightVision::Arm::Unload() {
    const std::lock_guard lock(g_mutex);
    Forget();
    g_skeleton = nullptr;
    g_motion = {};
    g_clear = {};
    g_gun = -1;
    g_shown = false;
    g_pawn = nullptr;
}

bool NightVision::Arm::Busy() {
    uint8_t* pawn = PawnNow();
    return pawn != nullptr && (Player::KeysNow() == FCSE::Crc32("vehicle_transitions") ||
                               std::any_of(std::begin(kBusy), std::end(kBusy), [&](uint32_t group) { return Does(pawn, group); }));
}

bool NightVision::Arm::HasGun() {
    uint8_t* pawn = PawnNow();
    return !g_installed || (pawn != nullptr && Holds(pawn) == ArmPose::Held::Gun);
}

bool NightVision::Arm::Reaching() { return g_pawn != nullptr; }
