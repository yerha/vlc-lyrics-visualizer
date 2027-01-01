# FLAC / MP3 Lyrics for VLC

一个给 macOS 版 VLC 3.0.24 用的原生音频可视化插件。它读取当前 FLAC 的 Vorbis Comment `LYRICS` 标签，或 MP3 的 ID3v2 `USLT` / `TXXX:LYRICS` 标签，解析 LRC 时间戳，并直接在 VLC 的可视化画面里显示歌词。

界面采用 Muci 双栏皮肤的风格：背景是专辑封面放大并高斯模糊、压暗后的画面；左栏纵向排列封面的清晰图、曲名、艺人、专辑及播放进度；右栏是左对齐的歌词，当前行高亮，前后行按距离逐级变淡。歌词列会一直显示到左栏时间行的下边界附近。

曲名过长时会缩小并折成最多两行，仍放不下时以省略号截断；艺人、专辑行也会限制在左栏宽度内。

不生成 SRT，不建立音乐库，不修改音乐文件，不需要联网。

![FLAC 实际渲染画面](docs/preview-flac.png)

![MP3 实际渲染画面](docs/preview-mp3.png)

## 安装与启用

插件以用户级方式加载，不改 `/Applications/VLC.app`，也不改它的签名：

```bash
cd ~/dev/vlc-lyrics-visualizer
./install.sh
```

脚本会：

- 把插件放到 `~/Library/Application Support/vlc-lyrics/plugins/`
- 创建 LaunchAgent，让以后通过 Finder 启动 VLC 时也带上 `VLC_PLUGIN_PATH`
- 把 `VLC_PLUGIN_PATH` 设为“用户插件目录:VLC.app 自带插件目录”，两者缺一不可
- 在当前登录会话设置同一个环境变量

`VLC_PLUGIN_PATH` 只指向用户插件目录时，python-vlc 不会再把 `/Applications/VLC.app/Contents/MacOS/plugins` 加进搜索路径，进程内所有 VLC 模块都会找不到，播放媒体会立刻进入 `Ended`。安装脚本会同时保留 VLC.app 自带的插件目录，避免影响依赖 python-vlc 的程序。修改环境变量后，已经启动的终端或 Python 程序需要重新打开才能取得新值。

构建产物会先写到临时文件再原子替换，所以 VLC 运行中也可以执行 `./install.sh`；当前进程继续用旧插件，重新打开 VLC 后才加载新插件。不要用 `cp` 之类的方式直接覆盖正在加载的 dylib，那会让 macOS 以代码签名失效终止 VLC。

完全退出 VLC 再打开，然后进入：

**`VLC → 偏好设置 → 音频 → 可视化`**，选择 **FLAC / MP3 Lyrics**。

选中 FLAC / MP3 Lyrics 后，插件会检查当前输入：有视频轨时不创建歌词画面，纯音频才显示，因此观看视频时不需要切换到“禁用”。

“自动”表示由 VLC 从优先级大于 0 的可视化模块中挑选。VLC 3.0.24 的内置可视化模块（如 Goom、libvisual）与本插件的优先级都是 0，所以“自动”不会显示任何可视化，音频也一样。请明确选择 FLAC / MP3 Lyrics；需要看视频且不显示歌词时，也可以保持选择插件。

设置里的可视化下拉框会动态枚举插件，所以不需要改 VLC 核心。VLC 3.0.24 的 macOS 版把 `音频 → 可视化` 子菜单写死了，因此**该子菜单不会出现这一项**。若想从命令行或配置文件直接启用，可使用 `audio-visual=lyricsviz`，或者退出 VLC 后运行 `./set-preference.sh`。

Homebrew 安装的官方 VLC 仍然由 Homebrew 管理。以后执行 `brew upgrade --cask vlc` 或重装 VLC，app 会更新为新的官方版本，用户目录里的插件和环境变量仍会保留；若新版改变插件 ABI，需要重新构建插件。

## 已验证

- VLC 3.0.24，本机 macOS 27，Apple Silicon；VLC.app 保持 Homebrew 的官方签名，包内没有插件文件。
- 通过 LaunchServices 启动官方 VLC 时，`VLC_PLUGIN_PATH` 能加载外部插件；`audio-visual=lyricsviz` 配置会自动启用它。
- 读取了测试 FLAC 的 27 行歌词和 MP3 的 69 行 `USLT` 歌词，按各自时间戳切行。
- 从 FLAC 的 `PICTURE` 和 MP3 的 `APIC` 帧读取专辑封面；无封面时左栏使用深色占位图。
- 画面按 2560×1440 渲染后交给 VLC 显示，界面按 1280×720 的布局坐标绘制。
- 纯音频输入创建歌词画面；带视频轨的输入不创建歌词输出；连续播放“音频 → 视频 → 音频”时切换正常。

当前版本解析带 LRC 时间标签的文本：FLAC 读取 Vorbis Comment 的 `LYRICS`、`SYNCEDLYRICS`、`UNSYNCEDLYRICS`；MP3 读取 ID3v2.3/2.4 的 `USLT` 或 `TXXX:LYRICS`。纯文本歌词、MP3 `SYLT`、侧挂 `.lrc` 文件均未支持。歌词行到点直接切换，不做滚动动画。

## 卸载

```bash
cd ~/dev/vlc-lyrics-visualizer
./uninstall.sh
```

脚本会移除用户目录里的插件、LaunchAgent 和环境变量；VLC.app 本身从未被修改。若之前把可视化设成了 FLAC / MP3 Lyrics，请在偏好设置里改回其他项。

## 构建与测试

```bash
cd ~/dev/vlc-lyrics-visualizer
./build.sh
./tests/test.sh
```

源码在 `src/lyricsviz.c`、`src/lyrics.c`、`src/id3lyrics.c`、`src/artwork.c`、`src/cover.m`、`src/render.c`。插件直接链接已安装 VLC 的 `libvlccore`，使用随项目附带的 VLC 3.0.24 头文件编译，不需要替换 VLC 的库。

本插件代码采用 GPL-2.0-or-later；随附的 VLC 头文件沿用 VLC 的许可证，见 `LICENSE` 和 `LICENSE.LGPL`。
