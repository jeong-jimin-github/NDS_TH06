"""Build the NDS asset tree from an extracted EoSD install.

  py -3.12 build_assets.py <work/raw> <nitrofiles>

Produces:
  nitrofiles/tex/<sheet>.ntx    DS textures (palette-banded, halved)
  nitrofiles/anm/<name>.nan     sprite table + animation scripts, fixed-point
  nitrofiles/bg/<name>.ntx      full-screen backdrops (menus, endings)
  nitrofiles/ecl, std, msg, end raw script data (float conversion is done by
                                the dedicated converters)

Every float in the ANM scripts is rewritten to 20.12 fixed point here, so the
ARM9 -- which has no FPU -- never has to touch IEEE-754 at runtime.
"""

from __future__ import annotations

import glob
import os
from pathlib import Path
import re
import shutil
import struct
import sys

import numpy as np
from PIL import Image

import anm as anmlib
from build_musicdb import build_musicdb
import texconv

Image.MAX_IMAGE_PIXELS = None

FIXED_SHIFT = 12
DYNAMIC_BAND = 0xFF   # sprite lives in a runtime-generated texture ('@' sheets)

# Sheets are halved, and that is not just a memory decision: the DS point-samples
# textures, with no filtering of any kind, so the only place a sprite is ever
# box-filtered is here.  Halving puts a sheet within 1.25x of its on-screen size
# (a 62 px emblem glyph becomes 31 texels for 25 screen pixels), which the point
# sampler handles cleanly.  Keeping a sheet at full resolution means the hardware
# minifies 2.5x by dropping texels, and thin strokes turn to noise -- tried on
# `front`, and the corner emblem came out visibly worse than at 1/2.
SHEET_SCALE_DIV: dict[str, int] = {}
DEFAULT_SCALE_DIV = 2


def to_fixed(v: float) -> int:
    x = int(round(v * (1 << FIXED_SHIFT)))
    lo, hi = -(1 << 31), (1 << 31) - 1
    if x < lo or x > hi:
        raise ValueError(f"{v} does not fit 20.12 fixed point")
    return x & 0xFFFFFFFF


def _raw_files(raw: str) -> dict[str, Path]:
    return {path.name.casefold(): path for path in Path(raw).iterdir() if path.is_file()}


def _image_file(files: dict[str, Path], name: str) -> Path | None:
    filename = name.replace("\\", "/").rsplit("/", 1)[-1].casefold()
    return files.get(filename) or files.get(Path(filename).with_suffix(".dds").name)


def load_planes(files: dict[str, Path], colour_name: str, alpha_name: str | None,
                declared: tuple[int, int] | None = None):
    """Load a sheet's colour plane and, if present, its separate alpha plane.

    A few sheets (eff04.png is 413x407) do not match the size their ANM entry
    declares; D3D rescaled them on load, so do the same here or the sprite
    rectangles will not line up.
    """
    cpath = _image_file(files, colour_name)
    if cpath is None:
        raise FileNotFoundError(f"Missing ANM texture {colour_name}")
    with Image.open(cpath) as color:
        im = color.convert("RGBA" if "A" in color.getbands() or "transparency" in color.info else "RGB")
    if declared and im.size != declared:
        im = im.resize(declared, Image.BOX)
    rgb = np.asarray(im.convert("RGB"))
    alpha = None
    if alpha_name:
        apath = _image_file(files, alpha_name)
        if apath is not None:
            with Image.open(apath) as source:
                a = source.convert("L")
            if a.size != im.size:
                a = a.resize(im.size, Image.BOX)
            alpha = np.asarray(a)
    if alpha is None and im.mode in ("RGBA", "LA"):
        alpha = np.asarray(im.convert("RGBA"))[:, :, 3]
    return rgb, alpha


