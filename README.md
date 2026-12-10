# PYD1

PYD1 runs OpenWrt 25.12.6 on the Jio JIDU6801 with a NAND-backed root and
writable overlay. It starts after the stock boot chain and keeps stock
firmware available for recovery.

## Choose a web interface

| LuCI | MaxNet | MoCI |
| --- | --- | --- |
| <a href="https://upload.wikimedia.org/wikipedia/commons/4/4b/LuCI_Interface%2C_OpenWRT_25.12.2.png"><img src="https://upload.wikimedia.org/wikipedia/commons/4/4b/LuCI_Interface%2C_OpenWRT_25.12.2.png" width="250" alt="LuCI firewall settings on OpenWrt 25.12.2"></a> | <a href="https://raw.githubusercontent.com/ohhmax/maxnet/668dd4f5991acff7bcf81a0968e11b6954769630/docs/images/desktop_dark.png"><img src="https://raw.githubusercontent.com/ohhmax/maxnet/668dd4f5991acff7bcf81a0968e11b6954769630/docs/images/desktop_dark.png" width="250" alt="MaxNet dark dashboard showing a network topology"></a> | <a href="docs/screenshots/moci-dashboard.png"><img src="docs/screenshots/moci-dashboard.png" width="250" alt="MoCI demo dashboard showing network status and traffic"></a> |
| Standard OpenWrt interface for status and configuration. | MaxNet dashboard for status. Configuration uses LuCI. | MoCI for status and configuration, with LuCI available for recovery. |
| [LuCI installer release](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/releases/tag/pyd1-openwrt-25.12.6-preview.2) | [MaxNet repository](https://github.com/dexapro-on-lexapro/pyd1-jidu6801-maxnet) · [MaxNet installer release](https://github.com/dexapro-on-lexapro/pyd1-jidu6801-maxnet/releases/tag/pyd1-maxnet-25.12.6-preview.1) | [MoCI repository](https://github.com/dexapro-on-lexapro/pyd1-jidu6801-moci) · [MoCI installer release](https://github.com/dexapro-on-lexapro/pyd1-jidu6801-moci/releases/tag/pyd1-moci-25.12.6-preview.1) |

Select a screenshot to enlarge it. These examples show LuCI on OpenWrt
25.12.2, the upstream MaxNet dashboard, and MoCI with simulated demo data.
[LuCI screenshot by Paowee, GPL-2.0-or-later](https://commons.wikimedia.org/wiki/File:LuCI_Interface,_OpenWRT_25.12.2.png) ·
[MaxNet screenshot gallery](https://github.com/ohhmax/maxnet/tree/v2.2.68-b68/docs/images) ·
[HudsonGraeme's MoCI demo](https://hudsongraeme.github.io/MoCI/)

## Installation

The steps below use the LuCI installer.

Requires a **stock JIDU6801 with root shell access**. R3.0.1 goes straight
to installation preflight. Other stock JIDU6801 releases continue if the
handoff compatibility checks pass. If `ubi2` lacks space, the installer
asks before permanently deleting a sole legacy `openwrt` volume.

> [!CAUTION]
> The NAND image has passed a warm reboot on R3.0.1. Preview 2's new
> compatibility and volume replacement paths still need a JIDU6801
> hardware trial.

1. Download the installer archive and SHA-256 file. Verify the archive and
   copy it to `/tmp` on the router. [GitHub prerelease](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/releases/tag/pyd1-openwrt-25.12.6-preview.2)
2. Run these commands from the router's stock root shell.

   ```sh
   cd /tmp
   tar -xzf pyd1-jidu6801-openwrt-25.12.6-stock-preview.2.tar.gz
   sh pyd1-install/install-stock.sh
   ```

3. After reboot, open LuCI and set a root password. [LuCI](http://192.168.1.1/cgi-bin/luci/)

See the [quick-start guide](docs/QUICKSTART.md) for storage requirements, diagnostics, and recovery.

## Validation

- The NAND build booted on one prepared R3.0.1 unit. A committed setting and
  the SSH host key survived an automatic warm reboot.
- Preview 2 passed host tests for firmware selection, ABI mismatches and
  storage confirmation. Hardware validation of these new paths and a cold
  power-cycle test of the NAND installation are pending.
- The earlier RAM build passed unattended cold boots with Wi-Fi and USB
  networking drivers loaded. [Stage F hardware record](docs/STAGE_F_TWO_REGION_AND_PACKAGE_BUILD.md)

See the [deployment and recovery record](docs/DEPLOYMENT.md) and
[roadmap](docs/ROADMAP.md) for the remaining checks.

## Earlier checkpoints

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

See the [pinned source references](docs/HANDOFF_SOURCES.md) for versions and
details. Co-author trailers in the commit history record Claude's assistance
on the earlier handoff work. Codex assisted with the NAND build and installer.
