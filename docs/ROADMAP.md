# From the RAM boot to persistent OpenWrt

Target a full OpenWrt router on the JIDU6801 R3.0.1 using the existing
stock-assisted boot. Completion means that OpenWrt owns the kernel, PID 1,
networking, and package management, retains its settings across power loss, and
can recover from a failed update. Keep the signed stock boot and its recovery
path available.

## Verified baseline

- The PID 1 pass-through probe preserved the stock watchdog and recovered to
  the original init path. The Stage D stager verified its payload in RAM.
  [Inspection](INSPECTION.md) · [Stage D](STAGE_D.md)
- Both Wi-Fi radios came up in Trial 6 when the stock driver had left the
  wireless coprocessor untouched. Stage F then booted the final Wi-Fi and USB
  networking RAM image on two consecutive unattended cold starts, in 78 and
  135 seconds. The router was subsequently confirmed back on stock.
  [Trial 6](DEVICE_SESSION_2026-11-12.md) · [Stage F](STAGE_F_TWO_REGION_AND_PACKAGE_BUILD.md)
- Those results cover one R3.0.1 unit. The saved archive contains LuCI,
  `apk`, DHCP/DNS, the firewall, and USB networking. End-to-end WAN
  routing and recovery from an interrupted update remain to be tested.

### Saved Stage F payload

The ignored local directory `evidence/jidu6801/stage-c-cleankernel/` has the
three reference files. The archive reports OpenWrt snapshot
`r0+5-2322e070d`, target `mediatek/filogic`, and contains modules for
`6.18.52`. The saved DTB reports `jiorouter,ax6000-jidu6101` and labels
switch ports 1 through 4 as `lan2`, `lan3`, `lan4`, and `lan1`.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| `Image` | 15,126,536 | `423ca78647f52b49f59a3b530b664e2ca54fd3d9d3f44fc581e159e32f9f6bf3` |
| `handoff.dtb` | 21,398 | `86bce0a02cd15e2f520511af6eac095bf226503748e594302f09dd974e278748` |
| `part1.bin` | 45,371,904 | `53913f162cc9fbc3618304136e60be1cb2a2344a03604a4dc5b935c458ccebd3` |

## 1. Make the OpenWrt build reproducible

1. Capture the final build's resolved OpenWrt config, feed revisions, and
   local patches. The pinned [Stage C recipe](STAGE_BC_BUILD.md) is a starting
   point. The Stage F payload includes later kernel and package changes.
