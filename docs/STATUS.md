# th06ds — engineering status

Measured on melonDS 1.1 with the DS's real limits: 4 MiB main RAM, 67 MHz
ARM946E-S with no FPU, 512 KiB texture VRAM, 2048 polygons / 6144 vertices per
frame, 256×192 per screen.

---

## 1. Decisions that shaped the port

### 1.1 Screen mapping is exact, not a compromise

EoSD renders into 640×480 with the playfield at (32,16) sized 384×448.

```
256 / 640 == 192 / 480 == 0.4
```

So the *whole* original layout — playfield, HUD strip, dialogue portraits —
maps onto the DS top screen with a single uniform 2/5 scale. 4:3 is preserved
and no element has to be repositioned. Verified against the emulator: the
playfield lands on x 12.8–166.4, y 6.4–185.6, matching `GAME_REGION * 0.4`
to the pixel.

### 1.2 Vertex units: one shift from game space

The 3D core takes `v16` vertices in 4.12 fixed point — a ±8.0 range, so pixel
coordinates cannot be fed in directly. The projection is set to span
2.5 × 1.875 world units, which makes the conversion from a 20.12 game coordinate
a single `>> 8`:

```
v16 = gameFixed >> 8            16 v16 units per game pixel
640 px * 16 / 4096 = 2.5        1/16 px subpixel resolution
480 px * 16 / 4096 = 1.875      ±2048 px of off-screen headroom
```

### 1.3 Fixed point is mandatory, not an optimisation

The ARM946E-S has no FPU, so every `float` op becomes a ~30-cycle softfloat
call. A busy EoSD frame issues on the order of 30,000 of them (640 bullets ×
~50 ops for movement + ANM VM + draw transform). At 67 MHz a 60 Hz frame is
~1.1M cycles, so softfloat alone would consume the entire budget.

20.12 was chosen over 16.16 because squared distances have to fit: 640² =
409,600 < 524,288. Resolution is 1/4096 game px = 1/1750 of a rendered pixel.

* multiplies → one ARM `smull` plus a shift
* divides → DS hardware divider (`divf32`)
* square roots → DS hardware sqrt (`sqrtf32`)
* sin/cos → libnds `sinLerp`/`cosLerp` with a radian→DS-angle scale
* atan2 → odd-polynomial approximation, worst case ~0.0006 rad

**Every float in the ANM scripts is rewritten to 20.12 by the converter**, so no
IEEE-754 value reaches the ROM at all.

### 1.4 Texture budget

All 79 sheets are 256×256. Halving them to 128×128 is free visually (the
playfield is rendered at 3/7 scale anyway) and cuts texture memory 4×.

DS paletted formats top out at 256 colours (opaque) or 32 colours + 3-bit alpha
(`GL_RGB32_A3`). A single 32-colour palette across a whole sheet bands badly, so
each sheet is split into **horizontal bands with their own palette**, and band
boundaries are only placed on rows that no sprite rectangle crosses — so every
sprite still lives inside exactly one band and its UVs stay trivial. That buys
up to 128 effective colours per sheet at no texel cost.

Format is chosen per band by measurement: gradient alpha → A3I5, otherwise
`GL_RGB256` with index 0 as the colour key.

### 1.5 VRAM bank assignment

```
A, B, C, D  ->  3D texture memory (4 × 128 KiB = 512 KiB)
E, F, G     ->  texture palettes (96 KiB)
H           ->  sub-engine BG  (bottom screen, 32 KiB)
I           ->  sub-engine OBJ (16 KiB)
```

Banks H and I are only visible to the sub engine, so the bottom screen costs the
3D pipeline nothing. `consoleDemoInit()` is deliberately avoided because it
claims bank C.

Inside bank H:

```
BG3  tileBase 0  (0 KiB)   UI artwork, 4bpp, 10.4 KiB of deduplicated tiles
     mapBase  6  (12 KiB)  32×24 screen entries, palette bank 1
BG0  tileBase 1  (16 KiB)  console font, 8 KiB
     mapBase 12  (24 KiB)  32×24 screen entries, palette bank 0
```

### 1.6 Additive blending

The 3D core has one global blend equation and no additive mode. EoSD uses
additive almost exclusively for bright-on-dark glows, where translucency reads
similarly, so additive sprites are drawn translucent with the alpha biased up.
Polygon IDs are rotated per sprite because the DS discards a translucent
fragment that lands on a translucent fragment of the same ID.

