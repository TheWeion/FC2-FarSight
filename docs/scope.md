# Scope modules and thermal sights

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
own palette. A real thermal pair would see only the warmth of the scope's glass; here it shows what the module does, as it would be
no use otherwise. Night vision does not gain the lens up again, nor turn itself down for it.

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

## The thermal sights

They stand where Weapon Customization's holographic sight does, which has to be bought first, and 4 changes between the two. The gun
is on that sight while its `AimingOverhaul.Holo` is 1, and its dot tells its side: `red-dot.png` on NATO guns, `green-dot.png` on
Warsaw Pact ones. `NightVision.ThermalSight` on the gun's entity is 1 while it is fitted, and is saved and handed on like a module.

While it is fitted, once a frame, as Weapon Customization sets both anew whenever the gun changes:

- the gun's `HOLO_LOD0` part is hidden. Weapon Customization overrules the engine only on parts it wants hidden, so this holds.
- `AimingOverhaul.HoloWindow` is set to the sight's screen, 44 by 33 mm and 66 mm nearer to the eye than the window was, so that
  Aiming Overhaul aims by it and says where it is. `WeaponCustomization.HoloWindow` has what it was, to put back.
- the sight's model is put on the gun with its origin in the middle of the old window.

Aiming Overhaul's draw of the dot has the window's four edges in pixel shader registers 1 to 4, and the dot's middle is where the
gun points. The draw is dropped, and the screen is drawn on those four corners instead: the heat of the world without the gun, as
much of it as the screen covers, round that point. So it does not magnify, although the real ones do ([1.55x](https://www.defenseindustrydaily.com/?p=3420)
and [3.1x](https://gunrf.ru/rg_pricel_shakhin_eng.html)): it is the red dot's place, for short range. Through goggles that are down it is drawn
into their picture, in the phosphor's green for a tube. It has no depth test, so a hand before it in a reload is behind its picture;
seen from the side it fades. With the depth not to be read (see [heat.md](heat.md)) it guesses from the frame, where its own housing is in the way.

## The model

The module is an entity of its own, made from `NightVision.ScopeModuleNV` or `NightVision.ScopeModuleThermal` in the
world's entity library and bound to the gun's root bone while the gun is in hand, as Wristwatch binds its watch. No file
of Weapon Customization's is touched. It is hidden and drawn close to the eye when the gun is, and left out of the
hierarchy a save or a change of world notes, so that no save holds one.

It sits at the front of the scope, on the ocular's axis. How far ahead that is goes by the ocular's radius, measured on
Weapon Customization's models: 92.5 mm for the AR-16's scope on all four guns, 267.4 mm for the M1903's, 327.2 mm for
the Dragunov's. The two models need their origin in the middle of the end that meets the scope, not on the ground.

## Tests

`tests/scope.cpp`, for the sights too, runs on this machine for the rules, and under wine with the game's `Dunia.dll` for the rest, the
engine's functions and the device faked.
