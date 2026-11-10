import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / "build/pyd1-test"
PRODUCTION = ROOT / "build/pyd1-host"
STUB = ROOT / "build/stock-stub"


class LauncherTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.work = Path(self.tmp.name)
        self.marker = self.work / "marker.json"
        self.output = self.work / "stock-output"
        self.env = dict(os.environ, PYD1_TEST_PID1="1",
                        PYD1_TEST_STOCK=str(STUB),
                        PYD1_TEST_MARKER=str(self.marker),
                        PYD1_STUB_OUTPUT=str(self.output))
        self.env.pop("WDTFD", None)

    def run_launcher(self, args=(), pass_fds=()):
        p = subprocess.Popen(["/sbin/procd", *args], executable=str(TEST),
                             env=self.env, pass_fds=pass_fds)
        self.assertEqual(p.wait(timeout=5), 0)
        return p.pid, self.output.read_bytes().split(b"\0")[:-1]

    def test_exec_preserves_pid_argv_and_startup_modes(self):
        pid, fields = self.run_launcher(["-h", "/etc/hotplug-preinit.json", "a b"])
        self.assertEqual(int(fields[0]), pid)
        self.assertEqual(fields[1:5], [b"/sbin/procd", b"-h",
                                      b"/etc/hotplug-preinit.json", b"a b"])
        marker = json.loads(self.marker.read_text())
        self.assertEqual(marker["pid"], pid)
        self.assertEqual(marker["mode"], "probe")
        self.assertEqual(marker["watchdog_fd"], -1)

    def test_inherited_watchdog_survives_exec(self):
        read_fd, write_fd = os.pipe()
        self.addCleanup(os.close, read_fd)
        self.addCleanup(os.close, write_fd)
        self.env["WDTFD"] = str(write_fd)
        _, fields = self.run_launcher(pass_fds=(write_fd,))
        self.assertEqual(fields[-1], f"WDTFD={write_fd};flags=0".encode())
        self.assertTrue(json.loads(self.marker.read_text())["watchdog_preserved"])

    def test_close_on_exec_watchdog_is_preserved(self):
        read_fd, write_fd = os.pipe()
        self.addCleanup(os.close, read_fd)
        self.addCleanup(os.close, write_fd)
        self.env["WDTFD"] = str(write_fd)
        self.env["PYD1_TEST_CLOEXEC"] = "1"
        _, fields = self.run_launcher(pass_fds=(write_fd,))
        self.assertEqual(fields[-1], f"WDTFD={write_fd};flags=0".encode())
        self.assertEqual(json.loads(self.marker.read_text())["watchdog_cloexec_before"], 1)

    def test_failed_stock_exec_holds_process_feeds_and_retries(self):
        target = self.work / "late-stock"
        self.env["PYD1_TEST_STOCK"] = str(target)
        read_fd, write_fd = os.pipe()
        self.addCleanup(os.close, read_fd)
        self.addCleanup(os.close, write_fd)
        self.env["WDTFD"] = str(write_fd)
        os.set_blocking(read_fd, False)
        p = subprocess.Popen([str(TEST)], env=self.env, pass_fds=(write_fd,))
        self.addCleanup(lambda: p.poll() is None and (p.kill(), p.wait()))
        deadline = time.monotonic() + 4
        heartbeat = b""
        while time.monotonic() < deadline:
            try:
                heartbeat += os.read(read_fd, 16)
            except BlockingIOError:
                pass
            if heartbeat:
                break
            time.sleep(0.02)
        self.assertEqual(heartbeat, b"\0")
        self.assertIsNone(p.poll())
        target.symlink_to(STUB)
        self.assertEqual(p.wait(timeout=5), 0)
        self.assertEqual(int(self.output.read_bytes().split(b"\0")[0]), p.pid)

    def test_non_pid1_delegation_does_not_write_marker(self):
        self.env.pop("PYD1_TEST_PID1")
        self.run_launcher(["-h", "/etc/hotplug.json"])
        self.assertFalse(self.marker.exists())

    def test_existing_marker_is_not_followed_or_overwritten(self):
        sentinel = self.work / "sentinel"
        sentinel.write_text("unchanged")
        self.marker.symlink_to(sentinel)
        self.run_launcher()
        self.assertEqual(sentinel.read_text(), "unchanged")

    def test_production_diagnostics_reject_malformed_watchdog(self):
        for value in ("-1", "0", "2", " 7", "+7", "7junk", "999999999999999999999999"):
            result = subprocess.run([str(PRODUCTION), "--inspect"],
                                    env=dict(os.environ, WDTFD=value),
                                    check=True, capture_output=True, text=True)
            self.assertEqual(json.loads(result.stdout)["watchdog_fd"], -1)

    def test_production_contains_no_test_configuration(self):
        self.assertNotIn(b"PYD1_TEST_", PRODUCTION.read_bytes())
        arm = ROOT / "build/pyd1-probe"
        if arm.exists():
            self.assertNotIn(b"PYD1_TEST_", arm.read_bytes())


if __name__ == "__main__":
    unittest.main()
