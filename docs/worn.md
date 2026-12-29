# On the head, and the hand that reaches for them

## The hand

`src/controls.cpp` first brings the hand to the goggles (0.38 s), then swings them (0.55 s), then lets the hand go back. Pressed
again on the way, they turn back with the hand still on them.

`src/arm.cpp` hooks the two functions that pose a skeleton, `0x003322C0` and the job `0x0064EC50`. Once the player's is posed, its
left arm is bent so that the wrist is at the housing's side (`src/arm_pose.h`: two limbs, the elbow kept down and out, the wrist's
twist spread along the forearm). Before it is posed again, each bone that still is as it was left gets its own pose back, so
neither the game nor Aiming Overhaul, which turns the same bones in the same place, builds on it.

The left arm, because the gun hangs from the right hand. The full body and the first-person arms are posed as one skeleton, so
it is seen from outside too. The arm stays with the game in a vehicle, with a map or another gadget out and while healing; the goggles
then move by themselves.

## The goggles

`src/worn.cpp` makes two entities of the layer's, `NightVision.Worn_<model>_band` and `_optic`, and binds them to the bone `Head`, once
the player is seen from outside (`0x80` in the pawn's effective flags is his own view). In his own view they are hidden. The
housing turns about its hinge as the goggles are lowered; the hinges are in `src/worn_data.h`, which `art/` writes.

The models fit one head, and each of the nine playable characters' brows is up to 16 mm from it: `kWearers` has the shifts, found by the
player's model. Another body gets none, and `fcse.log` says so.

`src/attachment.cpp` is what makes, binds and hides an entity, for these and for the scope modules, and leaves it out of saves.

## Not known without the game

- Whether the hand's place at the brow suits every weapon's pose.
- Whether the harness stays put as the head moves: it was fitted in the rest pose.
