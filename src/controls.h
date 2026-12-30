// The keys, with no engine in it: a tap flips, a hold opens the picker, two others work the mode's button or knob either way, and two
// more that of the module or sight on the gun. With Shift those four turn the brightness instead.
// Tested by tests/logic.cpp.
#pragma once

#include "devices.h"

namespace NightVision {

struct Keys {
    bool goggles = false; // held down now
    int palette = 0;      // which of the mode keys went down this frame: -1 the previous, 1 the next, and either times kBright with Shift
    int holding = 0;      // which of them is held down now
    bool drop = false;    // went down this frame
    int step = 0;         // the wheel: -1, 0, 1
    Module sight = Module::None; // what is on the gun in his hands
    int sightMode = 0;    // of its own two keys which went down this frame, as `palette`
    int sightHolding = 0; // and which is held down
    bool busy = false;    // the hands are at something the goggles wait for, or are being called off it
    bool playing = true;  // no menu, message or computer has the keys
    float pace = 1.0f;    // how fast the player's own time runs, which the hand and the goggles move by
};

// What a way is multiplied by when it is not to another mode but to a darker or a brighter picture.
constexpr int kBright = 2;
constexpr bool IsBrightness(int way) { return way == kBright || way == -kBright; }
// What works it on each: a tube has one knob and no modes, thermal goggles have another knob for more and less or two keys, and two
// buttons or one knob for the modes, and what is on a gun two keys.
constexpr int PartOf(Device device, int way) {
    if (!IsBrightness(way)) {
        return way < 0 && (device == Device::ThermalLow || device == Device::ThermalHigh) ? kBack : kModes;
    }
    return device == kNone || (SpecOf(device).modes & Has(Mode::Thermal)) == 0 ? kModes : way > 0 || device != Device::ThermalHigh ? kUp : kDown;
}
constexpr int PartOf(Module module, int way) { return !IsBrightness(way) || module == Module::NightVision ? kModes : way > 0 ? kUp : kDown; }

// A button pressed or a knob turned with the hand at it, and again while its key is held.
struct Turning {
    static constexpr int kGains = 3;
    static constexpr float kPress = 0.36f;    // seconds to press or turn it once
    static constexpr float kStay = 0.5f;      // seconds from a key going down in which the hand waits there for the next one
    static constexpr float kSlide = 0.16f;    // and to slide a finger from one key to another

    bool pressing = false;   // it is to be pressed or turned
    bool again = false;      // not by a press of the key, but because that is still held
    float press = 0.0f;      // how far it has got
    int way = 1;             // to which picture, as Keys has it
    int next = 1;            // and that of the one after it, by the key pressed last
    float stay = 0.0f;       // what is left of those seconds
    int part = kModes;       // the one the hand is at
    int from = kModes;       // the key it was at before, and how far it is on its way from there
    float slid = 1.0f;
    int pressed[kParts] = {}; // how many there have been of each, those back taken off, for where a knob has got to
    int gain = 1;            // the brightness: 0 low, 1 as it comes, 2 high

    // Whether there is anything that way, for what has several modes or not: the brightness has a stop at either end.
    bool Can(int to, bool modes) const { return IsBrightness(to) ? gain + to / kBright >= 0 && gain + to / kBright < kGains : modes; }
    // Never more than the one: presses kept for later would go on once the key is let go of. But the other key is heeded.
    void Ask(int to);
    // `moved` seconds of it, with `holding` which key is still down. True as the picture changes, to the one that `way` says.
    bool Work(float moved, int holding, bool modes);
    bool Wanted() const { return pressing || stay > 0.0f; }

    // Each, and the hand at it, seen turning: one back is one forward played backwards.
    struct Shown {
        int turns;
        float press;
    };
    Shown Seen(int which) const {
        const float at = which == part ? press : 0.0f;
        return way < 0 && at > 0.0f ? Shown{pressed[which] - 1, 1.0f - at} : Shown{pressed[which], at};
    }
};

struct Controls : Turning {
    static constexpr float kHold = 0.35f;     // seconds that make a press a hold
    static constexpr float kReach = 0.50f;    // seconds for the hand to get to them, and back; what else they take is each pair's own, in handling.h
    static constexpr float kRummage = 0.25f;  // seconds in the bag, in which the next pair's models load too
    static constexpr float kSettled = 3.0f;   // seconds into a loaded game before what he has is no longer on his head already
    static constexpr float kMostWait = 10.0f; // seconds it lets the hands finish what they are at
    static constexpr float kAcross = 0.22f;   // seconds between the housing and the mode's button or knob

    Device chosen = kNone;   // what the goggle key flips
    Device wearing = kNone;  // on the head, up or down
    bool down = false;       // where they are going
    float stow = 0.0f;       // 0 on the head, 1 at the bag, more with the hand in it
    float latched = 0.0f;    // how far their catch has been worked
    float seated = 1.0f;     // how far they have been set before the eyes since they came down
    float played = 0.0f;     // seconds since the game was loaded, or the first few of them
    float lowered = 0.0f;    // 0 up, 1 before the eyes
    float reach = 0.0f;      // 0 the hand is where it was, 1 on the goggles, which only then move
    float waited = 0.0f;     // seconds the hand has been kept from starting
    bool picking = false;
    Device pick = kNone;     // under the cursor while picking
    Mode mode = Mode::NightVision;
    Palette palette = Palette::WhiteHot;
    float going = -1.0f;     // where the last swing went, below 0 before the hand has made one
    float across = 0.0f;     // 0 the hand is for the housing, 1 for the mode's button or knob
    float held = 0.0f;
    bool was = false;

    enum class Event : uint8_t { None, FlipDown, FlipUp, TakeOff, PutOn, Open, Move, Choose, Palette, Drop };
    // One frame. Drop is only asked for, with `pick`: Gear does it, and `carried` tells the next frame.
    Event Tick(float seconds, const Keys& keys, uint32_t carried);

private:
    void Wear(Device device, float from);
};

// The module or thermal sight on the gun, whose own button or knob the hand goes to off the gun. A thermal one has white hot and black
// hot, a tube no modes.
struct SightControls : Turning {
    static constexpr float kReach = 0.4f; // seconds for the hand to get there, and back

    float reach = 0.0f, waited = 0.0f; // as Controls has them
    Palette palette = Palette::WhiteHot;

    // One frame. True as the picture changes.
    bool Tick(float seconds, const Keys& keys);
};

}
