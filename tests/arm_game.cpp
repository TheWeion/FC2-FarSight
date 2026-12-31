// The arm over the game's own posing, and beside another plugin that turns the same bones: tests/run.sh.
#include "../src/arm.cpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

// The goggles on his head, which tests/worn.cpp and tests/arm.cpp have.
bool NightVision::Worn::Eyes(const uint8_t*, Device, float (&)[16], ArmPose::Housing&) { return false; }
std::array<const uint8_t*, 8> NightVision::Worn::OwnBindings() { return {}; }
float NightVision::Worn::Wide() { return 0.0f; }

namespace {
    // Spine and camera, then each arm: three limbs and five fingers of three.
    constexpr int kArm = 18, kLeft = 2, kRight = kLeft + kArm, kCount = kRight + kArm;
    constexpr int kLeftHand = kLeft + 2, kRightHand = kRight + 2;
    std::string g_names[kCount] = {"Spine2", "Camera"};
    int g_parents[kCount] = {-1, 0};
    float g_places[kCount][3] = {{0, 0, 1.3f}, {0, 0.1f, 1.6f}};
    void Build() {
        for (int side = 0; side < 2; side++) {
            const int from = side == 0 ? kLeft : kRight;
            const float x = side == 0 ? -1.0f : 1.0f;
            const std::string start = side == 0 ? "L " : "R ";
            const float limbs[3][3] = {{0.2f * x, 0, 1.4f}, {0.25f * x, 0.1f, 1.15f}, {0.12f * x, 0.35f, 1.2f}};
            for (int i = 0; i < 3; i++) {
                g_names[from + i] = start + ArmPose::kLimbNames[i];
                g_parents[from + i] = i == 0 ? 0 : from + i - 1;
                std::copy_n(limbs[i], 3, g_places[from + i]);
            }
            for (int d = 0; d < 5; d++) {
                for (int j = 0; j < 3; j++) {
                    const int at = from + 3 + 3 * d + j;
                    g_names[at] = start + ArmPose::kDigitNames[d] + '0' + static_cast<char>('1' + j);
                    g_parents[at] = j == 0 ? from + 2 : at - 1;
                    const float place[3] = {limbs[2][0], 0.43f + 0.03f * static_cast<float>(j), 1.24f - 0.02f * static_cast<float>(d)};
                    std::copy_n(place, 3, g_places[at]);
                }
            }
        }
    }
    alignas(16) uint8_t g_fakeBones[kCount * kBoneSize];
    alignas(4) uint8_t g_fakeSkeleton[0x40];
    bool g_animates = true; // whether the game writes the bones anew
    int g_poses = 0;

    Matrix& At(int i) { return Field<Matrix>(g_fakeBones + i * kBoneSize, kBonePosed); }
    Matrix Animated(int i) {
        const float* p = g_places[i];
        return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, p[0], p[1], p[2], 1}};
    }
    void Animate() {
        ++g_poses;
        for (int i = 0; i < kCount; i++) {
            if (g_animates) {
                At(i) = Animated(i);
            }
            // Whatever the game or another plugin builds on is never what was turned here.
            assert(At(i) == Animated(i));
        }
    }
    void __fastcall FakePose(uint8_t*) { Animate(); }
    void __cdecl FakePoseJob(uint32_t**) { Animate(); }
    // As the engine's: the bone's posed matrix, then the parent's. And as Aiming Overhaul's over it, once he leans and his gun is
    // low: the camera is moved off its bone, and what else hangs there down with the gun besides.
    float g_lean = 0.0f, g_low = 0.0f;
    const uint8_t* g_theCamera = nullptr;
    void __fastcall FakePlaceChild(uint8_t*, void*, uint8_t* child, const float* matrix) {
        const int bone = Field<int32_t>(child, kChildBone);
        Matrix at = At(bone);
        if (bone == 1) {
            at.m[12] += g_lean;
            at.m[14] -= child == g_theCamera ? 0.0f : g_low;
        }
        ArmPose::Times(at.m, matrix, &Field<float>(child, kChildMatrix));
    }
    // What he does: the map of the keys, the groups of his state, and whether he sits in something.
    uint8_t g_fakeKeys[0x6C], g_fakeTerminalInside[0x140], g_fakeTerminal[8], g_fakeData[0x600];
    std::vector<uint32_t> g_groups;
    bool g_sits = false;
    uint8_t* __cdecl FakeTerminal() { return g_fakeTerminal; }
    void* __cdecl FakeVehicle(void*) { return g_sits ? g_fakeData : nullptr; }
    uint8_t* __fastcall FakeGadget(uint8_t*) { return nullptr; }
    bool __fastcall FakeBelongs(uint8_t*, void*, const uint32_t* group) { return std::find(g_groups.begin(), g_groups.end(), *group) != g_groups.end(); }
    uint8_t* __fastcall FakeDriver(uint8_t* pawn) { return pawn; }
    uintptr_t Resolve(FCSE_GameBuild, uint32_t rva) {
        return rva == 0x831870   ? reinterpret_cast<uintptr_t>(&FakeTerminal)
               : rva == 0xE7330  ? reinterpret_cast<uintptr_t>(&FakeVehicle)
               : rva == 0x129E20 ? reinterpret_cast<uintptr_t>(&FakeGadget)
               : rva == 0x29DBA0 ? reinterpret_cast<uintptr_t>(&FakeBelongs)
                                 : 0;
    }
    float Apart(const float* a, const float* b) { return ArmPose::Length(ArmPose::Row(a, 3) - ArmPose::Row(b, 3)); }
}

