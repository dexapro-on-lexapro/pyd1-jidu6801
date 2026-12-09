# PYD1

PYD1 boots a custom OpenWrt kernel and userland after stock firmware starts on
the Jio JIDU6801. On one R3.0.1 unit, the feature branch demonstrated two
consecutive unattended cold boots of the final RAM-root payload, with Wi-Fi
initialized and USB networking drivers loaded. The same unit now boots the
Kaveri OpenWrt 25.12.6 payload with a NAND-backed root and writable overlay.
Settings persistence passed an automatic warm reboot. Cold boot validation
and recoverable updates remain on the roadmap.
See the [Stage F hardware record](docs/STAGE_F_TWO_REGION_AND_PACKAGE_BUILD.md)
and the [deployment and verification record](docs/DEPLOYMENT.md).

For a stock JIDU6801 R3.0.1 with root shell access, see the
[one-script installation guide](docs/QUICKSTART.md).

The packaged `0.2.0-inspect` checkpoint is the PID 1 pass-through probe. It
was verified on R3.0.1 for early environment capture, watchdog retention,
automatic LAN SSH, and stock rollback. `v0.1.0-probe` tags the original
pass-through baseline. See [inspection validation](docs/INSPECTION.md) and
[handoff source provenance](docs/HANDOFF_SOURCES.md).

The analyzed stock init mounts its overlay during preinit, then execs
`/sbin/procd`. The real JIDU6801 R3.0.1 boot on 10 November 2026 confirmed
that the overlay launcher receives host PID 1, preserves watchdog FD 3, and
executes the original procd. Managed LAN SSH also returned automatically.
See `docs/DEVICE_SESSION_2026-11-10.md` for boot and rollback evidence and limits.

## Build

To assemble the OpenWrt 25.12.6 RAM payload and matching SquashFS, run
`bash openwrt/build.sh` on the Linux build host with Docker available. See the
[local OpenWrt build](docs/ROADMAP.md#local-openwrt-25126-candidate) for the
package selection and artifacts.

### PYD1 tools and probe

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

The packaged probe delegates every stock invocation mode and argument to
`/rom/sbin/procd`. When entered as PID 1, it preserves WDTFD and writes a
volatile marker plus the private `/tmp/pyd1-early.txt` environment snapshot.
The later kernel handoff is driven by a separate, opt-in stock init service.

## Layout

- `src/launcher.c`: production launcher plus compile-time host-test seams.
- `router/inspect.sh`: read-only device inventory.
- `router/manage.sh`: guarded preflight, overlay installation and stock restore.
- `router/dropbear.init`, `router/access.init`: reviewed persistent LAN SSH setup.
- `router/verify-probe.sh`: read-only checks after a real host probe boot.
- `router/autofire.init`: opt-in launch of the verified RAM payload.
- `router/backup-listener.sh`: standalone, RAM-only second SSH listener on
  port 2222, started before any operation that could affect the primary
  port-22 listener. See `docs/DEVICE_SESSION_2026-11-11.md`.
- `router/read-handoff-log.sh`: read-only, dumps `/sys/fs/pstore/*` and the
  `/overlay/pyd1` trial-state latch in one place after a reset. The only
  post-mortem available with no live UART; see
  `docs/DEVICE_SESSION_2026-11-11_STAGE_E_RETRY.md` for what it caught.
- `kmod/pyd1_handoff/`: the Stage E kernel-handoff module (`CPU_ON`-based
  jump to a second kernel in RAM). `src/trial.c` (`pyd1-trial`) is its
  durable one-shot arm/consume fire latch, built like the other router
  binaries via `make build/pyd1-trial`.
- `src/memzero.c` (`pyd1-memzero`): reads or zeroes a physical memory range
  via `mmap`'d `/dev/mem`, for regions plain `read`/`write` on `/dev/mem`
  can't reach (`no-map` reserved memory). Built via `make build/pyd1-memzero`.
- `mt76-patches/`: diagnostic patches for the separate `mt76` driver source
  on the jump-target OpenWrt build (not part of this repo's own build —
  see `mt76-patches/README.md`).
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
