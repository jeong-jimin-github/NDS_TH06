"""Extract every PBG3 archive from an EoSD install into a flat work directory."""

from __future__ import annotations

import hashlib
import os
import sys

from pbg3 import Pbg3Archive

ARCHIVES = ["MD", "IN", "TL", "CM", "ST", "ED"]


def main(game_dir: str, out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    seen: dict[str, str] = {}
    total = 0
    for name in ARCHIVES:
        path = os.path.join(game_dir, f"{name}.DAT")
        if not os.path.exists(path):
            path = os.path.join(game_dir, f"紅魔郷{name}.DAT")
        ar = Pbg3Archive(path)
        for i, e in enumerate(ar.entries):
            data = ar.read(i)
            total += len(data)
            digest = hashlib.sha1(data).hexdigest()
            if e.filename in seen and seen[e.filename] != digest:
                print(f"!! conflicting duplicate name: {e.filename}")
            seen[e.filename] = digest
            with open(os.path.join(out_dir, e.filename), "wb") as f:
                f.write(data)
        print(f"{name}.DAT -> {len(ar.entries)} entries")
    print(f"total {total} bytes across {len(seen)} unique names")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else r"G:\TH06",
         sys.argv[2] if len(sys.argv) > 2 else "work/raw")
