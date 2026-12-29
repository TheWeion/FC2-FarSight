// The keys, with no engine in it: a tap flips, a hold opens the picker. Tested by tests/logic.cpp.
#pragma once

#include "devices.h"

namespace NightVision {

struct Keys {
    bool goggles = false; // held down now
    bool palette = false; // went down this frame
    bool drop = false;    // went down this frame
    int step = 0;         // the wheel, or an arrow: -1, 0, 1
};

struct Controls {
    static constexpr float kHold = 0.35f;     // seconds that make a press a hold
    static constexpr float kFlip = 0.55f;     // seconds to swing the goggles down or up

    Device chosen = kNone;   // what the goggle key flips
    Device wearing = kNone;  // on the head, up or down
    bool down = false;       // where they are going
    float lowered = 0.0f;    // 0 up, 1 before the eyes
    bool picking = false;
    Device pick = kNone;     // under the cursor while picking
    Mode mode = Mode::NightVision;
    Palette palette = Palette::WhiteHot;
    float held = 0.0f;
    bool was = false;

    enum class Event : uint8_t { None, FlipDown, FlipUp, Open, Move, Choose, Palette, Drop };
    // One frame. Drop is only asked for, with `pick`: Gear does it, and `carried` tells the next frame.
    Event Tick(float seconds, const Keys& keys, uint32_t carried);
};

}
