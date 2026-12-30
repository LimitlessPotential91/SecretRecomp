"""Repository-only regression tests for the old builder."""
import tempfile
import unittest
from pathlib import Path

import legacy_disc as legacy


class DiscTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = self.folder = Path(tmp.name)

    def test_dolphin_names(self):
        for name in legacy.DOLPHIN_NAMES:
            path = self.root / name
            path.touch()
            path.chmod(0o755)
            self.assertEqual(path, legacy.find_dolphin(self.root / ".local", {"PATH": ""}))
            path.unlink()

    def fixture(self, suffix, disc_id=b"RSRE8P\0\0"):
        data = bytearray(256)
        offset = 0
        if suffix.lower() == ".rvz":
            data[:4] = b"RVZ\x01"
            offset = 0x58
        data[offset:offset+8] = disc_id
        data[offset+24:offset+28] = bytes.fromhex("5d1c9ea3")
        path = self.folder / ("Test game" + suffix)
        path.write_bytes(data)
        return path

    def test_headers(self):
        for suffix in [".iso", ".RVZ"]:
            legacy.validate(self.fixture(suffix))

    def test_bad_disc(self):
        for suffix in [".iso", ".rvz", ".txt"]:
            for disc_id in [b"RSRP8P\0\0", b"RSRE8P\0\1"]:
                with self.assertRaises(ValueError):
                    legacy.validate(self.fixture(suffix, disc_id))

    def test_corrupt(self):
        path = self.fixture(".rvz")
        path.write_bytes(b"RVZ\1")
        with self.assertRaises(ValueError):
            legacy.validate(path)
        (self.folder / "sys").mkdir()
        (self.folder / "sys/main.dol").write_bytes(b"wrong version")
        with self.assertRaises(ValueError):
            legacy.check_game(self.folder)
