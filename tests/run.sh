#!/bin/sh
# Runs the logic tests on this machine and, where FC2_DUNIA names the Steam build's Dunia.dll, the modules on the
# game's image under wine. Run from anywhere.
set -e
cd "$(dirname "$0")/.."
mkdir -p build-tests
native() {
  g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined -Isrc $2 -o "build-tests/$1"
  "build-tests/$1"
}
native logic "tests/logic.cpp src/controls.cpp"
native detect "tests/detect.cpp"
native scope "tests/scope.cpp"
native gear "tests/gear.cpp"
[ -n "${FC2_DUNIA:-}" ] || { echo "FC2_DUNIA is not set to the game's Dunia.dll, so the plugin itself was not run"; exit 0; }
[ -f "$FC2_DUNIA" ] || { echo "FC2_DUNIA: no such file: $FC2_DUNIA" >&2; exit 1; }
# Without the second, a new Wine prefix rewrites the desktop's own file associations.
export WINEDEBUG=-all WINEDLLOVERRIDES="winemenubuilder.exe="
dunia=$(winepath -w "$FC2_DUNIA")
host() {
  i686-w64-mingw32-g++ -std=c++20 -O1 -g -Wall -Wextra -mstackrealign -static -Isrc -Iexternal/fcse $2 -o "build-tests/$1.exe"
}
host detect "tests/detect.cpp src/detect.cpp"
i686-w64-mingw32-windres -I src src/sound_data.rc build-tests/sound_data.o
host sound "tests/sound.cpp build-tests/sound_data.o -lwinmm"
wine build-tests/sound.exe
wine build-tests/detect.exe "$dunia"
wine build-tests/detect.exe "$dunia" overhaul
host scope "tests/scope.cpp src/scope.cpp src/scope_frame.cpp src/scope_model.cpp"
wine build-tests/scope.exe "$dunia"
host heat "tests/heat.cpp -ld3dx9_36 -ld3d9"
wine build-tests/heat.exe "$dunia" build-tests/heat.png
host gear "tests/gear.cpp src/gear.cpp"
wine build-tests/gear.exe "$dunia"
