# Scope modules and sights

With Aiming Overhaul and Weapon Customization both loaded, a bought night vision or thermal module goes on a gun's
magnifying scope. They are looked for by file name at the first frame, when every plugin is in; without both there is
nothing to fit. A fitted night vision module is a passive tube and gives nobody away.

## Fitting

Hold reload for Weapon Customization's selector; its keys are 1 to 3, ours is **4**: none, night vision, thermal,
through what is owned. The selector says it is open on the FCSE channel `AimingOverhaul.Inspect` (a byte, 1 open).
While it is open it swallows every weapon slot's signal, so 4 changes no gun.

It always opens on a gun with a scope in use: a gun that can use a scope can use its irons too, and two usable sights
are enough. It does not know the AS50, the crossbow, the dart rifle, the MGL-140 or the Carl Gustaf, so it never opens on
them and they take no module.

A magnifying scope is told as Aiming Overhaul tells it, from the gun as it is now: the weapon's scope byte (+0x85,
which Weapon Customization clears on irons and the holographic sight), `AimingOverhaul.ScopeOcularRadius` above 0 and
no `AimingOverhaul.Holo`. So no table of Weapon Customization's is repeated.

What is fitted is `NightVision.ScopeModule` on the gun's entity: 0 none, 1 night vision, 2 thermal. The save carries
it. The engine makes a new object of a gun dropped and picked up, so `DropWeapon` and `CPickupWeapon::Pick` hand it on.
Changing to irons, or losing the module, hides it; the value stays and shows again.

## With goggles on

The module's picture is seen through the goggles, as it would be: green through night vision, and through a thermal pair's display in its
own palette. White hot or black hot there is the module's own, whatever the goggles are at. A real thermal pair would see only the warmth of the scope's glass; here it shows what the module does, as it would be
no use otherwise. Night vision does not gain the lens up again, nor turn itself down for it.

A thermal pair shows the lens and its reticle on the same display as the rest: as coarse, as noisy and as many times a second
(`thermal_glass_ps.hlsl`, then `thermal_screen_ps.hlsl`). Drawn sharp on top of that, the sight looked as if it lay over the goggles.

## Its own modes and brightness

`.` and `,` change the mode of what is on the gun, with goggles on or none, and with Shift its brightness: low, normal or high, with a stop at
either end (`SightControls` in `src/controls.h`). It is `Brightness` in `src/screen.cpp` that says how much that is.

