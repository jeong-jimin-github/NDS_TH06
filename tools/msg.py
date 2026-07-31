"""MSG (dialogue script) reader for Touhou 06.

Layout, from Gui.hpp:

  MsgRawHeader   i32 numScripts; u32 scriptOffsets[numScripts]
  MsgRawInstr    u16 time; u8 opcode; u8 argSize; args[argSize]

Opcodes:
  0  MSGDELETE          clear the dialogue box
  1  PORTRAITANMSCRIPT  i16 portraitIdx, i16 anmScriptIdx
  2  PORTRAITANMSPRITE  i16 portraitIdx, i16 spriteIdx
  3  TEXTDIALOGUE       i16 colour, i16 line, char text[]  (Shift-JIS)
  4  WAIT               i32 frames
  5  ANMINTERRUPT       i16 idx, u8 interrupt
  6  ECLRESUME          resume the stage timeline
  7  MUSIC              i32 track
  8  TEXTINTRO          like TEXTDIALOGUE, for the stage title card
  9  STAGERESULTS
 10  MSGHALT            wait for the player to press shoot
 11  STAGEEND
 12  MUSICFADEOUT
 13  WAITSKIPPABLE      i32 frames, skippable
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

OPCODE_NAMES = {
    0: "MSGDELETE", 1: "PORTRAITSCRIPT", 2: "PORTRAITSPRITE", 3: "TEXT",
    4: "WAIT", 5: "ANMINTERRUPT", 6: "ECLRESUME", 7: "MUSIC", 8: "TEXTINTRO",
    9: "STAGERESULTS", 10: "MSGHALT", 11: "STAGEEND", 12: "MUSICFADEOUT",
    13: "WAITSKIPPABLE",
}

TEXT_OPCODES = (3, 8)


@dataclass
class MsgInstr:
    time: int
    opcode: int
    args: bytes

    def text(self) -> str:
        if self.opcode not in TEXT_OPCODES or len(self.args) < 5:
            return ""
        raw = self.args[4:]
        raw = raw.split(b"\0")[0]
        return raw.decode("cp932", errors="replace")


@dataclass
class MsgScript:
    index: int
    instrs: list[MsgInstr] = field(default_factory=list)


def parse(data: bytes) -> list[MsgScript]:
    (count,) = struct.unpack_from("<i", data, 0)
    offsets = struct.unpack_from(f"<{count}I", data, 4)
    scripts = []
    for i, off in enumerate(offsets):
        s = MsgScript(i)
        p = off
        while p + 4 <= len(data):
            time, opcode, argsz = struct.unpack_from("<HBB", data, p)
            args = data[p + 4 : p + 4 + argsz]
            s.instrs.append(MsgInstr(time, opcode, args))
            p += 4 + argsz
            if opcode == 11:  # STAGEEND terminates a script
                break
        scripts.append(s)
    return scripts


def collect_charset(paths) -> set[str]:
    chars: set[str] = set()
    for p in paths:
        with open(p, "rb") as f:
            data = f.read()
        for s in parse(data):
            for ins in s.instrs:
                chars.update(ins.text())
    chars.discard("\0")
    return chars


if __name__ == "__main__":
    import glob
    import os
    import sys

    d = sys.argv[1] if len(sys.argv) > 1 else "../nitrofiles/msg"
    files = sorted(glob.glob(os.path.join(d, "msg*.dat")))
    for p in files:
        with open(p, "rb") as f:
            data = f.read()
        scripts = parse(data)
        print(f"{os.path.basename(p)}: {len(scripts)} scripts")
        for s in scripts[:2]:
            for ins in s.instrs[:10]:
                nm = OPCODE_NAMES.get(ins.opcode, str(ins.opcode))
                extra = repr(ins.text()) if ins.opcode in TEXT_OPCODES else ins.args.hex()
                print(f"    t={ins.time:<5} {nm:<15} {extra}")
            print("    ...")
    cs = collect_charset(files)
    print(f"\ntotal distinct characters: {len(cs)}")
    ascii_only = {c for c in cs if ord(c) < 128}
    print(f"  ascii: {len(ascii_only)}  non-ascii: {len(cs) - len(ascii_only)}")
