#!/bin/sh
# Builds the plugin and packs dist/FC2-NightVision-<version>.zip and, for the scope modules and thermal sights,
# dist/FC2-NightVision-Scope-Modules-<version>.zip, laid out as JackAll and Vortex take a mod: plugins/ and mods/.
# Only the plugin and the layers go in: the FCSE header's licence does not allow it on mod sites.
set -eu
cd "$(dirname "$0")/.."
version=${1:?usage: scripts/dist.sh <version>}
# What tools/make_layer.py writes last, and what art/ makes. Without them a pair could be bought and never dropped.
for made in layer/mods/worlds/world2/generated/entitylibrary.fcb/OA_MissionPickups/MissionPickups/NightVision_psq20.xml \
  layer/mods/graphics/objects/nightvision/psq20/psq20.xbg \
  layer-modules/mods/worlds/world2/generated/entitylibrary.fcb/NightVision/ThermalSightSoviet.xml; do
  [ -f "$made" ] || { echo "$made is missing: run tools/make_layer.py" >&2; exit 1; }
done
rm -rf dist
# FCSE loads the folders in plugins/ by name, and this one has to come after aiming-overhaul: docs/scope.md.
mkdir -p dist/goggles/plugins/nightvision dist/modules
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
ninja -C build
cp build/NightVision.dll dist/goggles/plugins/nightvision/
i686-w64-mingw32-strip dist/goggles/plugins/nightvision/NightVision.dll
cp -r layer/mods dist/goggles/
cp -r layer-modules/mods dist/modules/
(cd dist/goggles && zip -qr "../FC2-NightVision-$version.zip" plugins mods)
(cd dist/modules && zip -qr "../FC2-NightVision-Scope-Modules-$version.zip" mods)
rm -r dist/goggles dist/modules
(cd dist && sha256sum ./*.zip | sed 's# \./# #' > SHA256SUMS && cat SHA256SUMS)
