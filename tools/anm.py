"""ANM (sprite sheet + animation script) reader for Touhou 06.

Layout, from the decompilation (AnmManager::LoadAnm / ExecuteScript):

  AnmRawEntry header, little endian
    0x00 i32 numSprites
    0x04 i32 numScripts
    0x08 u32 textureIdx     (runtime only)
    0x0C i32 width
    0x10 i32 height
    0x14 u32 format
    0x18 u32 colorKey
    0x1C u32 nameOffset     -> colour plane filename, '@' means "blank texture"
    0x20 u32 spriteIdxOffset(runtime only)
    0x24 u32 alphaNameOffset-> alpha plane filename, 0 if none
    0x28 u32 version
    0x2C u32 unk1
    0x30 u32 textureOffset
    0x34 u32 hasData
    0x38 u32 nextOffset     -> next entry in the same file, 0 if last
    0x3C u32 unk2
    0x40 u32 spriteOffsets[numSprites]
         { u32 id; u32 codeOffset } scripts[numScripts]

  AnmRawSprite  { u32 id; f32 ox, oy; f32 w, h }              (20 bytes)
  AnmRawInstr   { i16 time; u8 opcode; u8 argBytes; u32 args[] } (4 + argBytes)

`argBytes` is a *byte* count, not an argument count -- the decomp advances with
`(u8*)instr->args + instr->argBytes`.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

# Opcode -> set of argument indices that hold IEEE-754 floats.  Everything else
# is an integer (sprite index, packed colour, frame count, jump byte offset...).
FLOAT_ARGS: dict[int, set[int]] = {
    2: {0, 1},        # SetScale
    9: {0, 1, 2},     # SetRotation
    10: {0, 1, 2},    # SetAngleVel
    11: {0, 1},       # SetScaleSpeed
    17: {0, 1, 2},    # SetPosition
    18: {0, 1, 2},    # PosTimeLinear
    19: {0, 1, 2},    # PosTimeDecel
    20: {0, 1, 2},    # PosTimeAccel
    27: {0},          # UVScrollX
    28: {0},          # UVScrollY
    30: {0, 1},       # ScaleTime  (arg 2 is an i16 frame count)
}

OPCODE_NAMES = {
    0: "Exit", 1: "SetActiveSprite", 2: "SetScale", 3: "SetAlpha", 4: "SetColor",
    5: "Jump", 6: "Nop", 7: "FlipX", 8: "FlipY", 9: "SetRotation",
    10: "SetAngleVel", 11: "SetScaleSpeed", 12: "Fade", 13: "BlendAdditive",
    14: "BlendDefault", 15: "ExitHide", 16: "SetRandomSprite", 17: "SetPosition",
    18: "PosTimeLinear", 19: "PosTimeDecel", 20: "PosTimeAccel", 21: "Stop",
    22: "InterruptLabel", 23: "AnchorTopLeft", 24: "StopHide", 25: "UsePosOffset",
    26: "SetAutoRotate", 27: "UVScrollX", 28: "UVScrollY", 29: "SetVisibility",
    30: "ScaleTime", 31: "SetZWriteDisable",
}

TERMINATORS = (0, 15)  # Exit, ExitHide


@dataclass
class Sprite:
    id: int
    x: float
    y: float
    w: float
    h: float


@dataclass
class Instr:
    time: int
    opcode: int
    args: list[int]          # raw 32-bit words
    offset: int              # byte offset from start of the script's code

    def float_arg(self, i: int) -> float:
        return struct.unpack("<f", struct.pack("<I", self.args[i] & 0xFFFFFFFF))[0]


@dataclass
class Script:
    id: int
    offset: int              # byte offset in the file of the first instruction
    instrs: list[Instr] = field(default_factory=list)


@dataclass
class AnmEntry:
    width: int
    height: int
    format: int
    color_key: int
    name: str
    alpha_name: str | None
    version: int
    sprites: list[Sprite]
    scripts: list[Script]


def _cstr(b: bytes, off: int) -> str:
    end = b.index(b"\0", off)
    return b[off:end].decode("cp932", errors="replace")


def parse(data: bytes) -> list[AnmEntry]:
    entries: list[AnmEntry] = []
    base = 0
    while True:
        (num_sprites, num_scripts, _texidx, width, height, fmt, ckey, name_off,
         _spidx, alpha_off, version, _unk1, _texoff, _hasdata, next_off,
         _unk2) = struct.unpack_from("<16I", data, base)

        name = _cstr(data, base + name_off) if name_off else ""
        alpha_name = _cstr(data, base + alpha_off) if alpha_off else None

        sprite_offs = struct.unpack_from(f"<{num_sprites}I", data, base + 0x40)
        script_tbl = struct.unpack_from(f"<{num_scripts * 2}I", data,
                                       base + 0x40 + num_sprites * 4)

        sprites = []
        for so in sprite_offs:
            sid, ox, oy, sw, sh = struct.unpack_from("<Iffff", data, base + so)
            sprites.append(Sprite(sid, ox, oy, sw, sh))

        scripts = []
        for i in range(num_scripts):
            sid = script_tbl[i * 2]
            code_off = base + script_tbl[i * 2 + 1]
            instrs = []
            p = code_off
            while True:
                time, opcode, argbytes = struct.unpack_from("<hBB", data, p)
                nargs = argbytes // 4
                args = list(struct.unpack_from(f"<{nargs}I", data, p + 4)) if nargs else []
                instrs.append(Instr(time, opcode, args, p - code_off))
                p += 4 + argbytes
                if opcode in TERMINATORS:
                    break
                if p >= len(data):
                    raise ValueError("ran off the end of an ANM script")
            scripts.append(Script(sid, code_off, instrs))

        entries.append(AnmEntry(width, height, fmt, ckey, name, alpha_name,
                                version, sprites, scripts))
        if next_off == 0:
            break
        base += next_off
    return entries


if __name__ == "__main__":
    import glob
    import os
    import sys

    raw = sys.argv[1] if len(sys.argv) > 1 else "../work/raw"
    verbose = "-v" in sys.argv
    tot_sprites = tot_scripts = tot_instrs = 0
    multi = []
    noninteger = []
    for path in sorted(glob.glob(os.path.join(raw, "*.anm"))):
        with open(path, "rb") as f:
            data = f.read()
        try:
            es = parse(data)
        except Exception as exc:  # noqa: BLE001
            print(f"{os.path.basename(path):<16} PARSE FAIL: {exc}")
            continue
        if len(es) > 1:
            multi.append((os.path.basename(path), len(es)))
        for e in es:
            tot_sprites += len(e.sprites)
            tot_scripts += len(e.scripts)
            tot_instrs += sum(len(s.instrs) for s in e.scripts)
            for sp in e.sprites:
                if any(v != int(v) for v in (sp.x, sp.y, sp.w, sp.h)):
                    noninteger.append((os.path.basename(path), sp))
            ids = [s.id for s in e.scripts]
            print(f"{os.path.basename(path):<16} {e.width}x{e.height} fmt={e.format} "
                  f"ck={e.color_key:#010x} ver={e.version} "
                  f"tex={e.name!r} alpha={e.alpha_name!r} "
                  f"sprites={len(e.sprites)} scripts={len(e.scripts)} "
                  f"ids={min(ids) if ids else '-'}..{max(ids) if ids else '-'}")
            if verbose:
                for s in e.scripts:
                    print(f"   script {s.id}:")
                    for ins in s.instrs:
                        nm = OPCODE_NAMES.get(ins.opcode, f"op{ins.opcode}")
                        fa = FLOAT_ARGS.get(ins.opcode, set())
                        pretty = [
                            f"{ins.float_arg(i):g}f" if i in fa else str(ins.args[i])
                            for i in range(len(ins.args))
                        ]
                        print(f"     t={ins.time:<5} {nm:<16} {', '.join(pretty)}")
    print(f"\nTOTAL sprites={tot_sprites} scripts={tot_scripts} instrs={tot_instrs}")
    if multi:
        print("multi-entry anm files:", multi)
    if noninteger:
        print(f"non-integer sprite rects: {len(noninteger)} e.g. {noninteger[:3]}")
