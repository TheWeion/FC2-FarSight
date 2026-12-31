#!/bin/sh
# Makes the models from nothing: meshes, maps, .blend files, the game's files in layer/, the icons and check renders.
#   BLENDER=blender JACKALL="dotnet jackall-cli.dll" [GAME=<install folder>] art/build.sh <work folder> [name...]
# The renders are left in the work folder. Needs Python with Pillow.
set -e
art=$(cd "$(dirname "$0")" && pwd)
root=$(dirname "$art")
mkdir -p "$1/back"
work=$(cd "$1" && pwd)
shift
[ $# -gt 0 ] || set -- pnv57e pvs5 pvs7 pvs15 thermal160 thermal320 psq20 module_nv module_thermal sight_nato sight_soviet sight_pvs17 sight_malysh
blend() {
  script=$1; shift
  ${BLENDER:-blender} -b -t 3 --python-exit-code 1 -P "$art/$script" -- "$@" > "$work/log.txt" 2>&1 || { cat "$work/log.txt"; exit 1; }
  grep "^BAKED\|^PACKED\|^BACK\|^WORN\|^UNDER" "$work/log.txt" || true
}

python3 -B "$art/plates.py" "$work"
for name; do
  [ -n "$KEEP_BAKES" ] || blend bake.py "$work" "$name"
  mkdir -p "$art/blend"
  cp "$work/$name.blend" "$art/blend/"
  blend export.py "$work" "$name"
  for stem in "$name" "${name}_ground" "${name}_switch" "${name}_up" "${name}_down"; do
    [ -f "$work/$stem.fc2model" ] || continue
    $JACKALL fc2model extract "$work/$stem.fc2model" -o "$root/layer" --all > /dev/null
    # Read back from the layer alone, for check.py to compare.
    $JACKALL fc2model export "$root/layer/mods/graphics/objects/nightvision/$name/$stem.xbg" -o "$work/back/$stem.fc2model" > /dev/null
    python3 -c 'import sys, zipfile, os
pack = zipfile.ZipFile(sys.argv[1])
for f in pack.namelist():
    if f.endswith(".png"): open(os.path.join(sys.argv[2], os.path.basename(f)), "wb").write(pack.read(f))' "$work/back/$stem.fc2model" "$work/back"
    blend check.py "$work/back" "$work" "$work" "$stem"
  done
  blend render.py "$work" icon "$name"
done
# Worn on the head: fitted to the game's own heads, so it needs GAME, the install folder. Only their measures are used.
if [ -n "$GAME" ]; then
  mkdir -p "$work/bodies"
  for body in andrehyppolite frankbilders hakimechebbi josipidromeno martyalencar paulferenc quarbani warrenclyde xianyongbai; do
    [ -f "$work/bodies/$body.fc2model" ] || $JACKALL fc2model export -g "$GAME" graphics/actors/buddy_$body/$body.xbg \
      --rig graphics/characters/_common/pelvis_ref.skeleton -o "$work/bodies/$body.fc2model" > /dev/null
  done
  blend worn.py "$work"
  for name in pnv57e pvs5 pvs7 pvs15 thermal160 thermal320 psq20; do
    for stem in "${name}_band" "${name}_optic" "${name}_switch" "${name}_mount" "${name}_dial" "${name}_dim" "${name}_prev" "${name}_rest"; do
      [ -f "$work/$stem.fc2model" ] || continue
      $JACKALL fc2model extract "$work/$stem.fc2model" -o "$root/layer" --all > /dev/null
      $JACKALL fc2model export "$root/layer/mods/graphics/objects/nightvision/$name/$stem.xbg" -o "$work/back/$stem.fc2model" > /dev/null
      blend check.py "$work/back" "$work" "$work" "$stem"
    done
  done
fi
python3 - "$work" "$root/assets/icons" <<'PY'
import glob, os, sys
from PIL import Image, ImageFilter
for path in glob.glob(sys.argv[1] + "/icon_*.png"):
    icon = Image.open(path).convert("RGBA").resize((256, 128), Image.LANCZOS)
    sharp = icon.convert("RGB").filter(ImageFilter.UnsharpMask(0.8, 60, 0))
    sharp.putalpha(icon.getchannel("A"))
    sharp.save(os.path.join(sys.argv[2], os.path.basename(path)[5:]), optimize=True)
PY
