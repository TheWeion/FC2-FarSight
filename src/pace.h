// How fast the player's own time runs, which a bullet time slows less than the world's: the goggles' swing and their sounds
// go by it too.
#pragma once

namespace NightVision::Pace {

bool Install();
// Whether the game stands still, as at a menu or a message.
bool Paused();
// Once a frame on the game thread: 1 at the usual speed, 0 while it is paused.
float Now();

}
