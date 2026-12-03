"""Render the port's bottom-screen touch UI and convert it to a DS tiled BG.

The sub engine only gets VRAM bank H (32 KiB) in this port, because banks A-D are
all committed to 3D texture memory.  A full-screen 256x192 4bpp image needs
768 tiles = 24 KiB before deduplication, which would leave no room for the text
layer, so identical tiles are collapsed (the layout is mostly flat panels, so
this typically lands under 10 KiB).

Output: nitrofiles/ui/bottom.nbg
    magic 'NBG1'
    u16 numTiles, u16 mapW, u16 mapH, u16 palLen, u16 pad
    u16 map[mapW*mapH]     (tile index | palette bank, DS screen-entry format)
    u8  tiles[numTiles*32] (4bpp, DS tile order)
    u16 palette[palLen]    (BGR555)
"""

from __future__ import annotations

import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 256, 192

# EoSD's scarlet/night palette, 16 entries.
PALETTE = [
    (0, 0, 0),          # 0 transparent/backdrop
    (16, 12, 24),       # 1 panel dark
    (34, 24, 44),       # 2 panel
    (58, 40, 70),       # 3 panel light
    (120, 24, 48),      # 4 scarlet dark
    (186, 36, 66),      # 5 scarlet
    (232, 92, 116),     # 6 scarlet light
    (248, 216, 224),    # 7 near-white
    (196, 196, 214),    # 8 grey text
    (140, 140, 164),    # 9 dim text
    (72, 72, 96),       # 10 rule
    (232, 196, 96),     # 11 gold
    (96, 160, 208),     # 12 blue accent
    (40, 120, 92),      # 13 green accent
    (255, 255, 255),    # 14 white
    (8, 6, 12),         # 15 shadow
]


