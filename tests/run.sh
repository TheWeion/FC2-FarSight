#!/bin/sh
# Runs the logic tests on this machine and, where FC2_DUNIA names the Steam build's Dunia.dll, the modules on the
# game's image under wine: no module's test needs another's, so they run side by side. Run from anywhere.
set -e
cd "$(dirname "$0")/.."
mkdir -p build-tests
jobs=
start() { # <name> <command...>: in the background, its output kept until it is done
  name=$1
  shift
  "$@" > "build-tests/$name.log" 2>&1 &
  jobs="$jobs $name:$!"
}
finish() {
  failed=0
  for job in $jobs; do
    result=ok
    wait "${job#*:}" || { result=FAILED failed=1; }
    echo "== ${job%:*}: $result"
    cat "build-tests/${job%:*}.log"
  done
  jobs=
  [ $failed = 0 ]
}
native() { # <name> <sources>
  g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined -Isrc $2 -o "build-tests/$1" && "build-tests/$1"
}
host() { # <name> <sources and libraries> <arguments, one run for each>
  name=$1 sources=$2
  shift 2
  i686-w64-mingw32-g++ -std=c++20 -O1 -g -Wall -Wextra -mstackrealign -static -Isrc -Iexternal/fcse $sources \
    -o "build-tests/$name.exe" || return 1
  for arguments; do
    wine "build-tests/$name.exe" "$dunia" $arguments || return 1
  done
}

start arm native arm tests/arm.cpp
start logic native logic "tests/logic.cpp src/controls.cpp"
start detect native detect tests/detect.cpp
start scope native scope tests/scope.cpp
start gear native gear tests/gear.cpp
start shaders native shaders tests/screen.cpp
[ -n "${FC2_DUNIA:-}" ] || { finish; echo "FC2_DUNIA is not set to the game's Dunia.dll, so the plugin itself was not run"; exit 0; }
[ -f "$FC2_DUNIA" ] || { echo "FC2_DUNIA: no such file: $FC2_DUNIA" >&2; exit 1; }
# Without the second, a new Wine prefix rewrites the desktop's own file associations.
export WINEDEBUG=-all WINEDLLOVERRIDES="winemenubuilder.exe="
dunia=$(winepath -w "$FC2_DUNIA")
i686-w64-mingw32-windres -I src src/sound_data.rc build-tests/sound_data.o
# The pictures are for looking at: build-tests/pictures.
mkdir -p build-tests/pictures
i686-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -mstackrealign -static -Isrc -Iexternal/fcse \
  tests/screen.cpp src/screen.cpp -o build-tests/screen.exe -ld3d9
start screen-1920 wine build-tests/screen.exe build-tests/pictures 1920
for part in 1 2 3; do
  start screen-3840-$part wine build-tests/screen.exe build-tests/pictures 3840:$part
done
start detect-game host detect tests/detect.cpp\ src/detect.cpp "" overhaul
start scope-game host scope "tests/scope.cpp src/scope.cpp src/scope_frame.cpp src/scope_model.cpp src/attachment.cpp" ""
start gear-game host gear "tests/gear.cpp src/gear.cpp" ""
start arm-game host arm tests/arm_game.cpp ""
start input-game host input tests/input.cpp ""
start worn-game host worn tests/worn.cpp ""
start crate-game host crate tests/crate.cpp ""
start pace-game host pace tests/pace.cpp ""
start pages-game host pages "tests/pages.cpp src/pages.cpp" ""
[ ! -f "$(dirname "$FC2_DUNIA")/FCSE.exe" ] || start addresses python3 -I tests/addresses.py "$(dirname "$FC2_DUNIA")/FCSE.exe" src
start goggles-game host goggles "tests/goggles.cpp -ld3d9" ""
start heat-game host heat "tests/heat.cpp -ld3dx9_36 -ld3d9" build-tests/heat.png
finish
# On its own: it times how long the game would wait. Its only argument is a file to record to.
start sound-game sh -c 'i686-w64-mingw32-g++ -std=c++20 -O1 -g -Wall -Wextra -mstackrealign -static -Isrc -Iexternal/fcse \
  tests/sound.cpp build-tests/sound_data.o -o build-tests/sound.exe -lwinmm && wine build-tests/sound.exe'
finish
