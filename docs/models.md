# Models

Everything is made from scratch by the scripts in `art/`. Each object is one folder in the layer,
`mods/graphics/objects/nightvision/<name>/`:

| Device | Name | Model, as the game's path |
| --- | --- | --- |
| 0 PNV-57E | `pnv57e` | `graphics\objects\nightvision\pnv57e\pnv57e.xbg` |
| 1 AN/PVS-5 | `pvs5` | `graphics\objects\nightvision\pvs5\pvs5.xbg` |
| 2 AN/PVS-7D | `pvs7` | `graphics\objects\nightvision\pvs7\pvs7.xbg` |
| 3 AN/PVS-15 | `pvs15` | `graphics\objects\nightvision\pvs15\pvs15.xbg` |
| 4 Thermal-Eye X200xp | `thermal160` | `graphics\objects\nightvision\thermal160\thermal160.xbg` |
| 5 Renegade-320 | `thermal320` | `graphics\objects\nightvision\thermal320\thermal320.xbg` |
| 6 AN/PSQ-20 | `psq20` | `graphics\objects\nightvision\psq20\psq20.xbg` |
| Night vision scope module | `module_nv` | `graphics\objects\nightvision\module_nv\module_nv.xbg` |
| Thermal scope module | `module_thermal` | `graphics\objects\nightvision\module_thermal\module_thermal.xbg` |
| AN/PAS-23 thermal sight | `sight_nato` | `graphics\objects\nightvision\sight_nato\sight_nato.xbg` |
| Katran-2 thermal sight | `sight_soviet` | `graphics\objects\nightvision\sight_soviet\sight_soviet.xbg` |

Beside each model are `<name>.xbm`, the material, and `<name>_d.xbt`, `<name>_n.xbt`, `<name>_s.xbt`. The glass
of all of them is `graphics\objects\nightvision\lens.xbm` with `lens_d.xbt` and `lens_s.xbt`, which reflects the
game's own `graphics\_textures\cubemap\lens_cubemap.xbt`.

Metres, z up, y the way the device looks, x to the wearer's right. One node, named `BODY`; one part, `BODY`, with
three levels of detail, drawn up to 6, 22 and 60 m: at most 8,000, 3,050 and 1,280 triangles. No collision is made.
The two sights have the part once for each of four states of wear, `BODY` to `BODY3`, alike but for the material, `<name>.xbm` to
`<name>3.xbm`, and the AN/PAS-23 its rail as `RAIL` to `RAIL3` ([scope.md](scope.md)).

Where the origin is:

- The seven devices: on the ground under the middle, so one placed at a point rests on it.
- `module_nv.xbg` and `module_thermal.xbg`, for the gun: in the middle of the end that meets the scope, on the
  optical axis.
- `sight_nato.xbg` and `sight_soviet.xbg`, for the gun: in the middle of the holographic window they stand in for, 74 mm before their screen.
- `module_nv_ground.xbg` and `module_thermal_ground.xbg`, in the same folders, are the same two for lying about:
  their origin is on the ground.

`assets/icons` has the icons, 256 by 128: a device's number, and the names of the modules and sights.

## Making them

`BLENDER=blender JACKALL="dotnet jackall-cli.dll" [GAME=<install folder>] art/build.sh <work folder> [name...]` models, bakes, writes the
game's files to `layer/`, reads them back and compares (`art/check.py`), and renders them from what it read. The
shapes are in `art/devices.py`, the paint and wear in `art/surfaces.py`; `art/blend/` has the results to open.

## Worn on the head

Each device has two more models beside its own, with the same materials and maps: `<name>_band.xbg`, the head harness, and
`<name>_optic.xbg`, the housing with its arm. Their axes are the ones above about the place of the skeleton's bone `Head`. Three
levels of detail, about 8,000 triangles in all for the two. Each has a `<name>_switch.xbg` too,
the button or knob that changes the picture, or its brightness where there is no other (`SWITCH` in `art/kit.py`), and `<name>_mount.xbg`,
the piece of housing about it, cut out by `MOUNTS` and closed where it is cut, for the wearer's own view. Those with thermal have a `<name>_dial.xbg` for the brightness
(`UP`), the Renegade-320 a `thermal320_dim.xbg` (`DOWN`), it and the X200xp a `<name>_prev.xbg` for the mode before (`BACK`), and the X200xp a piece of housing for that, `thermal160_rest.xbg` (`RESTS`). The modules and the thermal sights have a
`<name>_switch.xbg` as well, and all but the night vision module `_up` and `_down` (`UP`, `DOWN`), cut out of their own model. `src/worn.cpp` puts them on; `src/worn_data.h`, which `art/worn.py`
writes, holds the bone's axes, each optic's hinge and left side, and how far each playable character's brow is from the models'.

`art/worn.py` makes them of the same pieces as the models lying down: the straps are drawn taut round the heads of the nine
playable characters taken together, and every face keeps the place in the map it has there. It stops if the two are not the same
face for face. The bodies are read from the game and nothing of them is kept, so `art/build.sh` makes these only when `GAME`
names the install folder.

One size fits all nine, but only with each one's shift (up to 12 mm) added; the shifts of four men are also set by hand
(`FITTED`). The straps lie under Andre Hyppolite's locks and Warren Clyde's spikes, and the top strap under the knot of Quarbani
Singh's headcloth: these are left out of the measuring. The PVS-5 is a face mask and has no hinge: it is pushed up the forehead,
turning about the pad behind the head.

## The wearer's view

`blender -b -P art/wearer.py -- <the same work folder>` takes what an eye behind each device sees of it, bakes its
shading into the vertices, and writes `src/goggles_data.h`, which `src/goggles.cpp` draws. `art/blend/swing.blend`
has the swing, and `art/swing.jpg` every pair at seven moments of it by day, as Direct3D drew it.

The picture in `src/screen.cpp` leads: from the moment it comes into sight the housing is turned so that its glass is
where the picture is and as squashed. A push past the stop would part the two, so there is none; the hand's lift is
in the first 0.17 s, while the picture is still above the screen. If the numbers in `DrawGoggles` change, change
`rise` and `swing` in `art/wearer.py` and `Below`, `Squash` and `Rise` in `src/goggles.cpp`; `tests/goggles.cpp`
fails when the swing and the squash no longer agree.
