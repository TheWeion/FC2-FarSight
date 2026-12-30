// The keys, read with the game in front, and the wheel, taken from all else while the goggles' key is down.
#pragma once

#include "controls.h"

namespace NightVision::Input {

bool Install();
// The last two are for what is on the gun.
void SetKeys(int goggles, int next, int previous, int drop, int sightNext, int sightPrevious);
// Once a frame. While the goggles' key is down the wheel and the number keys do nothing else, and `reaching` keeps every key that
// needs a hand from doing anything. At a menu, a message or the shop's computer none is read.
Keys Read(bool picking, bool reaching);
// Weapon Customization's selector, for which the gun is held up, is closed before the next signal.
void CloseSelector();

}
