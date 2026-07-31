"""Measure colour/alpha characteristics of each EoSD sprite sheet.

EoSD stores a sheet's colour plane in <name>.png and, when it needs per-pixel
alpha, the alpha plane in a separate greyscale <name>_a.png.  Which NDS texture
format each sheet can use depends on how many distinct colours it holds and
whether its alpha is binary or a gradient, so measure rather than guess.
"""

from __future__ import annotations

import glob
import os
import sys

import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None


def load_rgba(raw: str, name: str):
    im = Image.open(os.path.join(raw, name)).convert("RGB")
    rgb = np.asarray(im)
    apath = os.path.join(raw, name.replace(".png", "_a.png"))
    if os.path.exists(apath):
        a = np.asarray(Image.open(apath).convert("L"))
        return rgb, a
    # No separate plane: an RGBA source carries its own, otherwise fully opaque.
    im2 = Image.open(os.path.join(raw, name))
    if im2.mode in ("RGBA", "LA") or (im2.mode == "P" and "transparency" in im2.info):
        return rgb, np.asarray(im2.convert("RGBA"))[:, :, 3]
    return rgb, None


def main(raw: str) -> None:
    names = sorted(
        os.path.basename(p)
        for p in glob.glob(os.path.join(raw, "*.png"))
        if not os.path.basename(p).endswith("_a.png")
    )
    print(f"{'sheet':<18}{'colours':>8}{'a-plane':>9}{'a-levels':>9}"
          f"{'a=0%':>7}{'a=255%':>8}{'mid%':>7}  verdict")
    tally: dict[str, int] = {}
    for name in names:
        rgb, a = load_rgba(raw, name)
        flat = rgb.reshape(-1, 3)
        ncol = len(np.unique(flat.view(np.void(flat.dtype.itemsize * 3).__class__)
                             if False else flat, axis=0))
        if a is None:
            verdict = "opaque"
            print(f"{name:<18}{ncol:>8}{'-':>9}{'-':>9}{'-':>7}{'-':>8}{'-':>7}  {verdict}")
        else:
            lv = np.unique(a)
            z = float((a == 0).mean() * 100)
            o = float((a == 255).mean() * 100)
            mid = 100.0 - z - o
            if len(lv) <= 2:
                verdict = "binary-alpha"
            elif mid < 3.0:
                verdict = "near-binary"
            else:
                verdict = "gradient-alpha"
            print(f"{name:<18}{ncol:>8}{'yes':>9}{len(lv):>9}"
                  f"{z:>7.1f}{o:>8.1f}{mid:>7.1f}  {verdict}")
        tally[verdict] = tally.get(verdict, 0) + 1
    print()
    for k, v in sorted(tally.items(), key=lambda kv: -kv[1]):
        print(f"{v:>4}  {k}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "../work/raw")
