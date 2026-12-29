// What the player carries: bought from the arms dealer, picked up, dropped, saved with the game.
#pragma once

#include "devices.h"

namespace NightVision::Gear {

bool Install();
// Everything here is the game thread's. Tick once a frame: settles purchases and what Inventory Overhaul dropped.
void Tick();
void Unload();
// Bits by Device; every one with `unlock all` on.
uint32_t Carried();
bool Owns(Module module);
// Puts it on the ground at the player's feet, where it can be picked up again.
bool Drop(Device device);
// The debug setting. Nothing it unlocks is saved.
void SetUnlockAll(bool on);

}
