// The keys, with no engine in it: a tap flips, a hold opens the picker, two others work the mode's button or knob either way.
// Tested by tests/logic.cpp.
#pragma once

#include "devices.h"

namespace NightVision {

struct Keys {
    bool goggles = false; // held down now
    int palette = 0;      // which of the mode keys went down this frame: -1 the previous, 1 the next
    int holding = 0;      // which of them is held down now
    bool drop = false;    // went down this frame
    int step = 0;         // the wheel: -1, 0, 1
    bool sight = false;   // a thermal module or sight is on the gun
    bool busy = false;    // the hands are at something the goggles wait for, or are being called off it
    bool playing = true;  // no menu, message or computer has the keys
    float pace = 1.0f;    // how fast the player's own time runs, which the hand and the goggles move by
};

struct Controls {
    static constexpr float kHold = 0.35f;     // seconds that make a press a hold
    static constexpr float kReach = 0.50f;    // seconds for the hand to get to them, and back; what else they take is each pair's own, in handling.h
    static constexpr float kRummage = 0.25f;  // seconds in the bag, in which the next pair's models load too
    static constexpr float kSettled = 3.0f;   // seconds into a loaded game before what he has is no longer on his head already
    static constexpr float kMostWait = 10.0f; // seconds it lets the hands finish what they are at
    static constexpr float kAcross = 0.22f;   // seconds between the housing and the mode's button or knob
    static constexpr float kPress = 0.36f;    // seconds to press or turn it once
    static constexpr float kStay = 0.5f;      // seconds from a key going down in which the hand waits there for the next one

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
    bool pressing = false;   // the mode's button is to be pressed, or its knob turned
    bool again = false;      // not by a press of the key, but because that is still held
    float press = 0.0f;      // how far it has got
    int way = 1;             // to which picture: -1 the previous, 1 the next
    int next = 1;            // and that of the one after it, by the key pressed last
    float stay = 0.0f;       // what is left of those seconds
    int pressed = 0;         // how many there have been, those back taken off, for where the knob has got to
    float across = 0.0f;     // 0 the hand is for the housing, 1 for the mode's button or knob
    float held = 0.0f;
    bool was = false;

    enum class Event : uint8_t { None, FlipDown, FlipUp, TakeOff, PutOn, Open, Move, Choose, Palette, Drop };
    // One frame. Drop is only asked for, with `pick`: Gear does it, and `carried` tells the next frame.
    Event Tick(float seconds, const Keys& keys, uint32_t carried);

    // The knob, and the hand at it, seen turning: one back is one forward played backwards.
    struct Shown {
        int turns;
        float press;
    };
    Shown Seen() const { return way < 0 && press > 0.0f ? Shown{pressed - 1, 1.0f - press} : Shown{pressed, press}; }

private:
    void Wear(Device device, float from);
};

}