### 1.7 Struct sizes

| Struct | Upstream | Here | Change |
|---|---|---|---|
| `AnmManager::vertexBuffer` | 2.36 MiB | 0 | removed; the DS renders immediately |
| `AnmVm` | 272 B | 184 B | dropped the cached 4×4 matrix and sub-frame timers |
| `AnmLoadedSprite` | 56 B | 16 B | texel rectangle instead of precomputed float UVs |
| `sprites[2048]` | 114 KiB | 32 KiB | |

Sub-frame timer fields are safe to drop because the DS runs at a fixed 60 Hz;
upstream only uses them for frame-rate compensation.

---

## 2. Measured numbers

From the running ROM (bottom-screen status panel):

| Metric | Value | Budget |
|---|---|---|
| Frame cost, 130 bullets + 24 background sprites + player | **12 %** | 100 % |
| Quads per frame | 112 | 2048 |
| Texture VRAM, 5 sheets loaded | 88 KiB | 512 KiB |
| SFX resident | 224 KiB | — |
| BGM RAM (ring + file buffer) | 20 KiB | — |
| ROM | 17.0 MiB | 512 MiB |

Extrapolating the 12 % figure: 640 bullets ≈ 55 % of the frame for
movement + ANM + draw, leaving room for the ECL VM, collision and the HUD.
Comfortable, but it is why fixed point was non-negotiable.

### Asset sizes

```
79 textures    1,338 KiB
   anm             74 KiB
   backdrops    1,419 KiB   (21 full-screen JPGs, one resident at a time)
   scripts        353 KiB   (ECL/STD/MSG/END, still raw)
   sfx            225 KiB
   bgm         13,606 KiB   (17 tracks, ADPCM mono 16 kHz)
```

---

## 3. Data formats

### PBG3 (`*.DAT`)
Bit-oriented container: MSB-first varints for the header and file table, then a
13-bit-offset / 4-bit-length LZSS stream per entry with a byte-sum checksum.
Reimplemented in `tools/pbg3.py` from `src/pbg3/*.cpp`. All 337 entries across
the six archives decompress with matching checksums.

### ANM → `.nan`
Sprite rectangles plus animation bytecode. The converter keeps the instruction
encoding (`i16 time; u8 opcode; u8 argBytes; u32 args[]`) byte-for-byte so jump
offsets stay valid, and rewrites only the float arguments to 20.12. 1191
sprites, 618 scripts, 5227 instructions across 84 files.

### Sheets → `.ntx`
Banded, palettised DS textures; see §1.4.

### Audio
SFX: IMA-ADPCM, 16384 Hz mono, one blob with an index. Round-tripped against an
independent decoder; SNR is 31–35 dB on the music-like effects and 12–19 dB on
the short harsh 8-bit ones, which is inherent to IMA on signals with that slew
rate.

BGM: `.pos` files turn out to hold **loop start and end as sample indices**.
Tracks are downmixed to mono, resampled to 16 kHz and ADPCM-encoded.

### BGM streaming without position readback

Tracks are 430 KiB – 1.25 MiB, so they stream. The hardware exposes no way to
read a channel's play position — but it does not need to, because the sound timer
and the LCD divide the same 33.513982 MHz clock:

```
requested 16000 Hz -> libnds programs timer 1048 -> 16756991/1048 Hz actual
video frame        -> 355 * 263 * 6 = 560190 master cycles

samples/frame = (16756991/1048) / (33513982/560190) = 560190 / 2096   exactly
```

Accumulating that fraction with an integer numerator/denominator means the write
cursor never drifts from the read cursor, with zero feedback from the hardware.
A 16 KiB PCM16 ring is refilled each frame, one quarter-second ahead.

At a loop point the decoder seeks and re-converges its predictor by decoding
2048 throwaway samples — cheaper than storing per-block state in the file, and
IMA converges well within that.

---

## 3a. Gameplay layer

Implemented and verified running on melonDS:

