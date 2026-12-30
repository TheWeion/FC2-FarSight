# On the head, and the hand that reaches for them

## The hands

`src/controls.cpp` first brings the hand to the goggles (0.5 s), then swings them (0.55 s), then lets the hand go back. Pressed
again on the way, they turn back with the hand still on them.

`src/arm.cpp` hooks the two functions that pose a skeleton, `0x003322C0` and the job `0x0064EC50`. Once the player's is posed, both
arms are turned (`src/arm_pose.h`), and before it is posed again each bone that still is as it was left gets its own pose back, so
neither the game nor Aiming Overhaul, which turns the same bones in the same place, builds on it.

- **The left hand** drops out from under the gun, comes up from the outside with its fingers opening, closes them on the housing,
  and follows it round the hinge. Two limbs, the elbow kept down and out, the wrist's twist spread along the forearm.
- **The right hand** lowers the gun, muzzle down, and the gun goes with it because it hangs from that hand.
- **Paper**, which is the map and Inventory Overhaul's notebook, hangs from the left hand. While that is away the right one carries it:
  `0x005530F0`, which places what hangs from a bone, is hooked, and the paper is put where the right hand has it. It sags a little.

While the hands are at it nothing else can be done with them. `input.cpp` swallows the signals of firing, sights, reloading,
changing, throwing, healing, using and sprinting, `CWeaponState::CanFire` (`0x0012EC50`) says no, and the sights are let go of. The other
way round, a reload, a change of weapon, a throw, a blow, a shot or a syringe is let finish first, for 10 s at most.

In a vehicle, or with another gadget out, the arms stay with the game and the goggles move by themselves.

## The goggles

`src/worn.cpp` makes two entities of the layer's, `NightVision.Worn_<model>_band` and `_optic`, and binds them to the bone `Head`, once
the player is seen from outside (`0x80` in the pawn's effective flags is his own view). In his own view they are hidden. The
housing turns about its hinge as the goggles are lowered; the hinges are in `src/worn_data.h`, which `art/` writes.

The models fit one head, and each of the nine playable characters' brows is up to 16 mm from it: `kWearers` has the shifts, found by the
player's model. Another body gets none, and `fcse.log` says so.

`src/attachment.cpp` is what makes, binds and hides an entity, for these and for the scope modules, and leaves it out of saves.

## Not known without the game

- Whether the hands' way suits every weapon's pose: it was drawn with an AK-47, the notebook and the map.
- Whether any state the hands wait for lasts longer than it should.
- Whether the harness stays put as the head moves: it was fitted in the rest pose.
