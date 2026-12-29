// The keys, read with the game in front, and the wheel, taken from the weapons while the picker is open.
#pragma once

#include "controls.h"

namespace NightVision::Input {

bool Install();
void SetKeys(int goggles, int palette, int drop);
// Once a frame. `picking` keeps the wheel and the number keys from changing weapons.
Keys Read(bool picking);

}
