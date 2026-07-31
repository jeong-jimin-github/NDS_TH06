"""Report the dimensions / VRAM cost of every image in the extracted work dir."""

from __future__ import annotations

import glob
import os
import sys

from PIL import Image

Image.MAX_IMAGE_PIXELS = None


def main(raw_dir: str) -> None:
    rows = []
    for path in sorted(glob.glob(os.path.join(raw_dir, "*.png")) +
                       glob.glob(os.path.join(raw_dir, "*.jpg"))):
        with Image.open(path) as im:
            w, h = im.size
            mode = im.mode
        rows.append((os.path.basename(path), w, h, mode, w * h))

    rows.sort(key=lambda r: -r[4])
    total = 0
    print(f"{'file':<22}{'w':>6}{'h':>6} {'mode':<6}{'px':>10}{'4bpp KiB':>10}")
    for name, w, h, mode, px in rows:
        total += px
        print(f"{name:<22}{w:>6}{h:>6} {mode:<6}{px:>10}{px/2/1024:>10.1f}")
    print(f"\ntotal pixels {total}  = {total/2/1024:.0f} KiB @4bpp"
          f"  {total/1024:.0f} KiB @8bpp  {total*2/1024:.0f} KiB @16bpp")

    # colour-only (non-alpha) subtotal: the *_a.png files are alpha channels for
    # the file of the same name, so they do not need their own texture.
    colour = sum(px for name, _, _, _, px in rows if not name.endswith("_a.png"))
    print(f"colour-plane pixels {colour} = {colour/2/1024:.0f} KiB @4bpp")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "../work/raw")
