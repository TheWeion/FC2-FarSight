// What the player carries: bought from the arms dealer, picked up, dropped, saved with the game.
#pragma once

#include "devices.h"

namespace NightVision::Gear {

// `crate` is whether what is bought can wait in the armoury (crate.h).
bool Install(bool crate);
// Everything here is the game thread's. Tick once a frame: settles purchases and what Inventory Overhaul dropped.
void Tick();
void Unload();
// Bits by Device; every one with `unlock all` on.
uint32_t Carried();
// Bought and not yet picked up.
uint32_t Waiting();
bool Owns(Module module);
// Puts it on the ground at the player's feet, where it can be picked up again.
bool Drop(Device device);
// The pair the game's hand is over, which it would pick up now; kNone for anything else.
Device Aimed();
// The debug setting. Nothing it unlocks is saved.
void SetUnlockAll(bool on);

}
