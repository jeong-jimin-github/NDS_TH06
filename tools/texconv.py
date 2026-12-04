"""Convert EoSD sprite sheets into Nintendo DS 3D textures.

Constraints this has to satisfy:

* The DS has 512 KiB of texture VRAM total (banks A-D).  A gameplay scene needs
  ~14 sheets live at once, so each sheet gets a 16 KiB budget: a 256x256 source
  halved to 128x128 at 8 bits per texel.
* Halving is exactly the right call anyway, because the playfield is rendered at
  192/448 = 3/7 of the original size, so the sheets were being minified regardless.
* DS paletted formats top out at 256 colours (opaque) or 32 colours + 3-bit alpha
  (GL_RGB32_A3 / "A3I5").  A single 32-colour palette across a whole sheet bands
  badly, so sheets are split into horizontal *bands*, each with its own palette.
  Band boundaries are only placed on rows that no sprite rectangle crosses, so
  every sprite still lives inside exactly one band and UVs stay simple.

Output is a `.ntx` blob; see write_ntx() for the layout.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None

# DS texture format ids (matching libnds GL_RGB* enum values we care about)
NTX_FMT_A3I5 = 1    # GL_RGB32_A3  : 8bpp, 32 colours + 3-bit alpha
NTX_FMT_PAL256 = 2  # GL_RGB256    : 8bpp, 256 colours, optional colour-0 key
NTX_FMT_PAL16 = 3   # GL_RGB16     : 4bpp, 16 colours, optional colour-0 key
NTX_FMT_A5I3 = 4    # GL_RGB8_A5   : 8bpp, 8 colours + 5-bit alpha

VALID_TEX_DIMS = (8, 16, 32, 64, 128, 256, 512, 1024)

# Share of a band's texels that must carry partial alpha before the band is worth
# encoding as A3I5.  Measured across EoSD's sheets, antialiasing alone accounts
# for a couple of percent; real glows and fades are well above 10%.
GRADIENT_ALPHA_FRACTION = 0.06


def pow2_up(n: int) -> int:
    for d in VALID_TEX_DIMS:
        if d >= n:
            return d
    raise ValueError(f"texture dimension {n} exceeds DS maximum")


def to_bgr555(rgb: np.ndarray) -> np.ndarray:
    """Pack an (N,3) uint8 RGB array into DS ABGR1555 with the alpha bit set."""
    r = (rgb[:, 0].astype(np.uint16) >> 3) & 0x1F
    g = (rgb[:, 1].astype(np.uint16) >> 3) & 0x1F
    b = (rgb[:, 2].astype(np.uint16) >> 3) & 0x1F
    return (0x8000 | (b << 10) | (g << 5) | r).astype(np.uint16)


@dataclass
class Band:
    y0: int            # first row of this band, in halved (texture) space
    h: int             # number of real rows
    tex_w: int         # padded, power-of-two
    tex_h: int
    fmt: int
    data: bytes        # tex_w * tex_h bytes (8bpp) or /2 (4bpp)
    palette: np.ndarray  # uint16 BGR555
    color0_transparent: bool


def choose_bands(height: int, sprite_rows: list[tuple[int, int]],
                 target: int = 32) -> list[tuple[int, int]]:
    """Split [0,height) into bands whose boundaries no sprite crosses.

    sprite_rows is a list of (y0, y1) half-open sprite row ranges in halved space.
    Returns a list of (y0, h).
    """
    cuts = [0]
    y = target
    while y < height:
        crossed = any(a < y < b for a, b in sprite_rows)
        if not crossed:
            cuts.append(y)
        y += target
    cuts.append(height)
    # collapse duplicates / zero-length
    out = []
    for i in range(len(cuts) - 1):
        h = cuts[i + 1] - cuts[i]
        if h > 0:
            out.append((cuts[i], h))
    return out or [(0, height)]


def build_palette(rgb: np.ndarray, alpha: np.ndarray | None, ncolors: int) -> Image.Image:
    """Median-cut a palette from the *visible* texels only."""
    if alpha is not None:
        vis = rgb[alpha > 8]
    else:
        vis = rgb.reshape(-1, 3)
    if len(vis) == 0:
        vis = np.zeros((1, 3), np.uint8)
    strip = Image.fromarray(vis.reshape(-1, 1, 3).astype(np.uint8), "RGB")
    # kmeans=0 keeps this deterministic and fast; median cut is plenty here.
    pal = strip.quantize(colors=min(ncolors, max(1, len(np.unique(vis, axis=0)))),
                         method=Image.Quantize.MEDIANCUT, kmeans=0)
    return pal


def remap(rgb: np.ndarray, pal_img: Image.Image, dither: bool) -> np.ndarray:
    src = Image.fromarray(rgb.astype(np.uint8), "RGB")
    d = Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE
    out = src.quantize(palette=pal_img, dither=d)
    return np.asarray(out, dtype=np.uint8)


def encode_alpha_paletted(rgb: np.ndarray, alpha: np.ndarray, ncolors: int,
                          alpha_bits: int, dither: bool):
    """Encode a band into one of the DS's two colour+alpha formats.

    Both pack an index and an alpha into a single byte: A3I5 is 32 colours with
    3-bit alpha, A5I3 is 8 colours with 5-bit alpha.  Which one wins depends
    entirely on the band -- a glowing white glyph on transparent needs alpha
    resolution far more than it needs colours, while a strip of coloured labels
    is the other way round -- so both are built and scored.

    Returns (texel, palette, reconstructed_rgb, reconstructed_alpha).
    """
    amax = (1 << alpha_bits) - 1
    idx_bits = 8 - alpha_bits

    pal_img = build_palette(rgb, alpha, ncolors)
    idx = remap(rgb, pal_img, dither)
    pal_rgb = np.asarray(pal_img.getpalette()[: ncolors * 3],
                         dtype=np.uint8).reshape(-1, 3)
    if len(pal_rgb) < ncolors:
        pal_rgb = np.vstack([pal_rgb, np.zeros((ncolors - len(pal_rgb), 3), np.uint8)])
    pal = to_bgr555(pal_rgb)

    aq = ((alpha.astype(np.uint16) * amax + 127) // 255).astype(np.uint8)
    idx = np.clip(idx, 0, (1 << idx_bits) - 1).astype(np.uint8)
    texel = ((aq & amax) << idx_bits) | idx

    # What the hardware will actually show: the palette entry is a 5-bit-per-
    # channel colour, and the alpha is the quantised step scaled back up.
    recon_pal = ((pal_rgb >> 3) << 3).astype(np.uint8)
    recon_rgb = recon_pal[idx]
    recon_a = (aq.astype(np.uint16) * 255 // amax).astype(np.uint8)
    return texel, pal, recon_rgb, recon_a


def premultiplied_error(rgb: np.ndarray, alpha: np.ndarray,
                        recon_rgb: np.ndarray, recon_a: np.ndarray) -> float:
    """Mean squared error of the composite over black.

    Comparing premultiplied colour scores colour loss and alpha loss on the same
    scale, which is exactly the trade being made between the two formats.
    """
    a = alpha.astype(np.float32)[:, :, None] / 255.0
    b = recon_a.astype(np.float32)[:, :, None] / 255.0
    d = rgb.astype(np.float32) * a - recon_rgb.astype(np.float32) * b
    da = alpha.astype(np.float32) - recon_a.astype(np.float32)
    return float((d * d).mean() + (da * da).mean() * 0.25)


def convert_band(rgb: np.ndarray, alpha: np.ndarray | None,
                 color_key: int | None, dither: bool, *, preserve_alpha: bool = False) -> Band:
    h, w = rgb.shape[:2]
    tex_w, tex_h = pow2_up(w), pow2_up(h)

    # A3I5 buys 3-bit alpha but costs 223 of the 255 available colours, which is a
    # terrible trade for a band whose alpha is essentially binary.  Antialiased
    # sprite edges put a *few* partial texels in almost every band, so a plain
    # "any partial alpha" test sent nearly the whole game to 32 colours and is
    # what left the HUD text and the stage backdrops looking posterised.  Only
    # take the hit when soft alpha covers a real part of the band.
    if alpha is not None:
        partial = ((alpha > 8) & (alpha < 248))
        partial_frac = float(partial.mean())
    else:
        partial_frac = 0.0
    has_gradient = partial_frac > (0 if preserve_alpha else GRADIENT_ALPHA_FRACTION)
    binary_only = alpha is not None and not has_gradient

    if has_gradient:
        # Build both alpha formats and keep whichever composites closer to the
        # source.  A3I5's three alpha steps turn a soft halo into an opaque
        # block, which is what reduced the corner emblem's kanji to grey
        # rectangles; A5I3 gets that band right at the cost of colours it does
        # not need.
        a3_texel, a3_pal, a3_rgb, a3_a = encode_alpha_paletted(rgb, alpha, 32, 3, dither)
        a5_texel, a5_pal, a5_rgb, a5_a = encode_alpha_paletted(rgb, alpha, 8, 5, dither)
        err3 = premultiplied_error(rgb, alpha, a3_rgb, a3_a)
        err5 = premultiplied_error(rgb, alpha, a5_rgb, a5_a)
        if err5 < err3:
            fmt, texel, pal = NTX_FMT_A5I3, a5_texel, a5_pal
        else:
            fmt, texel, pal = NTX_FMT_A3I5, a3_texel, a3_pal
        padded = np.zeros((tex_h, tex_w), np.uint8)
        padded[:h, :w] = texel
        return Band(0, h, tex_w, tex_h, fmt, padded.tobytes(), pal, False)

    # Opaque, or transparent-vs-opaque only: 256 colours with index 0 acting as
    # the colour key gives far better fidelity than either alpha format.
    need_key = binary_only or color_key is not None
    fmt, color0_t = NTX_FMT_PAL256, need_key
    ncol = 255 if need_key else 256

    pal_img = build_palette(rgb, alpha, ncol)
    idx = remap(rgb, pal_img, dither)
    pal_rgb = np.asarray(pal_img.getpalette()[: ncol * 3],
                         dtype=np.uint8).reshape(-1, 3)
    pal = to_bgr555(pal_rgb)

    if color0_t:
        # Shift every real colour up by one and reserve index 0 as the key.
        texel = (idx + 1).astype(np.uint8)
        pal = np.concatenate([np.array([0], np.uint16), pal])
        if alpha is not None:
            texel[alpha <= 8] = 0
        elif color_key is not None:
            key = np.array([[(color_key >> 16) & 0xFF, (color_key >> 8) & 0xFF,
                             color_key & 0xFF]], np.uint8)
            texel[(np.abs(rgb.astype(np.int16) - key).sum(axis=2) < 12)] = 0
    else:
        texel = idx.astype(np.uint8)

    # pad to the power-of-two texture footprint
    padded = np.zeros((tex_h, tex_w), np.uint8)
    padded[:h, :w] = texel

    return Band(0, h, tex_w, tex_h, fmt, padded.tobytes(), pal, color0_t)


def convert_sheet(rgb: np.ndarray, alpha: np.ndarray | None,
                  sprite_rects: list[tuple[int, int, int, int]],
                  scale_div: int = 2, band_target: int = 32,
                  color_key: int | None = None,
                  dither: bool = True, *, preserve_alpha: bool = False) -> list[Band]:
    """Halve a sheet, split it into palette bands and encode each one."""
    src_h, src_w = rgb.shape[:2]
    nw, nh = max(1, src_w // scale_div), max(1, src_h // scale_div)
    if preserve_alpha and (alpha is not None or color_key is not None):
        if alpha is None:
            key = [(color_key >> 16) & 0xFF, (color_key >> 8) & 0xFF, color_key & 0xFF]
            alpha = np.where(np.abs(rgb.astype(np.int16) - key).sum(axis=2) < 12, 0, 255).astype(np.uint8)
        # Filter the HUD's transparent pixels with their alpha so their
        # background colours cannot bleed into the emblem's glyph edges.
        rgba = Image.fromarray(np.dstack((rgb, alpha))).resize((nw, nh), Image.BOX)
        pixels = np.asarray(rgba)
        rgb_s, alpha_s = pixels[:, :, :3], pixels[:, :, 3]
    else:
        rgb_s = np.asarray(Image.fromarray(rgb).resize((nw, nh), Image.BOX))
        alpha_s = None if alpha is None else np.asarray(Image.fromarray(alpha).resize((nw, nh), Image.BOX))

    rows = []
    for (x, y, w, h) in sprite_rects:
        y0 = y // scale_div
        y1 = min(nh, -(-(y + h) // scale_div))
        if y1 > y0:
            rows.append((y0, y1))

    bands = []
    for (y0, bh) in choose_bands(nh, rows, band_target):
        sub_a = alpha_s[y0:y0 + bh] if alpha_s is not None else None
        b = convert_band(rgb_s[y0:y0 + bh], sub_a, color_key, dither, preserve_alpha=preserve_alpha)
        b.y0 = y0
        bands.append(b)
    return bands


def write_ntx(bands: list[Band], src_w: int, src_h: int, scale_div: int) -> bytes:
    """Serialise a converted sheet.

        magic  'NTX1'
        u8  numBands
        u8  scaleDiv          source pixels per texel
        u16 srcW, srcH        original sheet size in source pixels
        band[numBands]:
            u16 y0            first source-pixel row / scaleDiv
            u16 h             real texel rows
            u16 texW, texH    padded power-of-two footprint
            u8  fmt           NTX_FMT_*
            u8  flags         bit0 = colour 0 is transparent
            u16 palLen        palette entries
            u32 dataOff       from start of file
            u32 palOff        from start of file
        ... texel data, then palettes (both 4-byte aligned)
    """
    nb = len(bands)
    hdr = struct.pack("<4sBBHH", b"NTX1", nb, scale_div, src_w, src_h)
    entry_size = 2 + 2 + 2 + 2 + 1 + 1 + 2 + 4 + 4
    body_off = len(hdr) + nb * entry_size
    body_off = (body_off + 3) & ~3

    blobs = []
    offsets = []
    cur = body_off
    for b in bands:
        offsets.append(cur)
        blobs.append(b.data)
        cur += len(b.data)
        cur = (cur + 3) & ~3
    pal_offsets = []
    for b in bands:
        pal_offsets.append(cur)
        cur += len(b.palette) * 2
        cur = (cur + 3) & ~3

    out = bytearray(hdr)
    for i, b in enumerate(bands):
        out += struct.pack("<HHHHBBHII", b.y0, b.h, b.tex_w, b.tex_h, b.fmt,
                           1 if b.color0_transparent else 0, len(b.palette),
                           offsets[i], pal_offsets[i])
    while len(out) < body_off:
        out += b"\0"
    for i, b in enumerate(bands):
        while len(out) < offsets[i]:
            out += b"\0"
        out += b.data
    for i, b in enumerate(bands):
        while len(out) < pal_offsets[i]:
            out += b"\0"
        out += b.palette.astype("<u2").tobytes()
    return bytes(out)
