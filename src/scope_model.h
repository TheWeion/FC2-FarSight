// The module seen on the gun: a model of the layer's, put on the gun's own while it is in the player's hands.
#pragma once

#include "devices.h"

#include <cstdint>

namespace NightVision::Scope {

bool InstallModel();
// Once a frame on the game thread: `module` on the entity `gun`, its back at `at` in the gun's model space,
// metres. None, or a null gun, takes it off.
void ShowModel(uint8_t* gun, Module module, const float (&at)[3]);
// Lets go of it as the world, which frees it, unloads.
void ForgetModel();

}
