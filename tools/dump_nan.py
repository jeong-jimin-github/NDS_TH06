"""Print the sprite table and animation scripts inside a converted .nan.

    py -3.12 dump_nan.py ../nitrofiles/anm/front.nan [scriptId ...]

Float arguments are already 20.12 fixed by the converter, so they are shown both
raw and scaled.
"""

from __future__ import annotations

import struct
import sys

import anm as anmlib

OPCODES = {
    0: "Exit", 1: "SetSprite", 2: "SetScale", 3: "SetAlpha", 4: "SetColor",
    5: "Jump", 6: "Nop", 7: "FlipX", 8: "FlipY", 9: "SetRotation",
    10: "SetAngleVel", 11: "SetScaleSpeed", 12: "Fade", 13: "BlendAdd",
    14: "BlendDefault", 15: "ExitHide", 16: "SetRandomSprite", 17: "SetPosition",
    18: "PosTimeLinear", 19: "PosTimeDecel", 20: "PosTimeAccel", 21: "Stop",
    22: "InterruptLabel", 23: "AnchorTopLeft", 24: "StopHide", 25: "UsePosOffset",
    26: "SetAutoRotate", 27: "UVScrollX", 28: "UVScrollY", 29: "SetVisibility",
    30: "ScaleTime", 31: "SetZWriteDisable",
}


def fmt_args(opcode: int, args: list[int]) -> str:
    fa = anmlib.FLOAT_ARGS.get(opcode, set())
    out = []
    for i, a in enumerate(args):
        if i in fa:
            v = a - (1 << 32) if a >= (1 << 31) else a
            out.append(f"{v / 4096.0:g}")
        else:
            out.append(str(a if a < (1 << 31) else a - (1 << 32)))
    return ", ".join(out)


def main(path: str, wanted: set[int] | None) -> None:
    b = open(path, "rb").read()
    magic, nsp, nsc, nb, sd, flags = struct.unpack_from("<4sHHBBH", b, 0)
    spo, sco, co, no, total = struct.unpack_from("<IIIII", b, 12)
    tex = b[no:].split(b"\0")[0].decode()
    print(f"{path}: {magic.decode()} {nsp} sprites, {nsc} scripts, "
          f"{nb} band(s), 1/{sd} scale, tex={tex!r}")

    for i in range(nsc):
        sid, _, code_off = struct.unpack_from("<HHI", b, sco + i * 8)
        if wanted and sid not in wanted:
            continue
        print(f"  script {sid} @ +{code_off}")
        p = co + code_off
        for _ in range(64):
            time, opcode, argsz = struct.unpack_from("<hBB", b, p)
            nargs = argsz // 4
            args = list(struct.unpack_from(f"<{nargs}I", b, p + 4)) if nargs else []
            name = OPCODES.get(opcode, str(opcode))
            print(f"    t={time:<5} {name:<16} {fmt_args(opcode, args)}")
            p += 4 + argsz
            if opcode in (0, 15):
                break


if __name__ == "__main__":
    ids = {int(a) for a in sys.argv[2:]} or None
    main(sys.argv[1], ids)
