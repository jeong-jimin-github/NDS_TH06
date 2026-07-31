"""Transcribe EoSD's player shot tables into fixed-point C for the DS port.

BulletData.cpp holds ~1700 lines of CharacterPowerBulletData initialisers using
named constants (RADIANS(), ANM_SCRIPT_PLAYER_*, SOUND_*, BULLET_TYPE_*).
Copying those by hand would be error-prone, so this resolves the symbols out of
the decompilation's own headers and emits src/zun/shotdata.cpp.

    struct CharacterPowerBulletData {
        i16 waitBetweenBullets;   i16 bulletFrame;
        ZunVec2 motion;           ZunVec2 size;
        f32 direction;            f32 velocity;
        u16 damage;               u8 spawnPositionIdx;
        u8 bulletType;            i16 anmScriptIdx;   i16 soundIdx;
    };
"""

from __future__ import annotations

import math
import os
import re
import sys

FIXED_SHIFT = 12

# An identifier must not start mid-token: without the lookbehind, "0x400" yields
# a bogus identifier "x400" and the whole define fails to resolve.
IDENT_RE = r"(?<![\w.])[A-Za-z_]\w*"

BULLET_TYPES = {
    "BULLET_TYPE_0": 0,
    "BULLET_TYPE_1": 1,
    "BULLET_TYPE_2": 2,
    "BULLET_TYPE_LASER": 3,
}


def load_anm_symbols(path: str) -> dict[str, int]:
    """Resolve the #define chain in AnmIdx.hpp."""
    raw: dict[str, str] = {}
    pat = re.compile(r"^#define\s+(\w+)\s+(.+?)\s*$")
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = pat.match(line)
            if m:
                raw[m.group(1)] = m.group(2)

    resolved: dict[str, int] = {}

    def resolve(name: str, depth: int = 0) -> int | None:
        if name in resolved:
            return resolved[name]
        if depth > 8 or name not in raw:
            return None
        expr = raw[name]
        for ident in set(re.findall(IDENT_RE, expr)):
            v = resolve(ident, depth + 1)
            if v is None:
                return None
            expr = re.sub(rf"(?<![\w.]){ident}\b", str(v), expr)
        try:
            val = int(eval(expr, {"__builtins__": {}}, {}))
        except Exception:  # noqa: BLE001
            return None
        resolved[name] = val
        return val

    for k in list(raw):
        resolve(k)
    return resolved


def load_sound_symbols(path: str) -> dict[str, int]:
    """Read the SoundIdx enum, which is explicitly numbered."""
    out = {"NO_SOUND": -1}
    txt = open(path, encoding="utf-8").read()
    m = re.search(r"enum\s+SoundIdx\s*\{(.*?)\}", txt, re.S)
    if not m:
        return out
    for name, val in re.findall(r"(\w+)\s*=\s*(-?\d+)", m.group(1)):
        out[name] = int(val)
    return out


def to_fixed(v: float) -> int:
    return int(round(v * (1 << FIXED_SHIFT)))


def split_top_level(s: str) -> list[str]:
    """Split a brace-initialiser body on commas that are not nested."""
    out, depth, cur = [], 0, []
    for ch in s:
        if ch in "{(":
            depth += 1
        elif ch in "})":
            depth -= 1
        if ch == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    tail = "".join(cur).strip()
    if tail:
        out.append(tail)
    return out


def parse_tables(src: str, syms: dict[str, int]):
    """Yield (table_name, [fields...]) for every CharacterPowerBulletData array."""
    env = dict(syms)
    env.update(BULLET_TYPES)

    def value(expr: str) -> float:
        expr = expr.strip()
        expr = re.sub(r"RADIANS\(([^)]*)\)", r"((\1)*3.14159265358979323846/180.0)", expr)
        for ident in sorted(set(re.findall(IDENT_RE, expr)), key=len, reverse=True):
            if ident in env:
                expr = re.sub(rf"(?<![\w.]){ident}\b", str(env[ident]), expr)
        return float(eval(expr, {"__builtins__": {}}, {}))

    pat = re.compile(
        r"static const CharacterPowerBulletData (\w+)\[\d+\]\s*=\s*\{(.*?)\n\};", re.S)
    for m in pat.finditer(src):
        name, body = m.group(1), m.group(2)
        entries = []
        for raw in re.findall(r"\{((?:[^{}]|\{[^{}]*\})*)\}", body):
            parts = split_top_level(raw)
            if len(parts) != 11:
                raise ValueError(f"{name}: expected 11 fields, got {len(parts)}: {parts}")
            wait, frame, motion, size, direction, velocity, damage, spawn, btype, anm, snd = parts
            mx, my = [value(x) for x in split_top_level(motion.strip("{} "))]
            sx, sy = [value(x) for x in split_top_level(size.strip("{} "))]
            entries.append(dict(
                wait=int(value(wait)), frame=int(value(frame)),
                mx=to_fixed(mx), my=to_fixed(my),
                sx=to_fixed(sx), sy=to_fixed(sy),
                dir=to_fixed(value(direction)), vel=to_fixed(value(velocity)),
                damage=int(value(damage)), spawn=int(value(spawn)),
                btype=int(value(btype)), anm=int(value(anm)), snd=int(value(snd)),
            ))
        yield name, entries


def parse_power_data(src: str):
    """Yield (character_table, [(numBullets, powerThreshold, table_name)...])."""
    pat = re.compile(r"extern const CharacterPowerData (\w+)\[\d+\]\s*=\s*\{(.*?)\n\};", re.S)
    for m in pat.finditer(src):
        rows = re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\w+)\s*\}", m.group(2))
        yield m.group(1), [(int(a), int(b), c) for a, b, c in rows]


def main() -> None:
    ref = sys.argv[1] if len(sys.argv) > 1 else "../ref/th06-portable/src"
    out = sys.argv[2] if len(sys.argv) > 2 else "../src/zun/shotdata.cpp"

    syms = load_anm_symbols(os.path.join(ref, "AnmIdx.hpp"))
    syms.update(load_sound_symbols(os.path.join(ref, "SoundPlayer.hpp")))
    src = open(os.path.join(ref, "BulletData.cpp"), encoding="utf-8").read()

    tables = dict(parse_tables(src, syms))
    powers = dict(parse_power_data(src))

    lines = [
        "// Generated by tools/gen_shotdata.py from the th06 decompilation's",
        "// BulletData.cpp.  Do not edit by hand.",
        "//",
        "// All angles, speeds and sizes are 20.12 fixed point.",
        '#include "shotdata.h"',
        "",
    ]
    for name, entries in tables.items():
        lines.append(f"static const ShotBullet {name}[{len(entries)}] = {{")
        for e in entries:
            lines.append(
                "    {{{wait}, {frame}, fx::raw({mx}), fx::raw({my}), fx::raw({sx}), fx::raw({sy}), "
                "fx::raw({dir}), fx::raw({vel}), {damage}, {spawn}, {btype}, {anm}, {snd}}},".format(**e))
        lines.append("};")
        lines.append("")

    for name, rows in powers.items():
        lines.append(f"const ShotPower {name}[{len(rows)}] = {{")
        for n, p, tbl in rows:
            lines.append(f"    {{{n}, {p}, {tbl}}},")
        lines.append("};")
        lines.append("")

    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))

    n_entries = sum(len(v) for v in tables.values())
    print(f"{out}: {len(tables)} rank tables, {n_entries} bullet entries, "
          f"{len(powers)} shot types")


if __name__ == "__main__":
    main()
