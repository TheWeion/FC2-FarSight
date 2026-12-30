// The player's arms, over whatever the game animates: the left hand reaches up and swings the goggles down or up while the right
// one lowers the gun, or holds on to the notebook or map.
#pragma once

namespace NightVision::Arm {

bool Install();
// Once a frame on the game thread: how far the hand has got to the goggles, and how far they are lowered.
void Update(float reach, float lowered);
// Whether the hands are at something that has to end first: a reload, a syringe, a throw, a blow, another gun, a shot.
bool Busy();
// Whether they are at the goggles, so that nothing else can be done with them.
bool Reaching();
void Unload();

}
