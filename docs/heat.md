# The heat picture

`src/heat.cpp` makes a picture the size of the screen that says how warm each pixel of the world is, for the thermal
goggles and scopes. The finished frame does not hold this, so it is drawn again from the game's own draws.

## How it works

Only while a thermal picture is wanted:

1. **Recognise.** The engine's two draw calls (`0x423AF0`, `0x423A70`) and `SetParameters` (`0x41B130`), which it runs just
   before each draw, are hooked. The shader manager (`*0x1609834`, `+0x30`) holds the permutation being drawn: its low byte
   is the shader's number and each bit above is an option. The draw's transform gives its place in the world.
2. **Keep.** The draws that matter are kept: vertex shader and its constants, vertex textures, streams, indices, culling and
   viewport. Shadow passes are left out, and so are reflections, whose shape is not the screen's.
3. **Replay.** At the end of the sky's pass the world's depth is complete. The kept draws are issued again with a flat pixel
   shader into a surface of our own that has the scene's multisampling and uses **the scene's own depth buffer**, only
   tested, never written. So whatever hides a man in the picture hides him here, at each sample.
4. **Flames.** Additive particles come after the sky. Each is drawn a second time at once, red only, into the heat; at most 128
   in a frame, which an explosion near by would pass.
   **Falling water**, **smoke** and **blood** are particles too, blended by their alpha. Drawn again they only take from the heat's alpha, as
   much as they cover. At the pass's end, or when one follows the other, the water's or blood's level is laid over by that, or the smoke's added.
   Only what the game shows counts: drawn by index, in colour, nearer than the sky and into the scene. And only what an emitter gave: the
   engine sets a shader's parameters once for each draw of its queue, and one of them is of the type of a particle's material
   (`0x01608104`). What it draws past that queue still has the last particle's shader in place, and lay over the sky as flat sheets.
   All particles share one vertex buffer, each draw from its own offset. What lays the water's level midway restores the device with a state
   block, and that holds every stream but its offset, in Direct3D and DXVK alike (Wine's keeps it, so the test takes it away). `Render` puts
   the offsets back itself: without that the next smoke was drawn from another's vertices, for a frame, in a waterfall's shape or as torn sheets.
5. **Put together.** `Heat::Texture()` lays the first person's arms and gun over the world's heat, and fits a scope's lens to it.

| Kind | Known by | Level, night to day |
|---|---|---|
| Sky | nothing in the depth buffer | 0.02 to 0.07 (0.14 overcast or in rain) |
| Ground, buildings, cold objects | anything else | 0.22 to 0.44, warmest at 14:30 |
| Plants | `aaaleaf`, `mesh_bigleaf`, `mesh_grass`, `realtreetrunk` | 0.25 to 0.34 |
| Water, falls, foam, wakes and spray | `water`, `waterriver`; `particle` of one of 26 systems | 0.34 to 0.26 |
| Smoke of engines, fires, explosions and rockets | `particle` of one of 75 systems | up to 0.42 over what is behind it |
| Blood out of a wound | `particle` of one of six systems | 1, as it comes from within the body |
| Syrettes, syringes, pills and their bottle, a shard of glass | see-through `aaa`, by their triangles | 0.05 over the ground's |
| Bare skin, hides of animals | `mesh_skin`, eyes | 0.94 |
| Clothing, hair, hats; chickens and birds | skinned `mesh_cloth`, `mesh_hair`, skinned `aaa` | 0.60 to 0.76 |
| Engine, exhausts | the vehicle's surface near the `EngineSmoke` and `Exhaust` bones, once it runs, smokes or burns | from the ground's up to 0.8 and 1 of what is left to white |
| Barrel | the gun's draws near its muzzle | up to 1 |
| Fire, flashes, sparks | additive `particle` | their red light |

A little relief comes from the finished picture: a pixel brighter than those round it is taken for slightly warmer. The picture's
green channel holds how much warmer than the ground a thing is, without that relief, and the fused view's outline goes by it:
a bright edge is not a warm one.

**Plants far off** are less cold than near ones (`MergeFar`). A leaf seen as small as a pixel of the core cannot be told from what is behind
it; drawn as cold as it is, a crown before a hill went from black to grey with every breath of wind. So from where a leaf of 8 cm is ten of the
view's pixels wide to where it is three, a floor rises under the heat up to 0.02 below the ground's, in eight steps, each a square across the
view at that depth. The sky is laid after it and stays cold. The core also takes 1.25 pixels more round each of its own, as a lens blurs. In a
model of a swaying crown (leaves of 1.5 to 6 pixels) the two together leave a fifth to a quarter of the change from frame to frame through a
scope's module, and as much as before where the crown stands before the sky, which is as different in life.

[No thermal camera sees a flashlight's light](https://inspectandtest.net/guides/infrared-camera-light/), only a lamp that has grown warm, and the
player's own is out of his sight. The relief taken from the finished picture is by how many times brighter a spot is than what is round it, so a
beam adds none.

[Thermal cameras see through smoke](https://en.wikipedia.org/wiki/Thermal_imaging_camera), whose grains are smaller than the waves they see
by, but smoke fresh from an engine or a fire is hot. So it is added to what is behind it and hides nothing: a man in it is still seen.
How much it adds is our own guess. Dust a wheel or the wind raises is as warm as the ground it is of and left out, and so is the puff of the
player's own gun. What a hit throws up is not (`kThrown`: rounds, blasts, blades and what they break): shooters see
[the dirt it kicks up](https://www.snipershide.com/shooting/threads/hacked-jim-lr-mwir-thermal-spotter-for-elr.7186733) and
[hot fragments of the round](https://coldboremiracle.com/tag/armasight/). It adds as smoke does, but less, again by our own guess. So does a
splash: as cool as the river it was seen only from afar, where it stands before the bank or the sky. What smokes glows too: the game says which of an engine's smokes is on (`0x00105D60`, `+0x118`), and while one is, the engine is hot, running
or not. Water does not let long waves through and shows its own warmth
([FLIR](https://www.flir.com/discover/professional-tools/how-does-emissivity-affect-thermal-imaging/)), so a fall is as cool as the river.

Smoke, dust and spray share their textures in the game, and a draw leaves its textures behind for the next, so all go by the particle
system they are of. A system's resource is looked up by its name (`0x00298DB0`); its parameters, at `+0x38`, list its emitters, each with a
number and whose turn that number is, as one is given again once its emitter is gone. The engine keeps those by their
numbers in a table (`0x00F974F8`, `+0x0C`; the turns at `+0x0C` in that), where each has a material for every pass (`0x016090EC` says which
is on), and that material's parameters, at `+0x10`, are among those `SetParameters` gets for a draw of one of its particles. Emitters come
and go between two frames, and a new one may have the memory of an old: so they are looked up at a frame's first particle. Looked up at the
end of the frame before, a fall's foam was now and then taken for smoke, and flashed.

The engine's glow goes by how far each point of the car's surface is from the engine, so the bonnet and grille glow and what is behind or
under them does not. The `EngineSmoke` bone sits where the bonnet meets the cabin, so the middle is taken 40 cm further out and 15 cm
lower, and the glow reaches less far toward the cabin.

Bullet Time bends the finished picture in rings behind its rounds. The heat is made apart from that picture, so the same rings are drawn on
it once more, from the vertices Bullet Time draws them with (`Heat::Ripple`), but by a shader of our own (`heat_ripple_ps.hlsl`). Bullet
Time's also lets the crests catch the light, up to 44% brighter or darker, which stood as bright and dark strips in a thermal picture. Nor
do the rings write alpha, by which smoke and water know what they cover, or bend the gun's outline into view.

The gun's own flash is drawn after the gun's colour, with which the scene has the gun's depth again. That pass is not squeezed as its depth
pass is: it goes through an ordinary viewport, and only its projection, at `c8`, begins 1 cm from the eye where the world's begins at 10. That
cut the front sight's shape out of a flash seen through a sight of ours, so there a flash with that projection is drawn over everything (`PastGun`).
The world's own flames, smoke and water come before the gun's colour.

## The gun in hand

Its colour is not drawn yet when the heat is, and one hot spot over the whole of it made it a white patch. So the first person's
draws are first laid into a depth texture of our own (`INTZ`), which `heat_view_ps.hlsl` reads back as a shape:

- A gun is 0.05 warmer than the ground, brighter where it faces the eye, darker where it looks up at the cold sky and along each edge.
- The barrel's heat is worked out where the surface is, not where it is seen, so down the sights only the barrel glows. A shot
  adds 4% of what is left to the full heat.
- The display bends what is far hotter than the rest over short of white and adds the fine detail on top, as thermal cameras do
  with their detail enhancement. So hot things keep their detail and cold ones are still seen beside them.

What is see-through to the engine is not in that depth pass, and glass is left out of the picture as a rule. A watch needs its own, though:
its glass, dial and strap are blended, and without them the warm wrist showed through its case. They come with the first person's colour,
after the sky, and are laid over the rest as they do, with the view its case had, as the colour is projected from nearer the eye. The case is
known by its triangles (`kWatchCases`: Wristwatch's and the game's own), the others by where they are.

So it is with what heals. A syrette and its cap, a syringe, the shard drawn out of a wound, a malaria pill and its bottle have materials with
`AlphaBlendEnabled`, and were left out with the glass: the hand held nothing. The other props of tending a wound or a fallen buddy (knife,
pliers, matches, lighter, bandages, gauze, splinters, nails) are solid and were always there. The engine hangs all of them on the hand by one
function (`0x0012CAC0`), which gives a prop the hand's own nearness, so they come with the first person's colour as the watch's glass does and
are laid with the view the hands had. They are known by their triangles too (`kClear`), so that the glass of a gun's sight stays out. One in
someone else's hand, or lying about, is drawn as water is, after the world.

As the hands are laid over the world's heat, a match's flame or blood before them would be hidden by them. If the game draws it with the first
person's projection, it is drawn on them once more, against their own depth (`BeforeHands`).

They go over the world last, whatever the scene's depth says: nothing is nearer, and Aiming Overhaul leaves the gun out of that
depth while it is brought to the eye, when grass showed through it.

Aiming Overhaul also moves and widens the gun as it is drawn, below the engine, and puts the engine's view back after. So the view
is read from Direct3D's own `DrawIndexedPrimitive` (slot 82) at the moment of the draw. Read any later, the gun's heat lies beside the
gun, which showed as slanted lines.

## Through a scope

The world is drawn magnified over the whole screen, and Aiming Overhaul covers all but the lens with a second view, half as wide, that
is drawn before it. Its heat is drawn too while a scope is up. Inside the lens the magnified heat is shown as the glass shows its
picture, moved and pulled in at the rim alike, and without the gun; outside it the second view's, and the gun over that.

That real barrels show a gradient, and a single shot, is from [SSUSA](https://www.ssusa.org/articles/2017/2/13/using-thermography-to-see-your-gun-in-a-different-light)
and [Photonics Online](https://www.photonicsonline.com/doc/effects-of-heat-on-firearm-barrels-0001); that plain gain flattens a scene with something hot in it, and
what is done about it, from FLIR on [gain](https://oem.flir.com/learn/discover/basic-agc-for-radiometric-lepton-images/) and
[detail enhancement](https://oem.flir.com/de/support/support-center/knowledge-base/what-is-the-digital-detail-enhancement-dde-filter2/).

The game thread keeps short lists of the dead, vehicles that have run and guns that have fired, and hands a copy to the
render thread under a lock each frame. It does so with the thermal off as well, so that a body killed a minute ago is already
cooler. Engines warm in 45 s and cool in 300 s; barrels cool in 90 s.

The dead cool by the game's own clock, so sleeping in a safe house counts. It runs about 14 times as fast as ours by day. Skin and clothes go
first, with a time constant of 30 of its minutes, about two of ours; the trunk keeps its heat longer, 2 hours or about eight minutes: a
capsule from the neck to past the hips, which is drawn over the body and shrinks as it fades (`AddBody`). That is quicker than in life, where it
takes hours; the order is as in life: [the brow cools before the core](https://link.springer.com/article/10.1007/s00414-026-03736-x), and
[how fast depends on the part and what is about it](https://www.nature.com/articles/s41467-021-26318-4). The two rates are ours.

Who is dead is read from the health of every soldier, buddy and animal that is in the world (`Watch`), whatever killed him. One already dead
when he is first seen, as after a save is loaded or a body comes back into the world, is taken to have lain there for a day, and is cold.

## Why not another way

- **Stencil marks** would share the engine's stencil bits, which its water and lights use, and would have to be read before the
  engine clears them.
- **Capsules along the bones, tested against depth** need a readable depth. The engine only has one at some settings, the first
  person's weapon is missing from it, and it holds one sample for each pixel. Outlines would be sausages.
- **Known shaders by checksum** would break with every mod that replaces shaders. The permutation does not.

## The weather

`src/weather.h` has it. Sky Overhaul gives its weather through `SkyOverhaul_GetWeatherAPI`, version 3: cloud, rain, how wet things
are and how far one sees. Without it only the game's own rain is known.

- Cloud makes the sky warmer and halves how much the ground swings between day and night. Rain, and what it has wetted, evens
  everything out. [An army manual](https://www.globalsecurity.org/intell/library/policy/army/fm/34-81-1/appf.htm) says as much of rain, humidity and cloud (read in a search summary only).
- Warm things lose contrast with distance. Through light fog a long wave camera sees [about four times as far as the eye, and through
  heavy fog no farther](https://www.flir.com/discover/rd-science/can-thermal-imaging-see-through-fog-and-rain/); between 600 and 300 m of sight one goes over into the other. In full rain a man is lost at 500 m (our guess).

Night vision amplifies the finished frame, so fog, dark clouds, rain and lightning are in it already.

As the player blacks out, before a buddy's rescue and between its scenes, the game lays black over its finished picture: the post effect
`blackscreenfx`, by its colour mask (`0x003DEBC0`). A thermal picture has none of that, so all that the plugin draws is darkened by as much
(`MaskDetour` in `screen.cpp`; `screen: the first blackout` in the log). A mask with a texture is left alone: the tunnel of death and malaria's haze are not seen in thermal.

## With other mods

The hooks are at function entries and stack with those of Sky Overhaul, Aiming Overhaul and BulletTime. The scene's size and
multisampling are read from the surfaces each frame, so a scaled internal resolution needs nothing. Of several views in a frame
the widest is used. All device state is put back.

## Known limits

- A body that a mission only poses as dead looks alive, as its health says it is.
- One with no bone `Neck`, or neither `Pelvis` nor `Hips`, cools all over at the skin's rate. All that were looked at have them.
- An engine is taken to be a third warm when it is first seen running.
- Only bullet weapons heat up. A chicken or a bird has no such health and stays warm.
- A skinned part of a gun that has not been fired, such as a machine gun's feed cover, looks like clothing in others' hands.
- The Direct3D 10 renderer is not supported. The thermal then guesses from colour.
- Addresses are looked up for the GOG build too, but only the Steam build's image was tested.

## Tested

`tests/heat.cpp` loads the game's real `Dunia.dll`, checks that a pattern at each address used matches once and there, then feeds
the module a frame in the engine's order through a real Direct3D 9 device, without and with 4x multisampling, and checks
the heat at 31 places by day and 5 by night, then with the gun moved as Aiming Overhaul moves it, and through a scope's lens and past it. It compares the device's state before and after every call, and resets the
device to show that nothing is left over.

## What only the game can show

Each has a line in `bin\fcse.log`, written once:

| Line, after `heat:` | Shows that |
|---|---|
| `ready for a WxH picture, format F, multisampling M` | the sky's pass was found and the surfaces fit the scene |
| `a frame of N skin, N clothing, ...; N know their place, N in first person, ...` | the permutations and transforms read right. No line with skin while a man is in sight refutes the first, `0 know their place` the second |
| `the first falling water is drawn` | as smoke, below |
| `the first smoke is drawn` | a system's emitters are found by its name, and in a particle's draw |
| `smoke by shader S, N triangles, blended A to B` | what is taken for smoke, blood, falling water or a flame, each kind of draw once |
| `the first dust or splash of a hit is drawn` | as smoke |
| `the first blood is drawn` | a wound's particles are found |
| `the first see-through thing in the player's hand is drawn` / `in the world` | syrettes and the like are found by their triangles |
| `the first flame or blood before the player's own hands is drawn on them` | the game draws some of it with the first person's projection |
| `passed over what has a particle's shader, as ...` | something the game does not show was kept out |
| `the first engine smokes, and is hot` | the smoke's switch is hooked |
| `the first flame or flash is drawn` | fire is an additive particle, after the sky |
| `the first death, of a soldier` / `an animal` | health is read right |
| `the first of the dead is drawn, N% as warm as alive` | a body's draws have its entity's place |
| `the first running vehicle has N of its engine and exhaust bones` | the skeleton is read right |
| `the first fired gun's muzzle is N m from its origin` | the muzzle is read right: 0.2 to 1.2 |
| `the first hot spot is drawn, N m ahead` | vehicles' and guns' draws are found by place |
| `ready for what is past a scope, a WxH picture, ...` | the second view was found: half the screen's width |
| `a frame took N ms, with N flames and flashes` | a hitch while a thermal picture was up, and whether fire was in it. A load is one too |
| `N frames in a second, N ms of it for the heat, ...` | a second below 45 frames with a thermal picture up, 20 times at most, and how long the plugin's own drawing kept the processor. What the card needs for it is not in that |
| `... came from another thread and is left out` | the game thread was assumed wrongly |

The levels themselves, and how bright fire looks at each time of day, need an eye on the game too.
