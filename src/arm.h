// The player's left arm, which reaches up and swings the goggles down or up: over whatever the game animates.
#pragma once

namespace NightVision::Arm {

bool Install();
// Once a frame on the game thread: how far the hand has got to the goggles, and how far they are lowered.
void Update(float reach, float lowered);
void Unload();

}
