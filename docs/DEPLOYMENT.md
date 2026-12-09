# PYD1 device deployment

## JIDU6801 live baseline on 9 December 2026

The stock R3.0.1 startup path launches the saved Stage F payload. The Mac
observed the same Ethernet peer move from the stock LAN at `192.168.31.1`
to OpenWrt at `192.168.1.1`. LuCI and an authenticated LAN shell were
available in Stage F. The board negotiated 1 Gbps full duplex.

| Check | Live result |
| --- | --- |
| OpenWrt release | `SNAPSHOT r0+5-2322e070d`, `mediatek/filogic`, `aarch64_cortex-a53` |
| Kernel and init | Linux `6.18.52`, `procd` as PID 1, initramfs with a tmpfs root |
| Device tree | `jiorouter,ax6000-jidu6101`, the JIDU6101 profile used by Stage F on this JIDU6801 |
| Prior build evidence | Exact SHA-256 matches for `/etc/openwrt_release`, `/etc/init.d/handoff-ack` and the 245-package APK database against the saved Stage F archive |
| Boot selection evidence | The persisted `attempt-consumed` record contains the saved Stage F kernel and initramfs hashes. Its DTB hash is for the runtime-patched DTB. |
| CPUs and memory | Four CPUs present, CPUs 0 and 2–3 online, about 483 MiB reported RAM |
| Ethernet | `br-lan` up, `lan2` at 1 Gbps, WAN disconnected |
| Wi-Fi | Both PHYs registered with WM and WA firmware loaded. The two default APs were disabled. |
| Watchdog and logs | `mtk-wdt` active with a 30-second timeout. Two retained pstore records were visible. |
| Recovery | The installed `pyd1-autofire` script matches the repo and its enable flag was present. The stock LAN access service and existing handoff tools were present. |

The read-only stock overlay inspection used the already attached
`ubi0:rootfs_data` and unmounted it afterwards. The hardware layout matched
the [Stage F record](STAGE_F_TWO_REGION_AND_PACKAGE_BUILD.md). The table uses
the Stage F kernel's numbering. Stock Linux 5.4.225 adds the whole-chip
`spi0.1` device as `mtd0`, so stock `ubi` is `mtd5` and stock
`ubi2` is `mtd6`. Identify the partition by its label in each kernel.

| Partition | Capacity | Function |
| --- | ---: | --- |
| `mtd0` `BL2` | 1 MiB | Stock boot loader |
| `mtd1` `u-boot-env` | 512 KiB | Raw environment partition |
| `mtd2` `Factory` | 2 MiB | Factory radio calibration |
| `mtd3` `FIP` | 2 MiB | Stock trusted firmware and bootloader |
| `mtd4` `ubi` | 140 MiB | Stock A/B kernels and root filesystems, stock overlay, UBI environment |
| `mtd5` `ubi2` | 90 MiB | Dedicated PYD1 payload storage |
| `mtd6` `MFG` | 2 MiB | Factory identity and addresses |
| `mtd7` `Reserved` | 2 MiB | Reserved |

## OpenWrt 25.12.6 payload update

The candidate was built on Kaveri using the 25.12.6 ImageBuilder. Its
expected identity is `r33311-981c978eff` with Linux `6.12.112` and the
JIDU6101 device-tree profile retained from Stage F. The candidate includes
LuCI, the MediaTek Wi-Fi drivers, USB networking, and USB storage support.
The matching SquashFS is for the later persistent-root milestone.

| File installed in the PYD1 volume | SHA-256 |
| --- | --- |
| `Image` | `a283797697b02dde89c70260c1d0ac350edd1e6360e1c04e2b743a4228f5f0ba` |
| `handoff.dtb` | `e9a59e61f3fe945157ec1e54b52ca34aa41218aa3f40f51ff0222c31a58a40c7` |
| `part1.bin` | `4751b51cb68a706801ba1c0ce244bd46c0b3f0ea94d139e81e6391098f3a947f` |

Use the three matched files on the verified `ubi2` volume named
`pyd1-payload`. Keep the current kernel, DTB and initramfs as a complete
rollback set. The vendor firmware, bootloader, Factory and MFG data are
outside the update and recovery procedures.

