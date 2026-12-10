import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("prepare", Path(__file__).resolve().parents[1]/"tools/prepare_game.py")
prepare = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prepare)

class TestXbe(unittest.TestCase):
    def inspect(self, data):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)/"default.xbe"
            p.write_bytes(data)
            return prepare.inspect_xbe(p)

    def fixture(self):
        data = bytearray(1024)
        data[:4] = b"XBEH"
        struct.pack_into("<III", data, 0x104, 0x10000, 1024, 4096)
        struct.pack_into("<I", data, 0x118, 0x10200)
        struct.pack_into("<I", data, 0x208, 0x5655003F)
        return data

    def test_synthetic_header(self):
        info = self.inspect(self.fixture())
        self.assertEqual(info["title_id"], 0x5655003F)
        with self.assertRaises(ValueError):
            prepare.validate(info) # synthetic data must never pass the real hash

    def test_truncated(self):
        with self.assertRaises(ValueError):
            self.inspect(b"XBEH")

    def test_bad_certificate(self):
        data = self.fixture()
        struct.pack_into("<I", data, 0x118, 0xffffffff)
        with self.assertRaises(ValueError):
            self.inspect(data)

    def test_revision_gate(self):
        prepare.validate({"title_id":0x5655003F,"sha1":prepare.EXPECTED_SHA1})
        with self.assertRaises(ValueError):
            prepare.validate({"title_id":0,"sha1":prepare.EXPECTED_SHA1})

if __name__ == "__main__":
    unittest.main()
