#!/bin/zsh -f
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
umask 022
cd -- "${0:A:h:h}"
mkdir -p .build payload
job=$(mktemp -d "$PWD/.build/compile.XXXXXXXX")
src/dxmt/build.zsh "$job/dxmt" >"$job/dxmt.sha" & dx=$!
src/d3dmetal/build.zsh "$job/d3dmetal" >"$job/d3dmetal.sha"
wait $dx
src/media/build.zsh "$job/media" > "$job/media.log" || { tail -30 "$job/media.log"; exit 1; }
src/media/fixture.zsh "$job/media"
install -m 644 "$job/media"/{libgstlibav.dylib,HSRVideo.exe,HSRGray.h264} payload/
install -m 644 "$job/d3dmetal/MetalFactory.so" payload/
install -m 644 "$job/d3dmetal/d3d11.dll" payload/HSRMetal.dll
install -m 644 "$job/dxmt/d3d11.dll" payload/HSRDXMT.dll
install -m 644 "$job/d3dmetal/graphics-probe.exe" payload/HSRGPU.exe
install -m 644 "$job/d3dmetal/window.exe" payload/HSRWindow.exe
install -m 644 "$job/dxmt/temporal.exe" payload/HSRTemporal.exe
install -m 644 "$job/dxmt/nvngx.dll" payload/nvngx.dll
(cd payload && shasum -a 256 * | LC_ALL=C sort -k2) > checksums/payload.sha256
