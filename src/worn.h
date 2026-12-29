// The goggles on the player's own head, for whoever sees him from outside: the harness, and the housing on its hinge.
#pragma once

#include "devices.h"

namespace NightVision::Worn {

bool Install();
// Once a frame on the game thread: what is on the head, kNone for nothing, and how far it is lowered.
void Update(Device wearing, float lowered);
void Unload();

}
