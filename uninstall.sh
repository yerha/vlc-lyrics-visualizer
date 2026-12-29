#!/bin/bash
set -euo pipefail

PLUGIN_DIR="$HOME/Library/Application Support/vlc-lyrics/plugins"
PLIST="$HOME/Library/LaunchAgents/com.yerha.vlc-lyrics.plugin-path.plist"
LABEL="com.yerha.vlc-lyrics.plugin-path"

if launchctl print "gui/$(id -u)/$LABEL" >/dev/null 2>&1; then
    launchctl bootout "gui/$(id -u)/$LABEL" >/dev/null 2>&1 || true
fi
launchctl unsetenv VLC_PLUGIN_PATH >/dev/null 2>&1 || true
rm -f "$PLIST"
if [ -d "$PLUGIN_DIR" ]; then
    rm -rf -- "$PLUGIN_DIR"
fi

echo "已移除用户级 VLC 插件和 VLC_PLUGIN_PATH 启动项。"
echo "VLC.app 未被修改。如果已在偏好设置中选择了 FLAC / MP3 Lyrics，请改回其他可视化或禁用。"
