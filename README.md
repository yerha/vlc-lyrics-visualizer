# FLAC / MP3 Lyrics for VLC

一个给 macOS 版 VLC 3.0.24 用的原生音频可视化插件。它读取当前 FLAC 的 Vorbis Comment `LYRICS` 标签，或 MP3 的 ID3v2 `USLT` / `TXXX:LYRICS` 标签，解析 LRC 时间戳，并直接在 VLC 的可视化画面里显示歌词。

界面采用 Muci 双栏皮肤的风格：背景是专辑封面放大并高斯模糊、压暗后的画面；左栏纵向排列封面的清晰图、曲名、艺人、专辑及播放进度；右栏是左对齐的歌词，当前行高亮，前后行按距离逐级变淡。歌词列会一直显示到左栏时间行的下边界附近。

不生成 SRT，不建立音乐库，不修改音乐文件，不需要联网。

![FLAC 实际渲染画面](docs/preview-flac.png)

![MP3 实际渲染画面](docs/preview-mp3.png)

## 已验证

- VLC 3.0.24，本机 macOS 27.2.1，Apple Silicon；插件部署目标设为 macOS 11.0。
- 读取了测试 FLAC 的 27 行歌词，使用 `[mm:ss.xx]` 时间标签。
- 从 00:37 开始播放时，37.220 秒选中第二行；跨过 44.71 秒后自动切到第三行。
- 读取了测试 MP3 的 69 行 `USLT` 歌词；从 00:14 开始播放时，14.49 秒切到下一行。
- 从 FLAC 的 `PICTURE` 和 MP3 的 `APIC` 帧读取专辑封面；无封面时左栏使用深色占位图。
- 画面按 2560×1440 渲染后交给 VLC 显示，Retina 屏幕上文字边缘更清晰；界面按 1280×720 的布局坐标绘制。
- 在独立的 `VLC-Test.app` 副本里，用 macOS LaunchServices 启动也能加载插件。
- 保存为 `audio-visual=lyricsviz` 后，不传任何可视化命令行参数也能自动启用。
- 菜单补丁生效后，VLC 运行时的可视化选择列表实际出现 `lyricsviz - FLAC / MP3 Lyrics`；选中它后插件被加载并显示当前歌词行。

## 菜单入口

原版 VLC 3.0.24 的 macOS 界面把“音频 → 可视化”子菜单写死，只列出几个内置效果，不会自动枚举第三方 `visualization` 模块。只安装插件时，它只会出现在音频可视化首选项里。

本项目在 `patches/vlc-3.0.24-lyrics-menu.patch` 中给 VLC 3.0.24 加上了这个菜单项，并提供了匹配的 `prebuilt/libvlccore.9.dylib`。`install.sh` 会把该库和插件一起装进 VLC。播放 FLAC 或 MP3 时，进入 `音频 → 可视化 → FLAC / MP3 Lyrics` 即可。

修改 `libvlccore` 比只安装插件更深入，因此只针对 VLC 3.0.24 arm64。`install.sh` 会先备份整个原应用；升级或重装 VLC 后会回到原版，需要重新安装匹配的版本。

当前版本解析带 LRC 时间标签的文本：FLAC 读取 Vorbis Comment 的 `LYRICS`、`SYNCEDLYRICS`、`UNSYNCEDLYRICS`；MP3 读取 ID3v2.3/2.4 的 `USLT` 或 `TXXX:LYRICS`。纯文本歌词、MP3 `SYLT`、侧挂 `.lrc` 文件均未支持。

## 在独立副本中试用

```bash
cd ~/dev/vlc-lyrics-visualizer
./install.sh test
open VLC-Test.app
```

播放一个带歌词标签的 FLAC 或 MP3，然后打开 `音频 → 可视化 → FLAC / MP3 Lyrics`。如果希望以后启动时自动启用，在 VLC 偏好设置的音频部分把“可视化”选为 `FLAC / MP3 Lyrics`，然后重启 VLC。也可以用命令行直接验证：

```bash
./VLC-Test.app/Contents/MacOS/VLC --audio-visual=lyricsviz "/path/to/song.flac"
```

## 装进现有的 VLC

先完全退出 VLC，然后：

```bash
cd ~/dev/vlc-lyrics-visualizer
./install.sh system
```

脚本会先把原 VLC 备份到 `backup/VLC-original.app`，再安装插件和菜单补丁并重新进行本机 ad-hoc 签名。装上后播放音频，再从 `音频 → 可视化 → FLAC / MP3 Lyrics` 选择。也可以退出 VLC 后运行：

```bash
./set-preference.sh
```

它会把 `audio-visual=lyricsviz` 写入 VLC 配置并备份原配置。这个设置会让所有音频默认使用该可视化；不支持的文件会显示对应提示。

## 构建

插件直接链接已安装 VLC 的 `libvlccore`，用 VLC 3.0.24 的头文件编译：

```bash
cd ~/dev/vlc-lyrics-visualizer
./build.sh
./tests/test.sh
```

源码在 `src/lyricsviz.c`、`src/lyrics.c`、`src/id3lyrics.c`、`src/artwork.c`、`src/cover.m`、`src/render.c`。`install.sh` 修改了应用签名，所以以后用官方方式重装或升级 VLC 后，需要重新构建并安装匹配的插件。

`patches/README.md` 记录了菜单补丁的内容、编译选项和校验信息。预编译的 `prebuilt/libvlccore.9.dylib` 是 VLC 3.0.24 的 arm64 版本。

要撤销对正式版 VLC 的修改，完全退出 VLC 后，可以用 `backup/VLC-original.app` 覆盖回去，并恢复 `backup/` 中的 `vlcrc-*`；也可以直接重新安装官方 VLC 3.0.24。若安装时跳过了备份，则重新安装官方 VLC 恢复。

本插件代码采用 GPL-2.0-or-later；随附的 VLC 头文件沿用 VLC 的许可证，见 `LICENSE` 和 `LICENSE.LGPL`。
