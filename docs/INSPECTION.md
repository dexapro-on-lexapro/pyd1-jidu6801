# 0.2.0-inspect: early environment checkpoint

## Behavior

At real PID 1 entry, the launcher preserves the inherited watchdog descriptor,
reads 25 fixed proc/sys paths, exclusively creates /tmp/pyd1-early.txt with mode
0600, records the result in /tmp/pyd1-probe.json, and execs ROM procd. Stock
PID, argv, environment and inherited descriptors are retained. Inspection's
own descriptors use close-on-exec. Non-PID-1 invocation modes still delegate;
--version and --inspect remain non-PID-1 diagnostics.

The snapshot records boot ID/uptime, memory availability/reservations, loaded
modules, mounts, MTD/UBI availability, CPU masks and watchdog attributes. Each
section records bytes read, errno and truncation. A complete collection can
contain unavailable inputs: check the missing_or_failed summary.

Output is capped at 96 KiB, with per-file limits and a 50 ms monotonic budget
checked between operations. Known proc/sys files are opened nonblocking and
must be regular files; leaf symlinks/special files are rejected. Kernel file
operations are not forcibly preempted: this is not a guaranteed 50 ms deadline.
No signal handler or timer is changed. Collection/output failures continue
stock exec. No recursive walk, child, arbitrary startup shell, device-node
access, module loading, CPU offlining, service shutdown, persistent write or
kernel jump is added.

## Validation on 10 November 2026

- Eighteen host tests pass: PID/argv retention, inherited and close-on-exec
  watchdog preservation, failed-exec retry, missing/large inputs, FIFO/symlink
  rejection, unwritable output and exclusive marker/snapshot creation.
- Static AArch64 Linux artifact, without interpreter or test overrides;
  shell syntax and diff whitespace checks pass.
- Binary SHA256: 3ecd1fbef512010aa7a551a54865c43c65316f2432352b8a64fd62788264917d.
- Bundle transfer to /tmp, manifest checks, --version, and guarded upgrade
  preflight passed on the connected JIDU6801 R3.0.1 unit using the tagged
  `v0.2.0-inspect` archive
  (`b0f138e52d029c0c7d8359fd00cf7fe4772381c3e18bb65fd85651504d20c79b`).
- Production sandbox execution (`pid1-sandbox` + `stock-stub-arm64`) passed in
  a scratch `/tmp/pyd1-sandbox.*` PID namespace/chroot: namespace `pid=1`,
  `ppid=0`, `WDTFD=3` (`flags=0`), `snapshot_status=complete` (`1790` bytes,
  mode `0600`, `missing_or_failed=25`, `limited=0`), and unchanged host PID 1
  and `mtk-wdt` watchdog.
- Controlled warm boots and rollback verified with this exact launcher binary
  (`3ecd1fbef512010aa7a551a54865c43c65316f2432352b8a64fd62788264917d`):
  - First `0.2.0-inspect` boot (`815ba8ac-3b97-438c-9e34-e50f8db9e5a4`):
    automatic LAN SSH returned at uptime `38.51 s`; marker recorded
    `mode=inspect`, `pid=1`, `ppid=0`, `watchdog_fd=3`,
    `watchdog_preserved=true`, `snapshot_status=complete`, `snapshot_bytes=5764`,
    `snapshot_elapsed_us=1197`; BL2/FIP unchanged; early snapshot (`7.81 s`)
    recorded `MemAvailable=437288 kB`, 13 base modules (no `mt7915e`/`mt76`/
    `mac80211`/`cfg80211`), `ubi0` (`mtd5`) attached, and `ubi1` (`mtd6`) not
    yet attached (`missing_or_failed=8` including `ELOOP` on `/proc/mounts`).
  - `manage.sh restore-stock` and stock rollback boot
    (`f6705c24-bbd8-4202-85f8-b5d8dc4c5cf4`): `/sbin/procd` symlinked to
    `/rom/sbin/procd` (`cbd00d81...`), no probe marker/snapshot, automatic SSH
    returned at `38.50 s`.
  - Final `0.2.0-inspect` reinstall boot
    (`f5dd3e6d-ccd3-4832-a28b-2de69391102e`): automatic SSH returned at
    `38.52 s`, `snapshot_bytes=5764`, `snapshot_elapsed_us=1347`, 60 s managed
    LAN SSH stability window completed (`uptime=95.58 s`), and
    `router/verify-probe.sh` (updated from BusyBox-absent `stat` to `ls -ldn`)
    passed.
- Live read-only Stage B check confirmed `/proc/config.gz` (`2d1ffe08...`)
  matches `evidence/jidu6801/kernel.config` on every `CONFIG_*` entry (differing
  only in the compiler revision comment), `CONFIG_KALLSYMS=y` without
  `KALLSYMS_ALL`, and stock `leds-gpio.ko` `vermagic=5.4.225 SMP mod_unload aarch64`.

## Installed state and next gate

The router is left with `0.2.0-inspect`
(`3ecd1fbef512010aa7a551a54865c43c65316f2432352b8a64fd62788264917d`) installed
and verified on boot ID `f5dd3e6d-ccd3-4832-a28b-2de69391102e`. Raw snapshots,
DTB/DTS captures, `/proc/config.gz`, and private logs remain Git-ignored.

Next unblocked milestone: Stage B/C — recover or verify the exact stock 5.4.225
kernel module build environment (headers/vendor patch stack/ABI) and prepare a
pinned diagnostic 6j01-based OpenWrt RAM-root image, then Stage D (hardened
staging without jumping).