- **thermal**, module and sights: white hot and black hot, by a rubber key on top. The AN/PAS-23 has
  [no other palettes](https://www.thefirearmblog.com/blog/2021/07/02/insight-mtm/), nor has the clip-on
  [SU-232/PAS](https://readymaderesources.com/product/cnvd-t-su-232-pas-clip-on-night-vision-device-thermal-weapon-sight/). Nothing found
  says what the [Katran-2](https://binomik.ru/index.php?product=3376) has: that it is the same is a guess. Their 2x digital zoom is left out.
  Two more keys turn the brightness up and down. So do the arrows of the [AN/PAS-23](https://www.thefirearmblog.com/blog/2021/07/02/insight-mtm/), whose round
  key beside them opens the menu with the two pictures, and `UP` and `DOWN` of the [SU-232/PAS](https://manualsdir.com/manuals/402178/eotech-cnvd-t-su-232_pas-clip-on-night-vision-device-thermal.html?page=25).
  The Katran-2's two are part of the same guess, and so far apart that a finger on one leaves the other bare.
- **night vision**: no other mode, so one control. The module's knob says how far the tube is turned up, as on the
  [AN/PVS-22](https://www.knightarmco.com/wp-content/uploads/2018/04/AN-PVS-22-A1-4-12-18.pdf); a sight's how far both its tube and its red mark are. The
  [AN/PVS-17](https://www.junpin360.com/html/2013-07-08/2110.html)'s own is known to do the mark; the army's standard for
  [sights of that class](https://nightvisionequipmentemittedreflec.emilspec.com/MIL-PRF-49064/page4.html) asks for both, and here one knob has to do.

The left hand goes there off the gun (0.4 s), slides a finger from one key to another if need be (0.16 s), works it as it does the goggles' (0.36 s) and goes back, by the same rules (see
[worn.md](worn.md)), but the right one keeps the gun where it is and the sights stay up, so that the change is seen. With the gun at the
hip a long one's module is out of the arm's reach: then the gun comes in by what is missing, for a Dragunov's 5 cm to the night vision module and 7 to the thermal one (`Goal::brought`). Thumb and first
finger close on a knob from both sides (`kPinch`, and `kPinchSmall` for these). The way is worked out
in the gun's own axes, from the bone it hangs from, `R Hand` or, down the sights, `Camera`, and its own first bone or its cover (`Mount::space`), so it is the same in both
views. The place is `ControlOf` in `src/devices.h`; each key and the knob is a model of its own there (`_switch`, `_up`, `_down`), as the goggles' are. The modes are
not saved.

## The lens

Aiming Overhaul works out the lens on the render thread, with its own inertia, lag and eye relief. Rather than work it
out again, the plugin reads it off the draw: the glass is one `DrawPrimitiveUP`, a square round the lens, with the
lens's centre and radius (in screen heights off the middle) in pixel shader register 1. The square's corners say the
same and give the back buffer's size, and both have to agree before it is believed. It is drawn only while the zoomed
view shows, so raising, lowering and inspecting give no lens. Register 3 says where in the picture the lens looks, which the heat
picture needs. A lens without a module is known too, as thermal goggles look through it.

The draw is found through `IDirect3DDevice9`'s slot 83, hooked at the first frame; the engine device's
`Present` ends the frame. `Scope::FrameLens()` is this frame's, for the render thread; `Scope::Lens()` is the last
finished frame's, for the game thread.

The glass is drawn in the gun's pass, before the picture is finished. The reticle comes later, in Aiming Overhaul's
own `EndScene` hook at the finished frame. Of two hooks the later installed runs first, so **NightVision has to load
after Aiming Overhaul** for the reticle to go over the module's picture. FCSE loads what is in `plugins\` itself before
its folders, and folders in the order the system lists them: ship the plugin as `plugins\nightvision\NightVision.dll`.

With "Scope in the glass" off in Aiming Overhaul there is no glass, and a module shows nothing.

## The reticle in thermal

Most reticles are thin black lines, which are lost on a dark thermal picture, and thermal goggles would show nothing of any. So
while thermal goggles are down, or a thermal module is on the scope, Aiming Overhaul's reticle is caught on its way to the frame:
a `DrawPrimitiveUP` of two triangles making a square, 32 bytes a corner, with the whole of an image on it. It goes to a picture of
its own instead, and `reticle_ps.hlsl` draws it from there in white with a dark edge. By night vision alone it stays as Aiming
Overhaul draws it.

A holographic sight's dot is drawn the same way, but is light and not heat: a thermal picture does not have it, so there it is
dropped. Its corners say where on the screen they are, where a reticle's say where in the lens. Night vision shows it, and Aiming
Overhaul's laser; a thermal picture is made of heat alone and has neither.

## The sights

They stand where Weapon Customization's holographic sight does, which has to be bought first, and 4 goes from that to the thermal one and the
night vision one, of those that are owned. The gun
is on that sight while its `AimingOverhaul.Holo` is 1, and its dot tells its side: `red-dot.png` on NATO guns, `green-dot.png` on
Warsaw Pact ones. `NightVision.ThermalSight` on the gun's entity is 1 while the thermal one is fitted and 2 for the night vision one, and is saved and handed on like a module.

While it is fitted, once a frame, as Weapon Customization sets the gun up anew whenever it changes:

- the gun's `HOLO_LOD0` part is hidden. Weapon Customization overrules the engine only on parts it wants hidden, so this holds.
- the sight's model is put on the gun with its origin in the middle of `WeaponCustomization.HoloWindow`.

The model has its housing four times, `BODY` and `BODY1` to `BODY3`, each more worn than the last, and one is shown: by how much is left
of the gun's reliability (`0x0012E9F0`, over its most at `+0x24`, `+0x10`), from three quarters, half and a quarter down. Scratches and
chips come first, then dents and rust, on steel alone: the castings are aluminium and take a pale bloom instead, and rubber neither. With
`Sights wear with the gun` off it is always the first. NATO's two clamp onto a Picatinny rail. The AR-16 and the M249 have
their own, one lower under the holographic sight's window and one higher: there it is `LOW` or `HIGH`. Weapon Customization's window is nearer the eye on the AR-16
than on any other gun, so there the sight goes 25 mm farther on, which leaves it 19 cm from the eye. The others get `RAIL`, which brings a rail along, where Weapon Customization's red dot had its own.
All are there in the same states, and `FootOn` in `src/scope_rules.h` says which is for what gun. The engine hides and
shows the entries of an archetype's graphic component, not a model's parts, so each part has an entry (`parted` in `tools/make_layer.py`).

Its screen is round, 18.5 mm in radius and 74 mm behind that middle: `kSightRadius` and `kSightNearer` in `src/scope_rules.h`,
`SCREEN_RADIUS` and `SCREEN` in `art/devices.py`. Where it is seen comes from the draw of the sight's own model, known by its number of
triangles (`kSights` in `src/devices.h`, which `tests/scope.cpp` holds against the `.xbg`): the matrices bound for that draw put it on the
screen exactly, at the hip as well. Aiming Overhaul's window does not do for this: it is worked out with the world's field of view, while
the gun is drawn with the viewmodel's, and the dot is only drawn while aiming. The dot's draw is dropped, and only says where the gun
points; without one that is the middle of the view.

That is so while the gun points where the shots go, within a degree or two. Held low after a sprint, or aside, it does not: from 3 degrees off
the screen turns to what lies along the gun, wholly at 7 (`PointWithGun` in `src/scope_rules.h`). There is no second view of the world behind it, only
the frame's own heat and light, so where the gun points out of the frame the screen stays at its edge.

On the screen is the heat of the world without the gun, as much of it as the screen covers, round that point: it does not magnify, and
takes the red dot's place at short range. With the depth not to be read (see [heat.md](heat.md)) it guesses from the frame, where its own
housing is in the way.

It is a little 4 to 3 display behind one strong lens: `sight_ps.hlsl` lays the reticle over the picture, and `sight_lens_ps.hlsl` is the
eyepiece. A thermal one's display is 0.8 of the eyepiece high, so the round cuts its corners and there is black over and under it. The lens draws out
and colours its edge, one side goes dark when the eye is off the axis, and the light round the shooter lies faintly on the glass. The
display follows where the gun points by no more than a tenth of the eyepiece, or it would leave the glass at the hip.

The glass wears with the housing: hairlines first, then gouges, then cracks round one blow, a channel each in a texture made at the start
(`MakeWear`). `Scope::SetWorn` hands the state on, 0 with the setting off.

It is drawn against the depth kept of the first person (`Heat::Near`), 4 mm before its glass, so a hand or the magazine in a reload is
before it. Without that depth it is over everything.

Through goggles that are down it is drawn into their picture: in the phosphor's green for a tube, and by a thermal pair's own pixels, noise
and colours. A real thermal pair would see but a warm pane there, as neither glass nor a display's light is anything to it.

The game draws the gun's depth before the world's, so that the world is never shaded behind the gun: there is nothing there for the
screen to show. Aiming Overhaul leaves the gun out of that pass for its scopes. For a thermal sight all of that depth is cleared again
before the world's first draw: cleared only round where the gun last pointed, a kick brought the front sight into the picture as a hole.

A night vision sight has the light there instead, through the same tube as the module's, round and in green, with its marks in red.
`KeepLight` in `src/heat.cpp` keeps the scene as it is just before the first draw of the gun's colour, which is after the sky, the flames
and the water: the first draw past the sky that begins nearer the eye than 5 cm. So the gun's own muzzle flash is not in it. Without that it
has the finished frame, gun and all.

## The hands

The game's reloads and inspections know nothing of what is on the gun, and took the left hand through it. While one of ours is on the gun in hand
the arm is led round it (`KeepClear` in `src/arm_pose.h`): what is on the gun is two bars, the arm balls along its bones, and the hand moves and turns by no more
than it takes, over the top or underneath. Tried out on every first-person clip of all ten guns, it went 24 mm in at worst before; now it is under 7 but for a few
frames of the M249's reload as the hand pushes the cover shut by what is on it (25), the M1903 as it breaks (22) and the G3's bolt (16). The SPAS-12's inspection still takes the sleeve of the upper arm 20 mm in, which is
not led.

## The model

The module is an entity of its own, made from `NightVision.ScopeModuleNV` or `NightVision.ScopeModuleThermal` in the
world's entity library and bound to the gun's root bone, or its cover's, while the gun is in hand, as Wristwatch binds its watch. No file
of Weapon Customization's is touched. It is hidden and drawn close to the eye when the gun is, and left out of the
hierarchy a save or a change of world notes, so that no save holds one.

The engine places what is drawn in single precision, which far from the world's middle is good to a quarter of a millimetre. For the first
person's own body it hands each part what its place leaves out (`0x00552BB0` asks for it, `0x00519110` takes it, kept at the graphic's
`+0x1B0`), but not to what hangs from the gun. `src/attachment.cpp` asks for the gun's and hands the sum on; without it a sight shook by up
to 0.28 mm, some two pixels.

It sits at the front of the scope, on the ocular's axis. How far ahead that is goes by the ocular's radius, measured on
Weapon Customization's models: 92.5 mm for the AR-16's scope on all four guns, 267.4 mm for the M1903's, 327.2 mm for
the Dragunov's. The two models need their origin in the middle of the end that meets the scope, not on the ground.

A module is as thick as the scope's own front end and closed round that by a ring, and what carries it goes by the gun, as with the sights:

| Gun | Part | What it is |
|---|---|---|
| AR-16 | `LOW` | a clamp on the gun's own rail |
| M249 | `HIGH` | a clamp on the rail of its cover, where the scope makes room: see below |
| FAL, G3 | `RAIL` | the same clamp on a piece of rail of its own, screwed to the gun where the one that the scope came with ends |
| M1903 | `WOOD` | a saddle astride the wood, clear of the fingers round it |
| Dragunov | `TUBE` | a saddle with two bands round the cover of the gas tube |

## On the M249

Its rail is on the feed cover, the bone `CASING`, which a reload throws open by some 105 degrees. What stands on the rail goes with it: ours is bound to that
bone, by `kToCover` in `src/scope_model.cpp`, where that lies while shut. Weapon Customization's own holographic sight and scope are parts of the gun's
model, rigid on its body, and stayed in the air. So while the cover is open they are hidden there and `NightVision.CoverOptics`, the same file with only
those two parts shown, is drawn on the cover instead. Weapon Customization hides parts of those names on all but the player's own gun, by a hook on the engine's
call for it, so `ShowPart` takes the name away for as long as that lasts; Weapon Customization's file and its own state are left as they are.

Its scope stands at the very front of that rail, which left a module ahead of it in the air. So the scope is 60 mm farther back, four of the
rail's slots (`Foot::back`), with a module or without: it is the copy on the cover that is seen, shut or open, and `AimingOverhaul.ScopeOcularY` says where, on which Aiming Overhaul puts
the eye as far behind it as ever. `WeaponCustomization.ScopeOcularY` keeps the scope's own place, where it is until the copy has loaded. Aiming Overhaul's iron sights need nothing.

A jam throws the cover open too, by 65 degrees within its first 70 ms and all the way after that, while the sights take a few frames to go down; and with the gun
jammed he may aim again, the cover ajar by 4 to 14 degrees. Aiming Overhaul draws the scope's picture where the scope is with the cover shut, so the picture hung
in the air beside it. For as long as there is a picture (`LastLens`), a second copy that is fast to the gun is drawn and not the cover's.

## Tests

`tests/scope.cpp`, for the sights too, runs on this machine for the rules, and under wine with the game's `Dunia.dll` for the rest, the
engine's functions and the device faked.
