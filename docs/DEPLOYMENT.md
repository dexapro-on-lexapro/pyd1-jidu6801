# PYD1 device deployment

Status: v0.1.0-probe's real host PID 1 pass-through and automatic LAN SSH were
verified on the connected R3.0.1 unit on 10 November 2026. The separate
0.2.0-inspect launcher has passed host tests and RAM staging/preflight;
device execution and reboot validation are pending. Read INSPECTION.md for
current status and the dated baseline ledger for historical boot/rollback
results. This bundle inspects the early environment and continues stock.
It does not perform a kernel handoff,
root switch, raw partition write, sysupgrade, or automatic reboot.

## Collect before installation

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

## Stage and verify

Transfer and extract this archive in `/tmp`. Verify `SHA256SUMS`, then run
`sh router/manage.sh preflight`. Execute `bin/pyd1-probe --inspect` and
`bin/pyd1-probe --version` as ordinary processes. They do not install anything.
The new version diagnostic and guarded upgrade preflight passed on the unit.

Do not execute the launcher without a diagnostic option as a test: it delegates
to stock procd, including non-PID-1 hotplug invocation modes.

## Install the pass-through probe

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

## Restore stock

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

## Watchdog behavior and limits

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

## Upgrade validation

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

## Subsequent phases

1. Prove pass-through and rollback on the real unit.
2. Determine the minimal modules and hardware state available at this boundary.
3. Add a separately armed early handoff with a stock default and bounded failure
   state; never hide an experimental handoff behind this probe's version.
4. Add two complete image slots and transactional update/confirmation logic.
5. Test driver/DMA shutdown, watchdog ownership and power-loss behavior.
