# th06ds — Touhou 06 (Embodiment of Scarlet Devil) for Nintendo DS

A Nintendo DS port built on the [GensokyoClub/th06](https://github.com/GensokyoClub/th06)
decompilation, targeting a real, unmodified DS: 4 MiB of RAM, a 67 MHz ARM946E-S
with **no FPU**, 512 KiB of texture VRAM, and two 256×192 screens.

The game renders on the **top screen**; the **bottom touch screen** carries the
control reference, a live status panel and port-specific buttons.

No game assets are redistributed. The build converts data out of **your own EoSD
install**.

<p align="center">
  <img src="docs/images/th06ds_gameplay.png" alt="th06ds gameplay running on melonDS" width="380" />
  &nbsp;&nbsp;
  <img src="docs/images/th06ds_title.png" alt="th06ds title screen on melonDS" width="380" />
</p>

---

## Current state

Working and verified on hardware-accurate emulation (melonDS 1.1):

| Layer | Status |
|---|---|
| Asset pipeline (PBG3 → NDS) | **done** — 337 files, all checksums verified |
| Texture conversion (79 sheets) | **done** — palette-banded, 8bpp, 2× downscale |
| ANM sprite/animation VM | **done** — all 32 opcodes, fixed-point |
| 3D sprite renderer | **done** — 256×192, exact 640×480 → 0.4× mapping |
| Fixed-point math core (20.12) | **done** — hw divide/sqrt, sin/cos/atan2 |
| Bottom-screen touch UI | **done** |
| Sound effects (26, IMA-ADPCM) | **done** |
| BGM streaming (17 tracks) | **done** — loop points from `.pos` |
| ECL enemy-script VM (~130 opcodes) | **done** |
| STD 3D stage backgrounds | **done** |
| Player / bullets / items / collision | **done** |
| Dialogue (MSG) + Shift-JIS font | **done** |
| Menus, modes, stage progression | **done** — normal / Extra / practice |
| Endings, replays, music room | **done** |
| Save file (unlocks, high scores) | **done** |
| MIDI output | **not offered** — every track streams as ADPCM |

See [docs/STATUS.md](docs/STATUS.md) for measurements and the remaining plan.

---

## Building

### Windows build wizard

1. Download `TH06DS-Build-Wizard-win-x64.zip` from a [GitHub release](https://github.com/jeong-jimin-github/NDS_TH06/releases). Extract the whole ZIP and open `TH06DS-Build-Wizard.exe`.
2. Choose your TH06 installation and the folder where you want to save the ROM, then click **ROM 빌드**. The wizard saves `th06ds.nds` and a build log in the output folder.

The wizard automatically selects the bundled devkitPro tools. The ZIP also includes Python, the converters, the build sources, and a Japanese fallback font, so the build can run offline. Keep the original `bgm/th06_NN.wav` files under the game's `bgm` folder to include the music. See the [toolchain source and license notices](docs/WINDOWS-TOOLCHAIN.md).

For [Steam Classic](https://store.steampowered.com/app/4924840/), use **Manage → Browse local files** and select the folder containing `th06c.exe`. The wizard can also take the executable path. It reads PKGL archives and DDS textures and includes a decoder for Opus and Ogg music. Converter tests use generated data. A build from a retail copy of Steam Classic still needs verification.

### Automatic builds and releases

Every branch or tag push runs the Windows packaging job and the Nintendo DS build. When both jobs succeed, Actions publishes a prerelease with the Windows wizard ZIP and `th06ds-no-assets.nds`. The latter is a compilation check without game data. Use the wizard and your own TH06 installation to produce a playable ROM.

If GitHub does not allow Actions to tag the pushed commit, the files go to a Push builds prerelease instead. The filenames then include the commit SHA and Actions run ID.

### Manual build

#### 1. Toolchain

```bash
pacman -S --needed nds-dev
```

(devkitPro's pacman; the project needs `libnds`, `libfilesystem`, `libfat`, `ndstool`.)

Host-side converters need Python 3.10+ with `pillow` and `numpy`. Install `zstandard` for compressed PKGL archives and put `vgmstream-cli` on `PATH` for Opus or Ogg tracks. The Windows wizard includes these dependencies.

#### 2. Extract and convert your EoSD data

```bash
cd tools
py -3.12 extract_all.py "G:\TH06" ../work/raw
py -3.12 build_assets.py ../work/raw ../nitrofiles
py -3.12 build_ui.py ../nitrofiles
py -3.12 build_sound.py ../work/raw ../nitrofiles "G:\TH06"
py -3.12 build_musicdb.py
py -3.12 build_msgfont.py
cd ..
```

`extract_all.py` reads the six `MD/IN/TL/CM/ST/ED` archives. It verifies checksums for PBG3 entries and validates the sizes of PKGL entries. `build_sound.py` searches `bgm` and `data/bgm` for `th06_NN` tracks and uses the matching `.pos` files for loop points.

`build_msgfont.py` needs a Japanese Windows font such as MS Gothic, Meiryo, or Yu Gothic.

#### 3. Build the ROM

```bash
./scripts/build.ps1
```

Produces `th06ds.nds` (~17 MiB, mostly music).

#### 4. Run

```bash
./scripts/bind_keys.ps1
```

A freshly installed melonDS leaves **every keyboard control unbound**, so the ROM
looks like it ignores input until this is run. Then:

```bash
./scripts/run_emu.ps1 -Rom th06ds.nds -Out shots/boot.png
```

### Running it in the background

`run_emu.ps1` and `press.ps1` synthesise global keystrokes, which only reach
whichever window has focus — so they click melonDS first and take the desktop
away from whatever else is running. To drive the emulator **without** the
foreground, use `send_key.ps1`, which posts `WM_KEYDOWN`/`WM_KEYUP` straight to
melonDS's window queue, and `shot.ps1`, which captures with `PrintWindow`:

```bash
./scripts/drive.ps1 -Rom th06ds.nds -Keys "Z:300:1500,Z:300:1500" -Out shots/game.png
```

`-Keys` is a comma-separated sequence of `Key:holdMs:waitMs` steps.
`./scripts/zoom.ps1 -In shots/game.png -X 8 -Y 60 -W 256 -H 192 -Scale 3` crops a
capture to one screen and scales it up nearest-neighbour.

`web/index.html` plus `scripts/serve_emu.js` are a browser-based harness for the
same job (`node scripts/serve_emu.js`, then open `http://127.0.0.1:8099/`). It
drives the core through `gameManager.simulateInput`, reads frames back with
`gl.readPixels` and measures output level through an `AnalyserNode`, and it keeps
running while the tab is hidden. **It does not currently work for this ROM** —
both EmulatorJS DS cores (`desmume2015` and `melonds`) boot it to a white screen,
where melonDS 1.1 runs it at full speed. Use the PostMessage path above.

Default melonDS keys after binding: Z = A (shoot/confirm), X = B (bomb/back),
W = R (focus), Q = L (skip), Enter = Start, Backspace = Select, arrows = D-Pad.

`scripts/shot.ps1` grabs the emulator window via `PrintWindow`, so screenshots
survive other windows overlapping it.

---

## Controls

| Input | Action |
|---|---|
| D-Pad | Move |
| A / Y | Shoot |
| B / X | Bomb |
| R | Focus (slow movement) |
| L | Skip dialogue |
| START | Pause |
| SELECT | Menu |

| Touch: BOMB / FOCUS / PAUSE / MUTE | Port-specific toggles |

Main menu: Start / Extra Start / Practice Start / Replay / Music Room. Extra
unlocks after a full clear. There is no MIDI option — every track streams as the
converted ADPCM, and the `.mid` files in `MD.DAT` are not shipped in the ROM.

---

## Layout

```
src/fx.h, fx.cpp           20.12 fixed-point core (no FPU on the ARM9)
src/platform/gfx.*         3D sprite back end, texture VRAM management
src/platform/sound.*       ADPCM SFX + streaming BGM
src/platform/touchui.*     bottom-screen UI
src/platform/main.cpp      entry point
src/zun/anm.*              ANM sprite table + animation VM
src/zun/anmidx.h           sprite/script index offsets (from the decomp)
tools/pbg3.py              PBG3 archive reader
tools/anm.py               ANM parser
tools/texconv.py           sheet → DS texture conversion
tools/build_assets.py      asset tree builder
tools/build_sound.py       audio conversion
tools/build_ui.py          bottom-screen UI generator
ref/th06, ref/th06-portable  upstream decompilation (reference)
```

## Licence / assets

The port code here follows the upstream decompilation's licence. **EoSD's data is
ZUN's copyrighted work and is not included** — the converters read the copy you
already own, and the resulting `nitrofiles/` tree should not be redistributed.
