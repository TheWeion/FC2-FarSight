// The night vision and thermal modules for a magnifying scope and the thermal sights in a holographic one's place, with Aiming Overhaul and Weapon Customization.
#pragma once

#include "screen.h"

namespace NightVision::Scope {

// Whether both mods are there; without them there are no modules.
bool Install();
// Once a frame on the game thread. `pressed` is the module key while Weapon Customization's selector is open.
void Tick();
void Unload();
// The lens to look through, radius 0 unless a scope is aimed; its module is None where none is fitted.
Screen::Lens Lens();
// Whether the gun in hand has a thermal sight on, and whether it has that or a thermal module.
bool ThermalSight();
bool ThermalOnGun();
// Whether Weapon Customization's selector is open, for which the gun is held up.
bool Selecting();
// Whether a thermal sight shows how worn its gun is.
void SetWears(bool on);

}
