#!/bin/sh
# Compile only the mod-owned shader with Microsoft's d3dcompiler_43.dll: on
# Windows directly, elsewhere in an explicit Wine/Proton prefix that has the
# native DLL installed (winetricks d3dcompiler_43). Wine's built-in compiler
# writes bytecode that Windows' Direct3D 9 rejects.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tool_dir=$(mktemp -d "$root/tools/.edge-aa.XXXXXX")
tool="$tool_dir/edge_aa_compile.exe"
trap 'rm -f "$tool"; rmdir "$tool_dir"' EXIT
trap 'exit 1' HUP INT TERM
i686-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -static "$root/tools/edge_aa_compile.cpp" \
  -o "$tool"
case $(uname -s) in
MINGW* | MSYS* | CYGWIN*)
  "$tool" "$(cygpath -w "$root/src/edge_aa.hlsl")" "$(cygpath -w "$root/src/edge_aa_bytecode.hpp")"
  ;;
*)
  prefix=${GURUMIN_WINEPREFIX:?set GURUMIN_WINEPREFIX to a Wine prefix with native d3dcompiler_43}
  input=$(WINEPREFIX="$prefix" winepath -w "$root/src/edge_aa.hlsl")
  output=$(WINEPREFIX="$prefix" winepath -w "$root/src/edge_aa_bytecode.hpp")
  WINEPREFIX="$prefix" WINEDLLOVERRIDES=d3dcompiler_43=n wine "$tool" "$input" "$output"
  ;;
esac
