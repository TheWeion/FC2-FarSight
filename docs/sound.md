# Sound

`tools/make_sounds.py` makes every sound from nothing (Python and numpy, no samples) and writes `assets/sounds/*.wav`
and `src/sound_data.rc`, which embeds them in the plugin: 44.1 kHz, 16-bit, mono. The same script always
writes the same files. It measures each one and stops if it would clip, click at an end, or loop with a seam.
`tools/make_sounds.py <folder>` also draws the waveforms and spectrograms there (matplotlib).

## What plays

What each device should sound like is in [devices.md](devices.md); the pitches there are estimates.

| File | Heard | Devices |
|---|---|---|
| `flipdown_*`, `flipup_*` | The catch, the hinge, the stop, and what sets them before the eyes, at the seconds `src/handling.h` has | Each its own |
| `takeoff_*`, `puton_*` | Straps, and the canvas bag at the hip | Each its own |
| `poweron_*`, `poweroff_*` | The switch, and the high-voltage supply's rise or fall; on the thermal sights a rubber button | gen1, gen2, gen3; dual: PVS-15, PSQ-20; thermal |
| `hum_*` | A loop, for as long as they run | As above |
| `shutter_*` | One throw of the thermal core's shutter; played twice, 0.45 s apart | coarse: X200xp. fine: the others |
| `click_*`, `move_*` | A rubber button; a step in the picker | All |
| `drop_*` | Goggles dropped on earth | gen1: the two heavy ones. gen3: the others |
| `fit_1` | A module slid on a rail and locked | All |

The thermal cores are uncooled, so there is no fan or cooler: their loop is only a trace of hiss.

## How it plays

`src/sound.cpp` mixes on a thread of its own and hands the result to waveOut in blocks of 12 ms, four ahead. The game's
thread only notes what to play. Paused, or with another window in front, everything fades out within a block and goes
on from the same place afterwards. A sound asked for meanwhile is not played at all.

`main.cpp` plays the shutter whenever `Screen::ShutterClosed`, which also evens out the thermal picture's columns.

In slow motion they play slower and lower, with the goggles' own movement. `src/pace.cpp` asks no mod for it: it compares the seconds the
game gives the player's own animation with the frame's real ones. So it is the player's speed under Bullet Time, not the world's.

## Test

`tests/sound.cpp` steps the mixer through every device under wine, then runs the real thread, with or without a sound card:

    i686-w64-mingw32-windres -I src src/sound_data.rc build-tests/sound_data.o
    i686-w64-mingw32-g++ -std=c++20 -O1 -g -Wall -Wextra -mstackrealign -static -Isrc -Iexternal/fcse \
      tests/sound.cpp build-tests/sound_data.o -o build-tests/sound.exe -lwinmm
    WINEDEBUG=-all wine build-tests/sound.exe [heard.wav]
