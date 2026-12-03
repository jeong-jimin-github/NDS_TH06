# Windows build tools and corresponding source

The Windows wizard includes the devkitPro Nintendo DS toolchain and a subset of
the MSYS2 runtime used by the Makefile. The binaries are unmodified. The exact
binary packages, checksums and extraction paths are recorded in
[scripts/package_windows_toolchain.py](https://github.com/jeong-jimin-github/NDS_TH06/blob/main/scripts/package_windows_toolchain.py).

GitHub Actions verifies the SHA-256 of the [Windows toolchain snapshot](https://github.com/jeong-jimin-github/NDS_TH06/releases/tag/windows-devkitpro-r68-1) before including it in each wizard ZIP. The packaging script can assemble the same toolchain from upstream on a machine with access to the devkitPro package server.

## devkitPro packages

- devkitARM GCC 16.1.0 and the devkitPro patches [source](https://github.com/devkitPro/gcc/tree/devkitPro-gcc-16.1.0)
- devkitARM Binutils 2.46.0 and the devkitPro patches [source](https://github.com/devkitPro/binutils-gdb/tree/f425a81c142c55cabe436f12b4e63cf4a081de0d)
- devkitARM Newlib 4.6.0.20260123-5 [source](https://github.com/devkitPro/newlib/tree/57bd8e1ade3cf46d2e61a72516ac8bfaf8fdfd62)
- devkitARM build and packaging scripts [buildscripts](https://github.com/devkitPro/buildscripts/tree/5740da9beb433ff9f5b724fafc1127f3a5ddc944) and [package recipes](https://github.com/devkitPro/pacman-packages)
- devkitARM rules and startup code [rules](https://github.com/devkitPro/devkitarm-rules) and [crt files](https://github.com/devkitPro/devkitarm-crtls)
- Calico 1.2.0 [source](https://github.com/devkitPro/calico/tree/v1.2.0)
- Default ARM7 binaries 0.8.4 [source](https://github.com/devkitPro/default-arm7)
- libnds 2.0.2 [source](https://github.com/devkitPro/libnds/tree/v2.0.2)
- libfat-nds 2.1.0 [source](https://github.com/devkitPro/libdvm/tree/v2.1.0)
- general-tools 1.4.4 [source](https://github.com/devkitPro/general-tools/tree/v1.4.4)
- ndstool 2.3.1 [source](https://github.com/devkitPro/ndstool/tree/v2.3.1)

## MSYS2 packages

The wizard includes the shell, GNU Make, sed, several Coreutils programs and
the DLLs they load. The
MSYS2 source packages below include the packaging recipe and applicable
patches.

- [Bash 5.2.037-2](https://repo.msys2.org/msys/sources/bash-5.2.037-2.src.tar.zst)
- [Coreutils 8.32-5](https://repo.msys2.org/msys/sources/coreutils-8.32-5.src.tar.zst)
- [GNU Make 4.4.1-2](https://repo.msys2.org/msys/sources/make-4.4.1-2.src.tar.zst)
- [GNU sed 4.9-1](https://repo.msys2.org/msys/sources/sed-4.9-1.src.tar.zst)
- [MSYS2 runtime 3.6.1-4](https://repo.msys2.org/msys/sources/msys2-runtime-3.6.1-4.src.tar.zst)
- [Gettext 0.22.5-1](https://repo.msys2.org/msys/sources/gettext-0.22.5-1.src.tar.zst)
- [Libiconv 1.18-1](https://repo.msys2.org/msys/sources/libiconv-1.18-1.src.tar.zst)

License texts are included in the licenses directory and in the source
distributions.

## Steam converters

The wizard includes [python-zstandard 0.25.0](https://pypi.org/project/zstandard/0.25.0/) and the upstream [vgmstream r2168 for Windows](https://github.com/vgmstream/vgmstream/releases/tag/r2168). The decoder's license and its bundled library licenses are under `vgmstream/` in the wizard ZIP.

Sources are available from [vgmstream](https://github.com/vgmstream/vgmstream/tree/r2168), [FFmpeg](https://ffmpeg.org/download.html#get-sources), [Xiph](https://downloads.xiph.org/releases/) and [mpg123](https://www.mpg123.de/download.shtml). The [decoder build configuration](https://github.com/vgmstream/vgmstream/blob/r2168/ext_libs/extra/ffmpeg_options.txt) is published alongside the decoder source.