| System | Notes |
|---|---|
| HUD ("back plate") | `front.anm` frame, side panel, value plates, labels, life/bomb icons, power bar, rotating scarlet emblem |
| Bitmap text | `ascii.anm` glyphs, `sprite = char - 0x15`, 14 px advance; score popups |
| Game state | score roll-up, extends, rank/subrank, power, point items, graze |
| Player | movement + focus orbs, all four shot tables (193 bullet entries, generated), death/respawn, deathbomb window, bombs |
| Enemy bullets | all nine aim modes, ex-behaviours (accel, direction change, speed interp), spawn flashes, lasers |
| ECL VM | ~130 opcodes: control flow, variables, arithmetic, movement, bullets, lasers, spellcards, callbacks, interrupts |
| Stage timeline | opcodes 0-7 (spawn variants, incl. randomised coordinates), 8 dialogue, 11 power, 12 boss wait |
| Items | 7 types, falling/homing/auto-collect line, death scatter |
| Effects | hit sparks, graze flashes, enemy and player deaths |
| Collision | player hitbox, graze box, item grab box, bomb regions, enemy damage |
| Stage backdrop | STD parsed and rendered as 3D quads with a scripted camera |

| Game flow | title -> main menu -> character select -> difficulty -> stages 1-6 -> all clear / game over, with fades, on the original backdrop art |
| Modes | normal, Extra (stage 7, forced EXTRA difficulty), practice (any stage 1-6) |
| Playfield clipping | a DS viewport restricted to the 384x448 region, matching the original's D3D viewport |
| Dialogue | the MSG VM: portraits, two-line text box, waits, halts, music changes, stage title cards; the timeline blocks on it |
| Japanese text | a purpose-built Shift-JIS atlas -- 601 glyphs from MS Gothic at 12 px, 4bpp, binary-searched by SJIS code |
| Bombs | per-character damage geometry: Reimu A's six orbiting seals, Reimu B's growing circle, Marisa A's horizontal sweep, Marisa B's Master Spark column |
| Spellcard declaration | an expanding band wipe from the caster |
| Result screen | score, point items, graze, spellcards captured, misses and bombs used |
| Music room | all 17 tracks with their Japanese titles and ZUN's commentary from `musiccmt.txt`, gated by save-file unlocks |
| Endings | the `.end` scripts: backgrounds, music cues, timed text, colour changes; one per character/shot pair |
| Replays | RNG seed plus one packed button word per frame, four slots on the card |
| Save file | high score, per-character bests, clear flags, music and practice unlocks, Extra unlock; checksummed, on the card via libfat |

**MIDI output is deliberately not implemented.** EoSD ships MIDI versions of every
track in `MD.DAT`, and the original exposes a MIDI/WAVE toggle in its config.
This port streams the converted ADPCM for everything, offers no MIDI option
anywhere, and does not ship the `.mid` files in the ROM at all.

Bugs found and fixed by probing on hardware, each worth recording:

* **ECL difficulty mask is inverted from its name.** `skipForDifficulty` runs the
  instruction when the bit for the current difficulty is *set*, not clear
  (`EclManager.cpp:113`). Reading it the other way silently skipped almost every
  instruction, leaving enemies alive but invisible and inert.
* **ECL instructions fire on their exact frame**, not `time <= now`, and opcode 1
  (`UNIMP`) terminates the enemy -- it is what pads the end of a sub list.
* **Bullet colour is a sprite offset, not a script offset.** Adding it to the ANM
  script index selects a different bullet *shape*, which produced giant white
  orbs instead of coloured pellets.
* **libnds' `glOrthof32` negates the z axis** (its m[2][2] is `-2/(f-n)`), so in
  the 2D projection a *larger* z is nearer -- the opposite of the intuition. The
  HUD was placed at negative z, which put the panel tiles in front of the score
  readouts and hid them completely. Layers also need distinct z values: the depth
  test is "less than", so two layers sharing a z reject each other.
* **The playfield is masked by a viewport, not by depth.** EoSD narrows the D3D
  viewport to the 384x448 region while drawing world objects. Reproducing that
  with `glViewport` plus a projection over the same slice of game space is what
  stops enemies and bullets from drawing over the HUD panel; no z arrangement
  can do it, because sprites legitimately move past x=384.
* **STD instructions are a fixed-size array, not a size-chained list.** The
  `size` field is the argument size (12), while the stride is the full 20-byte
  record -- the original indexes the script with `instructionIndex`. Advancing by
  `size` desynchronised the camera script, so the stage camera never moved and
  the entire backdrop sat outside the frustum.
