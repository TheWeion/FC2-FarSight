#!/bin/sh
# Compiles src/shaders/*.hlsl, or those named, into <name>.h, each for the profile its first line gives
# ("// ps_2_a") as k<Name>Shader. FC2_D3DX names Microsoft's 32-bit d3dx9_36.dll, which the game's
# installers/DirectX/Nov2007_d3dx9_36_x86.cab holds: Wine's own compiler writes shaders that Windows refuses.
set -e
cd "$(dirname "$0")/.."
[ -f "${FC2_D3DX:-}" ] || { echo "FC2_D3DX is not set to Microsoft's d3dx9_36.dll" >&2; exit 1; }
# Wine's builtin says so in its header, and would otherwise do the work unnoticed.
! head -c 256 "$FC2_D3DX" | grep -q "Wine" || { echo "FC2_D3DX is Wine's own, not Microsoft's" >&2; exit 1; }
out=$(mktemp -d)
trap 'rm -r "$out"' EXIT
cp "$FC2_D3DX" "$out/d3dx9_36.dll"
i686-w64-mingw32-g++ -std=c++20 -O1 -static tools/compile_shader.cpp -o "$out/compile_shader.exe"
[ $# -gt 0 ] || set -- src/shaders/*.hlsl
for file; do
  name=$(basename "$file" .hlsl)
  profile=$(sed -n '1s#^// *\([pv]s_[0-9]_[0-9ab]\).*#\1#p' "src/shaders/$name.hlsl")
  [ -n "$profile" ] || { echo "$name.hlsl: its first line names no profile" >&2; exit 1; }
  symbol=k$(echo "$name" | sed -E 's/(^|_)([a-z])/\U\2/g')Shader
  WINEDLLOVERRIDES="d3dx9_36=n;winemenubuilder.exe=" WINEDEBUG=-all wine "$out/compile_shader.exe" "src/shaders/$name.hlsl" "src/shaders/$name.h" "$symbol" "$profile"
done
