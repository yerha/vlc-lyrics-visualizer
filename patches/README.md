# VLC 3.0.24 菜单补丁

VLC 3.0.24 的 macOS 原生界面从音频输出对象的 `visual` 变量读取“音频 → 可视化”子菜单。该变量原先只列内置效果，不会枚举第三方 `visualization` 模块。

`vlc-3.0.24-lyrics-menu.patch` 对 VLC 3.0.24 源码做两处修改：

- `src/audio_output/output.c`：当 `lyricsviz` 模块存在时，给 `visual` 的选项列表追加 `FLAC / MP3 Lyrics`
- `src/audio_output/filters.c`：让选中该选项时直接把 `audio-visual` 设为 `lyricsviz`，跳过旧的 `visual` effect-list 路径

`prebuilt/libvlccore.9.dylib` 是用官方 VLC 3.0.24 源码和这个补丁构建的 arm64 版本。构建时启用了 gettext/NLS 和 macOS 原有本地化；关闭了本补丁不需要的第三方编解码模块。原始 VLC 3.0.24 的对应文件 SHA-256 为 `720eaa8b2664314f6d027a3934c76020affaecbdfda7e0d335d25658c730241c`。

临时构建目录中使用的 configure 参数：

```bash
PATH="/opt/homebrew/opt/gettext/bin:$PATH" ./configure \
  --prefix=/tmp/vlc-core-install --enable-nls \
  --with-libintl-prefix=/opt/homebrew/opt/gettext \
  --disable-sout --disable-lua --disable-vlm --disable-dbus \
  --disable-macosx --disable-macosx-avfoundation --disable-live555 \
  --disable-ncurses --disable-x264 --disable-fluidsynth --disable-dav1d \
  --disable-libva --disable-vdpau --disable-avcodec --disable-avformat \
  --disable-swscale --disable-postproc --disable-qt --disable-oss \
  --disable-alsa --disable-pulse --disable-jack --disable-sdl \
  --disable-sdl-image --disable-v4l2 --disable-gles2 --disable-egl \
  --disable-sparkle --disable-growl --disable-breakpad
make -C src fourcc_tables.h
make -C compat
make -C src libvlccore.la
```

在测试副本的运行时选择列表中，已实测出现 `lyricsviz - FLAC / MP3 Lyrics`，并且将 `visual` 设为 `lyricsviz` 后 VLC 会加载歌词可视化并显示当前歌词行。
