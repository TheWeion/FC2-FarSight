// The logic that needs no game. tests/run.sh
#include "controls.h"
#include "handling.h"
#include "weather.h"
#include "worn_pose.h"

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace NightVision;
using Event = Controls::Event;

static Event Run(Controls& c, uint32_t carried, float seconds, Keys keys = {}) {
    Event last = Event::None;
    for (float t = 0; t < seconds; t += 0.01f) {
        const Event event = c.Tick(0.01f, keys, carried);
        last = event != Event::None ? event : last;
        keys.palette = 0;
        keys.drop = false;
        keys.step = 0;
    }
    return last;
}

// What is on the gun has keys of its own, and the hand goes to it and back. How many times it changed.
static int Work(SightControls& c, float seconds, Keys keys, bool held = false) {
    int changes = 0;
    for (float t = 0; t < seconds; t += 0.01f) {
        const SightControls last = c;
        changes += c.Tick(0.01f, keys);
        assert(std::fabs(c.reach - last.reach) < 0.03f && (c.reach >= 1.0f || c.press == last.press || keys.sight == Module::None));
        keys.sightMode = 0;
        keys.sightHolding = held ? keys.sightHolding : 0;
    }
    return changes;
}
// On each pair of goggles the brightness is worked by its own button or knob, if there is anything else to work.
static void CheckParts() {
    for (Device device = Device::Gen1; device != Device::Count; device = static_cast<Device>(static_cast<int>(device) + 1)) {
        const bool thermal = (SpecOf(device).modes & Has(Mode::Thermal)) != 0;
        const uint32_t carried = 1u << static_cast<int>(device);
        Controls c;
        Run(c, carried, 0.1f);
        Run(c, carried, 0.05f, {.goggles = true});
        Run(c, carried, 6.0f);
        assert(c.lowered == 1.0f && c.reach == 0.0f);
        // At the modes' first, then with Shift over to the other: from key to key it slides, to and from a knob it goes by the housing.
        // Nothing is worked on the way.
        const bool slides = !ControlOf(device, kModes).knob && !ControlOf(device, kUp).knob;
        const Mode mode = c.mode;
        const Palette palette = c.palette;
        Run(c, carried, 1.0f, {.palette = 1});
        assert(thermal ? c.pressed[kModes] == 1 && (c.mode != mode || c.palette != palette) : c.reach == 0.0f);
        bool by = false;
        Keys keys{.palette = kBright};
        for (float t = 0; t < 3.0f; t += 0.01f, keys.palette = 0) {
            const Controls last = c;
            c.Tick(0.01f, keys, carried);
            by |= c.reach == 1.0f && c.across == 0.0f;
            assert(c.part == last.part || c.across == 0.0f || last.reach == 0.0f || (slides && c.from == last.part && c.slid < 0.1f));
            assert(std::fabs(c.across - last.across) < 0.06f || last.reach == 0.0f);
            assert(c.press == last.press || (c.across == 1.0f && c.slid == 1.0f));
        }
        assert(c.gain == 2 && c.part == (thermal ? kUp : kModes) && c.pressed[c.part] == 1 && c.reach == 0.0f && by == (thermal && !slides));
        Run(c, carried, 3.0f, {.palette = -kBright});
        // A knob goes back; two keys are one each.
        const bool keyed = PartOf(device, -kBright) != PartOf(device, kBright);
        assert(c.gain == 1 && c.part == PartOf(device, -kBright) && c.pressed[c.part] == (keyed ? -1 : 0) && keyed == (device == Device::ThermalHigh));
        // The mode before has a button of its own where there are buttons, and is what the next one leaves.
        const Mode modeNow = c.mode;
        const Palette paletteNow = c.palette;
        if (thermal) {
            const int back = PartOf(device, -1), was = c.pressed[back];
            assert((back == kBack) == !ControlOf(device, kModes).knob && PartOf(device, 1) == kModes);
            Run(c, carried, 3.0f, {.palette = -1});
            assert(c.part == back && c.pressed[back] == was - 1 && (c.mode != modeNow || c.palette != paletteNow));
            Run(c, carried, 3.0f, {.palette = 1});
            assert(c.part == kModes && c.mode == modeNow && c.palette == paletteNow);
        }
        // What he sees of it himself is beside the picture, however wide two tubes make that, by more than half its own size.
        const Spec& spec = SpecOf(device);
        const float picture = (std::min)(0.48f * spec.fieldOfView / 40.0f, 0.49f) * (spec.tubes == 2 ? 1.36f : 1.0f);
        for (int part = 0; part < kParts; part++) {
            const Control control = ControlOf(device, part);
            const float out = 0.866f * (spec.tubes == 2 ? std::fabs(control.own[0]) : std::hypot(control.own[0], control.own[2])) / control.own[1];
            assert(out > picture + 0.18f && out < 0.89f);
            // All that are on one piece of housing are where that has them, whichever he is at.
            const Control first = ControlOf(device, kModes);
            if (PieceOf(device, part) == PieceOf(device, kModes)) {
                const auto turned = [](const Control& one) { return ArmPose::Vec{one.turned[0], one.turned[1], one.turned[2]}; };
                const ArmPose::Vec apart = {control.at[0] - first.at[0], control.at[1] - first.at[1], control.at[2] - first.at[2]};
                const ArmPose::Vec seen = ArmPose::About(ArmPose::Unit(turned(first), {1, 0, 0}), ArmPose::Length(turned(first)))(apart);
                const ArmPose::Vec own = {control.own[0] - first.own[0], control.own[1] - first.own[1], control.own[2] - first.own[2]};
                assert(ArmPose::Length(own - seen) < 0.001f && ArmPose::Length(turned(control) - turned(first)) < 1e-5f);
            }
            // At a mounted gun it is past the 10 cm that view begins at.
            assert(control.own[1] * ArmPose::kOff > 0.14f);
        }
    }
}
static void CheckSight() {
    for (const Module module : {Module::Thermal, Module::NatoSight, Module::SovietSight}) {
        // White hot and black hot, round either way. The hand is off the gun as long as that takes.
        SightControls c;
        assert(Work(c, 0.3f, {.sight = module, .sightMode = 1, .sightHolding = 1}) == 0 && c.reach > 0.7f && c.palette == Palette::WhiteHot);
        assert(Work(c, 2.0f, {.sight = module}) == 1 && c.palette == Palette::BlackHot && c.reach == 0.0f && c.pressed[0] == 1);
        assert(Work(c, 2.0f, {.sight = module, .sightMode = -1}) == 1 && c.palette == Palette::WhiteHot && c.reach == 0.0f && c.pressed[0] == 0);
        // Held down it goes on; let go of it stops, and nothing is left over.
        assert(Work(c, 2.0f, {.sight = module, .sightMode = 1, .sightHolding = 1}, true) >= 4);
        assert(Work(c, 2.0f, {.sight = module}) <= 1 && c.reach == 0.0f && !c.Wanted());
    }
    // With Shift it is the brightness, which has an end either way, at which a key does nothing and one held stops. A tube has no other mode.
    for (const Module module : {Module::NatoNight, Module::SovietNight}) {
        SightControls night;
        assert(Work(night, 2.0f, {.sight = module, .sightMode = 1}) == 0 && Work(night, 2.0f, {.sight = module, .sightMode = kBright}) == 1 && night.gain == 2 && night.part == kModes);
    }
    SightControls tube;
    const Keys more{.sight = Module::NightVision, .sightMode = kBright, .sightHolding = kBright};
    const Keys less{.sight = Module::NightVision, .sightMode = -kBright, .sightHolding = -kBright};
    assert(Work(tube, 2.0f, {.sight = Module::NightVision, .sightMode = 1, .sightHolding = 1}, true) == 0 && tube.gain == 1 && !tube.Wanted());
    assert(tube.gain == 1 && Work(tube, 3.0f, more, true) == 1 && tube.gain == 2 && tube.reach == 0.0f);
    assert(Work(tube, 1.0f, more) == 0 && tube.reach == 0.0f);
    assert(Work(tube, 4.0f, less, true) == 2 && tube.gain == 0 && tube.reach == 0.0f && tube.palette == Palette::WhiteHot);
    assert(Work(tube, 1.0f, less) == 0 && Work(tube, 2.0f, more) == 1 && tube.gain == 1);
    // Turned one way and thought better of before it clicked: back where it was, though that way there is no more.
    Work(tube, 2.0f, more);
    assert(Work(tube, 0.5f, less) == 0 && tube.press > 0.0f && tube.press < 0.5f);
    assert(Work(tube, 2.0f, more) == 0 && tube.gain == 2 && tube.reach == 0.0f);
    // Not while the hands are at something else, nor for ever; and with nothing on the gun, or the gun put away, not at all.
    SightControls busy;
    assert(Work(busy, 3.0f, {.sight = Module::Thermal, .sightMode = 1, .busy = true}) == 0 && busy.reach == 0.0f && busy.waited > 2.0f);
    assert(Work(busy, 2.0f, {.sight = Module::Thermal}) == 1);
    SightControls none;
    assert(Work(none, 2.0f, {.sightMode = 1, .sightHolding = 1}) == 0 && none.reach == 0.0f && !none.Wanted());
    Work(none, 0.5f, more);
    assert(none.press > 0.0f && Work(none, 1.0f, {}) == 0 && none.reach == 0.0f && none.gain == 1 && !none.Wanted());
    // A thermal one has both, and neither moves the other; a mode asked for half way to a brightness is what it gets.
    SightControls both;
    assert(Work(both, 3.0f, {.sight = Module::NatoSight, .sightMode = -kBright, .sightHolding = -kBright}, true) == 1 && both.gain == 0 && both.palette == Palette::WhiteHot);
    assert(Work(both, 2.0f, {.sight = Module::NatoSight, .sightMode = 1}) == 1 && both.gain == 0 && both.palette == Palette::BlackHot && both.pressed[kModes] == 1 && both.pressed[kDown] == -1);
    Work(both, 0.5f, {.sight = Module::NatoSight, .sightMode = kBright, .sightHolding = kBright}, true);
    assert(both.press > 0.0f && Work(both, 2.0f, {.sight = Module::NatoSight, .sightMode = 1}) == 1 && both.gain == 0 && both.palette == Palette::WhiteHot);
    // Each has a key of its own, and the finger slides from one to the next without a jump. Only the one it is at is pressed.
    SightControls keys;
    assert(Work(keys, 1.0f, {.sight = Module::Thermal, .sightMode = 1, .sightHolding = 1}, true) >= 1 && keys.part == kModes && keys.slid == 1.0f);
    bool slides = false;
    Keys up{.sight = Module::Thermal, .sightMode = kBright};
    for (float t = 0; t < 1.2f; t += 0.01f, up.sightMode = 0) {
        const SightControls last = keys;
        keys.Tick(0.01f, up);
        assert(keys.part == last.part || (last.press == 0.0f && keys.from == last.part && keys.slid < 0.1f));
        assert(keys.slid >= 1.0f || keys.press == 0.0f);
        slides |= keys.slid > 0.0f && keys.slid < 1.0f && keys.reach == 1.0f;
        assert(keys.Seen(kModes).press == (keys.part == kModes ? keys.press : 0.0f) && keys.Seen(kDown).press == 0.0f);
    }
    assert(slides && keys.part == kUp && keys.gain == 2);
    assert(Work(keys, 2.0f, {.sight = Module::Thermal, .sightMode = -kBright}) == 1 && keys.part == kDown && keys.gain == 1);
    // Asked for from the gun, it goes straight there.
    assert(keys.reach == 0.0f && Work(keys, 0.2f, {.sight = Module::NatoSight, .sightMode = 1}) == 0 && keys.part == kModes && keys.slid == 1.0f);
    // In slowed time it takes as much longer.
    SightControls slow;
    assert(Work(slow, 1.5f, {.sight = Module::Thermal, .sightMode = 1, .pace = 0.25f}) == 0 && slow.reach > 0.9f);
}

