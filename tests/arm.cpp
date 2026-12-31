// The arm that reaches for the goggles: tests/run.sh. With a skeleton's file it poses that one instead, for a picture:
// arm <in> <out> <own|worn|sight> <gun|paper|wheel|sight> <device, or module, which is on the bone Gun, then u or d for its brightness's> <reach> <lowered> <across> <press> [shift ahead, up,
// latched, seated, stow], the file a count, then
// each bone's name's length, name, parent and matrix.
#include "arm_pose.h"
#include "handling.h"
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
        const auto number = [&](int i) { return i < argc ? std::strtof(argv[i], nullptr) : 0.0f; };
        const bool sight = argv[3][0] == 's', own = argv[3][0] == 'o' || sight;
        const auto device = sight ? NightVision::Device::Gen1 : static_cast<NightVision::Device>(std::atoi(argv[5]));
        const int part = argv[5][1] == 'u' ? NightVision::kUp : argv[5][1] == 'd' ? NightVision::kDown : argv[5][1] == 'b' ? NightVision::kBack : NightVision::kModes;
        NightVision::Control control = sight ? NightVision::ControlOf(static_cast<NightVision::Module>(std::atoi(argv[5])), part) : NightVision::ControlOf(device, part);
        if (sight) {
            std::copy_n(control.at, 3, control.own);
        }
        const float (&told)[3] = own ? control.own : control.at;
        const Vec at = {told[0], told[1], told[2]};
        Motion motion = {argv[4][0] == 'g' ? Held::Gun : argv[4][0] == 'p' ? Held::Paper : argv[4][0] == 's' ? Held::Sight : Held::Wheel, number(6), number(7),
                         control.knob, at, number(8), number(9)};
        motion.wide = own && !sight ? number(15) : 0.0f;
        motion.loose = sight && argc > 10 && argv[10][0] == 'l';
        motion.turned = sight ? Vec{control.turned[0], control.turned[1], control.turned[2]} : NightVision::Worn::Lying(control, own);
        motion.out = NightVision::Worn::Out(control, own && !sight);
        ToRight(motion);
        motion.manner = NightVision::HandlingOf(device).manner;
        motion.latched = number(12);
        motion.seated = number(13);
        motion.stow = number(14);
        Bone camera = bones[find(sight ? "Gun" : "Camera")];
        if (own && motion.stow > 0.0f) {
            motion.housing = NightVision::Worn::InHand(motion.housing, device, motion.stow);
        }
        if (!own) {
            const float shift[3] = {0, number(10), number(11)};
            float eyes[16];
            NightVision::Worn::Eyes(shift, eyes);
            Times(eyes, bones[find("Head")].m, camera.m);
            motion.housing = NightVision::Worn::HousingOf(NightVision::Worn::kHinges[std::atoi(argv[5])]);
        }
        Reach(arms, Limbs(arms[0], count, parent), Limbs(arms[1], count, parent), camera.m, motion, [&](int i) { return bones[i].m; });
        // And after the bones the pair itself, straps and housing, where he sees it in his hand or others on him.
        const NightVision::Worn::Hinge& hinge = NightVision::Worn::kHinges[static_cast<size_t>(device)];
        const float shift[3] = {0, number(10), number(11)};
        float eyes[16], band[16], optic[16];
        if (own) {
            std::copy_n(Bone().m, 16, eyes);
            NightVision::Worn::Seen(band);
        } else {
            NightVision::Worn::Eyes(shift, eyes);
            NightVision::Worn::Shifted(NightVision::Worn::kHead, shift, band);
        }
        NightVision::Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, band, own ? 0.0f : motion.lowered, optic);
        for (const auto* part : {&band, &optic}) {
            float at[16];
            std::copy_n(*part, 16, at);
            NightVision::Worn::Carried(eyes, motion.manner, motion.stow, at);
            Times(at, own ? camera.m : bones[find("Head")].m, bones.emplace_back().m);
        }
        std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<const char*>(bones.data()), static_cast<std::streamsize>(bones.size() * sizeof(Bone)));
        return 0;
    }
}

