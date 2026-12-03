"""Locate the local source files used by the TH06 converters."""

from __future__ import annotations

from pathlib import Path

ARCHIVES = ("MD", "IN", "TL", "CM", "ST", "ED")
ARCHIVE_PREFIXES = ("", "紅魔郷", "th06", "th06_", "th06c", "th06c_")


def game_directory(location: str | Path) -> Path:
    """Accept an installation folder or a game executable inside it."""
    path = Path(location)
    if path.suffix.casefold() == ".exe" and path.is_file():
        return path.parent
    return path


def _files(directory: Path) -> dict[str, Path]:
    if not directory.is_dir():
        return {}
    return {path.name.casefold(): path for path in directory.iterdir() if path.is_file()}


def _data_directories(root: Path) -> tuple[Path, ...]:
    if not root.is_dir():
        return (root,)
    return (root, *(p for p in root.iterdir() if p.name.casefold() == "data" and p.is_dir()))


def _archive_paths(root: Path) -> dict[str, Path]:
    paths = {}
    for directory in _data_directories(root):
        files = _files(directory)
        for name in ARCHIVES:
            if name in paths:
                continue
            for prefix in ARCHIVE_PREFIXES:
                key = f"{prefix}{name}.dat".casefold()
                if key in files:
                    paths[name] = files[key]
                    break
    return paths


def validated_archives(location: str | Path) -> dict[str, Path]:
    root = game_directory(location)
    if not root.is_dir():
        raise FileNotFoundError(f"TH06 installation folder not found: {root}")

    files = _files(root)
    if "th06nc.exe" in files and "th06c.exe" not in files:
        raise ValueError("Choose the Steam Classic installation containing th06c.exe (app 4924840).")

    paths = _archive_paths(root)
    missing = [f"{name}.DAT" for name in ARCHIVES if name not in paths]
    if missing:
        raise FileNotFoundError(f"Missing TH06 archives in {root}: {', '.join(missing)}")

    for path in paths.values():
        archive_format(path)
    return paths


def archive_format(path: Path) -> bytes:
    with path.open("rb") as archive:
        magic = archive.read(4)
    if magic not in (b"PBG3", b"PKGL"):
        raise ValueError(f"{path.name}: unsupported archive header {magic!r}. Expected PBG3 or PKGL.")
    return magic


def bgm_files(location: str | Path) -> dict[str, Path]:
    files = {}
    for directory in _data_directories(game_directory(location)):
        if directory.is_dir():
            for child in directory.iterdir():
                if child.name.casefold() == "bgm":
                    for name, path in _files(child).items():
                        files.setdefault(name, path)
    return files
