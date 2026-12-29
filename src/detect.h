// Soldiers seeing the goggles: an infrared lamp, or the eyepieces' glow on the face. Thermal gives off nothing.
#pragma once

#include "devices.h"

namespace NightVision::Detect {

bool Install();
// Once a frame on the game thread; an all-zero emission, or off, tells no one.
void Update(const Emission& emission);
void Unload();

}
