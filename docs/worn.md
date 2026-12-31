# On the head, and the hand that reaches for them

## The hands

`src/controls.cpp` first brings the hand to the goggles (0.5 s), then swings them, then lets the hand go back. Pressed again on the
way, they turn back with the hand still on them.

How each pair is handled is in `src/handling.h`, one entry for each, and `tools/make_sounds.py` takes the seconds from there too. They are
estimates (e) after how the real ones are built:

| Pair | Catch | Swing | Set before the eyes | To or from the bag |
|---|---|---|---|---|
| PNV-57E | - | 0.80 s, falling at the end: the whole hand is round it | a ring turned to focus, 0.40 s | 0.80 s |
| AN/PVS-5 | - | 0.68 s, drawn down the brow from beneath | pressed to the face, 0.34 s | 0.75 s |
| AN/PVS-7D | a finger on the mount, 0.22 s | 0.56 s | - | 0.60 s |
| AN/PVS-15 | the lever pinched, 0.16 s | 0.42 s | the left tube moved over to the eye, 0.36 s | 0.60 s |
| X200xp | - | 0.34 s, flicked with the fingers' ends | - | 0.45 s |
| Renegade-320 | - | 0.66 s, stiff, in two pushes | slid back to the eye, 0.30 s | 0.50 s |
| AN/PSQ-20 | a lever, 0.18 s | 0.50 s, the hand coming across | its ring turned to focus, 0.44 s | 0.60 s |

Another pair chosen, the first swings up, comes off the head and goes into a bag at the left hip; after 0.25 s in there the next comes out,
goes on and swings down (`stow` in `Controls`, `ToBag` in `src/arm_pose.h`). So does the first pair after one was dropped or bought. A save
does not tell which pair was on, so for three seconds after it is loaded the best one is simply on his head, up. Pressed again on the way, a
pair in the hand goes on the head and stays up; with the hand still in the bag, it comes back empty.

`]`, the next mode's key, and `[`, the previous one's, bring the hand up the same way, then over to what changes the picture (0.22 s), and works it (0.36 s): a rubber button on top of
the X200xp and the Renegade-320, one for each way, a knob on the others, as `ControlOf` in `src/devices.h` has them and `art/devices.py`
models them. The picture changes half way through. Held, it goes on; let go of, it stops, and presses
made while the hand is busy are not kept for later, but for one of the other key: that stops a change just begun, or takes it back once it
is made. The hand waits there for 0.5 s from the last press (`kStay`), so pressing again and again does not send it back and forth, and
after a single press it goes at once. The finger waits 7 mm straight off its button (`kOffKey`) and goes straight in, as bent on its own it swept
over the one beside it. The button goes in 2 mm under it, and the knob goes round by one of its ten grips with the
hand and stays there. Back is the same turn backwards (`Turning::Seen`). What is on the gun is worked in the same way by `.` and `,`: see
[scope.md](scope.md).

With Shift the same keys turn the brightness, on every pair, which is `kBright` times a way in `Keys`. The three with thermal have a button
or knob of its own for that, `kUp` in `src/devices.h`, and the Renegade-320 another for less, `kDown`; the tubes have one knob and no modes (`PartOf` in `src/controls.h`). From one button
to the next the finger slides (`kSlide`); to or from a knob the hand goes by the housing (0.44 s), as they may be on either side of it. Shift counts as
it was when the key went down, so letting go of it first does not turn a held key into the other thing. Shift is the game's sprint too: a run
it has begun goes on meanwhile, and one is not begun while the hand is away.

The hand turns about what it touches until the wrist is bent by no more than 26 degrees (`kWristBends`); going
round with a knob adds up to 13 for a moment. At 70, as it was, the skin was
dragged up to 33 mm through what is worn on the wrist, as Wristwatch's watch is; now by 12 at most, where the game's own poses have 9. That
watch hangs from the last but one of the forearm's twist bones, so those are turned by the shares the game gives them.

`src/arm.cpp` hooks the two functions that pose a skeleton, `0x003322C0` and the job `0x0064EC50`. Once the player's is posed, both
arms are turned (`src/arm_pose.h`), and before it is posed again each bone that still is as it was left gets its own pose back, so
neither the game nor Aiming Overhaul, which turns the same bones in the same place, builds on it.

- **The left hand** drops out from under the gun, comes up from the outside with its fingers opening, closes them on the housing,
  and follows it round the hinge. Two limbs, the elbow kept down and out, the wrist's twist spread along the forearm.
- **The right hand** lowers the gun, muzzle down, and the gun goes with it because it hangs from that hand.
- **At the button** a finger comes over the top of the housing; **the knob** is taken by its rim
  between thumb and finger, with the hand off to the side of it (`kPinch`), and turned. On the way over
  to it the hand swings 8 cm round the housing (`kRound`) and comes to it from outside; straight across it went through the housing.
- **Where the goggles are** depends on who looks. Seen by others, the hand goes to the housing on his head: from the `Head` bone, by
  the hinge and the left side of that very pair (`src/worn_data.h`), and to its real button or knob. In his own view it goes by the
  `Camera` bone, and works a few centimetres aside of the real place, out of the picture (`own` in `ControlOf`). Aiming Overhaul moves
  what hangs from that bone with the gun, as after a sprint, so `0x005530F0` puts that piece back where the camera itself was put.
