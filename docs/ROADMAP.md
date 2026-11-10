# From the verified probe to full OpenWrt

## Objective

Boot a full OpenWrt kernel and userland automatically on JIDU6801 through an
early PYD1 stage after authenticated stock boot. Retain stock boot as recovery.
No soldered STM32 companion is part of this design.

Verified baseline: v0.1.0-probe receives host PID 1 at approximately 7.9 seconds,
preserves watchdog FD 3 and execs ROM procd. Managed LAN SSH and explicit stock
restoration work. This entry precedes normal procd services; exact hardware
and loaded-driver state at this boundary still needs measurement.

## 1. Record the early environment, then continue stock

Completed for `0.2.0-inspect` (`3ecd1fbef...`): 18 host tests, isolated PID
namespace sandbox, two warm pass-through boots, stock rollback, and early
snapshot collection all passed. See `INSPECTION.md` for exact findings and
timing. Cold power cycles and custom-kernel handoff remain untested.

Add a separately versioned inspection mode that records the mount layout,
loaded modules, storage availability, memory reservations, CPUs and watchdog
state at PYD1 entry, then performs the same stock pass-through. Avoid early
network or Wi-Fi setup. Compare this state with the prerequisites of the
user's existing working live handoff.

Online JIDU6801 handoff and shared 6j01 board-support sources are now pinned in
HANDOFF_SOURCES.md. The user excluded the older Kaveri project as this source.
The actual stock kernel build tree and tested module/image/DTB remain missing.
Do not infer a working handoff from chroot scripts or a matching version string.

## 2. Prepare a diagnostic OpenWrt kernel/initramfs

Completed for Stage B (`kmod/pyd1_stage/pyd1_stage.ko` matching stock 5.4.225
`struct module` ABI and passing live load/unload up to `96 MiB` contiguous)
and Stage C (`AKoo7` `820fbf4` + patches `0001`–`0004` diagnostic initramfs
build verified offline: `Image`, plain CPIO `part1.bin`, and `handoff.dtb`,
totalling ~`42.4 MiB`). See `STAGE_BC_BUILD.md` for pinned revisions and hashes.

Original target guidance: use a matching JIDU6801 board definition, kernel, DTB and initramfs, pinned to
specific source/build revisions. First boot needs a serial console, RAM root,
watchdog handling and deterministic LAN management. Wi-Fi and ordinary routing
can follow. Preserve per-device calibration, factory MACs and flash geometry.

Use RAM or identified non-destructive storage for the first payload. The saved
ubi2 partition was not established as empty; older guides calling mtd6 unused
are not sufficient authority to format it. Do not overwrite stock firmware
slots or use ordinary sysupgrade against the authenticated stock boot target.

## 3. Stage and validate without jumping

Integrate the actual handoff implementation's preparation step: validate image
hashes, board identity, memory sizes/alignment, entry address and DTB placement.
Match any stock-kernel module to Linux 5.4.225 and its real vendor build/config.
Stage the payload in suitable RAM, report preparation results, release it, and
continue stock. No general-purpose shell initializer substitutes for this test.

## 4. One-shot early OpenWrt trial

Arm one explicit trial. Persist and verify a consumed-attempt latch before
the irreversible handoff. On the next boot after a failed/unconfirmed trial,
PYD1 defaults to ROM procd and the verified stock SSH setup until rearmed.

Before jumping, establish the required CPU/cache, DMA, interrupts and driver
shutdown sequence. An earlier entry can reduce initialized hardware but does
not prove no shutdown is needed. Resolve watchdog ownership across kernels:
the old process's file descriptor cannot become a new kernel's live descriptor.
The replacement kernel must take control in time, using a tested hardware/API
sequence. Do not blindly disarm it or assume its 30-second timeout resets.

Validation failure before the jump can immediately exec stock. Failure after
the jump requires a reset; the persistent latch makes the subsequent normal
boot select stock. UART logging is especially useful for this stage because
stock SSH cannot remain available while a second kernel is taking over.

## 5. Prove a complete OpenWrt system

Confirm the new kernel identity and OpenWrt init as host PID 1, then LAN SSH,
storage, DHCP/DNS/firewall, WAN, both radios, calibration and acceleration.
Test warm/cold boots and the deliberate failed-trial path back to stock.
Add a positive boot confirmation only after management and required hardware
are healthy. A launcher marker or kernel-start message is not confirmation.

## 6. Persistent root and robust updates

After the RAM-root trial works, select storage from a verified live inventory.
Use complete matching kernel/DTB/rootfs image sets, inactive-slot updates,
integrity checks, a trial state and explicit success confirmation. Keep the
last confirmed image and stock recovery available. Add OpenWrt controls for
update, rollback and booting stock; isolate custom payload updates from stock
bootloader/firmware updates.

Version each milestone separately. Keep v0.1.0-probe as the recoverable baseline;
do not change its behavior silently under the existing release/tag.
