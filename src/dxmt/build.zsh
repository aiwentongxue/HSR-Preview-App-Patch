#!/bin/zsh -f
# Local rebuild only. Never touches a bottle or a game installation.
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
umask 077
cd -- "${0:A:h}"
CXX="$(command -v x86_64-w64-mingw32-g++)" || { print -ru2 "需要 MinGW-w64 的 x86_64-w64-mingw32-g++。"; exit 1; }
out="${1:-$PWD/build}"
[[ "$out" = /* ]] || { print -ru2 '请指定空的绝对路径，或省略路径。'; exit 64; }
[[ ! -e "$out" && ! -L "$out" ]] || { print -ru2 '输出目录已存在，换一个新目录以免覆盖。'; exit 1; }
mkdir -m 700 "$out"
typeset -a flags
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -static -s -Wl,--no-insert-timestamp)
"$CXX" $flags -shared -Wl,--image-base,0x231db0000 -Isrc src/driver.cpp -o "$out/d3d11.dll" -ldxgi -ldxguid -luuid -lgdi32
"$CXX" $flags -municode tests/graphics-probe.cpp -o "$out/graphics-probe.exe" -lwintrust -ldxguid -luuid
"$CXX" $flags -std=c++20 -Wno-unused-parameter -shared -Wl,--image-base,0x238420000 -Isrc src/nvngx.cpp -o "$out/nvngx.dll" -ldxguid -luuid
"$CXX" $flags -Isrc tests/temporal.cpp -o "$out/temporal.exe" -ld3d11 -ldxgi -ldxguid -luuid -lgdi32
for test in window lifetime; do
    "$CXX" $flags -Isrc "tests/$test.cpp" -o "$out/$test.exe" -ld3d11 -ldxgi -ldxguid -luuid -lgdi32
done
cd "$out"
shasum -a 256 d3d11.dll nvngx.dll temporal.exe graphics-probe.exe window.exe lifetime.exe