def find_font(size: int):
    candidates = [
        os.path.join(os.path.dirname(__file__), "..", "ref", "th06-portable", "NotoSans-Regular.ttf"),
        r"C:\Windows\Fonts\segoeui.ttf",
        r"C:\Windows\Fonts\arial.ttf",
    ]
    for c in candidates:
        if os.path.exists(c):
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def render() -> Image.Image:
    im = Image.new("P", (W, H), 0)
    flat = []
    for c in PALETTE:
        flat.extend(c)
    flat.extend([0] * (768 - len(flat)))
    im.putpalette(flat)
    d = ImageDraw.Draw(im)

    f_title = find_font(13)
    f_head = find_font(10)
    f_body = find_font(9)
    f_small = find_font(8)

    d.rectangle([0, 0, W - 1, H - 1], fill=1)

    # Everything is placed on the 8x8 grid the text layer uses, so runtime values
    # printed by the console land exactly inside the panels drawn here.
    def right_of(text, font):
        bb = d.textbbox((0, 0), text, font=font)
        return bb[2] - bb[0]

    # ---- title bar ----------------------------------------------------------
    d.rectangle([0, 0, W - 1, 15], fill=4)
    d.line([0, 15, W - 1, 15], fill=6)
    d.text((4, 0), "TOUHOU 06  EoSD", font=f_title, fill=7)
    tag = "NDS PORT"
    d.text((W - 4 - right_of(tag, f_head), 2), tag, font=f_head, fill=11)

    def panel(x0, y0, x1, y1, label):
        d.rectangle([x0, y0, x1, y1], fill=2)
        d.rectangle([x0, y0, x1, y0 + 9], fill=3)
        d.rectangle([x0, y0, x1, y1], outline=10)
        d.text((x0 + 3, y0 + 1), label, font=f_small, fill=11)

    # ---- controls -----------------------------------------------------------
    # x: 0..127 (char columns 0..15), rows on 8px centres
    panel(0, 16, 126, 127, "CONTROLS")
    rows = [
        ("D-Pad", "Move"),
        ("A / Y", "Shoot"),
        ("B / X", "Bomb"),
        ("R", "Focus"),
        ("L", "Skip talk"),
        ("START", "Pause"),
        ("SELECT", "Menu"),
        ("Touch", "see below"),
    ]
    y = 32
    for key, act in rows:
        d.text((5, y - 1), key, font=f_body, fill=7)
        d.text((60, y - 1), act, font=f_body, fill=8)
        y += 11

    # ---- status -------------------------------------------------------------
    # Labels occupy char columns 17..22; the runtime prints values from column 24.
    panel(128, 16, 255, 127, "STATUS")
    labels = ["Score", "Lives", "Bombs", "Power", "Graze", "Bullets", "Quads", "Frame%"]
    y = 32
    for lab in labels:
        # 8px pitch: the text layer prints each value on console row y/8, col 24.
        d.text((133, y), lab, font=f_small, fill=9)
        y += 8

    # ---- touch buttons ------------------------------------------------------
    def button(x0, y0, x1, y1, text, accent):
        d.rectangle([x0, y0, x1, y1], fill=accent)
        d.rectangle([x0, y0, x1, y1], outline=7)
        bbox = d.textbbox((0, 0), text, font=f_head)
        tw = bbox[2] - bbox[0]
        th = bbox[3] - bbox[1]
        d.text(((x0 + x1 - tw) // 2, (y0 + y1 - th) // 2 - 1), text, font=f_head, fill=7)

    # Four 64x32 hit zones aligned to the grid, so touch tests are a shift.
    button(0, 132, 62, 163, "BOMB", 5)
    button(64, 132, 126, 163, "FOCUS", 12)
    button(128, 132, 190, 163, "PAUSE", 13)
    button(192, 132, 255, 163, "MUTE", 3)

    # ---- footer -------------------------------------------------------------
    # One static line at screen row 21; row 22 is left clear for the live message.
    d.line([0, 165, 255, 165], fill=10)
    d.text((3, 168), "th06 decomp port - 20.12 fixed point", font=f_small, fill=9)
    return im


def to_bgr555(rgb):
    r, g, b = rgb
    return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)


def convert(im: Image.Image) -> bytes:
    idx = np.asarray(im, dtype=np.uint8)
    mapw, maph = W // 8, H // 8

    tiles: list[bytes] = []
    lookup: dict[bytes, int] = {}
    screen = np.zeros((maph, mapw), np.uint16)

    for ty in range(maph):
        for tx in range(mapw):
            blk = idx[ty * 8:(ty + 1) * 8, tx * 8:(tx + 1) * 8]
            # DS 4bpp tiles pack two texels per byte, low nibble first.
            packed = ((blk[:, 1::2].astype(np.uint8) << 4) | blk[:, 0::2]).tobytes()
            key = packed
            i = lookup.get(key)
            if i is None:
                i = len(tiles)
                lookup[key] = i
                tiles.append(packed)
            screen[ty, tx] = i

    pal = np.array([to_bgr555(c) for c in PALETTE], np.uint16)
    out = bytearray(struct.pack("<4sHHHHH", b"NBG1", len(tiles), mapw, maph, len(pal), 0))
    out += screen.astype("<u2").tobytes()
    for t in tiles:
        out += t
    out += pal.astype("<u2").tobytes()
    return bytes(out)


def build_ui(out_dir: str, preview: str | None = None) -> None:
    os.makedirs(os.path.join(out_dir, "ui"), exist_ok=True)
    im = render()
    blob = convert(im)
    path = os.path.join(out_dir, "ui", "bottom.nbg")
    with open(path, "wb") as f:
        f.write(blob)
    ntiles = struct.unpack_from("<H", blob, 4)[0]
    print(f"{path}: {len(blob)} bytes, {ntiles} unique tiles "
          f"({ntiles * 32 / 1024:.1f} KiB of tile data)")
    if preview:
        os.makedirs(os.path.dirname(preview), exist_ok=True)
        im.convert("RGB").resize((512, 384), Image.NEAREST).save(preview)


def main() -> None:
    build_ui(sys.argv[1] if len(sys.argv) > 1 else "../nitrofiles", "../shots/ui_preview.png")


if __name__ == "__main__":
    main()