1. Check the direct Ethernet route, board identity, and the SSH host key.
   A RAM boot can generate a new key. Reconfirm the peer on the direct
   interface and keep session-specific pins separate from the Mac's saved
   SSH keys. Keep both management addresses at hand.
2. Confirm the stock overlay contains the reviewed PYD1 service and tools.
   Disable the persistent `/etc/pyd1/autofire-enable` gate by renaming its
   marker on the stock overlay. Sync the write. Reboot and verify authenticated
   stock LAN access with the gate off. A reset during the update will then
   return to stock for recovery.
3. Identify MTD by its name and verify the attached UBI volume by its name.
   Check free filesystem space and all three Stage F hashes. Copy the
   candidate to a separate directory on that filesystem and verify its
   hashes. Keep the old files together in a verified rollback directory
   before replacing the three active filenames. Sync and read back every
   active file. Keep the persistent gate off throughout this step.
4. Run one trial from stock using the existing PYD1 service. Give it the
   enable flag through a temporary RAM-backed bind mount of its settings
   directory. A reset discards this mount and returns to stock. Use the
   stock shell to restore the three verified rollback files if the trial
   fails, or power-cycle to stock if the candidate loses management access.
5. Verify the candidate release, kernel, `procd` as PID 1, and the RAM root.
   Verify wired LAN, SSH, LuCI, both Wi-Fi PHYs, watchdog takeover and the
   mounted payload checksums. Re-enable the saved persistent flag only
   after these checks pass. Reboot once more and verify the automatic
   selection using both the live build identity and the persisted attempt.

For rollback from a working OpenWrt session, disarm the stock flag before
rebooting. Restore Stage F from stock, verify all three hashes, and confirm
that stock management stays reachable with the flag off. Keep the Ethernet
peer isolated during testing. Stage F's root password was empty and the
candidate uses factory OpenWrt credentials on its temporary RAM root.

### Installation record

Stock SSH returned at `192.168.31.1` with Linux `5.4.225` and the
persistent gate off. On stock, `ubi0` was attached to `mtd5` and
`ubi1` to `mtd6`. The mounted `pyd1-payload` volume had 50,348 KiB
free before the update. The three verified candidate files were streamed
from Kaveri into a staging directory on that volume.

The original Stage F files were hard-linked to
`.rollback-stage-f-20261209/` on the same volume. All three files in
both the active and rollback sets passed readback verification.

The one-shot trial booted the candidate with 196 packages, a tmpfs root,
and `procd` as PID 1. The stock-side attempt record matched the installed
kernel and initramfs hashes. LAN and SSH worked, LuCI served its HTTP
login page, both PHYs registered with firmware loaded, and the watchdog
was active at 30 seconds. The LAN link negotiated 1 Gbps full duplex.

After restoring the persistent gate, a normal reboot returned to
`192.168.1.1` and booted the same 25.12.6 build automatically. The live
boot ID and stock-side attempt ID both changed between the one-shot and
automatic boots. The new attempt independently recorded the same candidate
kernel and initramfs hashes. Both PHYs registered and the watchdog was
active after the automatic boot. This validates warm reboot and automatic
selection of the stored payload. Persistent settings, a cold power
cycle, WAN routing, and Wi-Fi client traffic remain separate tests.

