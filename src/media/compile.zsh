#!/bin/zsh -f
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
sdk="$1"
glib="$2"
ff=ffmpeg-7.1.6
av=gst-libav-1.28.4/ext/libav
python3 "${0:A:h}/prepare.py" "$glib/bin/glib-mkenums"
mkdir -p plugin
dst=plugin/libgstlibav.dylib
xcrun clang -std=gnu11 -arch arm64 -O3 -mmacosx-version-min=27.0 -dynamiclib \
  -Wl,-dead_strip -Wl,-install_name,@rpath/libgstlibav.dylib \
  -Wl,-exported_symbol,_gst_plugin_libav_get_desc -Wl,-exported_symbol,_gst_plugin_libav_register \
  -Wl,-rpath,@loader_path/../../aarch64 \
  -Iinclude -Igstreamer-1.28.4 -Igstreamer-1.28.4/libs -Igst-plugins-base-1.28.4/gst-libs \
  -I"$av" -I"$ff" -I"$glib/include/glib-2.0" -I"$glib/lib/glib-2.0/include" \
  -DGLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_78 -DGLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_78 \
  -DGST_USE_UNSTABLE_API -DHAVE_UNISTD_H=1 -DPACKAGE='"gst-libav"' -DPACKAGE_VERSION='"1.28.4"' \
  -DLIBAV_SOURCE='"FFmpeg 7.1.6"' -DGST_PACKAGE_NAME='"HSR Preview gst-libav"' \
  -DGST_PACKAGE_ORIGIN='"https://gstreamer.freedesktop.org/"' \
  entry.c video.c "$av"/{gstavcodecmap,gstavutils}.c \
  "$ff"/libavcodec/libavcodec.a "$ff"/libavutil/libavutil.a \
  -L"$sdk" -lgstpbutils-1.0 -lgstvideo-1.0 -lgstaudio-1.0 -lgstbase-1.0 -lgstreamer-1.0 -lgobject-2.0 -lglib-2.0 \
  -o "$dst"
# CrossOver SDK libraries advertise their build-time /opt/cxoffice IDs.
# Resolve only the private sibling ARM runtime when the plugin is loaded.
typeset -a changes
for dep in ${(f)"$(otool -L "$dst" | awk '/^\t\/opt\/cxoffice\/lib\/aarch64\//{print $1}')"}; do
  [[ -f "$sdk/${dep:t}" ]]
  changes+=(-change "$dep" "@rpath/${dep:t}")
done
strip -x "$dst"
if (( ${#changes} )); then install_name_tool "$changes[@]" "$dst"; fi
otool -L "$dst" | awk 'NR>1 && $1 !~ /^(@rpath\/|\/usr\/lib\/libSystem\.)/ {print "Unexpected dependency: " $1; exit 1}'
codesign --force --sign - --timestamp=none "$dst"
codesign --verify --strict "$dst"
[[ $(lipo -archs "$dst") == arm64 ]]
otool -L "$dst"
