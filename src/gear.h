// What the player carries: bought from the arms dealer, picked up, dropped, saved with the game.
#pragma once

#include "devices.h"

namespace NightVision::Gear {

// `crate` is whether what is bought can wait in the armoury (crate.h).
bool Install(bool crate);
// Everything here is the game thread's. Tick once a frame: settles purchases and what Inventory Overhaul dropped. `modules` is whether the
// scope modules can be used (Scope::Ready).
void Tick(bool modules);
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
// The debug setting. Nothing of ours that it unlocks is saved; Weapon Customization's optics, which our sights and modules go on, are lent
// and given back once it is off.
void SetUnlockAll(bool on);

}
