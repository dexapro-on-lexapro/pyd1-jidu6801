# PYD1

PYD1 brings OpenWrt 25.12.6 to the Jio JIDU6801 through the stock boot
chain, with a NAND-backed root and writable overlay. The implementation
and installer are on the
[OpenWrt development branch](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/tree/feature/early-environment).

## Install OpenWrt

The installer targets **stock JIDU6801 R3.0.1 with an existing root
shell**. The bundle includes PYD1. The NAND build and settings persistence
passed a warm reboot on a prepared unit. A fresh-stock installation run
and a cold power-cycle test remain pending.
[Quick-start guide and bundle build instructions](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/blob/feature/early-environment/docs/QUICKSTART.md) ·
[Deployment and recovery record](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/blob/feature/early-environment/docs/DEPLOYMENT.md)

## Original PYD1 probe

This branch contains the `v0.1.0-probe` checkpoint and its build instructions.

The analyzed stock init mounts its overlay during preinit, then execs
`/sbin/procd`. The real JIDU6801 R3.0.1 boot on 10 November 2026 confirmed
that the overlay launcher receives host PID 1, preserves watchdog FD 3, and
executes the original procd. Managed LAN SSH also returned automatically.
See `docs/DEVICE_SESSION_2026-11-10.md` for boot and rollback evidence and limits.

## Build

Requirements: an existing Zig C cross-compiler, native C compiler, Python 3 and
make. No Python runtime is needed on the router. No compiler downloads or SSH
server are needed for this first build.

```sh
make all       # static ARM64 Linux binary
make test      # host process/descriptor/failure tests
make package   # validate ELF, test, create hashed deployment archive
```

Zig's caches stay inside `build/`. Release binaries contain no test path
overrides. Host tests simulate PID 1 behavior and use an exec target that
records the surviving process identity, arguments and descriptors. They do not
prove Linux PID 1 semantics, actual device watchdog behavior or overlay timing.

`VERSION` must match the launcher's embedded version before packaging.
The already prepared `router/dropbear.init` is tracked, so routine builds do
not require a private firmware dump. To regenerate its reviewed boot patch,
run `python3 tools/patch_dropbear_boot.py /path/to/private/stock-dropbear.init`.

Raw device evidence, private overlay backups, build caches, generated packages,
and the personalized local chat-restoration snapshot are ignored by Git.
The sanitized device-session report and validation summary are tracked.

The release delegates every stock invocation mode and argument to
`/rom/sbin/procd`. When entered as PID 1, it records a volatile marker and
preserves WDTFD. No kernel handoff, root switching, auto-reboot or raw flashing
is implemented in this version.

## Layout

- `src/launcher.c`: production launcher plus compile-time host-test seams.
- `router/inspect.sh`: read-only device inventory.
- `router/manage.sh`: guarded preflight, overlay installation and stock restore.
- `router/dropbear.init`, `router/access.init`: reviewed persistent LAN SSH setup.
- `router/verify-probe.sh`: read-only checks after a real host probe boot.
- `tests/`: process and watchdog-descriptor verification.
- `tools/package.py`: ELF validation and reproducible packaging.
- `docs/DEPLOYMENT.md`: staged live-device procedure and recovery limitations.
- `docs/EVIDENCE.md`: reference binaries and the observed init path.
- `dist/`: generated installation archive and checksum; not committed.

The installer deliberately targets only the binaries already analyzed. Hash
checks distinguish a reviewed implementation from an unknown one; they are not
an assertion that R2/R3 firmware requires a different overall architecture.

The connected unit was identified on EN5 at 192.168.31.1. Production launcher
and installer contain no router connection address. Device-session verification
and host polling tools use the explicitly selected unit. SSH build servers can
be used for later kernel/module builds once a server is explicitly selected.

## Credits

- DeX maintains PYD1 and led the hardware validation of the two-region
  handoff and NAND-backed installation. [PYD1 repository](https://github.com/dexapro-on-lexapro/pyd1-jidu6801)
- AK Sharma (AKoo7) published the PSCI RAM handoff, staging tools, and
  OpenWrt patches that formed the basis for the early PYD1 handoff.
  [jidu_autoboot](https://github.com/AKoo7/jidu_autoboot/tree/126bad8e87ad0866c290b591d80c2542b32bdcf7)
- Kamal Bura documented the JIDU6801 board and NAND layout and proposed
  adding the model to the shared JIDU6J01 profile. [Hardware research](https://github.com/Kamalbura/jidu6801-research) · [OpenWrt draft PR #25468](https://github.com/openwrt/openwrt/pull/25468)
- sh3ikh-faisal authored the upstream JIDU6101 board support used by this
  build, and Hauke Mehrtens integrated it into OpenWrt.
  [Upstream board support commit](https://github.com/openwrt/openwrt/commit/daaf5bc69b4dd1e919a8b9d271bb95354aa571b1)
- The OpenWrt, Linux, and mt76 contributors provide the build system, kernel,
  and MediaTek Wi-Fi driver. [OpenWrt](https://github.com/openwrt/openwrt) ·
  [Linux](https://github.com/torvalds/linux) · [mt76](https://github.com/openwrt/mt76)

For versions and provenance, see the [pinned source references](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/blob/feature/early-environment/docs/HANDOFF_SOURCES.md).
