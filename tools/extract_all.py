"""Extract every PBG3 archive from an EoSD install into a flat work directory."""

from __future__ import annotations

import hashlib
import os
import sys
from pathlib import PureWindowsPath

from pbg3 import Pbg3Archive

ARCHIVES = ["MD", "IN", "TL", "CM", "ST", "ED"]


def find_archive(game_dir: str, name: str) -> str:
    for filename in (f"{name}.DAT", f"紅魔郷{name}.DAT"):
        path = os.path.join(game_dir, filename)
        if os.path.isfile(path):
            return path
    raise FileNotFoundError(f"{name}.DAT (or 紅魔郷{name}.DAT) in {game_dir}")


def main(game_dir: str, out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    seen: dict[str, str] = {}
    total = 0
    for name in ARCHIVES:
        ar = Pbg3Archive(find_archive(game_dir, name))
        for i, e in enumerate(ar.entries):
            if (not e.filename or e.filename in (".", "..")
                    or any(c in e.filename for c in "\\/:")
                    or PureWindowsPath(e.filename).is_reserved()):
                raise ValueError(f"{ar.path}: invalid archive filename {e.filename!r}")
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