* **The stage backdrop keeps the eye fixed and moves the world.** EoSD's
  `SetupCameraStageBackground` puts the eye at `(192, -224, -836.13)` looking at
  `(192, -224, 0)`, and `RenderObjects` subtracts the camera position from every
  vertex and negates y. Backdrop vertices also need a coarser scale than the 2D
  path (1/1024 rather than 1/256), because STD z reaches several thousand game
  units and v16 saturates at +-8.0.

### More bugs found by probing

* **The STD camera ran a whole keyframe behind.** A camera key holds the
  position *at* its own frame and the move runs to the **next camera key** —
  which is not the next instruction (stage 1 has a facing and a fog opcode
  sharing frame 1600 with one). Interpolating from the current position toward
  the key instead left the camera at (0,0,0) for the first 800 frames, which put
  every backdrop instance above the frustum: the playfield rendered pure black
  even though 58 quads were being emitted every frame. Fixed by keying off
  absolute script time and scanning forward for the next opcode 0.
* **A quad's `size` is a scale, not an extent.** `scaleX = size.x /
  sprite->widthPx`, and a zero size keeps the VM's own scale from the ANM script.
  Substituting the sprite size drew every backdrop tile at 1x — the source of the
  tiling gaps.
* **The backdrop quad budget was clipping the scene.** 320 quads is below what a
  stage 1 frame wants (~300 visible, and the budget cut in mid-frame), leaving a
  hard black band across the lower playfield. Raised to 800; the geometry engine
  retains 2048 polygons and 6144 vertices per frame.
* **MSG opcode 0 ends the script**, it does not just clear the text box
  (`GuiImpl::RunMsg` sets `currentMsgIdx = -1` and bails). The scripts inside one
  `msg?.dat` are packed back to back, so treating it as a clear ran the pre-boss
  conversation straight on into the post-boss one — whose last four instructions
  are STAGERESULTS / MUSICFADEOUT / WAIT / STAGEEND. The stage tore itself down a
  couple of seconds after the first line of dialogue.
* **BGM played at channel volume 80/127** against sound effects at 96, which on
  the DS's speakers left the music inaudible under gunfire. It now plays at 127,
  and the converter peak-normalises each track (worth about +1 dB on track 1;
  most are already at full scale after the mono downmix).
* **Halving the sheets is a sampling decision, not a memory one.** The DS point
  samples textures — there is no filtering of any kind — so the converter's
  `Image.BOX` downscale is the only place a sprite is ever properly resampled.
  Halving lands a sheet within 1.25x of its on-screen size, which the point
  sampler handles cleanly. Converting `front` at full resolution instead was
  tried, on the theory that the HUD needed the detail; it makes the hardware
  minify 2.5x by dropping texels and the emblem's kanji came out visibly worse.
  Reverted.
* **Bands now choose between the DS's two colour+alpha formats by measurement.**
  A3I5 is 32 colours with 3-bit alpha, A5I3 is 8 colours with 5-bit alpha; both
  are built and the one whose composite-over-black error is lower wins. Six
  bands across the game prefer A5I3.
* **Vertex depth is quantised to 1/16 of a game unit.** `gfx.h` converts z with
  `fx >> 8`, so two layers whose z differs by less than `fx::raw(256)` land on
  the same vertex depth and the layering silently stops working. `GUI_Z_STEP`
  names that quantum.
* **Larger z is nearer in this projection**, confirmed by experiment: moving the
  HUD's panel fill to z 1.9 made it cover every other HUD layer.

### Bugs found by playing the stage

* **ECL's ALU argument block starts at +0, not +4.** `EclRawInstrAluArgs` is
  `res, arg1, arg2, arg3`, so a timed move's duration is at +0 and its
  destination at +4/+8/+12. Reading the destination from +8 fed the y argument
  into x and z (almost always 0) into y, so every `MOVEPOSITIONTIME*` — which is
  how a boss flies to her position — landed at the top edge of the playfield,
  above the visible area. `MOVEATPLAYER` read its speed from the angle-offset
  slot for the same reason.
* **`MOVEDIRTIME*` and `MOVETIME*` are displacements, not speed ramps.** Both
  set `moveInterp = dir * speed * time / 2` and hand it to the position
  interpolator; the plain form takes no angle or speed argument at all and
  reuses the enemy's own. Their easing index was also computed off the
  direction-form base, which gave the four `MOVETIME*` opcodes the wrong curves.
* **Enemies with no scripted drop still drop items.** `itemDrop < 0` means
  "pick from `g_RandomItems`, one kill in three", not "nothing". Without that
  branch only the handful of enemies carrying an explicit drop id ever dropped,
  which reads in play as items appearing and then not.
* **Particle lifetimes must not undercut their ANM script.** etama4's
  enemy-death glow runs 40 frames and the player-death glow 60; capping them at
  24 and 40 deleted the sprite mid-fade at full size, so explosions looked
  chopped off. The cap is now only a backstop — the script's `Exit` ends them.
* **The sky was never drawn.** EoSD clears the playfield to the STD fog colour
  and fogs distant geometry into it. The DS has neither, so the playfield was
  black wherever no backdrop geometry had scrolled in — which is most of the
  opening of every stage. It is now a quad in the fog colour at z -7, behind
  both the sprites (z >= 0) and the perspective backdrop (depth ~0.86).
* **Score popups were missing the game-region origin.** They are spawned at an
  item's playfield coordinate, so like every other playfield entity they need
  the (32,16) offset; without it they drew up and to the left of the item, and
  near the top of the playfield fell outside the viewport and were clipped.
  They also inherited the item's z, which is 0.

## 4. Remaining work

In dependency order. The decompilation is the authoritative spec for each.

1. **MIDI output** — out of scope by request; see the note above.
2. **Bomb and spellcard visuals are approximations.** The damage geometry now
   matches each shot type, but the ANM set-pieces from `BombData.cpp` and
   `ScreenEffect.cpp` are drawn as tinted regions and a band wipe rather than
   the original sprites.
3. **Backdrop quads tile with visible gaps** on some stages, and the
   `autoRotate == 2` camera-facing variant is drawn as a plain quad.
4. **The staff roll** (`staff00.jpg` + `staff01-03.anm`) is not shown after the
   ending text.
5. **The corner emblem's lower two kanji are clipped by the panel fill.**
   東 and 方 render at their full 20x20 screen size; 魔 and 郷 are cut to 14 px
   at exactly game y=432, which is where the next row of `vms[6]` panel tiles
   begins. Skipping the tile loops makes both glyphs whole (measured 18x25 and
   20x22), so the tiles are unambiguously the cause. What it is *not*:
   - not the sprite table (`vms[0]` probes as sprite 0x600, 62x62, scale 1,1,
     position 472,320 — all correct),
   - not the asset pipeline (decoding the shipped `.ntx` and compositing it at
     the DS's scale and alpha reproduces readable 東方紅魔),
   - not `kEmblemOrder`, which matches `Gui::DrawGameScene` exactly,
   - not depth ordering: the emblem was tried at 0.9, 1.1, 1.5 and 1.55 with
     per-element steps, and the clip is identical at every one.
   The remaining suspect is the translucent-fragment rule in `gfx::applyState` —
   the kanji fade to alpha 160 and so take rotating polygon IDs, while the tiles
   are opaque on ID 0. Worth instrumenting `POLYGON_ATTR` per draw next.
6. **The HUD labels cannot be made legible as they stand.** They are 64 game
   pixels wide, which is 25 screen pixels after the 0.4 mapping, and no
   rendering change fits "HiScore" into that. The bottom screen's STATUS panel
   already carries the same values at full size, which is the port's answer;
   making the top screen's labels readable means re-laying-out the HUD rather
   than fixing a renderer.
7. **Replays record from stage 1 only** and do not resync mid-run; a desync
   would go unnoticed because nothing checksums the simulation.

### Known approximations

* Additive blending is emulated with translucency (§1.6).
* 32-colour A3I5 bands visibly quantise the high-colour sheets, most noticeably
  the character portraits (12k–24k colours in the source).
* Dynamic text sheets (`text.anm`, `music01/02.anm`, `capture.anm` use `'@'`
  placeholder textures that upstream fills at runtime) are parsed and marked, but
  the runtime text-to-texture path is not implemented; the intended replacement
  is to draw glyph quads from `ascii.anm` instead of rendering into VRAM.
* SFX quality on the short 8-bit effects is limited by IMA-ADPCM (§3).
