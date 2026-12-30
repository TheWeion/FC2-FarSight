// The player's arms, over whatever the game animates: the left hand reaches up, swings the goggles down or up or works their
// button or knob, while the right one lowers the gun, or holds on to the notebook, the map, a wheel or a mounted gun. Or it goes
// to the button or knob of what is on the gun, which the right one holds as it is, down the sights too.
#pragma once

#include "scope.h"

namespace NightVision::Arm {

bool Install();
// Once a frame on the game thread.
void Update(const Controls& controls, const SightControls& sight, const Scope::Mount& mount);
// Whether he has a gun in both hands and no more, so that one can go to what is on it.
bool HasGun();
// Whether the hands are at something that has to end first: a reload, a syringe, a throw, a blow, another gun, a shot, a car's door.
bool Busy();
// Whether they are at the goggles or at what is on the gun, so that nothing else can be done with them.
bool Reaching();
void Unload();

}
