#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
CONFIG="$HOME/Library/Preferences/org.videolan.vlc/vlcrc"

if pgrep -x VLC >/dev/null; then
    echo "请先完全退出 VLC，再运行此脚本" >&2
    exit 1
fi
if [ ! -f "$CONFIG" ]; then
    echo "没有找到 VLC 配置: $CONFIG" >&2
    exit 1
fi

mkdir -p "$ROOT/backup"
BACKUP="$ROOT/backup/vlcrc-$(date +%Y%m%d-%H%M%S)"
cp "$CONFIG" "$BACKUP"

python3 - "$CONFIG" <<'PY'
import re
import sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as handle:
    lines = handle.readlines()

output = []
found = False
for line in lines:
    if re.match(r"^\s*#?\s*audio-visual\s*=", line):
        if not found:
            output.append("audio-visual=lyricsviz\n")
            found = True
        continue
    output.append(line)
if not found:
    output.append("audio-visual=lyricsviz\n")
with open(path, "w", encoding="utf-8") as handle:
    handle.writelines(output)
PY

echo "已将默认音频可视化设为 FLAC / MP3 Lyrics。原配置备份在: $BACKUP"
