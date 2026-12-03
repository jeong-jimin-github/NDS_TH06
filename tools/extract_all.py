"""Extract the required PBG3 or PKGL archives into a flat work directory."""

from __future__ import annotations

import hashlib
import os
import sys
from pathlib import Path, PureWindowsPath

from game_source import ARCHIVES, archive_format, validated_archives
from pbg3 import Pbg3Archive
from pkgl import PkglArchive


def _flat_name(name: str, nested: bool) -> str:
    parts = name.replace("\\", "/").split("/") if nested else [name]
    for part in parts:
        if (not part or part in (".", "..") or part.endswith((" ", "."))
                or any(c in '\\/:<>|"?*' or ord(c) < 32 for c in part)
                or PureWindowsPath(part).is_reserved()):
            raise ValueError(f"invalid archive filename {name!r}")
    return parts[-1]


def main(game_dir: str, out_dir: str) -> None:
    paths = validated_archives(game_dir)
    os.makedirs(out_dir, exist_ok=True)
    seen: dict[str, tuple[str, bytes]] = {}
    total = 0
    for name in ARCHIVES:
        path = paths[name]
        nested = archive_format(path) == b"PKGL"
        ar = PkglArchive(path) if nested else Pbg3Archive(str(path))
        for i, e in enumerate(ar.entries):
            try:
                filename = _flat_name(e.filename, nested)
            except ValueError as exc:
                raise ValueError(f"{path.name}: {exc}") from exc
            data = ar.read(i)
            total += len(data)
            digest = hashlib.sha1(data).digest()
            key = filename.casefold()
            if key in seen:
                filename, previous = seen[key]
                if digest != previous:
                    print(f"!! conflicting duplicate name: {e.filename}")
            seen[key] = (filename, digest)
            output = Path(out_dir, filename)
            if output.is_symlink():
                raise ValueError(f"Refusing to overwrite symbolic link: {output}")
            output.write_bytes(data)
        print(f"{path.name} -> {len(ar.entries)} entries")
    print(f"total {total} bytes across {len(seen)} unique names")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else r"G:\TH06",
         sys.argv[2] if len(sys.argv) > 2 else "work/raw")