2. Use the Stage F artifact set as the regression reference. Evaluate the
   stable OpenWrt 25.12 line for the maintainable build. On 9 December 2026,
   the published stable tag was `v25.12.6` at
   `64900e756efa667774214f9c6b17c113222e01f7`. The JIDU6801 upstream draft
   only adds a variant label to the existing JIDU6J01 image profile. Keep
   PYD1's build recipe and compatibility checks explicit.
   [OpenWrt downloads](https://downloads.openwrt.org/) · [OpenWrt draft PR #25468](https://github.com/openwrt/openwrt/pull/25468)
3. Base the candidate on the shared Filogic board files and verify the
   physical port labels and factory MAC allocation on the test unit. The
   JIDU6J01 DTS labels LAN1–LAN4 in order, so switching DTS changes the
   mapping relative to Stage F. Check the MFG-derived LAN/WAN MACs on the
   actual DSA interfaces and verify the Factory EEPROM calibration on both
   radios. [Stable DTS](https://github.com/openwrt/openwrt/blob/v25.12.6/target/linux/mediatek/dts/mt7986a-jiorouter-ax6000-jidu6j01.dts) · [Board evidence](https://github.com/Kamalbura/jidu6801-research)
4. Build from a clean Linux checkout with pinned feeds. Export the matching
   kernel, DTB, rescue initramfs, SquashFS root, package manifest, kernel
   ABI, and SHA-256 checksums as one build set. Build the modules from that
   same tree and keep the signed `apk` repositories ABI-compatible.
   Rebuild from the package selections after kernel config changes.

### Local OpenWrt 25.12.6 candidate

The saved Stage F initramfs supplied its installed package list and kernel
ABI. Kaveri's original build tree still held the Stage F `.config` and
build metadata. Its 245 package names and versions match the saved initramfs.
The server's `Image-initramfs` also matches the saved `Image` SHA-256.
A local copy of the config and build metadata is under
`build/stage-f-provenance/`.

The [build recipe](../openwrt/build.sh) assembles the 25.12.6 candidate using
the pinned 25.12.6 ImageBuilder and that release's kernel and packages.
It uses the JIDU6101 DTB, as Stage F did, and applies the JIDU6801 factory
MAC rule when the MFG model matches. The package selection includes Stage F's
USB networking drivers, LuCI, and the USB storage and ext4 drivers for the
later persistent-root trial.

Run `bash openwrt/build.sh` from the project root on the Linux build host.
The build produces `Image`, `handoff.dtb`, a RAM-boot `part1.bin`,
`root.squashfs`, a resolved package manifest, and checksums under `dist/`.
The [persistent-root packing recipe](DEPLOYMENT.md#nand-backed-openwrt-root)
uses the RAM bundle and its matching SquashFS as inputs.

The Kaveri build uses Linux 6.12.112. Its checksums and simulated two-region
staging readback passed on the server. On the board, a one-shot trial and
an automatic warm reboot both reached 25.12.6 with the expected payload
hashes. See the [installation record](DEPLOYMENT.md#installation-record).

## 2. Verify the NAND-backed root

OpenWrt 25.12.6 now boots from a verified SquashFS image with a writable
UBIFS-backed overlay in the dedicated PYD1 volume. The one-shot boot and
automatic warm reboot both passed. A committed setting and the SSH host
key survived the reboot. The confirmed 25.12.6 RAM payload and Stage F
remain available for rollback. A cold power cycle remains to be tested.
[Persistent installation](DEPLOYMENT.md#nand-backed-openwrt-root)

The current bootstrap includes a RAM recovery root. A smaller bootstrap is
a possible follow-up if future image sets need more space.

For an internal install, inventory MTD labels, UBI volume names, and available
eraseblocks on the specific unit. Stage F measured `ubi` as the 140 MiB stock
A/B container and `ubi2` as the separate 90 MiB container that held the PYD1
payload on that unit. Use names to locate volumes. Preserve the stock UBI
volumes, BL2, FIP, environment, Factory and MFG. Use the PYD1 installer path
for its payloads. The sibling profiles' stock NAND upgrade logic targets a
different layout from the proposed PYD1 root.

Budget room for the confirmed build, a candidate, the writable overlay, and
UBI overhead before selecting an internal layout. Two copies of the saved
60,519,838-byte RAM payload already exceed the nominal 90 MiB container,
which is another reason to prototype the smaller bootstrap plus compressed
root.

## 3. Make failed updates recoverable

1. Make the stock service require successful durable arm and consume before
   a candidate handoff. In the Stage F baseline, `autofire.init` ignores
   these exit statuses and arms a fresh trial on each eligible boot. Read
   back the persisted attempt state on the next boot and fall back to the
   last confirmed image or stock when the candidate failed or timed out.
   [Stock service](../router/autofire.init) · [Trial state helper](../src/trial.c)
2. Require a boot acknowledgment tied to the candidate manifest and trial
   ID. Confirm only after mounting the intended writable overlay and
   checking management, networking, and watchdog health. Verify that
   switching back to stock restores the required stock services and Wi-Fi.
3. Write and verify the complete candidate before selecting it. Retain the
   confirmed build and ensure rollback can read its own compatible settings.
   Test power loss during the write, before the first candidate boot, and
   before confirmation.

## Hardware acceptance

| Area | Pass condition |
| --- | --- |
| Boot and storage | Correct board, kernel and PID 1. The first-boot setup and later config changes persist through warm reboot and a full power cycle. |
| Ethernet | Confirm WAN and all four LAN jacks, factory MACs, WAN DHCP, LAN DHCP/DNS, NAT/firewall, and IPv6 forwarding. |
| Wireless | Both bands use factory calibration, accept clients, and pass traffic. Check cold boot after restoring stock Wi-Fi. |
| Management and packages | LAN SSH and LuCI work, and a package from the matching signed feed installs and survives reboot. |
| USB | Verify enumeration and test real tethering traffic on the supported device types being released. |
| Recovery | A corrupt or unconfirmed candidate falls back without repeating indefinitely. Manual stock boot and recovery work with the old OpenWrt image still available. |
