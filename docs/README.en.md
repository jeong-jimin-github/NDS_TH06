# th06ds | Touhou 06 for Nintendo DS

[한국어](../README.md) · English · [日本語](README.ja.md) · [简体中文](README.zh-CN.md)

th06ds ports *Touhou Koumakyou ~ the Embodiment of Scarlet Devil.* to the Nintendo DS using the [GensokyoClub/th06](https://github.com/GensokyoClub/th06) decompilation. Gameplay runs on the top screen. The lower touch screen shows the controls, live status, and buttons for bomb, focus, pause, and mute.

The port supports the main game, Extra, practice, replays, and the Music Room. The Music Room plays converted soundtrack files and shows the Japanese track titles and notes. Building requires the files from your own PC installation of Touhou 06.

| Title | Stage 1 | Music Room |
| --- | --- | --- |
| ![Title screen in melonDS](images/th06ds_title.png) | ![Stage 1 gameplay in melonDS](images/th06ds_gameplay.png) | ![A track playing in the Music Room in melonDS](images/th06ds_music_room.png) |

## Windows build wizard

1. Download `TH06DS-Build-Wizard-win-x64.zip` from [GitHub Releases](https://github.com/jeong-jimin-github/NDS_TH06/releases) and extract the entire ZIP.
2. Open `TH06DS-Build-Wizard.exe`. Choose the Touhou 06 installation and output folders. You can also enter the game executable path in the source field.
3. Click **ROM 빌드** (Build ROM). The wizard creates `th06ds.nds` and a build log in the output folder. Open the ROM in melonDS.

The ZIP bundles devkitPro, the asset converters, a Japanese fallback font, and an Opus/Ogg decoder. It can build offline after extraction. [Bundled toolchain and licenses](WINDOWS-TOOLCHAIN.md)

- **Disc edition** · Select the installation containing the `MD/IN/TL/CM/ST/ED` archives. Keep `bgm/th06_NN.wav` in the `bgm` folder to include music.
- **Steam Classic** · In Steam, use **Manage → Browse local files** to locate the folder containing `th06c.exe`. The wizard handles PKGL archives, DDS textures, and Opus/Ogg audio. [Steam Classic](https://store.steampowered.com/app/4924840/)
- GitHub Releases includes `th06ds-no-assets.nds` as a compilation check. Use the wizard to build the playable `th06ds.nds`.

## Controls

| Input | Action |
| --- | --- |
| D-Pad | Move and navigate menus |
| A / Y | Shoot and confirm |
| B / X | Bomb and go back |
| R | Focus |
| L | Skip dialogue |
| START | Confirm in menus |
| Touch screen | Bomb, toggle focus, pause, and mute |

In the Music Room, use Up and Down to select a track, A to play it, Left and Right to turn pages of notes, and B to exit. Clear the main game to unlock Extra.

## Manual build

Install the devkitPro `nds-dev` group and Python 3.10 or later with `numpy`, `Pillow`, and `zstandard`. Opus and Ogg audio conversion also requires `vgmstream-cli` on PATH. The glyph-atlas converter uses a Japanese font such as MS Gothic, Meiryo, or Yu Gothic.

From the repository root in PowerShell, set `$game` to your installation directory and run these commands with devkitPro installed under `C:\devkitPro`.

```powershell
$game = 'G:\TH06'
python tools/extract_all.py "$game" work/raw
python tools/build_assets.py work/raw nitrofiles
python tools/build_ui.py nitrofiles
python tools/build_sound.py work/raw nitrofiles "$game"
python tools/build_msgfont.py nitrofiles/msg nitrofiles/ui
.\scripts\build.ps1
```

`build_assets.py` creates `nitrofiles/txt/music.db` when it finds the source commentary. On platforms with an initialized devkitPro environment, use `make` from the repository root to create the ROM after conversion. [Implementation status and measurements](STATUS.md)

GitHub Actions builds the Windows wizard ZIP and the asset-free compilation check on pushes. If the workflow cannot create a tag for an individual build, look for both files on the **Push builds** prerelease. The asset filenames identify the commit and workflow run.

## Game data

The original game data belongs to ZUN. The converters read data from your local installation. Keep the converted `nitrofiles/` and ROMs containing original game data private.
