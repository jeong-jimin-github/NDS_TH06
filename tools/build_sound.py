"""Convert EoSD audio to Nintendo DS formats.

Sound effects
    All 26 SFX are mono 22050 Hz already.  As raw 8-bit they would occupy about
    620 KiB of the DS's 4 MiB of main RAM; IMA-ADPCM, which the DS sound hardware
    decodes in silicon, brings that to roughly 155 KiB, so they can all stay
    resident.  Output: nitrofiles/snd/sfx.bin (one blob + an index).

Music
    EoSD ships its BGM as 44.1 kHz stereo WAV (325 MiB across 17 tracks) plus a
    .pos file per track holding the loop start/end in samples.  Those are
    downmixed to mono, resampled and ADPCM-encoded for streaming; the DS reads
    ~8 KiB/s off the card, so only a small double buffer lives in RAM.
    Output: nitrofiles/bgm/th06_NN.adp
"""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import wave

import numpy as np

from game_source import bgm_files

# The order here is EoSD's own g_SFXList (SoundPlayer.cpp), so a SoundIdx from the
# game code indexes this table directly.
SFX_LIST = [
    "plst00.wav", "enep00.wav", "pldead00.wav", "power0.wav",
    "power1.wav", "tan00.wav", "tan01.wav", "tan02.wav",
    "ok00.wav", "cancel00.wav", "select00.wav", "gun00.wav",
    "cat00.wav", "lazer00.wav", "lazer01.wav", "enep01.wav",
    "nep00.wav", "damage00.wav", "item00.wav", "kira00.wav",
    "kira01.wav", "kira02.wav", "extend.wav", "timeout.wav",
    "graze.wav", "powerup.wav",
]

STEP_TABLE = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
]
INDEX_TABLE = [-1, -1, -1, -1, 2, 4, 6, 8]

BGM_RATE = 16000
SFX_RATE = 16384
STEAM_LOOP_RATE = 44100


def read_wav_mono(path: str) -> tuple[np.ndarray, int]:
    with wave.open(path) as w:
        ch, width, rate, n = (w.getnchannels(), w.getsampwidth(),
                              w.getframerate(), w.getnframes())
        raw = w.readframes(n)
    if width == 1:
        s = (np.frombuffer(raw, np.uint8).astype(np.int16) - 128) << 8
    elif width == 2:
        s = np.frombuffer(raw, "<i2").astype(np.int16)
    else:
        raise ValueError(f"{path}: {width * 8}-bit samples not handled")
    if ch > 1:
        s = s.reshape(-1, ch).astype(np.int32).mean(axis=1).astype(np.int16)
    return s, rate


