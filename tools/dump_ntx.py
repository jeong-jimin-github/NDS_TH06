"""Decode a converted .ntx back to PNG, to check the conversion visually."""

from __future__ import annotations

import struct
import sys

import numpy as np
from PIL import Image


def main(path: str, out: str) -> None:
    blob = open(path, "rb").read()
    magic, nb, scale, srcW, srcH = struct.unpack_from("<4sBBHH", blob, 0)
    assert magic == b"NTX1", magic
    print(f"{path}: {nb} bands, scale 1/{scale}, source {srcW}x{srcH}")

    tiles = []
    off = struct.calcsize("<4sBBHH")
    for i in range(nb):
        y0, hgt, texW, texH, fmt, flags, palLen, dataOff, palOff = struct.unpack_from("<HHHHBBHII", blob, off)
        off += struct.calcsize("<HHHHBBHII")
        pal = np.frombuffer(blob, "<u2", count=palLen, offset=palOff)
        r = ((pal & 0x1F) << 3).astype(np.uint8)
        g = (((pal >> 5) & 0x1F) << 3).astype(np.uint8)
        b = (((pal >> 10) & 0x1F) << 3).astype(np.uint8)

        texels = np.frombuffer(blob, np.uint8, count=texW * texH, offset=dataOff).reshape(texH, texW)
        if fmt == 1:  # A3I5
            idx = texels & 0x1F
            alpha = ((texels >> 5) & 7).astype(np.uint16) * 255 // 7
        elif fmt == 4:  # A5I3
            idx = texels & 0x07
            alpha = ((texels >> 3) & 0x1F).astype(np.uint16) * 255 // 31
        else:  # PAL256
            idx = texels
            alpha = np.full(texels.shape, 255, np.uint16)
            if flags & 1:
                alpha[texels == 0] = 0
        idx = np.clip(idx, 0, palLen - 1)
        rgba = np.dstack([r[idx], g[idx], b[idx], alpha.astype(np.uint8)])
        print(f"  band {i}: y0={y0} h={hgt} {texW}x{texH} fmt={fmt} pal={palLen} "
              f"colours={len(np.unique(pal))}")
        tiles.append(rgba)

    total_h = sum(t.shape[0] for t in tiles)
    width = max(t.shape[1] for t in tiles)
    canvas = np.zeros((total_h, width, 4), np.uint8)
    y = 0
    for t in tiles:
        canvas[y:y + t.shape[0], :t.shape[1]] = t
        y += t.shape[0]
    # Composite over magenta so fully transparent areas are obvious.
    bg = np.zeros_like(canvas)
    bg[:, :] = (255, 0, 255, 255)
    a = canvas[:, :, 3:4].astype(np.uint16)
    comp = (canvas[:, :, :3].astype(np.uint16) * a + bg[:, :, :3].astype(np.uint16) * (255 - a)) // 255
    Image.fromarray(comp.astype(np.uint8)).resize((width * 3, total_h * 3), Image.NEAREST).save(out)
    print(f"-> {out}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "../shots/ntx_dump.png")
