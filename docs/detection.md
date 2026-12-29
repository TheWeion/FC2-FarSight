# Soldiers noticing night vision

`src/detect.cpp`, with its geometry and arbitration in `src/detect_model.h`. The distances are each device's
`Emission` in `src/devices.h`.

## What can be seen

- **The infrared lamp**: from inside its cone, up to `illuminator` metres, along the way the player looks.
- **The eyepieces' light on the face**: within 60 degrees either side of the way the player looks, up to
  `eyeGlow` metres.
- Both shrink with the light: nothing by day, half as far at half night, all of it at full night.
- The soldier must be turned toward the player, within 90 degrees.
- Thermal has an all-zero emission and is never seen.

Night comes from the engine: a soldier's sight term is `1 - night * fNightTimeMultiplier`.

## Where it acts

The engine updates each soldier's sight of each target in turn. `CSensorySystem::AdjustFOV` (Steam RVA
`0x00A01C60`, `RET 0x10`) sets his cones for one target and has a single caller. Its last argument is the night
term. The hook is on its entry and touches only a soldier's look at the player with the glow before him.

There is no scan for soldiers: the engine brings each one, with his eye and view in the context. The cost is one
virtual call and a few multiplications a look while the goggles are on, and one test while they are off.

### Without Combat Overhaul

That one look is given the night term 1, daylight. The engine does the same for three seconds after the player
fires a gun at night. Cones that night halves (60 m to 30 m as shipped) are whole again. Everything else is still
the soldier's own check: walls, bushes, grass, distance, stance and movement. He is never told where the player is.

### With Combat Overhaul

It replaces those checks with its own and reads the player's flashlight from FCSE's `flashlight.beam` channel,
inside `AdjustFOV`. While a lamp is lit, night shortens nobody's sight, and whoever sees the lamp recognises the
player from four times his distance. A lamp left lit for a frame would therefore show him to soldiers 60 m away.

So ours is lit just before `AdjustFOV` runs for the one soldier who can see the glow, and put out just after. The
engine works through soldiers one at a time (its list of targets is one global buffer), so no other look falls
between. The message has range 0: a lamp that is seen but shines on no one, so it reveals nothing to a turned back.

Combat Overhaul's own night sight is already 25 m, 30 m to notice. The glow therefore changes little there: mostly
a player at a soldier's side, in grass, half behind cover, or standing still. Tall grass between them and its
camo suit still hide him.

Whether it is there is found by counting the channel's listeners on the first frame, with an empty message that no
listener takes for a beam. Only one of the two ways is ever used.

### Beside the real flashlight

We listen on the channel too. While the flashlight is lit we send nothing. If it comes on during a look, our off
message is not sent.

## In the log

Once for each soldier in a world, when he had the glow before him at two looks running and his visibility of the
player had reached the line at which he notices:

    detection: soldier 1A2B3C4D notices the player, his goggles' light in view, from 18.2 m (by the game's own sight)

He may have noticed the player without the glow too: the line says that both held, not which came first.

## Tests

`tests/detect.cpp` runs natively for the model. Built for Windows with `src/detect.cpp`, it also hooks the engine's
own `AdjustFOV` in the Steam build's `Dunia.dll` and runs it.
