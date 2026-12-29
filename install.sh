#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
SOURCE_APP="${SOURCE_VLC_APP:-/Applications/VLC.app}"
MODE="${1:-}"

if [ "$MODE" != "test" ] && [ "$MODE" != "system" ]; then
    echo "用法: $0 test|system" >&2
    exit 2
fi

if [ "$MODE" = "test" ]; then
    TARGET="$ROOT/VLC-Test.app"
    if [ -d "$ROOT/VLC-Test.app" ] && pgrep -f "$ROOT/VLC-Test.app/Contents/MacOS/VLC" >/dev/null; then
        echo "请先退出 VLC-Test.app" >&2
        exit 1
    fi
else
    TARGET="$SOURCE_APP"
    if pgrep -x VLC >/dev/null; then
        echo "请先完全退出 VLC" >&2
        exit 1
    fi
fi

VERSION="$(defaults read "$TARGET/Contents/Info.plist" CFBundleShortVersionString 2>/dev/null || true)"
if [ "$VERSION" != "3.0.24" ]; then
    echo "此插件只针对 VLC 3.0.24，当前是: $VERSION" >&2
    exit 1
fi
if ! lipo -archs "$TARGET/Contents/MacOS/VLC" | grep -qw arm64; then
    echo "此插件只针对 Apple Silicon (arm64)" >&2
    exit 1
fi

VLC_APP="$SOURCE_APP" "$ROOT/build.sh"

if [ "$MODE" = "test" ]; then
    rm -rf "$ROOT/VLC-Test.app"
    ditto "$SOURCE_APP" "$ROOT/VLC-Test.app"
else
    mkdir -p "$ROOT/backup"
    if [ ! -d "$ROOT/backup/VLC-original.app" ]; then
        ditto "$SOURCE_APP" "$ROOT/backup/VLC-original.app"
    fi
fi

PLUGIN="$TARGET/Contents/MacOS/plugins/liblyricsviz_plugin.dylib"
cp "$ROOT/build/liblyricsviz_plugin.dylib" "$PLUGIN"
rm -f "$TARGET/Contents/MacOS/plugins/plugins.dat"
codesign --force --sign - "$PLUGIN"
CORE="$TARGET/Contents/MacOS/lib/libvlccore.9.dylib"
cp "$ROOT/prebuilt/libvlccore.9.dylib" "$CORE"
codesign --force --sign - "$CORE"
codesign --force --sign - --preserve-metadata=entitlements "$TARGET"
codesign --verify --deep --strict "$TARGET"

echo "已安装 FLAC / MP3 Lyrics 插件及菜单补丁到: $TARGET"
