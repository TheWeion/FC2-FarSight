// The picture through the goggles or a scope's module, and the picker.
#pragma once

#include "controls.h"

struct IDirect3DDevice9;

namespace NightVision::Screen {

// A scope's lens on the screen, in pixels of the back buffer; radius 0 for none.
struct Lens {
    Module module = Module::None;
    float x = 0, y = 0, radius = 0;
};

struct Look {
    Device device = kNone;
    float lowered = 0;
    Mode mode = Mode::NightVision;
    Palette palette = Palette::WhiteHot;
    bool picking = false;
    Device pick = kNone;
    uint32_t carried = 0;
    Lens lens;
    float seconds = 0; // since the game started, for noise and the thermal frame rate
};

// Hooks the frame: the one place that owns EndScene and the device's reset. It calls Heat and Goggles.
bool Install();
// From the game thread; the render thread draws the last one given.
void Set(const Look& look);

}
