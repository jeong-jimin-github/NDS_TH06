import struct
import tempfile
import unittest
import wave
from pathlib import Path

import numpy as np
from PIL import Image

from build_assets import copy_scripts, load_planes
from build_musicdb import build_musicdb
from build_sound import BGM_RATE, build_bgm
from extract_all import _flat_name
from game_source import archive_format
from pkgl import PkglArchive
from texconv import NTX_FMT_A3I5, NTX_FMT_A5I3, convert_sheet


# thdat-nc packed two synthetic files into th06MD.dat. The index uses that basename.
_ARCHIVE = bytes.fromhex(
    "504b474c590000000b61f0fdfe534b4b2d528896036bb73f0a61809291535b492d528896036b833f6"
    "e00f4f3be3653284022e4f32d1feb4b0a61f0fdfe532e492d528896036b963f0a61809291538b492d"
    "528896036b9a3f7a0de1fbff7d492043000000000000000000000000000000e7791233b57449c7d"
    "2383ab525e358a7e2af51afa6672171ff4cc7b5258c38ca5a94080d000000000000000000000000"
    "bba94ebaf400"
)


class SteamAssetTests(unittest.TestCase):
    def test_pkgl_reads_compressed_and_plain_entries(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "th06MD.dat")
            path.write_bytes(_ARCHIVE)
            self.assertEqual(archive_format(path), b"PKGL")
            archive = PkglArchive(path)
            self.assertEqual([entry.filename for entry in archive.entries], ["data/example.txt", "plain.bin"])
            self.assertEqual(archive.read(0), b"steam-classic-test\n" * 32)
            self.assertEqual(archive.read(1), b"test!")

    def test_pkgl_rejects_payload_past_eof(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "th06MD.dat")
            path.write_bytes(_ARCHIVE[:-2])
            with self.assertRaisesRegex(ValueError, "invalid PKGL payload"):
                PkglArchive(path)

    def test_pkgl_flattens_only_safe_paths(self):
        self.assertEqual(_flat_name("data/sprites/atlas.dds", nested=True), "atlas.dds")
        for name in ("../a.bin", "/a.bin", "data/../a.bin", "C:/a.bin", "a.bin:stream", "data/CON.txt"):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "invalid archive filename"):
                _flat_name(name, nested=True)

    def test_dds_is_available_for_anm_references_to_old_images(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder, "sheet.dds")
            Image.new("RGBA", (4, 4), (20, 40, 60, 123)).save(path)
            rgb, alpha = load_planes({"sheet.dds": path}, "data/sheet.bmp", None, (2, 2))
            self.assertEqual(rgb.shape, (2, 2, 3))
            self.assertEqual(int(alpha[0, 0]), 123)

    def test_music_labels_accept_opus_and_utf8(self):
        with tempfile.TemporaryDirectory() as folder:
            text = Path(folder, "musiccmt.txt")
            db = Path(folder, "music.db")
            text.write_text("@bgm/th06_01.opus\nテスト\nComment\n", encoding="utf-8")
            build_musicdb(str(text), str(db))
            self.assertIn("テスト".encode("cp932"), db.read_bytes())

    def test_music_labels_accept_utf16_with_bom(self):
        with tempfile.TemporaryDirectory() as folder:
            text = Path(folder, "musiccmt.txt")
            db = Path(folder, "music.db")
            text.write_text("@bgm/th06_01.opus\nテスト\nComment\n", encoding="utf-16")
            build_musicdb(str(text), str(db))
            self.assertIn("テスト".encode("cp932"), db.read_bytes())

    def test_bgm_uses_extracted_audio_and_case_insensitive_loop_file(self):
        with tempfile.TemporaryDirectory() as folder:
            raw = Path(folder, "raw")
            raw.mkdir()
            out = Path(folder, "nitrofiles")
            with wave.open(str(raw / "TH06_01.WAV"), "wb") as wav:
                wav.setparams((1, 2, BGM_RATE, 0, "NONE", "not compressed"))
                wav.writeframes(struct.pack("<8h", 1200, 2400, 1200, 0, -1200, -2400, -1200, 0))
            (raw / "TH06_01.POS").write_bytes(struct.pack("<II", 3, 7))
            build_bgm(folder, str(raw), str(out), range(1, 2))
            data = (out / "bgm" / "th06_01.adp").read_bytes()
            self.assertEqual(struct.unpack_from("<4s5I", data), (b"ADP1", BGM_RATE, 7, 3, 7, 0))
            self.assertEqual(len(data), 28)

    def test_hud_keeps_sparse_alpha_and_filters_out_transparent_color(self):
        rgb = np.zeros((16, 16, 3), dtype=np.uint8)
        rgb[0, 0] = [255, 255, 255]
        band, = convert_sheet(rgb, None, [(0, 0, 16, 16)], color_key=0, preserve_alpha=True)
        self.assertIn(band.fmt, (NTX_FMT_A3I5, NTX_FMT_A5I3))
        index_bits = 5 if band.fmt == NTX_FMT_A3I5 else 3
        self.assertGreater(band.data[0] >> index_bits, 0)
        self.assertLess(band.data[0] >> index_bits, (1 << (8 - index_bits)) - 1)
        self.assertEqual(band.palette[band.data[0] & ((1 << index_bits) - 1)], 0xFFFF)
        self.assertEqual(band.data[1] >> index_bits, 0)

    def test_asset_builder_packs_music_room_metadata(self):
        with tempfile.TemporaryDirectory() as folder:
            raw = Path(folder, "raw")
            out = Path(folder, "nitrofiles")
            raw.mkdir()
            copy_scripts(str(raw), str(out))
            db = out / "txt" / "music.db"
            self.assertFalse(db.exists())

            (raw / "MusicCmt.TXT").write_bytes(b"@data\\bgm\\TH06_02.mid\r\nTest tune\r\nTrack notes\r\n")
            copy_scripts(str(raw), str(out))
            self.assertEqual(db.read_bytes()[:8], b"MDB1\x02\0\0\0")
            self.assertIn(b"Test tune\0Track notes\0", db.read_bytes())