int main() {
    Build();
    for (int i = 0; i < kCount; i++) {
        Field<uint32_t>(g_fakeBones + i * kBoneSize, kBoneName) = FCSE::Crc32(g_names[i].c_str());
        Field<int32_t>(g_fakeBones + i * kBoneSize, kBoneParent) = g_parents[i];
    }
    Field<const void*>(g_fakeSkeleton, kBones) = g_fakeBones;
    Field<int32_t>(g_fakeSkeleton, kBoneCount) = kCount;
    g_originalPose = &FakePose;
    g_originalPoseJob = &FakePoseJob;
    g_originalPlaceChild = &FakePlaceChild;
    g_said = true; // no FCSE to log to

    // Another man's skeleton is not touched.
    g_motion.reach = 1.0f;
    PoseDetour(g_fakeSkeleton);
    assert(g_poses == 1 && At(kLeftHand) == Animated(kLeftHand) && At(kRightHand) == Animated(kRightHand));

    // His is, by both ways in; and it is as good as untouched when it is posed again, animated anew or not.
    g_skeleton = g_fakeSkeleton;
    uint32_t job[] = {1, 1, 0, 0, 0, 0, 0, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_fakeSkeleton))};
    uint32_t* context = job;
    for (const bool animates : {true, false, true, false}) {
        g_animates = animates;
        PoseDetour(g_fakeSkeleton);
        assert(!(At(kLeftHand) == Animated(kLeftHand)) && !(At(kRightHand) == Animated(kRightHand)) && At(1) == Animated(1));
        PoseJobDetour(&context);
        // At the goggles, and the gun's hand well below where it was.
        assert(Apart(At(kLeftHand).m, At(1).m) < 0.35f && At(kRightHand).m[14] < Animated(kRightHand).m[14] - 0.08f);
    }

    // What hangs from the left hand goes with it, but for paper, which stays in the right one as it was held.
    g_animates = true;
    alignas(16) uint8_t parent[0x100] = {}, child[0x100] = {};
    alignas(16) const float world[16] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 100, 200, 30, 1};
    const auto placed = [&] { return &Field<float>(child, kChildMatrix); };
    Field<const void*>(parent, kParentSkeleton) = g_fakeSkeleton;
    Field<int32_t>(child, kChildBone) = kLeftHand;
    PlaceChildDetour(parent, nullptr, child, world);
    float hand[16];
    ArmPose::Times(At(kLeftHand).m, world, hand);
    assert(Apart(placed(), hand) < 1e-4f);
    g_motion.held = ArmPose::Held::Paper;
    float right[16];
    for (const float reach : {0.001f, 0.5f, 1.0f}) {
        g_motion.reach = reach;
        PoseDetour(g_fakeSkeleton);
        PlaceChildDetour(parent, nullptr, child, world);
        ArmPose::Times(At(kRightHand).m, world, right);
        assert(std::fabs(Apart(placed(), right) - Apart(Animated(kLeftHand).m, Animated(kRightHand).m)) < 1e-4f);
        ArmPose::Times(At(kLeftHand).m, world, hand);
        assert(reach < 0.01f ? Apart(placed(), hand) < 0.01f : Apart(placed(), hand) > 0.1f);
    }
    // Not what another man holds, nor what hangs from another bone.
    Field<int32_t>(child, kChildBone) = kRightHand;
    PlaceChildDetour(parent, nullptr, child, world);
    assert(Apart(placed(), right) < 1e-4f);
    Field<int32_t>(child, kChildBone) = kLeftHand;
    Field<const void*>(parent, kParentSkeleton) = parent;
    PlaceChildDetour(parent, nullptr, child, world);
    assert(Apart(placed(), hand) < 1e-4f);
    // A mortar he has planted stands where the game has it, whatever the right hand does; what is on the left arm goes with that.
    g_motion.held = ArmPose::Held::Wheel;
    g_motion.control = {0.05f, 0.1f, 0.05f};
    g_motion.reach = g_motion.across = 1.0f;
    ArmPose::ToRight(g_motion);
    Field<const void*>(parent, kParentSkeleton) = g_fakeSkeleton;
    PoseDetour(g_fakeSkeleton);
    for (const bool planted : {false, true}) {
        g_planted = planted;
        for (const int bone : {kLeftHand, kRightHand}) {
            Field<int32_t>(child, kChildBone) = bone;
            PlaceChildDetour(parent, nullptr, child, world);
            ArmPose::Times((planted && bone == kRightHand ? Animated(bone) : At(bone)).m, world, hand);
            assert(Apart(placed(), hand) < 1e-4f);
        }
    }
    assert(Apart(At(kRightHand).m, Animated(kRightHand).m) > 0.1f && Apart(At(kLeftHand).m, Animated(kLeftHand).m) < 1e-4f);
    g_planted = false;
    g_motion = {ArmPose::Held::Gun, 1.0f};
    Field<int32_t>(child, kChildBone) = kLeftHand;
    // The housing he sees is where his view is, whatever becomes of the gun, and the hand goes to it there.
    alignas(16) uint8_t camera[0x100] = {}, housing[0x100] = {};
    Field<const void*>(parent, kParentSkeleton) = g_fakeSkeleton;
    Field<int32_t>(camera, kChildBone) = Field<int32_t>(housing, kChildBone) = 1;
    g_theCamera = camera;
    g_cameraBinding = camera;
    g_own[1] = housing;
    PoseDetour(g_fakeSkeleton);
    const Matrix upright = At(kLeftHand);
    const auto apart = [&] {
        PlaceChildDetour(parent, nullptr, camera, world);
        PlaceChildDetour(parent, nullptr, housing, world);
        return Apart(&Field<float>(camera, kChildMatrix), &Field<float>(housing, kChildMatrix));
    };
    g_low = 0.06f;
    assert(apart() < 1e-4f);
    g_lean = 0.1f;
    assert(apart() < 1e-4f);
    PoseDetour(g_fakeSkeleton);
    assert(std::fabs(At(kLeftHand).m[12] - upright.m[12] - 0.1f) < 0.02f);
    // At a mounted gun both are drawn out from his eye alike, so that he sees them where they were.
    const auto seen = [&](const float* m, float wide) {
        const ArmPose::Vec from = ArmPose::Row(m, 3) - ArmPose::Row(&Field<float>(camera, kChildMatrix), 3);
        const float* view = &Field<float>(camera, kChildMatrix);
        return ArmPose::Vec{Dot(from, ArmPose::Row(view, 0)) / wide, Dot(from, ArmPose::Row(view, 1)), Dot(from, ArmPose::Row(view, 2)) / wide};
    };
    const auto hangs = [&](float (&placed)[16]) {
        // A knob on that housing, 10 cm ahead and 8 to the right.
        const float knob[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0.08f, 0.1f, 0, 1};
        apart();
        ArmPose::Times(knob, &Field<float>(housing, kChildMatrix), placed);
    };
    float near[16], far[16], nearHand[16], farHand[16];
    hangs(near);
    ArmPose::Times(At(kLeftHand).m, world, nearHand);
    const ArmPose::Vec knobNear = seen(near, 1.0f), handNear = seen(nearHand, 1.0f);
    g_motion.wide = 1.55f;
    PoseDetour(g_fakeSkeleton);
    hangs(far);
    ArmPose::Times(At(kLeftHand).m, world, farHand);
    assert(Length(seen(far, 1.55f) - knobNear * ArmPose::kOff) < 1e-4f && Length(seen(farHand, 1.55f) - handNear * ArmPose::kOff) < 1e-4f);
    g_motion.wide = 0.0f;
    PoseDetour(g_fakeSkeleton);
    // Another's is left where it was put, and so is his once the camera is elsewhere.
    g_own[1] = nullptr;
    assert(std::fabs(apart() - 0.06f) < 1e-4f);
    g_viewAge = 100;
    PoseDetour(g_fakeSkeleton);
    assert(At(kLeftHand) == upright);
    // Seen by others it goes to the head, wherever his own view is.
    const Matrix own = At(kLeftHand);
    g_seen = true;
    g_head = 0;
    const float over[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0.1f, 0.2f, 1};
    std::copy_n(over, 16, g_eyes);
    PoseDetour(g_fakeSkeleton);
    assert(std::fabs(own.m[14] - At(kLeftHand).m[14] - 0.1f) < 0.02f);
    g_seen = false;
    // To what is on the gun: the finger on its key, however the wrist has eased, wherever the gun is by its own space and its bone, and the right hand not at all.
    const ArmPose::Motion toGoggles = g_motion;
    g_motion.held = ArmPose::Held::Sight;
    g_motion.across = 1.0f;
    g_motion.control = {0, 0.1f, 0.05f};
    g_gunSpace = {{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 0.05f, 0.02f, 0, 1}};
    Matrix onHand, onCamera;
    for (Matrix* at : {&onHand, &onCamera}) {
        g_gun = at == &onHand ? kRightHand : 1;
        PoseDetour(g_fakeSkeleton);
        *at = At(kLeftHand);
        assert(At(kRightHand) == Animated(kRightHand) && !(At(kLeftHand) == Animated(kLeftHand)));
        float key[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0.1f, 0.05f, 1}, root[16], place[16];
        ArmPose::Times(key, g_gunSpace.m, root);
        ArmPose::Times(root, Animated(g_gun).m, place);
        const ArmPose::Vec to = ArmPose::Row(place, 3) - ArmPose::Row(at->m, 3);
        assert(std::fabs(Length(to) - 0.1393f) < 1e-3f && std::fabs(Dot(to, ArmPose::Row(at->m, 0)) - 0.1189f) < 1e-3f);
        assert(g_motion.loose == (at == &onHand));
    }
    assert(Apart(onHand.m, onCamera.m) > 0.2f);
    g_gun = kCount; // no bone of his
    PoseDetour(g_fakeSkeleton);
    assert(At(kLeftHand) == Animated(kLeftHand));
    g_gun = -1;
    g_motion = toGoggles;
    // The hand let go of, the arm is the game's again.
    g_motion.reach = 0.0f;
    PoseDetour(g_fakeSkeleton);
    assert(At(kLeftHand) == Animated(kLeftHand) && At(kRightHand) == Animated(kRightHand) && g_turned.empty());
    // With a sight on the gun where the game's own hand goes, that is led out of it, whichever bone the gun hangs from, and by the same whether
    // it is animated anew or not; and with nothing there, or once that is off the gun, it is where the game has it.
    for (const int bone : {kRightHand, 1}) {
        float inverse[16];
        const Matrix hangs = Animated(bone);
        for (int i = 0; i < 16; i++) {
            inverse[i] = i % 5 == 0 ? 1.0f : 0.0f;
        }
        const ArmPose::Vec wrist = ArmPose::Row(Animated(kLeftHand).m, 3) - ArmPose::Row(hangs.m, 3);
        ArmPose::SetRow(inverse, 3, {Dot(wrist, ArmPose::Row(hangs.m, 0)), Dot(wrist, ArmPose::Row(hangs.m, 1)), Dot(wrist, ArmPose::Row(hangs.m, 2))});
        g_clear.bone = bone;
        std::copy_n(inverse, 16, g_clear.space.m);
        g_clear.bars = BarsOf({Module::NatoNight, nullptr, {0.0f, 0.0f, -0.02f}});
        g_clear.led = {};
        for (int i = 0; i < 40; i++) {
            g_animates = i % 3 != 1;
            g_clear.last -= std::chrono::milliseconds(16);
            PoseDetour(g_fakeSkeleton);
        }
        const float led = Apart(At(kLeftHand).m, Animated(kLeftHand).m);
        assert(led > 0.02f && led < 0.13f && At(kRightHand) == Animated(kRightHand));
        g_animates = false;
        g_clear.last -= std::chrono::milliseconds(16);
        PoseDetour(g_fakeSkeleton);
        assert(std::fabs(Apart(At(kLeftHand).m, Animated(kLeftHand).m) - led) < 0.004f);
        g_animates = true;
        g_clear.bars = BarsOf({Module::NatoNight, nullptr, {0.0f, 1.0f, 0.0f}});
        g_clear.led = {};
        PoseDetour(g_fakeSkeleton);
        assert(At(kLeftHand) == Animated(kLeftHand));
        g_clear.bars = BarsOf({});
        assert(g_clear.bars.empty());
        PoseDetour(g_fakeSkeleton);
        assert(At(kLeftHand) == Animated(kLeftHand));
    }
    // A body that is not a man's stays as it is.
    g_motion.reach = 1.0f;
    Field<uint32_t>(g_fakeBones + kLeftHand * kBoneSize, kBoneName) = 1;
    Forget();
    PoseDetour(g_fakeSkeleton);
    assert(At(kLeft + 1) == Animated(kLeft + 1));
    std::puts("arm over the game's pose: ok");

    // His right hand stays on what stands by itself: a wheel, a mounted gun in a car or on land, and a mortar once it is planted.
    FCSE_PluginAPI api = {};
    api.apiVersion = FCSE_API_VERSION;
    api.ResolveFrom = &Resolve;
    api.gameBuild = FCSE_GAME_BUILD_103_UPLAY;
    api.Log = [](const char* line) { std::puts(line); };
    api.Hook = [](void*, void*, void**) { return false; };
    api.FindPattern = [](const char*, uint32_t*) -> uintptr_t { return 0; };
    assert(FCSE::Bind(&api));
    Field<void*>(g_fakeTerminal, 4) = g_fakeTerminalInside;
    Field<void*>(g_fakeTerminalInside, Player::kKeysOnTop) = g_fakeKeys;
    void* table[0x80 / 4] = {};
    table[kDriverSlot] = reinterpret_cast<void*>(&FakeDriver);
    void* man[8] = {table};
    auto* pawn = reinterpret_cast<uint8_t*>(man);
    Field<void*>(pawn, Player::kData) = g_fakeData;
    const auto keys = [](const char* name) { Field<uint32_t>(g_fakeKeys, Player::kKeysName) = FCSE::Crc32(name); };
    keys("gameplay");
    assert(Holds(pawn) == ArmPose::Held::Gun);
    g_sits = true;
    assert(Holds(pawn) == ArmPose::Held::Wheel);
    g_sits = false;
    keys("using_mounted_weapon");
    assert(Holds(pawn) == ArmPose::Held::Wheel);
    keys("mortar");
    assert(Holds(pawn) == ArmPose::Held::Gun);
    g_groups = {FCSE::Crc32("::Pawn Weapons/Weapon Mechanics/States/PlantedWeapon/PlantNoJump")};
    assert(Holds(pawn) == ArmPose::Held::Wheel);
    std::puts("what the right hand holds on to: ok");
}
