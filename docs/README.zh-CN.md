# th06ds | 东方红魔乡 Nintendo DS 移植版

[한국어](../README.md) · [English](README.en.md) · [日本語](README.ja.md) · 简体中文

th06ds 是《东方红魔乡 ～ the Embodiment of Scarlet Devil.》的 Nintendo DS 移植版，基于 [GensokyoClub/th06](https://github.com/GensokyoClub/th06) 的反编译项目。上屏显示游戏，下方触摸屏显示操作说明和实时状态，也可以用来放炸弹、切换低速、暂停和静音。

移植版支持主线、Extra、练习、录像和音乐室。音乐室可以播放转换后的游戏曲目，并显示日文曲名和曲目介绍。构建时需要使用自己拥有的 PC 版安装文件。

| 标题 | 第 1 关 | 音乐室 |
| --- | --- | --- |
| ![melonDS 中的标题画面](images/th06ds_title.png) | ![melonDS 中的第 1 关游戏画面](images/th06ds_gameplay.png) | ![melonDS 中正在播放曲目的音乐室](images/th06ds_music_room.png) |

## Windows 一键构建向导

1. 前往 [GitHub Releases](https://github.com/jeong-jimin-github/NDS_TH06/releases) 下载 `TH06DS-Build-Wizard-win-x64.zip`，解压全部文件。
2. 运行 `TH06DS-Build-Wizard.exe`，选择东方红魔乡的安装文件夹和输出文件夹。也可以在来源栏中直接输入游戏程序的路径。
3. 点击 **ROM 빌드**（构建 ROM）。输出文件夹内会生成 `th06ds.nds` 和构建日志。使用 melonDS 打开生成的 ROM。

ZIP 内含 devkitPro、资源转换工具、日文字体和 Opus/Ogg 解码器，解压后即可离线构建。 [工具链与许可证](WINDOWS-TOOLCHAIN.md)

- **光盘版**请选择包含 `MD/IN/TL/CM/ST/ED` 数据归档的安装文件夹。若要包含音乐，请将 `bgm/th06_NN.wav` 保留在 `bgm` 文件夹下。
- **Steam Classic 版**可在 Steam 中通过 **管理 → 浏览本地文件** 找到包含 `th06c.exe` 的文件夹。向导可转换 PKGL 归档、DDS 纹理以及 Opus/Ogg 音频。 [Steam Classic](https://store.steampowered.com/app/4924840/)
- GitHub Releases 中的 `th06ds-no-assets.nds` 用于验证编译。可游玩的 `th06ds.nds` 由向导生成。

## 操作

| 输入 | 操作 |
| --- | --- |
| 方向键 | 移动和选择菜单 |
| A / Y | 射击和确认 |
| B / X | 放炸弹和返回 |
| R | 低速移动 |
| L | 跳过对话 |
| START | 在菜单中确认 |
| 触摸屏 | 放炸弹、切换低速、暂停和静音 |

在音乐室可用上下键选择曲目，按 A 播放，用左右键翻阅曲目介绍，按 B 返回。通关主线后可解锁 Extra。

## 开发与游戏数据

手动构建步骤见 [英文版 Manual build](README.en.md#manual-build)，移植进度和性能数据见 [开发状态](STATUS.md)。每次推送都会触发 GitHub Actions 构建 Windows 向导和用于编译验证的 ROM。

原版游戏数据的版权归 ZUN 所有。转换工具读取本地安装文件。请勿传播转换后的 `nitrofiles/` 或包含原版游戏数据的 ROM。
