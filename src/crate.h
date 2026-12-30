// What was bought waits in the armoury: an open weapon crate with the pairs in it, near whichever armoury the player is.
#pragma once

#include "devices.h"

namespace NightVision::Crate {

bool Install();
// Once a frame, game thread: the player's entity or null, and the pairs still to be picked up, bits by Device.
void Update(const uint8_t* player, uint32_t waiting);
// As the world, which frees them, unloads.
void Unload();

}
