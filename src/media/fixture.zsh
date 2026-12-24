#!/bin/zsh -f
# 24 silent synthetic gray levels. No game data or third-party media.
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
out=${1:A}
mkdir -p "$out"
ffmpeg -v error -nostdin -f lavfi -i 'nullsrc=size=2560x1440:rate=30,geq=lum=16+8*N:cb=128:cr=128' \
  -an -c:v libx264 -pix_fmt yuv420p -profile:v high -level:v 5.0 -preset veryfast \
  -threads 1 -qp 18 -g 12 -bf 0 -x264-params 'aud=1:repeat-headers=1:scenecut=0' \
  -frames:v 24 -f h264 "$out/HSRGray.h264"
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -Werror -O2 -static -municode -s \
  -Wl,--no-insert-timestamp "${0:A:h}/tests/transform.cpp" -o "$out/HSRVideo.exe" -lmfplat -lmfuuid -lole32 -luuid
