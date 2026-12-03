"""Build a Shift-JIS glyph atlas for EoSD's dialogue.

The MSG scripts are Japanese, so the game's own ascii.anm font cannot render
them.  This collects every character the seven msg?.dat files actually use (557
in EoSD, 536 of them non-ASCII), renders each with MS Gothic -- the font the
original uses -- and packs them into one DS texture.

Format choice: the glyphs are monochrome and get tinted by the polygon colour, so
a 4bpp paletted texture with a 15-step grey ramp (index 0 transparent) gives
antialiased, tintable text at half the memory of an 8bpp format.

Outputs
  nitrofiles/ui/msgfont.ntx   512x256 GL_RGB16, 64 KiB
  nitrofiles/ui/msgfont.idx   'MFN1', u16 cell size, u16 count, u16 sjis[count]
                              sorted, so the runtime can binary-search
"""

from __future__ import annotations

import glob
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import msg

CELL = 12          # glyph cell in texels; drawn 1:1 on the DS screen
ATLAS_W = 512
ATLAS_H = 256
NTX_FMT_PAL16 = 3

def pick_font(size: int, fallback: str | None = None):
    fonts = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts")
    candidates = [os.path.join(fonts, name) for name in
                  ("msgothic.ttc", "meiryo.ttc", "YuGothR.ttc", "NotoSansJP-VF.ttf")]
    if fallback:
        candidates.append(fallback)
    for path in candidates:
        if os.path.exists(path):
            try:
                return ImageFont.truetype(path, size), path
            except OSError:
                continue
    raise RuntimeError("no Japanese font found")


def build_msgfont(msg_dir: str, out_dir: str, fallback_font: str | None = None,
                  preview: str | None = None) -> None:
    os.makedirs(out_dir, exist_ok=True)

    root = os.path.dirname(msg_dir)
    files = sorted(glob.glob(os.path.join(msg_dir, "msg*.dat")))
    chars = msg.collect_charset(files)

    # The stage and song names in the STD headers use the same font.
    for p in sorted(glob.glob(os.path.join(root, "std", "*.std"))):
        with open(p, "rb") as f:
            b = f.read(1168)
        for off in (16, 144, 272, 400, 528):
            chars.update(b[off:off + 128].split(b"\0")[0].decode("cp932", "replace"))

    # Ending scripts and the music room commentary.
    for p in sorted(glob.glob(os.path.join(root, "end", "*.end"))):
        with open(p, "rb") as f:
            raw = f.read()
        for chunk in raw.replace(b"\n", b"\0").split(b"\0"):
            if chunk[:1] == b"@":
                continue
            chars.update(chunk.decode("cp932", "replace"))
    for p in sorted(glob.glob(os.path.join(root, "txt", "*.txt"))):
        with open(p, "rb") as f:
            chars.update(f.read().decode("cp932", "replace"))

    # The music room and ending screens label things in Latin, and the source
    # files only happen to contain a handful of ASCII letters, so include the
    # whole printable range rather than whatever the data happened to use.
    chars.update(chr(c) for c in range(0x20, 0x7F))

    chars.discard("\0")
    chars.discard("\uFFFD")
    chars.discard("\n")
    chars.discard("\r")

    # Sort by Shift-JIS code so the runtime can binary-search the table.
    coded = []
    for c in sorted(chars):
        try:
            e = c.encode("cp932")
        except UnicodeEncodeError:
            continue
        code = e[0] if len(e) == 1 else (e[0] << 8) | e[1]
        coded.append((code, c))
    coded.sort()

    cols = ATLAS_W // CELL
    rows = ATLAS_H // CELL
    if len(coded) > cols * rows:
        raise RuntimeError(f"{len(coded)} glyphs exceed the {cols * rows}-cell atlas")

    font, font_path = pick_font(CELL, fallback_font)
    img = Image.new("L", (ATLAS_W, ATLAS_H), 0)
    d = ImageDraw.Draw(img)
    for i, (_, c) in enumerate(coded):
        x = (i % cols) * CELL
        y = (i // cols) * CELL
        # Centre each glyph in its cell; CJK is full-width, latin is not.
        bb = d.textbbox((0, 0), c, font=font)
        gw = bb[2] - bb[0]
        gh = bb[3] - bb[1]
        d.text((x + (CELL - gw) // 2 - bb[0], y + (CELL - gh) // 2 - bb[1]), c, font=font, fill=255)

    # 15 grey levels above transparent index 0.
    a = np.asarray(img, dtype=np.uint16)
    idx = ((a * 15 + 127) // 255).astype(np.uint8)
    packed = ((idx[:, 1::2] << 4) | idx[:, 0::2]).astype(np.uint8)

    pal = np.zeros(16, np.uint16)
    for i in range(1, 16):
        v = (i * 31) // 15
        pal[i] = 0x8000 | (v << 10) | (v << 5) | v

    # .ntx with a single band, mirroring tools/texconv.py::write_ntx
    hdr = struct.pack("<4sBBHH", b"NTX1", 1, 1, ATLAS_W, ATLAS_H)
    entry = struct.calcsize("<HHHHBBHII")
    body = (len(hdr) + entry + 3) & ~3
    data_off = body
    pal_off = (data_off + packed.nbytes + 3) & ~3
    out = bytearray(hdr)
    out += struct.pack("<HHHHBBHII", 0, ATLAS_H, ATLAS_W, ATLAS_H, NTX_FMT_PAL16, 1, 16, data_off, pal_off)
    while len(out) < data_off:
        out += b"\0"
    out += packed.tobytes()
    while len(out) < pal_off:
        out += b"\0"
    out += pal.astype("<u2").tobytes()

    ntx_path = os.path.join(out_dir, "msgfont.ntx")
    with open(ntx_path, "wb") as f:
        f.write(out)

    idx_blob = struct.pack("<4sHH", b"MFN1", CELL, len(coded))
    idx_blob += np.array([c for c, _ in coded], dtype="<u2").tobytes()
    idx_path = os.path.join(out_dir, "msgfont.idx")
    with open(idx_path, "wb") as f:
        f.write(idx_blob)

    print(f"font: {os.path.basename(font_path)} @ {CELL}px")
    print(f"{ntx_path}: {len(out):,} B, {len(coded)} glyphs in {cols}x{rows} cells")
    print(f"{idx_path}: {len(idx_blob)} B")
    if preview:
        os.makedirs(os.path.dirname(preview), exist_ok=True)
        img.point(lambda v: 255 - v).save(preview)


def main() -> None:
    build_msgfont(sys.argv[1] if len(sys.argv) > 1 else "../nitrofiles/msg",
                  sys.argv[2] if len(sys.argv) > 2 else "../nitrofiles/ui",
                  preview="../shots/msgfont_preview.png")


if __name__ == "__main__":
    main()
