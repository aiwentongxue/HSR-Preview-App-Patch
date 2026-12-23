#!/bin/zsh -f
# Build independent copies in a new folder. No Wine or game session is required.
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
umask 077
here="${0:A:h}"
dst="${1:-$here/build}"
[[ "$dst" = /* && ! -e "$dst" && ! -L "$dst" ]] || { print -ru2 '请指定新的绝对路径，以免覆盖已有文件。'; exit 64; }
cd -- "$here/src"
mkdir -m 700 "$dst"
obj=$(mktemp -d "$dst/metal-build.XXXXXXXX")
trap 'rm -f -- "$obj/MetalFactory.o"; rmdir -- "$obj"' EXIT
xcrun clang -std=c11 -c -fobjc-arc -fblocks -arch arm64 -mmacosx-version-min=27.0 -Wall -Wextra -Werror -O2 -fvisibility=hidden MetalFactory.m -o "$obj/MetalFactory.o"
xcrun clang++ -std=c++17 -fobjc-arc -fblocks -framework Metal -framework Foundation -framework QuartzCore -arch arm64 -mmacosx-version-min=27.0 -Wall -Wextra -Werror -O2 -dynamiclib -fvisibility=hidden -Wl,-install_name,@rpath/MetalFactory.so "$obj/MetalFactory.o" shared.mm -o "$dst/MetalFactory.so"
codesign --force --sign - --timestamp=none "$dst/MetalFactory.so"
x86_64-w64-mingw32-g++ -std=c++17 -shared -static -O2 -Wall -Wextra -Werror -s -Wl,--no-insert-timestamp -Wl,--image-base,0x232db0000 driver.cpp -o "$dst/d3d11.dll" -ldxgi -ldxguid -luuid -lgdi32
cd -- "$here"
typeset -a flags
flags=(-std=c++17 -static -O2 -Wall -Wextra -Werror -s -Wl,--no-insert-timestamp)
x86_64-w64-mingw32-g++ $flags -municode tests/graphics-probe.cpp -o "$dst/graphics-probe.exe" -lwintrust -ldxguid -luuid
for test in window lifetime; do
    x86_64-w64-mingw32-g++ $flags -Isrc "tests/$test.cpp" -o "$dst/$test.exe" -ld3d11 -ldxgi -ldxguid -luuid -lgdi32
done
x86_64-w64-mingw32-g++ $flags -Isrc tests/bench.cpp -o "$dst/bench.exe" -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 -ld3dcompiler_47
cd -- "$dst"
shasum -a 256 d3d11.dll MetalFactory.so graphics-probe.exe lifetime.exe window.exe bench.exe