def write_nan(entry: anmlib.AnmEntry, bands: list[texconv.Band] | None,
              scale_div: int, tex_name: str) -> bytes:
    """Serialise one ANM entry with fixed-point script arguments.

        magic 'NAN1'
        u16 numSprites, u16 numScripts, u8 numBands, u8 scaleDiv, u16 flags
        u32 spriteOff, scriptOff, codeOff, texNameOff, fileSize
        sprite { u16 id; u8 band; u8 pad; u16 u,v,w,h; u16 srcW, srcH }   (16 B)
        script { u16 id; u16 pad; u32 codeOffset }                        ( 8 B)
        code   { i16 time; u8 opcode; u8 argBytes; u32 args[] } ...
        texName asciiz (the .ntx stem, empty for '@' sheets)
    """
    nsp, nsc = len(entry.sprites), len(entry.scripts)
    nb = len(bands) if bands else 0

    sprite_recs = bytearray()
    for sp in entry.sprites:
        x, y, w, h = int(sp.x), int(sp.y), int(sp.w), int(sp.h)
        if bands:
            ty = y // scale_div
            band = 0
            for i, b in enumerate(bands):
                if b.y0 <= ty < b.y0 + b.h:
                    band = i
                    break
            u = x // scale_div
            v = ty - bands[band].y0
            tw = max(1, w // scale_div)
            th = max(1, h // scale_div)
        else:
            band = DYNAMIC_BAND
            u, v, tw, th = x, y, w, h
        sprite_recs += struct.pack("<HBBHHHHHH", sp.id, band, 0, u, v, tw, th, w, h)

    code = bytearray()
    script_recs = bytearray()
    for s in entry.scripts:
        script_recs += struct.pack("<HHI", s.id, 0, len(code))
        # Jump targets are byte offsets relative to the script's own code, and
        # the instruction encoding is unchanged, so offsets stay valid verbatim.
        for ins in s.instrs:
            fa = anmlib.FLOAT_ARGS.get(ins.opcode, set())
            args = bytearray()
            for i, a in enumerate(ins.args):
                if i in fa:
                    args += struct.pack("<I", to_fixed(ins.float_arg(i)))
                else:
                    args += struct.pack("<I", a & 0xFFFFFFFF)
            code += struct.pack("<hBB", ins.time, ins.opcode, len(args)) + args

    name_b = tex_name.encode("ascii") + b"\0" if tex_name else b"\0"

    hdr_size = 4 + 2 + 2 + 1 + 1 + 2 + 4 * 5
    sprite_off = hdr_size
    script_off = sprite_off + len(sprite_recs)
    code_off = script_off + len(script_recs)
    name_off = code_off + len(code)
    total = name_off + len(name_b)
    total = (total + 3) & ~3

    out = bytearray()
    out += struct.pack("<4sHHBBH", b"NAN1", nsp, nsc, nb, scale_div, 0)
    out += struct.pack("<IIIII", sprite_off, script_off, code_off, name_off, total)
    assert len(out) == hdr_size, len(out)
    out += sprite_recs + script_recs + code + name_b
    while len(out) < total:
        out += b"\0"
    return bytes(out)


def convert_anms(raw: str, out: str) -> dict[str, int]:
    os.makedirs(os.path.join(out, "tex"), exist_ok=True)
    os.makedirs(os.path.join(out, "anm"), exist_ok=True)
    stats: dict[str, int] = {}
    tex_written: dict[str, int] = {}
    files = _raw_files(raw)

    for name, path in sorted(files.items()):
        if not name.endswith(".anm"):
            continue
        stem = Path(name).stem
        try:
            entries = anmlib.parse(path.read_bytes())
        except (ValueError, struct.error) as exc:
            raise ValueError(f"{path.name}: unsupported or damaged ANM data: {exc}") from exc
        if len(entries) != 1:
            print(f"  !! {stem}: {len(entries)} entries, only the first is used")
        e = entries[0]

        bands = None
        tex_stem = ""
        scale_div = DEFAULT_SCALE_DIV
        if e.name and e.name != "@":
            tex_stem = Path(e.name.replace("\\", "/")).stem.casefold()
            scale_div = SHEET_SCALE_DIV.get(tex_stem, DEFAULT_SCALE_DIV)
            ntx_path = os.path.join(out, "tex", tex_stem + ".ntx")
            if tex_stem not in tex_written:
                rgb, alpha = load_planes(files, e.name, e.alpha_name, (e.width, e.height))
                rects = [(int(s.x), int(s.y), int(s.w), int(s.h)) for s in e.sprites]
                ck = e.color_key & 0xFFFFFF if (e.color_key >> 24) else None
                bands = texconv.convert_sheet(rgb, alpha, rects, scale_div=scale_div,
                                              band_target=32, color_key=ck)
                blob = texconv.write_ntx(bands, rgb.shape[1], rgb.shape[0], scale_div)
                with open(ntx_path, "wb") as f:
                    f.write(blob)
                tex_written[tex_stem] = len(blob)
                stats["tex_bytes"] = stats.get("tex_bytes", 0) + len(blob)
                fmts = "/".join(str(b.fmt) for b in bands)
                print(f"  tex {tex_stem:<14} {len(bands)} band(s) fmt={fmts} "
                      f"{len(blob):>7} B")
            else:
                # Shared sheet (e.g. title01s reuses title01's alpha plane): we
                # still need band geometry to place sprites, so recompute it.
                rgb, alpha = load_planes(files, e.name, e.alpha_name, (e.width, e.height))
                rects = [(int(s.x), int(s.y), int(s.w), int(s.h)) for s in e.sprites]
                ck = e.color_key & 0xFFFFFF if (e.color_key >> 24) else None
                bands = texconv.convert_sheet(rgb, alpha, rects, scale_div=scale_div,
                                              band_target=32, color_key=ck)

        blob = write_nan(e, bands, scale_div, tex_stem)
        with open(os.path.join(out, "anm", stem + ".nan"), "wb") as f:
            f.write(blob)
        stats["anm_bytes"] = stats.get("anm_bytes", 0) + len(blob)
    stats["tex_count"] = len(tex_written)
    return stats


def convert_backdrops(raw: str, out: str) -> int:
    """Convert disc JPG and Steam DDS backdrops to DS textures."""
    os.makedirs(os.path.join(out, "bg"), exist_ok=True)
    files = _raw_files(raw)
    backdrops = {Path(name).stem: path for name, path in files.items() if name.endswith(".jpg")}
    for name, path in files.items():
        if re.fullmatch(r"(title00|select00|result|end\d{2}[a-z]?|staff00)\.dds", name):
            backdrops.setdefault(Path(name).stem, path)

    total = 0
    for stem, path in sorted(backdrops.items()):
        with Image.open(path) as source:
            im = source.convert("RGB")
        # 640x480 (or 640x780 for the staff roll) squeezed onto the 256x192 screen
        target_h = round(im.height * 256 / im.width)
        im = im.resize((256, target_h), Image.BOX)
        rgb = np.asarray(im)
        band = texconv.convert_band(rgb, None, None, dither=True)
        band.y0 = 0
        blob = texconv.write_ntx([band], 256, target_h, 1)
        with open(os.path.join(out, "bg", stem + ".ntx"), "wb") as f:
            f.write(blob)
        total += len(blob)
    return total


def copy_scripts(raw: str, out: str) -> int:
    total = 0
    for sub, pats in (("ecl", ["*.ecl"]), ("std", ["*.std"]),
                      ("msg", ["msg*.dat"]), ("end", ["*.end"]),
                      ("rpy", ["*.rpy"])):
        d = os.path.join(out, sub)
        os.makedirs(d, exist_ok=True)
        for pat in pats:
            for path in glob.glob(os.path.join(raw, pat)):
                shutil.copy2(path, d)
                total += os.path.getsize(path)

    commentary = _raw_files(raw).get("musiccmt.txt")
    if commentary is not None:
        folder = Path(out) / "txt"
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copy2(commentary, folder / "musiccmt.txt")
        database = folder / "music.db"
        build_musicdb(str(commentary), str(database))
        total += commentary.stat().st_size + database.stat().st_size
    return total


def build_assets(raw: str, out: str) -> None:
    print("converting sprite sheets and animation scripts...")
    stats = convert_anms(raw, out)
    print("converting full-screen backdrops...")
    bg = convert_backdrops(raw, out)
    print("copying script data...")
    sc = copy_scripts(raw, out)

    print()
    print(f"  {stats['tex_count']:>4} textures   {stats.get('tex_bytes', 0):>9,} B")
    print(f"  {'':>4} anm        {stats.get('anm_bytes', 0):>9,} B")
    print(f"  {'':>4} backdrops  {bg:>9,} B")
    print(f"  {'':>4} scripts    {sc:>9,} B")
    tot = stats.get('tex_bytes', 0) + stats.get('anm_bytes', 0) + bg + sc
    print(f"  {'':>4} TOTAL      {tot:>9,} B  ({tot/1024/1024:.2f} MiB)")


def main() -> None:
    build_assets(sys.argv[1] if len(sys.argv) > 1 else "../work/raw",
                 sys.argv[2] if len(sys.argv) > 2 else "../nitrofiles")


if __name__ == "__main__":
    main()
