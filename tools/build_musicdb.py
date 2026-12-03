"""Turn musiccmt.txt into a compact record the music room can index.

EoSD's commentary file is one block per track:

    @bgm/th06_NN.mid
    <title>
    No.N <title>
    <comment lines...>

Parsing 5 KiB of Shift-JIS on the ARM9 every time the music room opens would be
wasteful, so the blocks are split here.

Output: nitrofiles/txt/music.db
    'MDB1', u16 count, u16 pad
    entry[count] { u32 titleOff, u32 commentOff }   offsets from file start
    ... NUL-terminated Shift-JIS strings
"""

from __future__ import annotations

import os
import re
import struct
import sys


def build_musicdb(src: str, out: str) -> None:
    raw = open(src, "rb").read().decode("cp932", errors="replace")
    # Blocks start at a @bgm/... line; keep them in file order.
    parts = re.split(r"^@bgm/th06_(\d+)\.mid\s*$", raw, flags=re.M)
    # parts = [preamble, "01", body, "02", body, ...]
    tracks: dict[int, tuple[str, str]] = {}
    for i in range(1, len(parts) - 1, 2):
        num = int(parts[i])
        body = [ln.strip() for ln in parts[i + 1].splitlines()]
        body = [ln for ln in body if ln]
        title = body[0] if body else f"th06_{num:02d}"
        # Drop the redundant "No.N <title>" line the file repeats.
        comment = [ln for ln in body[1:] if not ln.startswith("No.")]
        tracks[num] = (title, "\n".join(comment))

    count = max(tracks) if tracks else 0
    header = struct.pack("<4sHH", b"MDB1", count, 0)
    table_size = count * 8
    blob = bytearray()
    entries = []
    base = len(header) + table_size

    def add(s: str) -> int:
        off = base + len(blob)
        blob.extend(s.encode("cp932", errors="replace") + b"\0")
        return off

    for n in range(1, count + 1):
        title, comment = tracks.get(n, (f"th06_{n:02d}", ""))
        entries.append((add(title), add(comment)))

    data = bytearray(header)
    for t, c in entries:
        data += struct.pack("<II", t, c)
    data += blob
    while len(data) % 4:
        data += b"\0"

    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(data)
    print(f"{out}: {count} tracks, {len(data):,} B")
    for n in range(1, min(count, 4) + 1):
        print(f"  {n:2d} {tracks.get(n, ('?', ''))[0]}")


def main() -> None:
    build_musicdb(sys.argv[1] if len(sys.argv) > 1 else "../nitrofiles/txt/musiccmt.txt",
                  sys.argv[2] if len(sys.argv) > 2 else "../nitrofiles/txt/music.db")


if __name__ == "__main__":
    main()
