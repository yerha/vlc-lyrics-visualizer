#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
VLC_APP="${VLC_APP:-/Applications/VLC.app}"
VLC_LIB="$VLC_APP/Contents/MacOS/lib"
VLC_INCLUDE="$ROOT/vendor/vlc-3.0.24-include"
OUTPUT="$ROOT/build/liblyricsviz_plugin.dylib"
TEMP="$OUTPUT.tmp"
trap 'rm -f "$TEMP"' EXIT

mkdir -p "$ROOT/build"

clang -bundle -fPIC -arch arm64 -mmacosx-version-min=11.0 -O2 \
    -DMODULE_STRING='"lyricsviz"' -D__PLUGIN__ \
    -I"$VLC_INCLUDE" \
    -I"$ROOT/src" \
    "$ROOT/src/lyricsviz.c" "$ROOT/src/lyrics.c" "$ROOT/src/id3lyrics.c" \
    "$ROOT/src/artwork.c" "$ROOT/src/render.c" "$ROOT/src/cover.m" \
    -L"$VLC_LIB" -lvlccore \
    -framework CoreFoundation -framework CoreGraphics -framework CoreText \
    -framework ImageIO -framework CoreImage -framework Foundation \
    -Wl,-rpath,"$VLC_LIB" \
    -o "$TEMP"

codesign --force --sign - "$TEMP"
mv -f "$TEMP" "$OUTPUT"
trap - EXIT
echo "$OUTPUT"
