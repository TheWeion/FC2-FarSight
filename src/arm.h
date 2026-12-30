// The player's arms, over whatever the game animates: the left hand reaches up, swings the goggles down or up or works their
// button or knob, while the right one lowers the gun, or holds on to the notebook, the map, a wheel or a mounted gun.
#pragma once

#include "controls.h"

namespace NightVision::Arm {

bool Install();
// Once a frame on the game thread.
void Update(const Controls& controls);
// Whether the hands are at something that has to end first: a reload, a syringe, a throw, a blow, another gun, a shot, a car's door.
bool Busy();
// Whether they are at the goggles, so that nothing else can be done with them.
bool Reaching();
void Unload();

}
