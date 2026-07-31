"""PBG3 archive reader for Touhou 06 (Embodiment of Scarlet Devil).

Ported from the GensokyoClub/th06 decompilation
(src/pbg3/{IPbg3Parser,Pbg3Parser,Pbg3Archive}.cpp).

The container is a bit-oriented format: the header and the file table are
written as MSB-first bitstreams of "varints", and each entry's payload is a
13-bit-offset / 4-bit-length LZSS stream verified by a byte-sum checksum.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass


class BitReader:
    """MSB-first bit reader over a bytes object.

    Fetches lazily, one byte at a time, so that the number of source bytes
    touched matches the original parser exactly (needed for the checksum).
    """

    __slots__ = ("data", "size", "pos", "acc", "nbits")

    def __init__(self, data: bytes, pos: int = 0):
        self.data = data
        self.size = len(data)
        self.pos = pos
        self.acc = 0
        self.nbits = 0

    def seek_byte(self, offset: int) -> None:
        self.pos = offset
        self.acc = 0
        self.nbits = 0

    def take(self, n: int) -> int:
        acc, nbits, pos = self.acc, self.nbits, self.pos
        data, size = self.data, self.size
        while nbits < n:
            b = data[pos] if pos < size else 0
            pos += 1
            acc = (acc << 8) | b
            nbits += 8
        nbits -= n
        v = (acc >> nbits) & ((1 << n) - 1)
        self.acc = acc & ((1 << nbits) - 1)
        self.nbits = nbits
        self.pos = pos
        return v

    def bit(self) -> int:
        return self.take(1)

    def varint(self) -> int:
        """2-bit length header selects an 8/16/24/32-bit big-endian payload."""
        hdr = self.take(2)
        return self.take(8 * (hdr + 1))

    def magic(self) -> int:
        return struct.unpack("<I", bytes(self.take(8) for _ in range(4)))[0]

    def string(self, maxlen: int = 0x20) -> str:
        out = bytearray()
        for _ in range(maxlen):
            c = self.take(8)
            if c == 0:
                return out.decode("cp932", errors="replace")
            out.append(c)
        raise ValueError("unterminated string in PBG3 file table")


LZSS_DICTSIZE = 0x2000
LZSS_DICTMASK = 0x1FFF


def lzss_decompress(raw: bytes, out_size: int) -> tuple[bytearray, int]:
    """Inflate one PBG3 entry. Returns (data, checksum)."""
    out = bytearray(out_size)
    outpos = 0
    dic = bytearray(LZSS_DICTSIZE)
    head = 1

    br = BitReader(raw)
    take = br.take

    while True:
        if take(1):
            b = take(8)
            out[outpos] = b
            outpos += 1
            dic[head] = b
            head = (head + 1) & LZSS_DICTMASK
        else:
            off = take(13)
            if off == 0:
                break
            length = take(4) + 3
            for i in range(length):
                b = dic[(off + i) & LZSS_DICTMASK]
                out[outpos] = b
                outpos += 1
                dic[head] = b
                head = (head + 1) & LZSS_DICTMASK

    consumed = min(br.pos, br.size)
    checksum = sum(raw[:consumed]) & 0xFFFFFFFF
    return out, checksum


@dataclass
class Pbg3Entry:
    unk2: int
    unk1: int
    checksum: int
    data_offset: int
    uncompressed_size: int
    filename: str


class Pbg3Archive:
    def __init__(self, path: str):
        self.path = path
        with open(path, "rb") as f:
            self.blob = f.read()

        br = BitReader(self.blob)
        if br.magic() != 0x33474250:  # 'PBG3'
            raise ValueError(f"{path}: not a PBG3 archive")
        count = br.varint()
        self.file_table_offset = br.varint()

        br.seek_byte(self.file_table_offset)
        self.entries: list[Pbg3Entry] = []
        for _ in range(count):
            self.entries.append(
                Pbg3Entry(
                    unk2=br.varint(),
                    unk1=br.varint(),
                    checksum=br.varint(),
                    data_offset=br.varint(),
                    uncompressed_size=br.varint(),
                    filename=br.string(),
                )
            )

    def raw(self, idx: int) -> bytes:
        e = self.entries[idx]
        if idx == len(self.entries) - 1:
            end = self.file_table_offset
        else:
            end = self.entries[idx + 1].data_offset
        return self.blob[e.data_offset : end]

    def read(self, idx: int) -> bytes:
        e = self.entries[idx]
        data, csum = lzss_decompress(self.raw(idx), e.uncompressed_size)
        if csum != e.checksum:
            raise ValueError(
                f"{self.path}:{e.filename}: checksum mismatch "
                f"(got {csum:#x}, want {e.checksum:#x})"
            )
        return bytes(data)

    def find(self, name: str) -> int:
        for i, e in enumerate(self.entries):
            if e.filename == name:
                return i
        return -1

    def __iter__(self):
        for i, e in enumerate(self.entries):
            yield e, self.read(i)


if __name__ == "__main__":
    import os
    import sys

    if len(sys.argv) < 2:
        sys.exit("usage: pbg3.py <archive.dat> [outdir]")
    ar = Pbg3Archive(sys.argv[1])
    outdir = sys.argv[2] if len(sys.argv) > 2 else None
    if outdir:
        os.makedirs(outdir, exist_ok=True)
    total = 0
    for i, e in enumerate(ar.entries):
        data = ar.read(i)
        total += len(data)
        print(f"{e.filename:<24} {len(data):>9}  csum={e.checksum:#010x}")
        if outdir:
            with open(os.path.join(outdir, e.filename), "wb") as f:
                f.write(data)
    print(f"-- {len(ar.entries)} entries, {total} bytes uncompressed")
