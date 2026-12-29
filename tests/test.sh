#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/build"
clang -std=c17 -Wall -Wextra -Werror \
    -I"$ROOT/src" "$ROOT/src/lyrics.c" "$ROOT/tests/test_lyrics.c" \
    -o "$ROOT/build/test_lyrics"
"$ROOT/build/test_lyrics"
clang -std=c17 -Wall -Wextra -Werror \
    -I"$ROOT/src" "$ROOT/src/lyrics.c" "$ROOT/src/id3lyrics.c" \
    "$ROOT/tests/test_id3.c" -o "$ROOT/build/test_id3"
"$ROOT/build/test_id3"
