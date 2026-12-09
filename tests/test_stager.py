import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
STAGER = ROOT / "build/pyd1-stage-host"
STAGER_ARM64 = ROOT / "build/pyd1-stage"


def make_arm64_image(size=4096, image_size=0x200000, text_offset=0, magic=b"ARM\x64"):
    buf = bytearray(size)
    for i in range(64, size):
        buf[i] = (i * 37 + 11) & 0xFF
    struct.pack_into("<IIQQQ", buf, 0, 0x14000000, 0, text_offset, image_size, 0xA)
    buf[56:60] = magic
    return bytes(buf)


def make_cpio_initrd(size=2048):
    buf = bytearray(size)
    buf[:6] = b"070701"
    for i in range(6, size):
        buf[i] = (i * 19 + 3) & 0xFF
    return bytes(buf)


def make_fdt(initrd_prop_len=8, include_chosen=True):
    strings = b"linux,initrd-start\x00linux,initrd-end\x00"

    def pad4(b):
        return b + (b"\x00" * ((4 - len(b) % 4) % 4))

    tokens = bytearray()
    tokens += struct.pack(">I", 1) + pad4(b"\x00")
    if include_chosen:
        tokens += struct.pack(">I", 1) + pad4(b"chosen\x00")
        tokens += struct.pack(">III", 3, initrd_prop_len, 0) + pad4(b"\x00" * initrd_prop_len)
        tokens += struct.pack(">III", 3, initrd_prop_len, 19) + pad4(b"\x00" * initrd_prop_len)
        tokens += struct.pack(">I", 2)
    tokens += struct.pack(">I", 2)
    tokens += struct.pack(">I", 9)

    rsvmap = struct.pack(">QQ", 0, 0)
    off_rsv = 40
    off_struct = off_rsv + len(rsvmap)
    off_strings = off_struct + len(tokens)
    totalsize = off_strings + len(strings)
    hdr = struct.pack(
        ">10I",
        0xD00DFEED,
        totalsize,
        off_struct,
        off_strings,
        off_rsv,
        17,
        16,
        0,
        len(strings),
        len(tokens),
    )
    return hdr + rsvmap + bytes(tokens) + strings


class StagerTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.d = Path(self.tmp.name)
        self.img = self.d / "Image"
        self.initrd = self.d / "initrd.cpio"
        self.dtb = self.d / "handoff.dtb"
        self.release = self.d / "openwrt_release"
        self.manifest = self.d / "manifest.txt"
        self.stage_info = self.d / "pyd1_stage"
        self.stage_mem = self.d / "pyd1_stage_mem"
        self.stage_mem2 = self.d / "pyd1_stage_mem2"

        img_bytes = make_arm64_image()
        rd_bytes = make_cpio_initrd()
        dtb_bytes = make_fdt()
        self.img.write_bytes(img_bytes)
        self.initrd.write_bytes(rd_bytes)
        self.dtb.write_bytes(dtb_bytes)
        self.release.write_text("DISTRIB_RELEASE='GMOBJIO_JIDU6801_R3.0.1'\n")
        self.manifest.write_text(
            f"board=GMOBJIO_JIDU6801_\n"
            f"image_len={len(img_bytes)}\n"
            f"image_sha256={hashlib.sha256(img_bytes).hexdigest()}\n"
            f"initrd_len={len(rd_bytes)}\n"
            f"initrd_sha256={hashlib.sha256(rd_bytes).hexdigest()}\n"
            f"dtb_len={len(dtb_bytes)}\n"
            f"dtb_sha256={hashlib.sha256(dtb_bytes).hexdigest()}\n"
        )
        self.stage_info.write_text(
            "run_phys       : 0x49400000\n"
            "run_size       : 0x800000 (8 MiB)\n"
            "run2_phys      : 0x4a000000\n"
            "run2_size      : 0x400000 (4 MiB)\n"
        )
        self.stage_mem.write_bytes(b"\xaa" * (8 * 1024 * 1024))
        self.stage_mem2.write_bytes(b"\xaa" * (4 * 1024 * 1024))

    def tearDown(self):
        self.tmp.cleanup()

    def run_stager(self, *args):
        return subprocess.run([str(STAGER), *args], capture_output=True, text=True)

    def test_unknown_mode_and_flags_rejected_without_writes(self):
        before = hashlib.sha256(self.stage_mem.read_bytes()).hexdigest()
        for bad in (["--go"], ["frobnicate"], ["verify", "--unknown", "x"]):
            r = self.run_stager(*bad)
            self.assertEqual(r.returncode, 2)
        self.assertEqual(hashlib.sha256(self.stage_mem.read_bytes()).hexdigest(), before)

    def test_verify_and_stage_roundtrip_and_dtb_patch(self):
        r = self.run_stager(
            "verify",
            "--image", str(self.img),
            "--initrd", str(self.initrd),
            "--dtb", str(self.dtb),
            "--manifest", str(self.manifest),
            "--board-release", str(self.release),
        )
        self.assertEqual(r.returncode, 0, r.stderr)

        r = self.run_stager(
            "stage",
            "--image", str(self.img),
            "--initrd", str(self.initrd),
            "--dtb", str(self.dtb),
            "--manifest", str(self.manifest),
            "--stage-info", str(self.stage_info),
            "--stage-mem", str(self.stage_mem),
            "--stage-mem2", str(self.stage_mem2),
            "--board-release", str(self.release),
        )
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("readback SHA256/CRC32 and zero-gap checks PASSED", r.stdout)

        mem = self.stage_mem.read_bytes()
        img_bytes = self.img.read_bytes()
        rd_bytes = self.initrd.read_bytes()
        self.assertEqual(mem[:len(img_bytes)], img_bytes)
        self.assertEqual(mem[len(img_bytes):0x200000], b"\x00" * (0x200000 - len(img_bytes)))
        dtb_end = 0x200000 + self.dtb.stat().st_size
        patched_dtb = mem[0x200000:dtb_end]
        self.assertEqual(mem[dtb_end:dtb_end + len(rd_bytes)], b"\xaa" * len(rd_bytes))
        mem2 = self.stage_mem2.read_bytes()
        self.assertEqual(mem2[:len(rd_bytes)], rd_bytes)
        self.assertEqual(mem2[len(rd_bytes):len(rd_bytes) + 1], b"\xaa")
        self.assertIn(struct.pack(">Q", 0x4a000000), patched_dtb)
        self.assertIn(struct.pack(">Q", 0x4a000000 + len(rd_bytes)), patched_dtb)
        self.assertIn(f"crc32={zlib.crc32(patched_dtb) & 0xffffffff:08x}", r.stdout)

    def test_negative_image_and_initrd_cases(self):
        self.img.write_bytes(b"short")
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--dtb", str(self.dtb)).returncode, 0)

        self.img.write_bytes(make_arm64_image(magic=b"NOPE"))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--dtb", str(self.dtb)).returncode, 0)

        self.img.write_bytes(make_arm64_image(text_offset=0x80000))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--dtb", str(self.dtb)).returncode, 0)

        self.img.write_bytes(make_arm64_image())
        self.initrd.write_bytes(b"\xfd7zXZ\x00notplaincpio")
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb)).returncode, 0)

    def test_negative_fdt_bounds_and_strings(self):
        good = bytearray(make_fdt())

        # Truncated DTB vs totalsize
        self.dtb.write_bytes(bytes(good[:-4]))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb)).returncode, 0)

        # Overflowing size_struct
        bad = bytearray(good)
        struct.pack_into(">I", bad, 36, 0xFFFFFF00)
        self.dtb.write_bytes(bytes(bad))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb)).returncode, 0)

        # Missing /chosen
        self.dtb.write_bytes(make_fdt(include_chosen=False))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb)).returncode, 0)

        # Wrong initrd property length (4 bytes instead of 8)
        self.dtb.write_bytes(make_fdt(initrd_prop_len=4))
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb)).returncode, 0)

    def test_negative_manifest_board_alignment_and_size(self):
        # Wrong board release
        self.release.write_text("DISTRIB_RELEASE='JCOW414'\n")
        r = self.run_stager(
            "verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb),
            "--manifest", str(self.manifest), "--board-release", str(self.release),
        )
        self.assertNotEqual(r.returncode, 0)
        self.release.write_text("DISTRIB_RELEASE='GMOBJIO_JIDU6801_R3.0.1'\n")

        # Tampered manifest hash
        self.manifest.write_text(self.manifest.read_text().replace("image_sha256=", "image_sha256=0" * 0) + "")
        bad_man = self.d / "bad_manifest.txt"
        lines = [l if not l.startswith("image_sha256=") else "image_sha256=" + ("0" * 64) for l in self.manifest.read_text().splitlines()]
        bad_man.write_text("\n".join(lines) + "\n")
        self.assertNotEqual(self.run_stager("verify", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb), "--manifest", str(bad_man), "--board-release", str(self.release)).returncode, 0)

        stage_info = self.stage_info.read_text()

        # Unaligned run_pa
        self.stage_info.write_text(stage_info.replace("0x49400000", "0x49401000"))
        self.assertNotEqual(self.run_stager("layout", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb), "--stage-info", str(self.stage_info)).returncode, 0)

        # Overlapping reserved secmon region
        self.stage_info.write_text(stage_info.replace("0x49400000", "0x43000000"))
        self.assertNotEqual(self.run_stager("layout", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb), "--stage-info", str(self.stage_info)).returncode, 0)

        # Neither region fits the Image and DTB.
        undersized_regions = stage_info.replace("0x800000 (8 MiB)", "0x200000 (2 MiB)")
        self.stage_info.write_text(undersized_regions.replace("0x400000 (4 MiB)", "0x200000 (2 MiB)"))
        self.assertNotEqual(self.run_stager("layout", "--image", str(self.img), "--initrd", str(self.initrd), "--dtb", str(self.dtb), "--stage-info", str(self.stage_info)).returncode, 0)

    def test_arm64_binary_built(self):
        self.assertTrue(STAGER_ARM64.exists())
        data = STAGER_ARM64.read_bytes()
        self.assertEqual(data[:6], b"\x7fELF\x02\x01")
        self.assertEqual(struct.unpack_from("<HH", data, 16), (2, 183))