def read_bgm_mono(path: Path, decoder: Path | None) -> tuple[np.ndarray, int]:
    if path.suffix.casefold() == ".wav":
        return read_wav_mono(str(path))

    command = str(decoder) if decoder is not None and decoder.is_file() else shutil.which("vgmstream-cli")
    if command is None:
        raise RuntimeError(f"{path.name}: vgmstream-cli is required to decode Opus/Ogg music.")

    with TemporaryDirectory(prefix="th06ds-audio-") as folder:
        wav = Path(folder) / "decoded.wav"
        result = subprocess.run(
            [command, "-i", "-W", "1", "-o", str(wav), str(path.resolve())],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        if result.returncode or not wav.is_file():
            details = result.stderr.strip() or result.stdout.strip()
            raise ValueError(f"{path.name}: vgmstream could not decode the audio. {details}")
        return read_wav_mono(str(wav))


def resample(s: np.ndarray, src_rate: int, dst_rate: int) -> np.ndarray:
    if src_rate == dst_rate:
        return s
    n = int(len(s) * dst_rate / src_rate)
    idx = np.arange(n, dtype=np.float64) * (src_rate / dst_rate)
    lo = np.floor(idx).astype(np.int64)
    hi = np.minimum(lo + 1, len(s) - 1)
    frac = idx - lo
    out = s[lo] * (1.0 - frac) + s[hi] * frac
    return np.clip(out, -32768, 32767).astype(np.int16)


def normalise(s: np.ndarray, peak: float = 0.89) -> np.ndarray:
    """Scale a track so its loudest sample sits just under full scale.

    EoSD's WAVs are mastered well below 0 dBFS -- some tracks peak around -9 dB --
    and the DS has no output gain to make that up, so the music arrived far
    quieter than the sound effects.  A little headroom is left because IMA-ADPCM
    can overshoot the signal it is tracking.
    """
    top = int(np.abs(s.astype(np.int32)).max())
    if top == 0:
        return s
    gain = (peak * 32767.0) / top
    if gain <= 1.0:
        return s
    return np.clip(s.astype(np.float32) * gain, -32768, 32767).astype(np.int16)


def adpcm_encode(samples: np.ndarray) -> bytes:
    """IMA-ADPCM with the DS's 4-byte state header, low nibble first."""
    pred = 0
    index = 0
    nibbles = bytearray()
    for sv in samples.tolist():
        step = STEP_TABLE[index]
        diff = sv - pred
        sign = 8 if diff < 0 else 0
        if diff < 0:
            diff = -diff
        delta = 0
        if diff >= step:
            delta |= 4
            diff -= step
        if diff >= step >> 1:
            delta |= 2
            diff -= step >> 1
        if diff >= step >> 2:
            delta |= 1
        code = delta | sign

        diffq = step >> 3
        if delta & 4:
            diffq += step
        if delta & 2:
            diffq += step >> 1
        if delta & 1:
            diffq += step >> 2
        pred += -diffq if sign else diffq
        pred = max(-32768, min(32767, pred))
        index += INDEX_TABLE[delta]
        index = max(0, min(88, index))
        nibbles.append(code)

    if len(nibbles) & 1:
        nibbles.append(0)
    packed = bytes((nibbles[i] | (nibbles[i + 1] << 4)) for i in range(0, len(nibbles), 2))
    # header: initial predictor in the low 16 bits, initial table index above it
    return struct.pack("<I", (0 & 0xFFFF) | (0 << 16)) + packed


def build_sfx(raw: str, out: str) -> int:
    """sfx.bin: u16 count, u16 pad, then (u32 offset, u32 byteLen, u32 rate) each."""
    os.makedirs(os.path.join(out, "snd"), exist_ok=True)
    blobs = []
    for name in SFX_LIST:
        s, rate = read_wav_mono(os.path.join(raw, name))
        s = resample(s, rate, SFX_RATE)
        blobs.append(adpcm_encode(s))

    n = len(blobs)
    hdr_size = 4 + n * 12
    body = hdr_size
    entries = bytearray()
    for b in blobs:
        entries += struct.pack("<III", body, len(b), SFX_RATE)
        body += len(b)
        body = (body + 3) & ~3

    data = bytearray(struct.pack("<HH", n, 0)) + entries
    for b in blobs:
        while len(data) % 4:
            data += b"\0"
        data += b
    while len(data) % 4:
        data += b"\0"

    path = os.path.join(out, "snd", "sfx.bin")
    with open(path, "wb") as f:
        f.write(data)
    print(f"  sfx.bin  {n} effects, {len(data):,} B "
          f"({len(data)/1024:.0f} KiB resident)")
    return len(data)


def build_bgm(game_dir: str, raw: str, out: str, tracks: range, decoder: Path | None = None) -> int:
    os.makedirs(os.path.join(out, "bgm"), exist_ok=True)
    music = bgm_files(game_dir)
    extracted = {path.name.casefold(): path for path in Path(raw).glob("*") if path.is_file()}
    total = 0
    for i in tracks:
        stem = f"th06_{i:02d}"
        names = [stem + suffix for suffix in (".wav", ".opus", ".ogg")]
        track = next((source[name] for source in (music, extracted) for name in names if name in source), None)
        if track is None:
            print(f"  th06_{i:02d}: missing, skipped")
            continue
        s, rate = read_bgm_mono(track, decoder)
        loop_start = loop_end = 0
        loop_name = stem + ".pos"
        sidecar = next((path for path in track.parent.iterdir() if path.name.casefold() == loop_name and path.is_file()), None)
        pos = sidecar or extracted.get(loop_name)
        if pos is not None:
            with open(pos, "rb") as f:
                loop_start, loop_end = struct.unpack("<2I", f.read(8))
        # Steam's Opus loop positions retain their original 44.1 kHz units.
        loop_rate = rate if track.suffix.casefold() == ".wav" else STEAM_LOOP_RATE
        ls = loop_start * BGM_RATE // loop_rate
        le = loop_end * BGM_RATE // loop_rate
        s = resample(s, rate, BGM_RATE)
        if not len(s):
            raise ValueError(f"{track.name}: no audio samples to convert.")
        s = normalise(s)
        if le <= 0 or le > len(s):
            le = len(s)
        if ls >= le:
            ls = 0
        body = adpcm_encode(s[:le])
        blob = struct.pack("<4sIIII", b"ADP1", BGM_RATE, le, ls, le) + body
        path = os.path.join(out, "bgm", f"th06_{i:02d}.adp")
        with open(path, "wb") as f:
            f.write(blob)
        total += len(blob)
        print(f"  th06_{i:02d}  {le/BGM_RATE:6.1f}s  loop {ls/BGM_RATE:5.1f}s "
              f"-> {len(blob)/1024:7.0f} KiB")
    return total


def build_sound(raw: str, out: str, game: str, only: str = "all", *,
                decoder: Path | None = None) -> None:
    total = 0
    if only in ("all", "sfx"):
        print("encoding sound effects...")
        total += build_sfx(raw, out)
    if only in ("all", "bgm"):
        print("encoding music...")
        rng = range(1, 18)
        total += build_bgm(game, raw, out, rng, decoder)
    print(f"\naudio total {total:,} B ({total/1024/1024:.2f} MiB)")


def main() -> None:
    build_sound(sys.argv[1] if len(sys.argv) > 1 else "../work/raw",
                sys.argv[2] if len(sys.argv) > 2 else "../nitrofiles",
                sys.argv[3] if len(sys.argv) > 3 else r"G:\TH06",
                sys.argv[4] if len(sys.argv) > 4 else "all")


if __name__ == "__main__":
    main()
