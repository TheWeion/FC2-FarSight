// The night vision and thermal modules for a magnifying scope, with Aiming Overhaul and Weapon Customization.
#pragma once

#include "screen.h"

namespace NightVision::Scope {

// Whether both mods are there; without them there are no modules.
bool Install();
// Once a frame on the game thread. `pressed` is the module key while Weapon Customization's selector is open.
void Tick();
void Unload();
// The lens to draw through, radius 0 unless a fitted gun is aimed.
Screen::Lens Lens();

}
