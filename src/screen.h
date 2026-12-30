// The picture through the goggles or a scope's module, and the picker.
#pragma once

#include "controls.h"

struct IDirect3DDevice9;

namespace NightVision::Screen {

// A scope's lens on the screen, in pixels of the back buffer, and where in the magnified picture its middle looks; radius 0
// for none.
struct Lens {
    Module module = Module::None;
    float x = 0, y = 0, radius = 0;
    float lookX = 0, lookY = 0;
};

struct Look {
    Device device = kNone;
    float lowered = 0;
    Mode mode = Mode::NightVision;
    Palette palette = Palette::WhiteHot;
    bool picking = false;
    Device pick = kNone;
    uint32_t carried = 0;
    float seconds = 0; // since the game started, for noise and the thermal frame rate
    const char* dropKey = "Backspace"; // its name, for the picker's hint
    float on = 0; // seconds since the worn pair was switched on, 0 while off
    Device aimed = kNone; // the pair on the ground or in the crate that the game would pick up now
    float working = 0; // how far the wearer's hand is over to the button or knob he sees beside the picture
    bool distant = false; // and whether that is held further off than on foot, and so smaller
    Palette sightPalette = Palette::WhiteHot; // of a thermal module or sight on the gun
    int sightGain = 1, gain = 1; // how bright that is turned, and the goggles
    int part = kModes;           // which of the buttons and knobs that hand is at
};

// How far down the housing's tilt switch turns the pair on, and off again on the way up: as it comes into view.
inline constexpr float kSwitch = 0.2f;

// Whether a thermal core's shutter is down, `on` seconds after it was switched on: it is heard, and evens out the picture's
// columns. Twice as it settles, then every 45 s. A real one freezes the picture too, which in play is taken for a fault.
constexpr bool ShutterClosed(float on) {
    const float at = on < 10.0f ? on - (on < 5.0f ? 1.5f : 6.0f)
                                : on - 45.0f * static_cast<float>(static_cast<int>(on / 45.0f));
    return on >= 1.5f && at >= 0.0f && at < 0.45f;
}

// Hooks the frame: the one place that owns EndScene and the device's reset. It calls Heat and Goggles.
bool Install();
// From the game thread; the render thread draws the last one given.
void Set(const Look& look);
// A rectangle Bullet Time is about to draw, by the render thread: true when it is not to, as goggles would hide it and it is
// shown with them instead.
bool KeepSlowMotion(IDirect3DDevice9* device, const float (&corners)[4][6]);

}
