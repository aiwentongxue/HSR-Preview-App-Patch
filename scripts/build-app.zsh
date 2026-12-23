#!/bin/zsh -f
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
umask 022
cd -- "${0:A:h:h}"
if [[ ${1:-} != --ui-only ]]; then scripts/build.zsh "$@"; fi
mkdir -p dist .build
out="${HSR_APP_OUTPUT:-$HOME/Library/Caches/HSR-Preview-App-Patch/Build}"
[[ "$out" == /* && ! -L "$out" ]]
mkdir -p "$out"
job=$(mktemp -d "$out/.App.XXXXXXXX")
app="$job/星穹铁道 Preview 补丁.app"
contents="$app/Contents"
res="$contents/Resources"
mkdir -p "$res" "$contents/Helpers" "$contents/MacOS" "$job/AppIcon.iconset"
(cd tools && shasum -a 256 -c hsr-preview-app-patch.sha256)
install -m 755 tools/hsr-preview-app-patch "$contents/Helpers/"
install -m 644 src/app/Info.plist "$contents/"
install -m 644 docs/使用说明.txt THIRD_PARTY_NOTICES.md "$res/"
mkdir "$res/licenses"
for x in licenses/*(.); do install -m 644 "$x" "$res/licenses/"; done
plutil -lint "$contents/Info.plist"
xcrun swift scripts/icon.swift "$job/AppIcon.iconset"
iconutil -c icns -o "$res/AppIcon.icns" "$job/AppIcon.iconset"
xcrun swiftc -parse-as-library -O -target arm64-apple-macosx27.0 src/app/PreviewPatch.swift -o "$contents/MacOS/HSRPreviewAppPatch"
# File Provider sometimes adds Finder layout metadata to a freshly built bundle.
if xattr "$app" | grep -qx com.apple.FinderInfo; then xattr -d com.apple.FinderInfo "$app"; fi
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict "$app"
if [[ -e "$out/${app:t}" ]]; then
  [[ ! -L "$out/${app:t}" && -f "$out/${app:t}/Contents/MacOS/HSRPreviewAppPatch" ]]
  mv "$out/${app:t}" "$job/Previous.app"
fi
mv "$app" "$out/"
codesign --verify --deep --strict "$out/${app:t}"
print -r -- "$out/${app:t}"