int main(int argc, char** argv) {
    if (argc > 9) {
        return Pose(argc, argv);
    }
    // A turn and its parts.
    const Turn quarter = About({0, 0, 1}, 1.5707963f);
    assert(Near(quarter({1, 0, 0}), {0, 1, 0}) && Near(Part(Then(quarter, quarter), 0.5f)({1, 0, 0}), {0, quarter({1, 0, 0}).y, 0}));
    assert(Near(AxisAngle(About({0, 1, 0}, -2.0f)), {0, -2, 0}));
    assert(Near(Between({0, 0, 2}, {1, 0, 0}, {0, 3, 0}, {1, 0, 0})({0, 0, 1}), {0, 1, 0}));

    // Two arms on a chest: each a shoulder, an elbow, a twist bone two thirds on, a wrist and fifteen finger joints.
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
        add(start + "Elbow", 0, elbow); // not the arm's, as the game has it
        add(start + "D Forearm twist U", fore, Mix(elbow, wrist, 2.0f / 3.0f));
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
    assert(left[find("L UpperArm")] == Limb::Upper && left[find("L D Forearm twist U")] == Limb::Fore && left[find("L Elbow")] == Limb::Elbow && left[find("L Pinky03")] == Limb::Hand);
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
                Motion motion = {held, part(0), part(80), knob, control, part(160), step <= 320 ? part(240) : part(320)};
                motion.out = {0, 0, 1};
                Reach(arms, left, right, camera.m, motion, [&](int i) { return now[i].m; });
                const auto place = [&](int i) { return Row(now[i].m, 3); };
                if (step == 0) {
                    assert(std::equal(now.begin(), now.end(), posed.begin(), [](const Bone& a, const Bone& b) { return std::equal(a.m, a.m + 16, b.m); }));
                }
                for (int i = 0; i < count; i++) {
                    // The bones keep their lengths and stay turns, the shoulders and the chest their places.
                    if (names[i].ends_with("Elbow")) {
                        assert(Near(place(i), place(find(names[i].substr(0, 2) + "Forearm"))));
                    } else if (parents[i] > 0) {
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
                    // The hand goes round with a knob; to a button it goes straight in, but for an arm at its full length.
                    const auto turned = [&](int bone) {
                        return Length(AxisAngle(Between(Row(before[bone].m, 0), Row(before[bone].m, 1), Row(now[bone].m, 0), Row(now[bone].m, 1))));
                    };
                    assert(knob ? turned(hand) > 0.4f : turned(hand) < 1e-3f && std::fabs(Dot(Row(before[hand].m, 3) - place(hand), Row(camera.m, 2)) - kOffKey) < 1e-3f);
                }
            }
            const Vec held0 = Row(posed[arms[0].hand].m, 3) - Row(posed[arms[1].hand].m, 3);
            assert(clear > 0.95f * Length({held0.x, 0, held0.z}));
        }
    }
    // A hand that only twists: the bone a watch hangs from turns with it.
    {
        std::vector<Bone> now = posed;
        const int fore = arms[0].fore, hand = arms[0].hand, watch = find("L D Forearm twist U");
        const Turn twist = About(Unit(Row(posed[hand].m, 3) - Row(posed[fore].m, 3), {}), 1.0f);
        Bend(arms[0], left, {Row(posed[hand].m, 3), twist, {}, 0.0f}, [&](int i) { return now[i].m; });
        assert(Near(Row(now[watch].m, 1), twist(Row(posed[watch].m, 1)), 1e-3f) && Near(Row(now[fore].m, 1), Row(posed[fore].m, 1), 1e-3f));
    }
    // At a mounted gun he sees the hand where he sees it on foot, in a view as much wider and past where that one begins. What is on his
    // right is the right hand's, and the left one is on the gun meanwhile.
    for (const float across : {0.0f, 0.5f, 1.0f}) {
        const Bone camera = At(0, 0.1f, 1.6f);
        const auto view = [&](const Bone& bone) { return Row(bone.m, 3) - Row(camera.m, 3); };
        std::vector<Bone> plain = posed, wide = posed, other = posed;
        Motion motion = {Held::Wheel, 1.0f, 1.0f, true, {0.080f, 0.105f, -0.004f}, across, 0.2f};
        motion.out = {1, 0, 0};
        Reach(arms, left, right, camera.m, motion, [&](int i) { return plain[i].m; });
        motion.wide = 1.55f;
        Reach(arms, left, right, camera.m, motion, [&](int i) { return wide[i].m; });
        motion.wide = 0.0f;
        ToRight(motion);
        assert(motion.right);
        Reach(arms, left, right, camera.m, motion, [&](int i) { return other[i].m; });
        for (int i = 0; i < count; i++) {
            const Vec from = view(plain[i]), to = view(wide[i]);
            assert(left[i] == Limb::None ? Near(from, to) : Near({to.x / 1.55f, to.y, to.z / 1.55f}, from * kOff));
            assert(Near(Cross(Row(other[i].m, 0), Row(other[i].m, 1)), Row(other[i].m, 2), 3e-3f));
        }
        const auto moved = [&](const Arm& arm) { return Length(Row(other[arm.hand].m, 3) - Row(posed[arm.hand].m, 3)); };
        assert(across < 1.0f ? moved(arms[0]) > 0.05f : moved(arms[0]) == 0.0f);
        assert(across > 0.0f ? moved(arms[1]) > 0.05f : moved(arms[1]) == 0.0f);
        if (across == 1.0f) {
            // Thumb and finger on either side of it, and the hand outside.
            const Vec knob = {0.080f, 0.105f, -0.004f}, thumb = view(other[arms[1].digits[0][2]]), finger = view(other[arms[1].digits[1][2]]);
            assert(Length(finger - knob) < 0.07f && Length(thumb - knob) < 0.11f && view(other[arms[1].hand]).x > 0.10f);
        }
    }
    // A sight's button at hand, and a module's farther ahead than the arm is long: the wrist stays all but straight, and from the hip the
    // gun comes in until the finger is there, but one before the eye stays.
    for (const float ahead : {0.0f, 0.45f}) {
        for (const bool loose : {true, false}) {
            const Bone gun = At(0.12f, 0.24f + ahead, 1.40f);
            std::vector<Bone> now = posed;
            Motion motion = {Held::Sight, 1.0f, 0.0f, false, {-0.013f, 0.0f, 0.04f}, 1.0f};
            motion.loose = loose;
            motion.turned = {1.3f, -0.2f, 0.5f};
            Reach(arms, left, right, gun.m, motion, [&](int i) { return now[i].m; });
            const auto place = [&](int i) { return Row(now[i].m, 3); };
            const Vec fore = Unit(place(arms[0].hand) - place(arms[0].fore), {}), brought = place(arms[1].hand) - Row(posed[arms[1].hand].m, 3);
            assert(Dot(fore, Row(now[arms[0].hand].m, 0)) > std::cos(kWristBends + 0.02f) - (ahead > 0.0f && !loose ? 0.1f : 0.0f));
            assert(loose && ahead > 0.0f ? Length(brought) > 0.05f && Length(brought) < 0.35f && brought.y < 0.0f : Length(brought) < 1e-4f);
        }
    }
    // The finger waits straight off its key and goes straight in: another is as near as a finger is wide.
    for (const NightVision::Module module : {NightVision::Module::Thermal, NightVision::Module::NatoSight, NightVision::Module::SovietSight}) {
        for (int part = 0; part < NightVision::kBack; part++) {
            const NightVision::Control control = NightVision::ControlOf(module, part);
            const Bone gun = At(0.05f, 0.24f, 1.45f);
            const auto tip = [&](float press) {
                std::vector<Bone> now = posed;
                Motion motion = {Held::Sight, 1.0f, 0.0f, false, {control.at[0], control.at[1], control.at[2]}, 1.0f, press};
                motion.turned = {control.turned[0], control.turned[1], control.turned[2]};
                motion.out = {control.out[0], control.out[1], control.out[2]};
                Reach(arms, left, right, gun.m, motion, [&](int i) { return now[i].m; });
                return Row(now[arms[0].digits[1][2]].m, 3);
            };
            const Vec in = tip(0.5f) - tip(0.0f), out = Vec{control.out[0], control.out[1], control.out[2]};
            assert(Near(in, out * -kOffKey, 0.0015f));
            for (int other = 0; other < part; other++) {
                const NightVision::Control next = NightVision::ControlOf(module, other);
                assert(std::hypot(next.at[0] - control.at[0], next.at[1] - control.at[1]) > 0.0115f);
            }
        }
    }
    // The game's own hand, on its way past what is on the gun: led round it, whichever side it comes from, and no farther off than it
    // has to be. A hand that is clear is left alone.
    for (const float height : {0.10f, 0.02f, 0.045f, -0.03f}) {
        const Bar bar = {0.0f, 0.0f, -0.09f, 0.03f, 0.0235f};
        std::vector<Bone> now = posed;
        // The gun's origin so far under the hand's middle finger.
        const Vec finger = Row(now[arms[0].digits[2][1]].m, 3);
        const Bone gun = At(finger.x, finger.y + 0.03f, finger.z - height);
        const auto deepest = [&] {
            float in = -1.0f;
            for (const auto& digit : arms[0].digits) {
                for (int j = 0; j < 3; j++) {
                    const Vec at = Row(now[digit[j]].m, 3) - Row(gun.m, 3);
                    in = std::max(in, bar.radius + kFinger[j] - Length(at - Vec{bar.x, std::clamp(at.y, bar.back, bar.front), bar.z}));
                }
            }
            return in;
        };
        const float before = deepest();
        Led led;
        bool moves = false;
        for (int frame = 0; frame < 30; frame++) {
            now = posed;
            moves = KeepClear(arms[0], left, gun.m, std::span(&bar, 1), 1.0f / 60, led, [&](int i) { return now[i].m; });
        }
        assert(moves == (Length(led.by) > 0.0f) && Length(led.by) <= 0.12f);
        assert(before > 0.0f ? moves && deepest() < 0.002f : true);
        assert(height < 0.1f || (!moves && Length(led.by) < 2e-4f));
        // Gone from the gun, the hand goes back to where it is by itself.
        for (int frame = 0; frame < 60; frame++) {
            now = posed;
            KeepClear(arms[0], left, gun.m, {}, 1.0f / 60, led, [&](int i) { return now[i].m; });
        }
        assert(Length(led.by) < 2e-4f && Length(Row(now[arms[0].hand].m, 3) - Row(posed[arms[0].hand].m, 3)) < 1e-3f);
    }
    // Seen by others: whatever the head does, the hand goes to where the housing on it is, up and down, and to the very button or knob.
    for (int device = 0; device < 7; device++) {
        const NightVision::Worn::Hinge& hinge = NightVision::Worn::kHinges[device];
        const float brow[3] = {0, 0.005f, -0.004f};
        const Turn nod = About(Unit({1, 0.4f, 0.3f}, {}), -0.4f);
        // The Head bone's axes run up, ahead and to the left.
        Bone skull = At(0, 0.02f, 1.53f);
        SetRow(skull.m, 0, nod({0, 0, 1}));
        SetRow(skull.m, 1, nod({0, 1, 0}));
        SetRow(skull.m, 2, nod({-1, 0, 0}));
        float eyes[16], view[16], band[16];
        NightVision::Worn::Eyes(brow, eyes);
        Times(eyes, skull.m, view);
        NightVision::Worn::Shifted(NightVision::Worn::kHead, brow, band);
        const auto from = [](const float* m, Vec v) { return Row(m, 0) * v.x + Row(m, 1) * v.y + Row(m, 2) * v.z + Row(m, 3); };
        assert(Row(view, 1).y > 0.8f && Row(view, 0).x > 0.8f);
        const auto reached = [&](float lowered, float across, float press, const NightVision::Control& control = {}) {
            std::vector<Bone> now = posed;
            Motion motion = {Held::Gun, 1.0f, lowered, control.knob, {control.at[0], control.at[1], control.at[2]}, across, press,
                             NightVision::Worn::Lying(control, false), NightVision::Worn::HousingOf(hinge)};
            motion.out = NightVision::Worn::Out(control, false);
            Reach(arms, left, right, view, motion, [&](int i) { return now[i].m; });
            return now;
        };
        for (const float lowered : {0.0f, 0.5f, 1.0f}) {
            float optic[16], turned[16];
            NightVision::Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, band, lowered, optic);
            Times(optic, skull.m, turned);
            const Vec side = from(turned, {hinge.side[0], hinge.side[1], hinge.side[2]});
            const std::vector<Bone> now = reached(lowered, 0.0f, 0.0f);
            // Its left side is in the palm, short of the fingers' ends.
            const float* hand = now[arms[0].hand].m;
            const Vec grip = Row(hand, 3) + Row(hand, 0) * 0.095f + Row(hand, 1) * 0.040f;
            assert(Near(grip, side, 0.006f) || Length(Row(hand, 3) - Row(now[arms[0].upper].m, 3)) > 0.5f);
        }
        // Each pair in its own manner: the hand takes hold where it should, keeps hold all the way to the bag, and nothing jumps.
        const Manner& how = NightVision::kHandling[device].manner;
        std::vector<Bone> last;
        Vec kept{};
        float opened = 0.0f;
        for (int step = 0; step <= 500; step++) {
            const auto part = [&](int from) { return std::clamp(static_cast<float>(step - from) / 100.0f, 0.0f, 1.0f); };
            const float stow = 1.3f * (1.0f - part(100));
            std::vector<Bone> now = posed;
            Reach(arms, left, right, view, {Held::Gun, part(0), part(300), false, {}, 0.0f, 0.0f, {}, NightVision::Worn::HousingOf(hinge), how, part(200), part(400), stow},
                  [&](int i) { return now[i].m; });
            float optic[16], turned[16];
            NightVision::Worn::OpticMatrix(hinge.place, hinge.up, hinge.lift, band, part(300), optic);
            NightVision::Worn::Carried(eyes, how, stow, optic);
            Times(optic, skull.m, turned);
            const Vec side = from(turned, {hinge.side[0], hinge.side[1], hinge.side[2]});
            const float* hand = now[arms[0].hand].m;
            const Vec off = Row(hand, 3) + Row(hand, 0) * 0.095f + Row(hand, 1) * 0.040f - side;
            const bool whole = Length(Row(hand, 3) - Row(now[arms[0].upper].m, 3)) < 0.5f;
            if (step >= 100 && whole) {
                // Within a thumb's width of where it is taken, but for the moment it is worked or set.
                assert(Length(off) < Length(how.at) + (step <= 200 || step == 300 || step == 400 || step == 500 ? 0.006f : 0.05f));
                kept = off;
            }
            for (int i = 0; i < count && !last.empty(); i++) {
                assert(Near(Row(now[i].m, 3), Row(last[i].m, 3), 0.05f));
                assert(Near(Cross(Row(now[i].m, 0), Row(now[i].m, 1)), Row(now[i].m, 2), 3e-3f));
            }
            const float open = -Length(Row(now[arms[0].digits[1][2]].m, 3) - Row(now[arms[0].digits[0][2]].m, 3));
            opened = step == 100 ? open : opened;
            if (step == 170) {
                assert(open != opened); // the hand is open in the bag and shut on them out of it
            }
            last = now;
        }
        assert(Length(kept) > 0.0f);
        for (const int part : {NightVision::kModes, NightVision::kUp, NightVision::kDown, NightVision::kBack}) {
            const NightVision::Control control = NightVision::ControlOf(static_cast<NightVision::Device>(device), part);
            const Vec at = {control.at[0], control.at[1], control.at[2]};
            const std::vector<Bone> now = reached(1.0f, 1.0f, control.knob ? 0.0f : 0.5f, control);
            assert(Near(Row(now[arms[0].digits[1][2]].m, 3), from(view, at), 0.07f)); // the joint before its tip
            // To a knob it comes from outside, not through the housing that has it.
            if (control.knob) {
                const std::vector<Bone> coming = reached(1.0f, 0.7f, 0.0f, control);
                const Vec out = from(view, Vec{control.out[0], control.out[1], control.out[2]}) - from(view, {});
                assert(Dot(Row(coming[arms[0].digits[1][2]].m, 3) - Row(now[arms[0].digits[1][2]].m, 3), out) > 0.01f);
            }
            // It goes in as it is pressed, or round by one grip, and is where it was when the next begins.
            float pressed[16];
            const auto moved = [&](int turns, float press, Vec v) {
                NightVision::Worn::Pressed(control, turns, press, pressed);
                const Vec eyesAt = {NightVision::Worn::kEyes[0], NightVision::Worn::kEyes[1], NightVision::Worn::kEyes[2]};
                return from(pressed, v + eyesAt) - eyesAt;
            };
            const Vec rim = at + Vec{0, 0, 0.01f};
            assert(Near(moved(0, 0, rim), rim) && Near(moved(0, 0.999f, rim), moved(1, 0, rim)) && Near(moved(10, 0, rim), rim) && Near(moved(-1, 0.999f, rim), rim));
            const float gone = Length(moved(0, 0.5f, rim) - rim);
            assert(control.knob ? gone > 0.004f && Near(moved(0, 0.5f, at), at) : gone > 0.0015f && gone < 0.0025f);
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
