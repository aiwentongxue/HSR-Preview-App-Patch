#!/bin/zsh -f
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
umask 022
cd -- "${0:A:h:h}"
[[ $(uname -s) == Darwin && $(uname -m) == arm64 ]]
[[ ${1:-} == --tool-only ]] || scripts/build-payload.zsh
(cd payload && shasum -a 256 -c ../checksums/payload.sha256)
mkdir -p tools
export CGO_ENABLED=1 GOOS=darwin GOARCH=arm64 MACOSX_DEPLOYMENT_TARGET=27.0 CGO_CFLAGS="-O2 -mmacosx-version-min=27.0" CGO_LDFLAGS="-O2 -mmacosx-version-min=27.0"
go build -trimpath -buildvcs=false -ldflags='-s -w -buildid=' -o tools/hsr-preview-app-patch .
codesign --force --sign - --timestamp=none tools/hsr-preview-app-patch
codesign --verify --strict tools/hsr-preview-app-patch
(cd tools && shasum -a 256 hsr-preview-app-patch > hsr-preview-app-patch.sha256)
tools/hsr-preview-app-patch --help
