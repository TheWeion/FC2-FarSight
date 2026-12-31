![FarSight: night vision and thermal optics for Far Cry 2](media/header.png)

# FarSight

An [FCSE](https://github.com/jbebe/farcry-sdk/tree/main/tools/FCSE) plugin for Far Cry 2 v1.03: night vision and thermal goggles to buy from the arms dealer, wear, drop and pick up, and modules and sights that put the same picture on a rifle. For single player.

| | |
|---|---|
| ![Night vision, AN/PVS-7D](media/screenshots/1-night-vision-pvs7d.jpg) | ![Thermal, white hot](media/screenshots/3-thermal-white-hot.jpg) |
| ![The goggles coming down](media/screenshots/2-goggles-coming-down.jpg) | ![The Katran-2 thermal sight, black hot](media/screenshots/4-thermal-sight-black-hot.jpg) |

## The goggles

![All seven goggles](media/models/all.jpg)

| Goggles | Diamonds | Sees | Seen by soldiers at night, from the front |
|---|---|---|---|
| PNV-57E | 10 | Generation 1: dim, grainy, distorted, with an infrared lamp | the lamp from 40 m, the glow on the face from 8 m |
| AN/PVS-5 | 20 | Generation 2 | 5 m and 3 m |
| Thermal X200xp | 30 | Heat, 160 x 120 at 9 pictures a second | never |
| AN/PVS-7D | 35 | Generation 3, one tube for both eyes | 5 m and 6 m |
| AN/PVS-15 | 50 | Generation 3, two tubes | 5 m and 4 m |
| Renegade-320 | 60 | Heat, 320 x 240 at 30 pictures a second | never |
| AN/PSQ-20 | 90 | Generation 3, heat, or both at once | 5 m and 4 m |

The better ones go on sale later in the story. Where the figures come from is in [docs/devices.md](docs/devices.md).

- **Night vision** (`screen.cpp`) is a tube, not a tint: it gathers light over time, blooms round lamps, drowns in noise when it is dark, and is seen through that model's eyepieces. Daylight washes it out, and so does your own flashlight, the older the tube the more.
- **Thermal** (`heat.cpp`) draws the game's people, animals, engines, barrels and fires again by how warm they are, behind whatever hides them. The dead cool, and so do engines and barrels. A smoking engine glows and its smoke shows warm, as does that of fires and explosions. What a shot or a blast throws up shows a little warmer than what is behind it, dust from wheels and wind not at all; falling water is as cool as the river. Rain, fog and cloud, Sky Overhaul's too, cost it contrast and reach. See [docs/heat.md](docs/heat.md).
- **The hands**: the left one reaches up, swings them down, each pair in its own way, and presses the button or turns the knob that changes the picture, while the right one lowers the gun, or holds on to the map, the notebook or a wheel (`arm.cpp`). At a wheel or a mounted gun the right one works what is on the right. Changing to another pair puts the first in a bag at the hip and takes the next one out of it. Nothing else can be done with the hands meanwhile. The brightness has a button or knob of its own where the real one has. They move with the hands, on the goggles and on what is on the gun. From outside, as with Third Person, the goggles are seen on the head (`worn.cpp`), and the hand goes to them there. See [docs/worn.md](docs/worn.md).
- **Soldiers notice** night vision by its type (`detect.cpp`), with or without Combat Overhaul. Thermals give off nothing. See [docs/detection.md](docs/detection.md).
- **Scope modules** (`scope.cpp`), night vision for 30 diamonds and thermal for 55, need Aiming Overhaul and Weapon Customization. Hold reload for the selector and press 4. Their picture is seen through goggles too. See [docs/scope.md](docs/scope.md).
- **Sights** take the place of Weapon Customization's holographic ones. Thermal: the AN/PAS-23 for 50 diamonds on NATO guns, the Katran-2 for 30 on Warsaw Pact ones. Night vision: the AN/PVS-17B for 40 and the 1PN93-1 for 20. Press 4 there too. They scratch, dent and rust as the gun wears down, and their glass scratches and cracks. A red dot gives off no heat, so thermal goggles do not show it.
- **Bullet Time's** effects show through the goggles as that pair would show them, its rings behind the rounds in thermal too; its gauge stays as it is.
- **The shop's computer** has messages about all of it, and Inventory Overhaul's note a picture of each pair (`pages.cpp`).
- **What you buy** waits in an open weapon crate in the armoury, until you pick it up there (`crate.cpp`). See [docs/items.md](docs/items.md).
- **Inventory Overhaul** lists the goggles, and drops them from there. See [docs/items.md](docs/items.md).

![The four sights and the two scope modules](media/models/sights.jpg)

Pictures of each are in [media/models](media/models).

## Getting started

![Buying, collecting and wearing the goggles, fitting sights and scope modules, and which guns take them](media/guide/getting-started.png)

## Controls and settings

![The keys on a keyboard and what each does](media/guide/controls.png)

| Key | Does |
|---|---|
| N | flips the goggles down or up |
| N, held | chooses between those carried with the mouse wheel, which does nothing else meanwhile; Backspace drops the one chosen |
| ] | next mode, and on through them while held: white hot, black hot, red hot, ironbow; on the AN/PSQ-20 night vision and both at once too |
| [ | the previous mode, the same way |
| Shift + ] or [ | the goggles brighter or darker: low, normal, high |
| . and , | next and previous mode of the thermal module or sight on the gun, goggles or none: white hot or black hot; the night vision ones have only the one |
| Shift + . or , | what is on the gun brighter or darker; of a night vision sight its red mark too |

![The picker, the name of a pair to pick up, the line that says what is on the gun, and the view through goggles and a sight](media/guide/screen.png)

The keys count while playing, not in the pause menu, the main menu, a message or the shop's computer.

Under `[FarSight]` in `bin\fcse.ini` and on FCSE's Mod Configuration Menu: the six keys (Shift is always Shift), `Enemies notice night vision`, `Sound effects`, `Sights wear with the gun`, and `Debug: unlock everything`, which lends every goggle and, with the scope modules installed, every sight and module and the Weapon Customization optics they go on. Switch it off and what was lent goes back.

## Installing

1. Install [FCSE](https://github.com/jbebe/farcry-sdk/tree/main/tools/FCSE) 1.5.0 or later.
2. Add `FC2-FarSight-<version>.zip` to JackAll. With Aiming Overhaul and Weapon Customization installed, add `FC2-FarSight-Scope-Modules-<version>.zip` too. Deploy.
3. Start the game with `FCSE.exe`.

The plugin has to stay in `bin\plugins\farsight\`, so that it loads after Aiming Overhaul. The game must run in DirectX 9: look for `Platform="d3d9"` in `Documents\My Games\Far Cry 2\GamerProfile.xml`.

## Building

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
ninja -C build
```

- `tests/run.sh` runs the logic tests, then each module on the real `Dunia.dll` (Steam) under wine with the engine's functions faked. Set `FC2_DUNIA` to that file's path, or the second part is skipped.
- `tools/compile_shaders.sh` rebuilds the shaders' `.h` files with Microsoft's compiler: set `FC2_D3DX` to the `d3dx9_36.dll` that came with the game. It refuses Wine's.
- `tools/make_sounds.py` makes the sounds, `art/promo.py` and `tools/make_trailer.py` the pictures of the models and the trailer, `art/guide.py` the diagrams above, `art/` the models and icons ([docs/models.md](docs/models.md)), `tools/make_layer.py` the game data.

## Releases

Every push to `main` runs `.github/workflows/release.yml`, which versions from the [Conventional Commits](https://www.conventionalcommits.org) since the last tag: `fix:` is a patch, `feat:` a minor and `!` a major release. Those before 1.0.0 are marked as prereleases. `scripts/dist.sh <version>` makes the same zips here.

## Credits

Contains code from Far Cry 2 Modding by Bálint Juhász - https://github.com/jbebe/farcry-sdk

That is `external/fcse/fcse_api.h`, which stays under its own licence and out of the release zips. The engine's addresses come from the same project's reverse engineering.

The picker's letters are Fira Sans, © Mozilla Foundation and Telefonica S.A., under the SIL Open Font License 1.1. The devices' names belong to their makers, who have no part in this.
