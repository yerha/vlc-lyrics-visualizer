#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
APP="${VLC_APP:-/Applications/VLC.app}"
PLUGIN_DIR="$HOME/Library/Application Support/vlc-lyrics/plugins"
PACKAGED_PLUGINS="$APP/Contents/MacOS/plugins"
PLUGIN_PATH="$PLUGIN_DIR:$PACKAGED_PLUGINS"
PLIST="$HOME/Library/LaunchAgents/com.yerha.vlc-lyrics.plugin-path.plist"
LABEL="com.yerha.vlc-lyrics.plugin-path"

if [ $# -gt 0 ]; then
    echo "用法: $0（无参数）" >&2
    exit 2
fi
if [ ! -x "$APP/Contents/MacOS/VLC" ]; then
    echo "找不到 VLC: $APP" >&2
    exit 1
fi

VERSION="$(defaults read "$APP/Contents/Info.plist" CFBundleShortVersionString 2>/dev/null || true)"
if [ "$VERSION" != "3.0.24" ]; then
    echo "此插件只针对 VLC 3.0.24，当前是: $VERSION" >&2
    exit 1
fi
ARCHS="$(lipo -archs "$APP/Contents/MacOS/VLC")"
case " $ARCHS " in
    *" arm64 "*) ;;
    *)
    echo "此插件只针对 Apple Silicon (arm64)" >&2
    exit 1
    ;;
esac
if ! codesign --verify --deep --strict "$APP" 2>/dev/null; then
    echo "当前 VLC.app 的签名不完整。请先用 brew reinstall --cask vlc 恢复官方版本。" >&2
    exit 1
fi
SIGNATURE="$(codesign -dv --verbose=2 "$APP" 2>&1 || true)"
case "$SIGNATURE" in
    *"Authority=Developer ID Application: VideoLAN"*) ;;
    *)
    echo "当前 VLC.app 不是 VideoLAN 官方签名版本。请先用 brew reinstall --cask vlc 恢复。" >&2
    exit 1
    ;;
esac
if [ -f "$APP/Contents/MacOS/plugins/liblyricsviz_plugin.dylib" ]; then
    echo "检测到旧版插件装在 VLC.app 内。请先用 brew reinstall --cask vlc 恢复官方版本。" >&2
    exit 1
fi

VLC_APP="$APP" "$ROOT/build.sh"

mkdir -p "$PLUGIN_DIR" "$HOME/Library/LaunchAgents"
PLUGIN_NEW="$PLUGIN_DIR/liblyricsviz_plugin.dylib.new"
cp "$ROOT/build/liblyricsviz_plugin.dylib" "$PLUGIN_NEW"
mv -f "$PLUGIN_NEW" "$PLUGIN_DIR/liblyricsviz_plugin.dylib"

cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>$LABEL</string>
    <key>ProgramArguments</key>
    <array>
        <string>/bin/launchctl</string>
        <string>setenv</string>
        <string>VLC_PLUGIN_PATH</string>
        <string>$PLUGIN_PATH</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
    <key>LimitLoadToSessionType</key>
    <string>Aqua</string>
</dict>
</plist>
EOF
plutil -lint "$PLIST" >/dev/null
launchctl setenv VLC_PLUGIN_PATH "$PLUGIN_PATH"
if launchctl print "gui/$(id -u)/$LABEL" >/dev/null 2>&1; then
    launchctl bootout "gui/$(id -u)/$LABEL" >/dev/null 2>&1 || true
fi
launchctl bootstrap "gui/$(id -u)" "$PLIST"

echo "插件已安装到: $PLUGIN_DIR"
echo "已设置 VLC_PLUGIN_PATH，并保留 VLC.app 自带的插件目录；VLC.app 本身没有被修改。"
if pgrep -x VLC >/dev/null 2>&1; then
    echo "VLC 正在运行；当前进程继续用旧插件，重新打开后加载新插件。"
fi
echo "如果 Python 程序已经打开，请重新启动它，让新环境变量生效。"
echo "然后在 VLC 偏好设置 → 音频 → 可视化里选择 FLAC / MP3 Lyrics。"
