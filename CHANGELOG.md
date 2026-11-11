# Changelog

## Unreleased

- **First full, stable boot of the target OpenWrt build from a stock,
  secure-boot-locked JIDU6801 via RAM handoff** (trial 3, WiFi modules
  stripped from the initramfs): real networking, DHCP, DNS, SSH, LuCI, 3 of
  4 CPUs online, ~17 minutes of stable uptime. This is the project's actual
  milestone. The one CPU that didn't come up is fully explained (not a new
  problem — see the device-session doc) and likely fixable via the
  already-present `park_cpu0_off` module param.
- Narrowed the remaining WiFi-driver blocker through two further live
  trials with the full fire sequence unchanged: zeroing the WiFi
  co-processor's shared DRAM regions before firing produced an identical
  crash (disproves "stale shared-memory content"); instrumenting the
  driver's own hardware bring-up sequence with explicit logging showed it
  completes with full success every time (disproves "hardware bring-up
  fails silently"). Leading open hypothesis: a secure-world (ATF/BL31)
  dependency outside what this project's non-secure-only jump can reach.
  Full record: `docs/DEVICE_SESSION_2026-11-11_STAGE_E_WIFI_INVESTIGATION.md`.
- Added `src/memzero.c` (`pyd1-memzero`): reads or zeroes an arbitrary
  physical memory range via `mmap`'d `/dev/mem`, needed because plain
  `read`/`write` on `/dev/mem` fails for `no-map` reserved-memory regions.
- Added `mt76-patches/999-pyd1-debug-wmac-logging.patch`: two `dev_err()`
  calls added to the Stage C build's `mt76` driver source, used for the
  trial above. Not part of this repo's own build; applies to the separate
  OpenWrt tree on the `kaveri` build host. See `mt76-patches/README.md`.

- **First confirmed cross-kernel jump.** Retried the Stage E kernel handoff
  (11 Nov 2026) with the `psci_cpu_off()` fix below, live. CPU3 executed the
  stub and booted an independent second kernel (6.18.52, built from the
  Stage C AKoo7-based OpenWrt tree) that ran its own `init`/`procd`/ethernet/
  module-loading for ~18 seconds before oopsing in the MT76/MT7915 WiFi
  driver during firmware bring-up (`Could not release semaphore` →
  `mt7915_mac_reset_work` → null/read-only write) — captured via the new
  kernel's own kmsg dumper into the same `ramoops` carveout, read back after
  the device self-recovered to stock without a manual reset. The handoff
  mechanism itself (`CPU_ON`, the stub, staging) is now demonstrated
  working; the remaining issue is WiFi-driver firmware handoff, not the
  jump. Added `src/trial.c` (`pyd1-trial`, a durable one-shot arm/consume
  latch guarding against an accidental repeat fire of the same payload) and
  its host tests. Full record, open questions, and suggested next step:
  `docs/DEVICE_SESSION_2026-11-11_STAGE_E_RETRY.md`.
- Fixed a likely root cause of the earlier Stage E trial's silent, un-
  recoverable hang: `kmod/pyd1_handoff/pyd1_handoff_main.c` called the
  kernel's internal `psci_cpu_off()` directly via a raw function pointer, on
  CPU0, outside the hotplug machinery that function assumes is already set
  up. Removed that call path outright; CPU0 now just parks in `WFI` after a
  confirmed `CPU_ON`, with an explicit raw-PSCI-SMC `CPU_OFF` attempt
  available but off by default. Added explicit logging of the `CPU_ON`
  return code on both outcomes (previously only logged on failure, leaving
  that trial's evidence ambiguous). This was committed untested first, then
  verified live as described above.

- Added `router/backup-listener.sh`: a standalone, RAM-only second SSH
  listener (port 2222), meant to be started before any operation that could
  affect the primary port-22 Dropbear listener. Reuses the existing RSA
  host key so its fingerprint can be checked against the one already
  pinned for port 22. Developed and exercised live on 11 November 2026
  during a real recovery: a targeted `kill` of the old unmanaged listener
  left port 22 briefly down (`Connection refused`) before the managed
  instance was brought up; the backup listener provided independent access
  throughout and was used to restart the managed service. See
  `docs/DEVICE_SESSION_2026-11-11.md`.
- Re-verified and reinstalled the `v0.1.0-probe` baseline on the device
  after a reset (host key and state fully regenerated); re-neutralized
  `jHealthCheck` via `router/manage.sh prepare-access`. Takes effect on the
  next boot; no reboot was performed in this session.

## 0.1.0-probe — 2026-11-10

First Git checkpoint of the native JIDU6801 PID 1 pass-through launcher.

- Confirmed real host PID 1 entry on R3.0.1 / Linux 5.4.225, at approximately
  7.9 seconds after boot, followed by exec of original ROM procd.
- Preserved inherited watchdog FD 3 and stock watchdog feeding.
- Fixed persistent LAN SSH with a reviewed overlay Dropbear boot-policy
  change, enable=1, LAN readiness and managed-listener verification.
- Added hash-guarded overlay installation and atomic ROM-symlink restoration.
- Verified three probe warm boots, one corrected stock SSH boot, and an
  explicit stock rollback boot. Automatic SSH returned in all five tests.
- Passed 13 host tests, shell syntax, target ELF checks, package manifests
  and reproducible packaging. BL2 and FIP hashes remained unchanged.

This version performs no custom-kernel handoff or root takeover. Cold power
cycles, power-loss behavior and inaccessible-boot recovery remain untested.
Private dumps, full device logs and overlay backups remain local.
