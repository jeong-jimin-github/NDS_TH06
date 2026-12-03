"""Assemble the Windows Nintendo DS build tools from pinned devkitPro packages."""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile
from tempfile import TemporaryDirectory

from backports import zstd
from py7zr import SevenZipFile

SERVER = "https://pkg.devkitpro.org"
MSYS_ARCHIVE = "msys-2.10.0.1.7z"
MSYS_SHA256 = "60297bd72a30b642262b6112e337699876b7d0781f1c7151b89146bdbaf8d0aa"
# These are the MSYS2 programs used by the Makefile and their non-system DLLs.
MSYS_FILES = (
    "msys2/etc/fstab",
    "msys2/usr/bin/bash.exe",
    "msys2/usr/bin/sh.exe",
    "msys2/usr/bin/env.exe",
    "msys2/usr/bin/make.exe",
    "msys2/usr/bin/mkdir.exe",
    "msys2/usr/bin/mktemp.exe",
    "msys2/usr/bin/rm.exe",
    "msys2/usr/bin/sed.exe",
    "msys2/usr/bin/tr.exe",
    "msys2/usr/bin/true.exe",
    "msys2/usr/bin/msys-2.0.dll",
    "msys2/usr/bin/msys-iconv-2.dll",
    "msys2/usr/bin/msys-intl-8.dll",
)
# SHA-256 values come from the official dkp-libs and dkp-windows databases.
PACKAGES = {
    "calico-1.2.0-1-any": "54117cf7697192c59944cf47c98617ae3f684b7bb24ac4bb3d17248f3abbe90d",
    "default-arm7-0.8.4-4-any": "0847cf734611bc97e1729c2482b0527cbf83bbefd34e9cf0e3e5ea998e47ab4e",
    "devkitarm-crtls-1.2.6-1-any": "65faf10f62c219a1a8a3a182b0c4c56da7992599035ea32b3d79e39e79f964bb",
    "devkitarm-newlib-4.6.0.20260123-5-any": "d314c644c143bd5b104bd82cdc27602f6449cf907cb9c37ccfb8c0707182f89d",
    "devkitarm-rules-1.6.0-4-any": "35023b2b5f07a2dcfb600063854c712206341fb5df3ffbaf8ff825d3cbc15fcc",
    "libfat-nds-2.1.0-4-any": "10369c4a8bd5306d03283417a67e5b663ad6fda2860f5133db190617fb48e335",
    "libnds-2.0.2-1-any": "ed7ab1b1879e97bbc11accf1a1a56ebdf6cb303e07ae1fba495a317d3a9057be",
    "devkitarm-binutils-2.46.0-1-x86_64": "d19277f5ae8d7967fdef316faa6129fde44053a3fdf2057890148398d167e966",
    "devkitarm-gcc-16.1.0-1-x86_64": "e88fd817412cd026fa50bf92ad40db04e03aed0253bd9f3bca77e28a86db0f6b",
    "general-tools-1.4.4-1-x86_64": "a0fcea1a26c4f472c2ac98c409847dbec9d8e86ed82cd8b02131454f63d239f1",
    "ndstool-2.3.1-1-x86_64": "a70ec4be66e0f83d0f072613354419f83829b8fe9685de0297ed7212da42a80f",
}
LICENSES = (
    ("gcc/devkitPro-gcc-16.1.0/COPYING", "GPL-2.0.txt",
     "231f7edcc7352d7734a96eef0b8030f77982678c516876fcb81e25b32d68564c"),
    ("gcc/devkitPro-gcc-16.1.0/COPYING3", "GPL-3.0.txt",
     "8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903"),
    ("gcc/devkitPro-gcc-16.1.0/COPYING.LIB", "LGPL-2.1.txt",
     "a9bdde5616ecdd1e980b44f360600ee8783b1f99b8cc83a2beb163a0a390e861"),
    ("gcc/devkitPro-gcc-16.1.0/COPYING3.LIB", "LGPL-3.0.txt",
     "a853c2ffec17057872340eee242ae4d96cbf2b520ae27d903e1b2fef1a5f9d1c"),
    ("gcc/devkitPro-gcc-16.1.0/COPYING.RUNTIME", "GCC-Runtime-Exception.txt",
     "9d6b43ce4d8de0c878bf16b54d8e7a10d9bd42b75178153e3af6a815bdc90f74"),
    ("calico/v1.2.0/COPYING", "Calico.txt",
     "7da59a8c1cf34798793829576e33849a1dc640f8b093baa21ad80c92bef0289e"),
    ("libdvm/v2.1.0/COPYING", "libdvm.txt",
     "7da59a8c1cf34798793829576e33849a1dc640f8b093baa21ad80c92bef0289e"),
    ("libnds/v2.0.2/libnds_license.txt", "libnds.txt",
     "aaaf01678073b427478a35e84fc91399c454db45666c7fde7ac144215da5f8af"),
)


def download(url: str, file: Path, expected: str) -> None:
    print(f"Downloading {file.name}", flush=True)
    subprocess.run(["curl", "--fail", "--silent", "--show-error", "--location",
                    "--retry", "3", "--connect-timeout", "20", "--max-time", "180",
                    "--output", str(file), url], check=True)
    with file.open("rb") as source:
        if hashlib.file_digest(source, "sha256").hexdigest() != expected:
            raise ValueError(f"Checksum mismatch for {file.name}")


def assemble(destination: Path) -> None:
    if destination.exists():
        raise FileExistsError(destination)

    with TemporaryDirectory(prefix="devkitpro-") as temp:
        scratch = Path(temp)
        msys = scratch / MSYS_ARCHIVE
        download(f"{SERVER}/{MSYS_ARCHIVE}", msys, MSYS_SHA256)
        kit = scratch / "opt" / "devkitpro"
        with SevenZipFile(msys) as archive:
            archive.extract(path=kit, targets=list(MSYS_FILES))
        for relative in MSYS_FILES:
            if not (kit / relative).is_file():
                raise FileNotFoundError(relative)

        for name, digest in PACKAGES.items():
            repository = "packages/windows/x86_64" if name.endswith("-x86_64") else "packages"
            file = scratch / f"{name}.pkg.tar.zst"
            download(f"{SERVER}/{repository}/{file.name}", file, digest)
            with zstd.open(file, "rb") as source, tarfile.open(fileobj=source, mode="r|") as package:
                # Keep the original package path while extracting its hard links.
                members = (item for item in package if item.name.startswith("opt/devkitpro"))
                package.extractall(scratch, members=members, filter="data")
            file.unlink()

        licenses = kit / "licenses"
        licenses.mkdir(exist_ok=True)
        for path, name, digest in LICENSES:
            download(f"https://raw.githubusercontent.com/devkitPro/{path}", licenses / name, digest)
        shutil.copy2(Path(__file__).resolve().parents[1] / "docs" / "WINDOWS-TOOLCHAIN.md", kit)
        shutil.move(kit, destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    assemble(parser.parse_args().destination.resolve())
