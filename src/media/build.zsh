#!/bin/zsh -f
# Build one native ARM decoder against Preview's existing GStreamer libraries.
emulate -L zsh
setopt ERR_EXIT NO_UNSET PIPE_FAIL
export LC_ALL=C
umask 022
here=${0:A:h}
cache=${HSR_MEDIA_CACHE:-$here/../../.build/media-sources}
if [[ -z ${HSR_MEDIA_CACHE:-} && -d "$here/upstream" ]]; then cache="$here/upstream"; fi
sdk="${HSR_PREVIEW_APP:-/Applications/CrossOver Preview.app}/Contents/SharedSupport/CrossOver/lib/aarch64"
glib=${HSR_GLIB:-/opt/homebrew/opt/glib}
[[ $# == 1 && $1 == /* && $(uname -m) == arm64 && -x "$glib/bin/glib-mkenums" && -d "$sdk" ]]
mkdir -p "$1" "$cache"
dst=${1:A}
cache=${cache:A}
# FFmpeg configure requires a working directory without spaces.
work=$(mktemp -d /private/tmp/hsr-codec.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
while read -r hash archive; do
  file="$cache/$archive"
  if [[ ! -f "$file" ]]; then
    case "$archive" in
      ffmpeg-*) url="https://ffmpeg.org/releases/$archive" ;;
      *) url="https://gstreamer.freedesktop.org/src/${archive%-1.28.4.tar.xz}/$archive" ;;
    esac
    curl --proto '=https' --proto-redir '=https' --http1.1 --fail --location --retry 3 \
      --connect-timeout 15 --max-time 240 --silent --show-error "$url" -o "$archive"
    [[ $(shasum -a 256 "$archive" | cut -d' ' -f1) == "$hash" ]]
    mv "$archive" "$file"
  fi
  [[ -f "$file" && ! -L "$file" && $(shasum -a 256 "$file" | cut -d' ' -f1) == "$hash" ]] || {
    print -u2 "源码校验失败 $archive"; exit 1
  }
  tar -xJf "$file"
done < "$here/sources.sha256"
(
  cd ffmpeg-7.1.6
  ./configure --prefix=/usr --cc=clang --arch=arm64 --disable-autodetect --disable-all --enable-avcodec --enable-avutil --enable-decoder=h264 --enable-parser=h264 --enable-pthreads --enable-pic --disable-debug --disable-doc --disable-network --disable-programs --disable-shared --enable-static --disable-gpl --disable-nonfree --disable-version3 --extra-cflags='-O3 -mmacosx-version-min=27.0'
  make -j 8 libavcodec/libavcodec.a libavutil/libavutil.a
)
"$here/compile.zsh" "$sdk" "$glib"
install -m 644 plugin/libgstlibav.dylib "$dst/"