// Every pair's own seconds, and nothing that jumps, whatever is pressed on the way.
static void CheckHandling() {
    for (size_t i = 0; i < kDevices; i++) {
        const Device device = static_cast<Device>(i), other = static_cast<Device>((i + 1) % kDevices);
        const Handling& on = HandlingOf(device);
        const uint32_t both = Bit(device) | Bit(other);
        // A swing takes what it should, and no two pairs are handled alike.
        float lowered = 0.0f, seconds = 0.0f;
        for (; lowered < 1.0f; seconds += 0.001f) {
            lowered += 0.001f / on.flip * SwingRate(on, lowered);
        }
        assert(std::fabs(seconds - on.flip) < 0.02f);
        for (size_t j = 0; j < i; j++) {
            assert(kHandling[j].flip != on.flip && (kHandling[j].manner.palm.x != on.manner.palm.x || kHandling[j].manner.at.x != on.manner.at.x));
        }
        // From one to the other: up, off the head, into the bag, out of it, on, and down; and set before the eyes last of all.
        Controls c;
        Run(c, both, 0.1f);
        c.chosen = device;
        c.wearing = other;
        c.down = true;
        c.lowered = 1.0f;
        std::vector<Event> told;
        Controls last = c;
        float took = 0.0f;
        for (; took < 9.0f && !(c.wearing == device && c.lowered >= 1.0f && c.reach <= 0.0f); took += 0.01f) {
            const Event event = c.Tick(0.01f, {}, both);
            if (event != Event::None) {
                told.push_back(event);
            }
            // They change only in the bag, and move only in the hand.
            assert(c.wearing == last.wearing || (last.stow > 0.9f && c.stow > 1.0f && c.lowered == 0.0f));
            assert(std::fabs(c.lowered - last.lowered) < 0.06f && (c.wearing != last.wearing || std::fabs(c.stow - last.stow) < 0.03f));
            assert(c.reach >= 1.0f || (c.stow == last.stow && c.lowered == last.lowered));
            assert(c.stow == 0.0f || c.lowered == 0.0f);
            last = c;
        }
        assert((told == std::vector{Event::FlipUp, Event::TakeOff, Event::PutOn, Event::FlipDown}) && c.seated == 1.0f && c.stow == 0.0f);
        const Handling& off = HandlingOf(other);
        const float due = 2 * Controls::kReach + off.latch + off.flip + off.stow + Controls::kRummage + on.stow + on.latch + on.flip + on.seat;
        assert(std::fabs(took - due) < 0.15f);
        // Tapped again at any moment of putting them on, they end where they were told, with no jump.
        for (float at = 0.05f; at < due; at += 0.05f) {
            Controls back;
            back.played = Controls::kSettled;
            back.down = true;
            Run(back, Bit(device), at);
            Run(back, Bit(device), 0.05f, {.goggles = true});
            Controls before = back;
            for (int step = 0; step < 600; step++) {
                back.Tick(0.01f, {}, Bit(device));
                assert(std::fabs(back.lowered - before.lowered) < 0.06f && back.seated >= before.seated - (back.lowered >= 1.0f && before.lowered < 1.0f ? 1.0f : 0.0f));
                assert(back.stow <= before.stow || before.wearing == kNone);
                assert(before.reach <= 0.0f || before.wearing == back.wearing);
                before = back;
            }
            assert(back.reach == 0.0f && back.lowered == 0.0f && back.stow == 0.0f);
        }
    }
}

