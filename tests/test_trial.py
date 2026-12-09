import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
TRIAL = ROOT / "build/pyd1-trial-host"


class TrialLatchTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name) / "pyd1"
        self.sha1 = "a" * 64
        self.sha2 = "b" * 64
        self.sha3 = "c" * 64

    def tearDown(self):
        self.tmp.cleanup()

    def run_trial(self, *args):
        return subprocess.run([str(TRIAL), *args], capture_output=True, text=True)

    def test_arm_consume_and_double_consume_rejected(self):
        r = self.run_trial(
            "arm", "--dir", str(self.dir), "--trial-id", "trial_01",
            "--image-sha", self.sha1, "--initrd-sha", self.sha2, "--dtb-sha", self.sha3,
        )
        self.assertEqual(r.returncode, 0, r.stderr)
        data = json.loads((self.dir / "trial-state.json").read_text())
        self.assertEqual(data["state"], "armed")

        # Mismatched hash refuses consume
        bad = self.run_trial(
            "consume", "--dir", str(self.dir), "--trial-id", "trial_01",
            "--image-sha", "d" * 64, "--initrd-sha", self.sha2, "--dtb-sha", self.sha3,
        )
        self.assertNotEqual(bad.returncode, 0)
        self.assertEqual(json.loads((self.dir / "trial-state.json").read_text())["state"], "armed")

        # Exact consume succeeds
        c = self.run_trial(
            "consume", "--dir", str(self.dir), "--trial-id", "trial_01",
            "--image-sha", self.sha1, "--initrd-sha", self.sha2, "--dtb-sha", self.sha3,
        )
        self.assertEqual(c.returncode, 0, c.stderr)
        self.assertEqual(json.loads((self.dir / "trial-state.json").read_text())["state"], "attempt-consumed")

        # Second consume refused
        c2 = self.run_trial(
            "consume", "--dir", str(self.dir), "--trial-id", "trial_01",
            "--image-sha", self.sha1, "--initrd-sha", self.sha2, "--dtb-sha", self.sha3,
        )
        self.assertNotEqual(c2.returncode, 0)
