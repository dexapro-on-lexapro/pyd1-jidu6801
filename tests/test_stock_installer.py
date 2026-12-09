import gzip
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


PROJECT = Path(__file__).resolve().parents[1]
VERMAGIC = b"\0vermagic=5.4.225 SMP mod_unload aarch64\0"
CONFIG = b"# CONFIG_MODVERSIONS is not set\nCONFIG_MODULES=y\n"
IMPORTS = """
__arch_copy_from_user __arch_copy_to_user __check_object_size __get_free_pages __stack_chk_fail
_mcount free_pages kallsyms_lookup_name memcpy memset mutex_lock mutex_unlock noop_llseek printk
proc_create remove_proc_entry seq_lseek seq_printf seq_read single_open single_release sscanf
""".split()


def digest(data):
    return hashlib.sha256(data).hexdigest()


@unittest.skipUnless(shutil.which("sha256sum"), "stock installer uses sha256sum")
class StockInstallerTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.commands = self.root / "commands"
        self.env = {**os.environ, "PATH": f"{self.commands}:{os.environ['PATH']}", "STOCK_FIXTURE": str(self.root)}

        installer = (PROJECT / "router/install-stock.sh").read_text()
        payload = (PROJECT / "router/payload.sh").read_text()
        paths = re.compile(r"/(?:rom/|lib/modules/|proc/|sys/|etc/|dev/|tmp/pyd1-)")
        installer = paths.sub(lambda match: f"{self.root}{match[0]}", installer)
        payload = paths.sub(lambda match: f"{self.root}{match[0]}", payload)
        installer = installer.replace(
            "5a56b417a62018145457c58bcd366c4042630fb9990dc585808f3e2934cc5c2a", digest(VERMAGIC)
        ).replace(
            "aa874c9aed457ca6098d8323a6c3f5d2785208c1343ce21e3e2197295d4fcbaa", digest(CONFIG)
        )
        self.write("bundle/install-stock.sh", installer)
        self.write("bundle/router/payload.sh", payload)
        self.write("bundle/router/manage.sh", '[ "$1" = preflight-install ]\n')
        self.executable("bundle/bin/pyd1-stage", '[ "$1" = verify ]')
        files = [path for path in (self.root / "bundle").rglob("*") if path.is_file()]
        self.write("bundle/SHA256SUMS", "".join(
            f"{digest(path.read_bytes())}  {path.relative_to(self.root / 'bundle')}\n" for path in files
        ))

        self.executable("commands/id", 'echo 0')
        self.executable("commands/uname", 'case "$1" in -m) echo aarch64 ;; -r) echo 5.4.225 ;; *) exit 1 ;; esac')
        self.executable("commands/zcat", f'exec "{shutil.which("gzip")}" -dc "$@"')
        self.executable("commands/ubirmvol", '''
printf 'remove %s %s %s\n' "${1##*/}" "$2" "$3" >> "$STOCK_FIXTURE/operations"
rm -r "$STOCK_FIXTURE/sys/class/ubi/ubi1_0"
echo 678 > "$STOCK_FIXTURE/sys/class/ubi/ubi1/avail_eraseblocks"
''')
        self.executable("commands/ubimkvol", '''
printf 'create %s %s %s\n' "${1##*/}" "$2" "$3" >> "$STOCK_FIXTURE/operations"
exit 1
''')
        for command in ("ubiattach", "mount", "sync", "umount", "ubus"):
            self.executable(f"commands/{command}", f'echo "unexpected {command}" >> "$STOCK_FIXTURE/operations"\nexit 1')

        self.set_release("GMOBJIO_JIDU6801_R3.0.1")
        self.write("lib/modules/5.4.225/leds-gpio.ko", VERMAGIC)
        self.write("proc/kallsyms", "".join(f"0000000000000000 T {symbol}\n" for symbol in IMPORTS))
        self.write("proc/device-tree/psci/method", b"smc\0")
        self.write("proc/iomem", """40000000-42ffffff : System RAM
43030000-4fbfffff : System RAM
4ffc0000-5fffffff : System RAM
""")
        self.write("sys/class/mtd/mtd6/name", "ubi2\n")
        self.write("sys/class/mtd/mtd6/size", "94371840\n")
        self.write("sys/class/ubi/ubi1/mtd_num", "6\n")
        self.write("sys/class/ubi/ubi1/avail_eraseblocks", "678\n")
        self.write("dev/null", "")
        self.write("etc/pyd1/mt7915e.stock", "reviewed\n")
        (self.root / "etc/pyd1/install.sha256").write_bytes((self.root / "bundle/SHA256SUMS").read_bytes())
        (self.root / "tmp").mkdir()

    def write(self, name, data):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data if isinstance(data, bytes) else data.encode())
        return path

    def executable(self, name, body):
        self.write(name, "#!/bin/sh\n" + body + "\n").chmod(0o755)

    def set_release(self, release):
        self.write("rom/etc/openwrt_release", f"DISTRIB_RELEASE='{release}'\n")

    def occupy_ubi(self, volume="openwrt"):
        self.write("sys/class/ubi/ubi1/avail_eraseblocks", "0\n")
        self.write("sys/class/ubi/ubi1_0/name", f"{volume}\n")
        self.write("sys/class/ubi/ubi1_0/reserved_ebs", "678\n")

    def run_installer(self, *args, answer=""):
        return subprocess.run(
            ["sh", str(self.root / "bundle/install-stock.sh"), *args], env=self.env,
            input=answer, capture_output=True, text=True, timeout=5,
        )

    @property
    def operations(self):
        log = self.root / "operations"
        return log.read_text().splitlines() if log.exists() else []

    def test_r301_skips_abi_and_free_ubi_needs_no_confirmation(self):
        result = self.run_installer()
        self.assertIn("validated release", result.stdout)
        self.assertNotIn("[y/N]", result.stderr)
        self.assertEqual(self.operations, ["create ubi1 -N pyd1-payload"], result.stderr)

    def test_older_and_newer_6801_continue_after_abi_pass(self):
        self.write("proc/config.gz", gzip.compress(CONFIG + b"CONFIG_BT=y\nCONFIG_BT_HCI=y\n"))
        for version in ("2.9.1", "3.2.6"):
            with self.subTest(version=version):
                self.set_release(f"GMOBJIO_JIDU6801_R{version}")
                result = self.run_installer()
                self.assertIn("passed the handoff compatibility checks", result.stdout, result.stderr)
                self.assertIn("could not create the PYD1 volume", result.stderr)
        self.assertEqual(self.operations, ["create ubi1 -N pyd1-payload"] * 2)

    def test_non_bluetooth_config_mismatch_stops_before_storage(self):
        self.set_release("GMOBJIO_JIDU6801_R3.2")
        self.write("proc/config.gz", gzip.compress(CONFIG + b"CONFIG_HOTPLUG_CPU=y\n"))
        result = self.run_installer()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("kernel config differs", result.stderr)
        self.assertIn("did not pass the handoff compatibility checks", result.stderr)
        self.assertEqual(self.operations, [])

    def test_other_model_can_run_abi_diagnostic_but_cannot_install(self):
        self.set_release("SKYWJIO_JIDU6701_R3.2")
        self.write("proc/config.gz", gzip.compress(CONFIG))
        diagnostic = self.run_installer("--check-abi")
        self.assertEqual(diagnostic.returncode, 0, diagnostic.stderr)
        self.assertIn("ABI checks passed", diagnostic.stdout)
        result = self.run_installer()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("requires stock GMOBJIO_JIDU6801 firmware", result.stderr)
        self.assertEqual(self.operations, [])

    def test_check_only_reports_occupied_ubi(self):
        self.occupy_ubi()
        result = self.run_installer("--check", answer="yes\n")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("0 free eraseblocks", result.stdout)
        self.assertIn("ask before deleting", result.stdout)
        self.assertEqual(self.operations, [])

    def test_no_blank_and_eof_preserve_existing_volume(self):
        self.occupy_ubi()
        for answer in ("no\n", "\n", ""):
            with self.subTest(answer=answer):
                result = self.run_installer(answer=answer)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("[y/N]", result.stderr)
                self.assertIn("Existing volumes were preserved", result.stderr)
        self.assertEqual(self.operations, [])

    def test_yes_removes_legacy_volume_then_creates_payload(self):
        self.occupy_ubi()
        result = self.run_installer(answer="yes\n")
        self.assertIn("permanently erase", result.stderr)
        self.assertEqual(self.operations, ["remove ubi1 -N openwrt", "create ubi1 -N pyd1-payload"], result.stderr)

    def test_yes_cannot_delete_other_volumes(self):
        self.occupy_ubi("rootfs_data")
        result = self.run_installer(answer="yes\n")
        self.assertIn("no sole legacy openwrt volume", result.stderr)
        self.occupy_ubi()
        self.write("sys/class/ubi/ubi1_1/name", "other\n")
        result = self.run_installer(answer="yes\n")
        self.assertIn("no sole legacy openwrt volume", result.stderr)
        self.assertEqual(self.operations, [])