- **The elbow** has a bone of its own, `L Elbow`, which carries the sleeve about the joint and hangs from the pelvis. It is put at the
  bent elbow with half of the bend, as the game's own rule for it has it. Left behind, it drew the sleeve out into a spike.
- **Paper**, which is the map and Inventory Overhaul's notebook, hangs from the left hand. While that is away the right one carries it:
  `0x005530F0`, which places what hangs from a bone, is hooked, and the paper is put where the right hand has it. It sags a little.

While the hands are at it nothing else can be done with them. `input.cpp` swallows the signals of firing, sights, reloading,
changing, throwing, healing, using, planting a mortar, sprinting, the watch, looking the gun over, and leaving or changing a seat, `CWeaponState::CanFire` (`0x0012EC50`) says no, and the sights are let go of. The other
way round, a reload, a change of weapon, a throw, a blow, a shot or a syringe is let finish first, for 10 s at most.

Looking the gun over is not waited for but ended. The game's own begins when he has stood idle (the group `IdleCycleBreaker`): it is sent
`abort`, as Aiming Overhaul does, and its countdown is kept from running out. Weapon Customization's selector holds the gun up and says so
on `AimingOverhaul.Inspect`: it is sent a change of weapon, at which it closes and which it keeps from the game.

While N is down the wheel is the picker's alone. All its signals, `cycleweapon`, `notebook_wheel`, `camera_acceleration` and
`ds_wheel`, are taken where the game's listener begins, before any other mod's hook that was there already.

In a vehicle, as driver, passenger or gunner, the left hand does the same and the right one stays on the wheel or the gun. But a button or
knob on his right is worked by the right hand there, with the left one back on its grip (`ArmPose::ToRight`): the right arm is posed as a
left one in a mirror, which its bones allow, as each is its counterpart's image but for the third axis. The map hangs
from the view there, not from a hand. Getting in, out and across is let finish first. A mounted gun on land is the same, told by its map of the
keys, `using_mounted_weapon`, and so is a mortar while it is planted, told by the group `PlantNoJump`. That one hangs from the right hand, so it is put
where the game's own pose has that; planting it, loading and firing are let finish first, and letting go of it is never held back. With another gadget out, such as the phone, the
arms stay with the game and the goggles move by themselves.

## When the keys count

Only while the game's own keys are those of playing. The engine keeps a stack of key maps and compares the name of the top one before it
lays another over it; the pause menu and the shop's computer lay `pausemenu`, a message `showconsole`. `input.cpp` reads the same name and
goes on only for the maps of `kPlay`. In any other, in the main menu and while the game is paused, no key counts and nothing moves. The log
names each map it stopped for, once: `the goggles' keys rest while the game's keys are map`.

## The goggles

`src/worn.cpp` makes two entities of the layer's, `NightVision.Worn_<model>_band` and `_optic`, and binds them to the bone `Head`, once
the player is seen from outside (`0x80` in the pawn's effective flags is his own view). In his own view they are hidden. Each pair
has a third, `_switch`, its button or knob, and those with thermal a fourth, `_dial`, for the brightness, the Renegade-320 a fifth, `_dim`, and it and the X200xp one for the mode before, `_prev`. He sees them himself too, on
`_mount`, a piece of the housing, all bound to the bone `Camera` and turned toward him, shown only while his hand is over at them, at `own`
in `ControlOf`: beside the picture, so farther out for a pair with two tubes, whose picture is wider and would show them. The
X200xp's dial is too far from its buttons for one piece, so it is on another, `_rest`. Whatever is on one piece has the same place on it in
`own`, so the piece stays where it is as the hand goes from one to the next. At a mounted gun or a wheel the engine draws his arms with the
world, in a view 1.35 times as wide at a field of view of 92 degrees, that begins 10 cm from the eye. Piece and arm are posed there as on
foot and then drawn out from the eye, 1.5 times as far off and as much wider as the view is (`ArmPose::Stretched`), so that he sees the very
same. The engine takes a bone's matrix whole, stretched or not. How wide the view is comes from the player's own camera (`+0x108`), which has a
seat's angle and any zoom in it. The scene camera's angle has been widened for the screen's shape by then, 1.8 times on a 21:9 one, and taken
from there it put the piece at the screen's edge. The dark beside the picture is lit softly
there meanwhile (`work` in `light_eyepiece_ps.hlsl`), or he would see none of it. On the way to the bag and back he sees the harness and the
housing in his hand, two more on the bone `Camera`, moved by the same `Carried` as those on his head and as the hand itself. The
housing turns about its hinge as the goggles are lowered; the hinges are in `src/worn_data.h`, which `art/` writes.

The models fit one head, and each of the nine playable characters' brows is up to 16 mm from it: `kWearers` has the shifts, found by the
player's model. Another body gets none, and `fcse.log` says so.

`src/attachment.cpp` is what makes, binds and hides an entity, for these and for the scope modules, and leaves it out of saves.

## Not known without the game

- Whether the hand meets a sight's key as well down the sights: it was drawn at the hip, and with the gun held up before the eye.
- Whether the hands' way suits every weapon's pose: it was drawn with an AK-47, the notebook, the map, a jeep's wheel, a
  mounted gun, a passenger's seat and an airboat; as others see it, on Warren Clyde standing with an AK-47, at ease and ready.
- Whether any state the hands wait for lasts longer than it should.
- Whether the harness stays put as the head moves: it was fitted in the rest pose.
