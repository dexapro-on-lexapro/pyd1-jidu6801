# Changelog

## Unreleased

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
