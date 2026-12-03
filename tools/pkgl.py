"""Read local PKGL game archives used by Steam TH06.

Container layout documented by thdat-nc.
https://github.com/Renko6626/thdat-nc/blob/main/src/pkgl.h
"""

from __future__ import annotations

import os
from pathlib import Path
import struct
import zlib
from dataclasses import dataclass


@dataclass(frozen=True)
class Entry:
    filename: str
    compressed: bool
    seed: int
    size: int
    stored_size: int
    offset: int


_HEADER = struct.Struct('<4sI')
_RECORD = struct.Struct('<HIQQQH')
_UINT64 = (1 << 64) - 1
_MAX_ENTRY_SIZE = 512 * 1024 * 1024


def _splitmix_final(value: int) -> int:
    value &= _UINT64
    value = ((value ^ (value >> 30)) * 0xBF58476D1CE4E5B9) & _UINT64
    value = ((value ^ (value >> 27)) * 0x94D049BB133111EB) & _UINT64
    return value ^ (value >> 31)


def _decode_block(stored: bytes, seed: int) -> bytearray:
    start = (seed * 0x9E3779B1 + 1) ^ (seed << 32)
    step = 0x9E3779B97F4A7C15
    key = struct.pack('<QQ', _splitmix_final(start + step), _splitmix_final(start + 2 * step))
    decoded = bytearray(stored)
    for index, mask in enumerate(key):
        translation = bytes(value ^ mask for value in range(256))
        decoded[index::len(key)] = decoded[index::len(key)].translate(translation)
    return decoded


class PkglArchive:
    def __init__(self, path: Path):
        self.path = path
        with path.open('rb') as source:
            file_size = os.fstat(source.fileno()).st_size
            header = source.read(_HEADER.size)
            if len(header) != _HEADER.size or header[:4] != b'PKGL':
                raise ValueError(f'{path.name}: invalid PKGL header')
            _, directory_size = _HEADER.unpack(header)
            payload_start = _HEADER.size + directory_size
            if payload_start > file_size:
                raise ValueError(f'{path.name}: truncated PKGL directory')
            directory = source.read(directory_size)
            if len(directory) != directory_size:
                raise ValueError(f'{path.name}: truncated PKGL directory')

        seed = zlib.crc32(path.stem.encode('utf-8'))
        decoded = _decode_block(directory, seed)
        self.entries = self._parse_directory(decoded, payload_start, file_size)

    def _parse_directory(self, directory: bytearray, start: int, end: int) -> list[Entry]:
        entries = []
        cursor = 0
        while cursor < len(directory):
            if len(directory) - cursor < _RECORD.size:
                raise ValueError(f'{self.path.name}: incomplete PKGL directory record')
            flags, seed, size, stored_size, offset, name_size = _RECORD.unpack_from(directory, cursor)
            cursor += _RECORD.size
            if not 1 <= name_size <= 255 or cursor + name_size > len(directory):
                raise ValueError(f'{self.path.name}: invalid PKGL name length at offset {cursor}')
            try:
                name = directory[cursor:cursor + name_size].decode('utf-8')
            except UnicodeDecodeError as exc:
                raise ValueError(f'{self.path.name}: invalid PKGL name at offset {cursor}') from exc
            cursor += name_size
            compressed = bool(flags & 1)
            if not start <= offset <= end or stored_size > end - offset:
                raise ValueError(f'{self.path.name}/{name}: invalid PKGL payload offset or size')
            if size > _MAX_ENTRY_SIZE or stored_size > _MAX_ENTRY_SIZE:
                raise ValueError(f'{self.path.name}/{name}: PKGL entry exceeds the build input limit')
            if not compressed and stored_size != size:
                raise ValueError(f'{self.path.name}/{name}: inconsistent PKGL payload size')
            entries.append(Entry(name, compressed, seed, size, stored_size, offset))
        return entries

    def read(self, index: int) -> bytes | bytearray:
        entry = self.entries[index]
        label = f'{self.path.name}/{entry.filename}'
        with self.path.open('rb') as source:
            source.seek(entry.offset)
            stored = source.read(entry.stored_size)
        if len(stored) != entry.stored_size:
            raise ValueError(f'{label}: truncated PKGL payload')

        decoded = _decode_block(stored, entry.seed)
        if not entry.compressed:
            return decoded

        try:
            import zstandard
        except ModuleNotFoundError as exc:
            raise RuntimeError('Install the zstandard package to read compressed PKGL entries.') from exc

        try:
            frame_size = zstandard.frame_content_size(decoded)
            if frame_size not in (-1, entry.size):
                raise ValueError(f'{label}: PKGL and Zstandard sizes disagree')
            result = zstandard.ZstdDecompressor().decompress(
                decoded, max_output_size=max(1, entry.size), allow_extra_data=False)
        except zstandard.ZstdError as exc:
            raise ValueError(f'{label}: invalid Zstandard payload: {exc}') from exc
        if len(result) != entry.size:
            raise ValueError(f'{label}: wrong size after Zstandard decompression')
        return result