int main() {
    CheckSight();
    CheckParts();
    CheckHandling();
    // Clear air by day and by night, and rain as it was before there was any other weather.
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    const Levels noon = LevelsAt(14.5f, {}), night = LevelsAt(2.5f, {}), rain = LevelsAt(14.5f, {1, 1, 1});
    assert(near(noon.sky, 0.07f) && near(noon.ground, 0.44f) && near(noon.plant, 0.34f) && near(noon.water, 0.26f));
    assert(near(night.sky, 0.02f) && near(night.ground, 0.22f) && near(night.plant, 0.25f) && near(night.water, 0.34f));
    assert(near(rain.sky, 0.14f) && near(rain.ground, 0.32f) && near(rain.plant, 0.30f) && near(rain.water, 0.29f));
    // Under cloud there is less between day and night, and the sky is no longer black.
    const Levels dull = LevelsAt(14.5f, {.cloud = 1}), mild = LevelsAt(2.5f, {.cloud = 1});
    assert(dull.ground < noon.ground && mild.ground > night.ground && dull.sky > noon.sky && mild.sky > night.sky);
    // Thick fog hides a man from it as from the eye, thin fog at four times the distance, and heavy rain within half a kilometre.
    assert(Through(400.0f, {}) == 1.0f);
    assert(near(Through(200.0f, {.fogEnd = 200, .fog = 1}), std::exp(-4.0f)) && near(Through(2400.0f, {.fogEnd = 600, .fog = 1}), std::exp(-4.0f)));
    assert(Through(100.0f, {.rain = 1}) > 0.4f && Through(500.0f, {.rain = 1}) < 0.02f);

    const Keys hold{.goggles = true};
    // Nothing carried: the key does nothing, held or tapped.
    Controls none;
    assert(Run(none, 0, 1.0f, hold) == Event::None && Run(none, 0, 0.1f) == Event::None && !none.down);

    // A tap brings the best pair down and another puts it up.
    const uint32_t two = Bit(Device::Gen1) | Bit(Device::ThermalHigh);
    Controls c;
    Run(c, two, 0.1f);
    Run(c, two, 0.1f, hold);
    assert(Run(c, two, 2.0f) == Event::FlipDown && c.wearing == Device::ThermalHigh && c.lowered == 1.0f);
    assert(c.mode == Mode::Thermal);
    // The hand gets there before they move, and is back where it was afterwards.
    assert(c.reach == 0.0f);
    Controls hand;
    Run(hand, two, 0.1f);
    Run(hand, two, 0.1f, hold);
    assert(Run(hand, two, 0.35f) == Event::None && hand.reach > 0.5f && hand.lowered == 0.0f);
    assert(Run(hand, two, 0.25f) == Event::FlipDown && hand.reach == 1.0f && hand.lowered > 0.0f);
    // Pressed again half way, they turn back with the hand still on them.
    Run(hand, two, 0.05f, hold);
    assert(Run(hand, two, 0.05f) == Event::FlipUp && hand.reach == 1.0f);
    // In slow motion the hand and the goggles take as much longer, and the key is held no longer for it.
    Controls slow;
    Run(slow, two, 0.1f);
    Run(slow, two, 0.1f, {.goggles = true, .pace = 0.5f});
    const Keys half{.pace = 0.5f};
    assert(Run(slow, two, 0.9f, half) == Event::None && slow.reach > 0.8f && slow.lowered == 0.0f);
    assert(Run(slow, two, 0.7f, half) == Event::FlipDown && slow.lowered > 0.3f && slow.lowered < 0.8f);
    Controls held;
    Run(held, two, 0.1f, half);
    assert(Run(held, two, 0.4f, {.goggles = true, .pace = 0.1f}) == Event::Open);
    // A reload is waited for, though not for ever; once the hand is on its way nothing holds it.
    Controls reloading;
    Run(reloading, two, 0.1f);
    Run(reloading, two, 0.1f, hold);
    Keys busy;
    busy.busy = true;
    assert(Run(reloading, two, 3.0f, busy) == Event::None && reloading.reach == 0.0f && reloading.down);
    assert(Run(reloading, two, 0.1f) == Event::None && reloading.reach > 0.0f);
    assert(Run(reloading, two, 0.6f, busy) == Event::FlipDown);
    Controls stuck;
    Run(stuck, two, 0.1f);
    Run(stuck, two, 0.1f, hold);
    assert(Run(stuck, two, 20.0f, busy) == Event::FlipDown && stuck.lowered == 1.0f);
    // So it is for a pair still in the bag, unless that is dropped meanwhile.
    Controls bagged;
    bagged.played = Controls::kSettled;
    Run(bagged, two, 0.1f, hold);
    assert(Run(bagged, two, 1.0f, busy) == Event::None && bagged.down && bagged.reach == 0.0f);
    Controls lost = bagged;
    assert(Run(bagged, two, 5.0f) == Event::FlipDown && bagged.lowered == 1.0f);
    assert(Run(lost, 0, 5.0f) == Event::None && lost.wearing == kNone && lost.reach == 0.0f && lost.lowered == 0.0f);
    // Four palettes and round again. The hand goes to the button first, and back.
    assert(Run(c, two, 0.4f, {.palette = 1}) == Event::None && c.palette == Palette::WhiteHot && c.reach > 0.7f && c.across == 1.0f);
    assert(Run(c, two, 1.2f) == Event::Palette && c.palette == Palette::BlackHot && c.reach < 1.0f && c.press == 0.0f);
    for (int i = 2; i <= 4; i++) {
        assert(Run(c, two, 2.0f, {.palette = 1}) == Event::Palette && static_cast<int>(c.palette) == i % 4 && c.reach == 0.0f);
    }
    // With Shift its brightness, on any pair, to a stop either way; which picture it is stays as it was, and another pair is as it comes.
    for (Device device = Device::Gen1; device != Device::Count; device = static_cast<Device>(static_cast<int>(device) + 1)) {
        Controls bright;
        Run(bright, Bit(device), 4.0f);
        Run(bright, Bit(device), 0.1f, {.goggles = true});
        Run(bright, Bit(device), 8.0f);
        const Mode mode = bright.mode;
        assert(bright.lowered == 1.0f && bright.gain == 1);
        for (const int gain : {2, 2, 1, 0, 0}) {
            const bool stop = gain == bright.gain;
            assert(Run(bright, Bit(device), 2.5f, {.palette = gain == 2 ? kBright : -kBright}) == (stop ? Event::None : Event::Palette));
            assert(bright.gain == gain && bright.mode == mode && bright.palette == Palette::WhiteHot && bright.reach == 0.0f);
        }
        // Without it one that has only the one picture stays as it is.
        const bool modes = (SpecOf(device).modes & Has(Mode::Thermal)) != 0;
        assert(Run(bright, Bit(device), 2.5f, {.palette = 1}) == (modes ? Event::Palette : Event::None) && bright.gain == 0);
    }
    // Hammered at for two seconds and let go of, it makes the press it is at and no other. However often: they do not add up.
    const Keys tap{.palette = 1, .holding = 1}, back{.palette = -1, .holding = -1};
    Controls spam = c;
    for (int i = 0; i < 20; i++) {
        Run(spam, two, 0.05f, tap);
        Run(spam, two, 0.05f);
    }
    const int made = spam.pressed[0];
    assert(made >= c.pressed[0] + 2 && made <= c.pressed[0] + 5);
    // Pressed again and again, as fast as such pressing is, the hand stays at the button from the first press to the last. Then it goes at once.
    for (const float apart : {0.1f, 0.25f, 0.35f, 0.45f}) {
        Controls often = c;
        Run(often, two, 1.0f, tap);
        for (float t = 0.0f; t < 4.0f; t += apart) {
            Run(often, two, 0.05f, tap);
            for (float rest = 0.05f; rest < apart; rest += 0.01f) {
                Run(often, two, 0.01f);
                assert(often.reach == 1.0f && often.across == 1.0f);
            }
        }
        Run(often, two, 0.8f);
        assert(often.press == 0.0f && often.reach < 1.0f);
        assert(Run(often, two, 1.0f) == Event::None && often.reach == 0.0f);
    }
    // After one press, or one held and let go of, it does not wait.
    for (const float kept : {0.05f, 1.3f}) {
        Controls once = c;
        Run(once, two, 0.01f, tap);
        Run(once, two, kept, {.holding = 1});
        for (int i = 0; i < 200 && (once.pressing || once.across < 1.0f); i++) {
            Run(once, two, 0.01f);
        }
        Run(once, two, 0.03f);
        assert(!once.pressing && once.reach < 1.0f);
    }
    Run(spam, two, 2.0f);
    assert(spam.pressed[0] <= made + 1 && !spam.pressing && spam.reach == 0.0f);
    // Held it goes on, and let go of before the next has changed the picture it stops there, the button back out.
    Controls on = c;
    Run(on, two, 1.3f, tap);
    assert(on.pressed[0] == c.pressed[0] + 2 && on.again && on.press > 0.0f && on.press < 0.5f && on.palette == Palette::RedHot);
    assert(Run(on, two, 2.0f) == Event::None && on.pressed[0] == c.pressed[0] + 2 && on.palette == Palette::RedHot && on.press == 0.0f && on.reach == 0.0f);
    // The other key goes back the same way, from the first to the last too, by the button for that.
    Controls round = c;
    for (const Palette palette : {Palette::Ironbow, Palette::RedHot, Palette::BlackHot, Palette::WhiteHot}) {
        assert(Run(round, two, 2.0f, {.palette = -1}) == Event::Palette && round.palette == palette && round.reach == 0.0f);
    }
    assert(round.pressed[kBack] == c.pressed[kBack] - 4 && round.pressed[kModes] == c.pressed[kModes]);
    // Held it goes on, back too; and what turns has no jump in it, a turn back being one forward backwards.
    for (const Device device : {c.wearing, Device::Fusion}) {
        Controls turned = c;
        if (device == Device::Fusion) {
            turned = {};
            Run(turned, Bit(device), 4.0f);
            Run(turned, Bit(device), 0.1f, {.goggles = true});
            Run(turned, Bit(device), 8.0f);
        }
        const auto at = [&](int part) { return static_cast<float>(turned.Seen(part).turns) + turned.Seen(part).press; };
        for (const Keys& keys : {back, tap, back}) {
            Run(turned, Bit(device), 0.01f, keys);
            for (float t = 0.0f, was[] = {at(kModes), at(kBack)}; t < 0.9f; t += 0.01f) {
                Run(turned, Bit(device), 0.01f, {.holding = keys.holding});
                assert(std::fabs(at(kModes) - was[0]) < 0.03f && std::fabs(at(kBack) - was[1]) < 0.03f);
                was[0] = at(kModes);
                was[1] = at(kBack);
            }
        }
        assert(turned.pressed[device == Device::Fusion ? kModes : kBack] < 0);
    }
    // One too many, and back at once: the press begun changes nothing any more, or is made and taken back.
    for (const float after : {0.05f, 0.55f, 0.65f, 0.75f, 0.85f, 0.95f}) {
        Controls sorry = c;
        Run(sorry, two, after, {.palette = 1});
        const bool changed = sorry.palette == Palette::BlackHot;
        assert(changed == (after > 0.69f));
        assert(Run(sorry, two, 3.0f, {.palette = -1}) == Event::Palette && sorry.reach == 0.0f && !sorry.pressing);
        assert(sorry.palette == (changed ? Palette::WhiteHot : Palette::Ironbow) && sorry.pressed[kModes] == c.pressed[kModes] + changed && sorry.pressed[kBack] == c.pressed[kBack] - 1);
    }
    // It waits for a reload as for the goggles.
    Run(c, two, 2.0f, {.palette = 1});
    Run(c, two, 2.0f, {.palette = 1});
    assert(Run(c, two, 3.0f, {.palette = 1, .busy = true}) == Event::None && c.reach == 0.0f && c.pressing);
    assert(Run(c, two, 2.0f) == Event::Palette && c.palette == Palette::Ironbow);
    assert(Run(c, two, 2.0f, {.palette = 1}) == Event::Palette && c.palette == Palette::WhiteHot);
    // Taken off meanwhile: the press begun is made, no other, and they swing up once the hand is back at the housing.
    Controls off = c;
    Run(off, two, 0.8f, tap);
    assert(off.press > 0.0f && off.pressing);
    Run(off, two, 0.02f, hold);
    assert(Run(off, two, 3.0f) == Event::FlipUp && off.lowered == 0.0f && off.palette == Palette::BlackHot && !off.pressing);
    // And if they are up it is no use pressing.
    assert(Run(off, two, 1.0f, {.palette = 1}) == Event::None && off.reach == 0.0f);

    // A menu: no key counts, what was held is let go of, and with the game paused nothing moves.
    Controls menu = c;
    Run(menu, two, 0.1f, hold);
    assert(Run(menu, two, 1.0f, {.playing = false}) == Event::None && menu.down && menu.lowered == 1.0f);
    assert(Run(menu, two, 0.5f, hold) == Event::Open && Run(menu, two, 0.1f, {.playing = false}) == Event::None && !menu.picking);
    Run(menu, two, 0.1f, hold);
    Run(menu, two, 0.8f);
    const float half_way = menu.lowered;
    assert(half_way > 0.0f && half_way < 1.0f);
    Run(menu, two, 1.0f, {.playing = false, .pace = 0.0f});
    assert(menu.lowered == half_way && Run(menu, two, 2.0f) == Event::None && menu.lowered == 0.0f);

    // Held: the picker, one step on, and the other pair is swapped in on release.
    assert(Run(c, two, 0.5f, hold) == Event::Open && c.picking && c.down);
    assert(c.Tick(0.01f, {.goggles = true, .step = 1}, two) == Event::Move && c.pick == Device::Gen1);
    assert(c.Tick(0.01f, {}, two) == Event::Choose && c.chosen == Device::Gen1);
    Run(c, two, 5.0f);
    assert(c.wearing == Device::Gen1 && c.lowered == 1.0f && c.mode == Mode::NightVision);
    // The wheel turned with the key just down opens it too, one on already, and what is then let go of is no tap.
    Controls quick = c;
    quick.Tick(0.01f, hold, two);
    assert(quick.Tick(0.01f, {.goggles = true, .step = -1}, two) == Event::Open && quick.picking && quick.pick == Device::ThermalHigh);
    assert(quick.Tick(0.01f, {}, two) == Event::Choose && quick.chosen == Device::ThermalHigh && quick.down);
    // Generation 1 has no thermal picture to step to.
    assert(Run(c, two, 1.0f, {.palette = 1}) == Event::None && c.reach == 0.0f);

    // Dropped off the head while picking.
    Run(c, two, 0.5f, hold);
    assert(c.Tick(0.01f, {.goggles = true, .drop = true}, two) == Event::Drop && c.pick == Device::Gen1);
    Run(c, Bit(Device::ThermalHigh), 0.05f, hold);
    assert(c.wearing != Device::Gen1 && c.lowered == 0.0f && c.pick == Device::ThermalHigh);

    // The fused pair: night vision, fused, then the thermal pictures, and back.
    Controls f;
    const uint32_t fusion = Bit(Device::Fusion);
    Run(f, fusion, 0.1f, hold);
    // The first one he gets is not on his head, but in the bag.
    assert(f.wearing == kNone);
    Run(f, fusion, 4.0f);
    assert(f.wearing == Device::Fusion && f.lowered == 1.0f && f.reach == 0.0f);
    // With none on the goggles' keys do nothing.
    Controls bare;
    assert(Run(bare, 0, 1.0f, {.palette = 1}) == Event::None && bare.reach == 0.0f);
    const Keys palette{.palette = 1};
    assert(f.mode == Mode::NightVision);
    Run(f, fusion, 1.5f, palette);
    assert(f.mode == Mode::Fusion);
    Run(f, fusion, 1.5f, palette);
    assert(f.mode == Mode::Thermal && f.palette == Palette::WhiteHot);
    for (int i = 0; i < 4; i++) {
        Run(f, fusion, 1.5f, palette);
    }
    assert(f.mode == Mode::NightVision);
    Run(f, fusion, 1.5f, {.palette = -1});
    assert(f.mode == Mode::Thermal && f.palette == Palette::Ironbow);
    for (int i = 0; i < 4; i++) {
        Run(f, fusion, 1.5f, {.palette = -1});
    }
    assert(f.mode == Mode::Fusion && f.palette == Palette::WhiteHot);
    std::puts("logic: ok");
}
