import importlib.util
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("pyd1_package", ROOT / "tools/package.py")
PACKAGE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGE)


class ArtifactTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.binary = (ROOT / "build/pyd1-probe").read_bytes()

    def test_actual_target_is_static_arm64(self):
        PACKAGE.validate_elf(self.binary)

    def test_wrong_architecture_rejected(self):
        altered = bytearray(self.binary)
        struct.pack_into("<H", altered, 18, 62)
        with self.assertRaises(ValueError):
            PACKAGE.validate_elf(altered)

    def test_dynamic_interpreter_rejected(self):
        altered = bytearray(self.binary)
        offset = struct.unpack_from("<Q", altered, 32)[0]
        struct.pack_into("<I", altered, offset, 3)
        with self.assertRaises(ValueError):
            PACKAGE.validate_elf(altered)

    def test_truncated_binary_rejected(self):
        with self.assertRaises(ValueError):
            PACKAGE.validate_elf(self.binary[:64])

    def test_test_build_cannot_be_packaged(self):
        with self.assertRaises(ValueError):
            PACKAGE.validate_elf(self.binary + b"PYD1_TEST_STOCK")
