"""Exercise the filesystem sandbox with synthetic BKN profiles only."""
from pathlib import Path
import os
import tempfile
import unittest
from unittest.mock import patch

from manual_lab import SAVE, copy_slot, finish, fingerprint, prepare, profile

TITLE = "BLES00758"
SLOT = TITLE + "-PLAYER-DATA-00"


def make_slot(path, identity):
    path.mkdir(parents=True)
    (path / "PARAM.SFO").write_bytes(b"fixture")
    data = bytearray(0x3670)
    data[:6] = b"BKN\0\0\x05"
    data[8:12] = len(data).to_bytes(4, "big")
    data[0xC5] = identity
    (path / "PLAYER.BIN").write_bytes(data)


class ManualLabTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.data = Path(work.name) / "data"
        self.run = Path(work.name) / "session"
        self.a = self.data / SAVE / SLOT
        self.b = self.data / "manual-lab" / SLOT
        make_slot(self.a, 65)
        make_slot(self.b, 66)
        env = patch.dict(os.environ, {"BAKUGAN_MANUAL_A": str(self.a), "BAKUGAN_MANUAL_B": str(self.b)})
        env.start()
        self.addCleanup(env.stop)

    def test_separate_sources(self):
        before = fingerprint(self.data)
        prepare(self.run, self.data, TITLE, "ab")
        self.assertNotEqual(profile(self.run / "A" / SLOT, TITLE), profile(self.run / "B" / SLOT, TITLE))
        (self.run / SAVE / SLOT / "PLAYER.BIN").write_bytes(b"scratch")
        self.assertEqual(fingerprint(self.data), before)
        (self.run / "manual.log").touch()
        finish(self.run, self.data, TITLE)
        self.assertEqual(list(self.run.iterdir()), [self.run / "manual.log"])

    def test_imported_pair_precedes_legacy_slots(self):
        os.environ.pop("BAKUGAN_MANUAL_A")
        os.environ.pop("BAKUGAN_MANUAL_B")
        pair = self.data / "manual-lab" / "profiles"
        second = TITLE + "-PLAYER-DATA-01"
        make_slot(pair / "A" / SLOT, 67)
        make_slot(pair / "B" / second, 68)
        prepare(self.run, self.data, TITLE, "ab")
        self.assertEqual(profile(self.run / "A" / SLOT, TITLE)[0xB5], 67)
        self.assertEqual(profile(self.run / "B" / second, TITLE)[0xB5], 68)
        empty = self.run.parent / "empty"
        prepare(empty, self.data, TITLE, "b-only")
        self.assertFalse((empty / "A").exists())
        self.assertEqual(list((empty / SAVE).iterdir()), [])
        self.assertEqual(profile(empty / "B" / second, TITLE)[0xB5], 68)

    def test_missing_owner(self):
        prepare(self.run, self.data, TITLE, "b-only")
        self.assertFalse((self.run / "A").exists())
        self.assertFalse(list((self.run / SAVE).iterdir()))
        self.assertTrue((self.run / "B" / SLOT).is_dir())
        (self.a / "PLAYER.BIN").write_bytes(b"changed")
        self.assertRaises(ValueError, finish, self.run, self.data, TITLE)

    def test_create_b(self):
        fresh = self.data / "fresh"
        prepare(self.run, fresh, TITLE, "create-b")
        make_slot(self.run / SAVE / SLOT, 66)
        finish(self.run, fresh, TITLE)
        self.assertEqual(profile(fresh / "manual-lab" / SLOT, TITLE), profile(self.b, TITLE))
        self.assertFalse((fresh / SAVE).exists())
        self.assertRaises(ValueError, prepare, self.run, fresh, TITLE, "create-b")

    def test_invalid(self):
        self.assertRaises(ValueError, profile, self.a, "BLUS30356")
        (self.a / "PARAM.SFO").unlink()
        self.assertRaises(ValueError, profile, self.a, TITLE)
        (self.a / "PARAM.SFO").write_bytes(b"fixture")
        self.assertRaises(FileExistsError, copy_slot, self.b, self.a)
        (self.b / "PLAYER.BIN").write_bytes((self.a / "PLAYER.BIN").read_bytes())
        self.assertRaises(ValueError, prepare, self.run, self.data, TITLE, "ab")
        self.assertFalse((self.run / (TITLE + ".ready")).exists())
        for invalid in (b"BKN", bytes(0x3670)):
            (self.b / "PLAYER.BIN").write_bytes(invalid)
            self.assertRaises(ValueError, profile, self.b, TITLE)


if __name__ == "__main__":
    unittest.main()