With management available, restore Stage F by disarming the stock gate,
rebooting to stock, and restoring the three active filenames from the
rollback directory. Verify against the saved Stage F payload table before
rearming. If management is unavailable while automatic handoff is enabled,
use the established out-of-band recovery path to disarm it. The installed
service can retry an unconfirmed payload on every boot.
[Stage F hashes](ROADMAP.md#saved-stage-f-payload)

## NAND-backed OpenWrt root

The persistent variant keeps the same OpenWrt 25.12.6 kernel and JIDU6101
device tree. The [Kaveri packing recipe](../openwrt/pack-persistent.sh)
uses the verified RAM bundle to produce a guarded SquashFS and a boot
archive that contains a RAM recovery root.

From the PYD1 project root on the Linux build host, build the RAM bundle
with `bash openwrt/build.sh`. Set `base` to the absolute path printed by
that build, then package the persistent variant with the same build image.

```sh
out="$(mktemp -d "$PWD/dist/openwrt-25.12.6-persistent.XXXXXX")"
docker run --rm --cpus 4 \
    --mount "type=bind,source=$base,target=/base,readonly" \
    --mount "type=bind,source=$PWD/openwrt,target=/recipe,readonly" \
    --mount "type=bind,source=$out,target=/out" \
    --entrypoint /bin/bash pyd1-jidu6801-openwrt-builder:25.12.6 \
    /recipe/pack-persistent.sh
(cd "$out" && sha256sum -c SHA256SUMS)
```

The bootstrap locates the `ubi2` partition by label, opens the
`pyd1-payload` UBIFS volume and verifies its
`system-25.12.6/root.squashfs`. It mounts that image read-only at `/rom`.
OverlayFS uses the UBIFS `system-25.12.6/state/upper` and `work`
directories for writes. The same state directory is visible at
`/overlay` and the payload volume at `/mnt/pyd1-payload`.

| Persistent variant file | SHA-256 |
| --- | --- |
| `part1.bin` | `174b97d448f008febdd07a3ff0bef7c51f95f3e4758f137bbc4d81c06f75f4f3` |
| `system-25.12.6/root.squashfs` | `df9535e271a310e8cc98cf4ed07bf0d855ead67601b95cf8e7bca5768b171678` |

The persistent build owns its root mounts. It guards the generic
`mount_root`, factory reset and `sysupgrade` entry points because the
inherited JIDU6101 upgrade layout targets the stock partitions. If the
persistent mounts fail, the bootstrap starts its RAM recovery root and
records the failed phase in `/pyd1-boot-status`.

Use the existing one-shot trial procedure for this variant. Save the
verified RAM-boot payload before replacing the active `part1.bin`.
Carry committed UCI settings and OpenWrt's host keys and local account
files forward on the board. Confirm an OverlayFS root, the expected
SquashFS and UBIFS backing mounts, and a committed configuration value
after reboot before declaring settings persistence verified.

On 9 December 2026, the one-shot and automatic warm boots both reached
OpenWrt 25.12.6 with the NAND-backed overlay. A committed UCI test setting
and the existing OpenWrt SSH host key survived the automatic reboot. The
test setting was then removed. LAN, SSH, LuCI, both Wi-Fi PHYs and the
30-second watchdog were available. The volume had 18,504 KiB free with
both rollback payloads present. A cold power-cycle test remains pending.

The earlier 25.12.6 RAM payload is retained in
`.rollback-25.12.6-ram-20261209/`, along with the existing Stage F rollback.
To return to the verified RAM-only 25.12.6 build, disable the stock
autofire flag, reboot into stock, and restore the three active payload
files from that directory. Verify them against the
[RAM payload checksums](#openwrt-25126-payload-update) before rearming.
The NAND overlay can stay in place for a subsequent attempt.

## Historical stock pass-through probe

The `v0.1.0-probe` and `0.2.0-inspect` checkpoints verified pass-through,
early environment capture, watchdog retention and stock rollback on the
R3.0.1 unit. This section documents that precursor, independently of the
Stage F payload update. [Inspection record](INSPECTION.md)

### Collect before installation

Identify the actual router and management address with the user. Do not reuse
the JCOW414 address or any historical SSH server automatically. A UART console
and a tested recovery path are needed before changing the early executable.

Run `sh router/inspect.sh` on stock and save the output on the host. This is
read-only. Check the running firmware, root mounts, ROM executable hashes,
modification-reset service and watchdog descriptors. Check whether another
supervisor restarts the health monitor. Verify the recovery method can restore
the overlay entry even if management networking never starts.

The reviewed binaries are from the supplied R3.0.1 partition dump. Other
versions can use the same architecture but require a binary/control-flow review;
do not just replace the installer's expected hashes to force acceptance.

### Stage and verify

Transfer and extract this archive in `/tmp`. Verify `SHA256SUMS`, then run
`sh router/manage.sh preflight`. Execute `bin/pyd1-probe --inspect` and
`bin/pyd1-probe --version` as ordinary processes. They do not install anything.
The new version diagnostic and guarded upgrade preflight passed on the unit.

Do not execute the launcher without a diagnostic option as a test: it delegates
to stock procd, including non-PID-1 hotplug invocation modes.

### Install the pass-through probe

On the connected R3.0.1 unit, the vendor Dropbear boot function disables SSH
according to its release/production policy. `manage.sh prepare-access` installs
a hash-reviewed overlay copy changing only that script's boot function to
preserve the user's enable setting. It commits enable=1 once if needed.
S99pyd1-access and the approved rc.local call wait for LAN and invoke the
standard managed Dropbear service. Readiness requires a running procd instance
and a listener bound to LAN port 22, followed by a stability window. It does
not change passwords, keys, auth options, LAN binding or firewall rules, and
does not rewrite config each boot. The same
explicit preparation command disables the hash-reviewed software reset service
jHealthCheck. Before persistent edits, it bind-mounts an inert RAM-backed script
over that checker's executable after confirming no checker is running. This
volatile guard disappears on reboot; the disabled startup entry persists.
The hardware watchdog remains untouched. Back up the original
overlay first; restoration of this preparation is separate from restore-stock.

Verify SSH returns automatically on a stock-only reboot before proceeding.
After live watchdog/reset-service review, use `sh router/manage.sh install-probe`.
The installer blocks an enabled or running known jDeviceHealthCheck service.
It does not disable that service itself. Disabling a service symlink alone does
not stop an already running process or establish hardware-watchdog control.

The installer writes an atomic executable replacement to `/sbin/procd` through
the merged overlay mount. The backing upper file should be
`/overlay/upper/sbin/procd`. It never writes the live backing upperdir directly,
because doing so bypasses overlayfs's bookkeeping. It leaves signed partitions
and the ROM executable untouched. It never reboots automatically.

Read back the merged and upper hashes. Ensure /rom/sbin/procd is intact. Capture
a serial log for a deliberate reboot, then read `/tmp/pyd1-probe.json` and the
private `/tmp/pyd1-early.txt` snapshot. Success
requires marker pid=1, stock procd running as PID 1, continued management access,
and no reset/overlay loss over repeated warm and cold boots. A volatile marker
does not by itself prove successful stock startup or reliable persistence.

### Restore stock

While stock remains accessible, run `sh router/manage.sh restore-stock`. It
recognizes this exact packaged probe and its reviewed v0.1.0-probe predecessor,
and restores `/sbin/procd` as a
symlink to `/rom/sbin/procd` using an atomic rename through the merged mount.
This leaves an intentional overlay symlink that follows the current ROM copy.
It avoids copying an old firmware's binary and avoids creating a whiteout.
Check its resolved hash before reboot.

If a boot failure prevents management access, the above shell command is not a
recovery path. Use the independently verified recovery environment to remove or
restore the upper entry while that overlay is unmounted. No tested serial/BROM
recovery recipe is supplied in this first bundle.

### Watchdog behavior and limits

The probe retains argv, environment and inherited open descriptors. In PID 1 it
validates the numeric WDTFD (fd >= 3, open character device) and clears only its
close-on-exec flag. It does not open, close or disarm the hardware watchdog.
Normal successful pass-through leaves feeding to stock procd. If exec fails,
the launcher remains PID 1, retries once per second and attempts a null-byte
heartbeat on that inherited descriptor. This is not a guarantee against a reset:
an unknown watchdog, invalid descriptor, unsupported feed API or broken storage
can still prevent recovery. No background child is forked in this recovery loop.

Only /tmp and kernel logging are written by the running probe. No persistent
attempt counter or failure fallback into a second custom image exists yet.

### Upgrade validation

The installer accepts only this bundle's exact launcher or the immutable
reviewed v0.1.0-probe predecessor. Merged/upper views must agree, ROM init/procd
must match reviewed hashes, and the established SSH/reset-service guards must
pass. Unknown files/symlinks are refused; no automatic reboot is performed.

First test the production binary using tools/pid1-sandbox.c and the harmless
tests/stock_stub.c in a scratch PID namespace/chroot. The helper uses /dev/null
as its inherited test descriptor and never the real watchdog. After it passes,
install deliberately, reboot deliberately, restage the verified bundle in /tmp,
and run router/verify-probe.sh. Missing early proc/sys attributes are explicit
snapshot diagnostics and never prevent stock exec.

### Subsequent phases

1. Prove pass-through and rollback on the real unit.
2. Determine the minimal modules and hardware state available at this boundary.
3. Add a separately armed early handoff with a stock default and bounded failure
   state; never hide an experimental handoff behind this probe's version.
4. Add two complete image slots and transactional update/confirmation logic.
5. Test driver/DMA shutdown, watchdog ownership and power-loss behavior.
