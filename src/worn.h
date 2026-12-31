// The goggles on the player's own head, for whoever sees him from outside: the harness, the housing on its hinge, and on that the
// button or knob he works; which he himself sees beside his picture, on a piece of the housing, while his hand is at it.
#pragma once

#include "arm_pose.h"
#include "controls.h"

#include <array>

namespace NightVision::Worn {

bool Install();
// Once a frame on the game thread.
void Update(const Controls& controls);
// How far his hand is over to a button or knob he sees, 0 to 1.
float Working();
// How wide his arms are drawn, as Stretched has it.
float Wide();
// What binds that piece, and the button or knob on it, to his view.
std::array<const uint8_t*, 8> OwnBindings();
// The place between the player's eyes in his Head bone's space, and the housing from there; false until his body is loaded.
bool Eyes(const uint8_t* pawn, Device device, float (&eyes)[16], ArmPose::Housing& housing);
void Unload();

}
