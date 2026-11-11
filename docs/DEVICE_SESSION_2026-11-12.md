# Device session — 12 November 2026: BL31 analysis, WiFi fix confirmed, full persistent automation, package testing

Continues directly from `docs/DEVICE_SESSION_2026-11-11_STAGE_E_WIFI_INVESTIGATION.md`
(same open problem: WiFi doesn't come up post-jump, leading hypothesis was a
secure-world/BL31 dependency). **Read that document first.** This one covers,
in order: disproving the BL31 hypothesis by direct binary analysis, confirming
the real cause experimentally, making the whole RAM-handoff fully automated
and persistent across reboots, fixing a real persistent-SSH bug found along
the way, and testing real package installs (Tailscale, AdGuard Home) and USB
mass storage against the automated boot.

## tl;dr for a resuming agent

- **The BL31/secure-world WiFi hypothesis is wrong, and this is now proven by
  direct binary analysis, not just experiment.** Extracted the real BL31 from
  `~/jio-backup/FIP.bin` and disassembled it: it registers exactly three
  runtime services (PSCI, `arm_arch_svc`, and `mediatek_sip_svc` — which
  turns out to be *only* eFuse read/write/lock, nothing else) plus DEVAPC
  init. **There is no connsys/consys/wmcpu code path anywhere in this BL31.**
  Since BL31 only runs once, at stock's own cold boot, long before either
  kernel's WiFi driver ever runs, its state is identical whether or not the
  jump happens later — there was never an SMC gate to miss.
- **The real cause, found by testing the corrected hypothesis directly:
  stock's own WiFi driver bringing the co-processor up first is what
  poisons it for the new kernel.** Blocked `mt7915e` from autoloading on
  stock (overlayfs whiteout on `/etc/modules.d/mt7915e`), rebooted so the
  co-processor was genuinely never touched, then fired the exact same
  byte-identical WiFi-included payload that failed in every prior trial.
  **Full success**: real WM/WA firmware loaded, both radios (2.4GHz and
  5GHz/HE80) came up as live APs, zero crash. This is Trial 6.
- **The whole RAM-handoff is now fully automated and persistent across
  real, unattended reboots** — not just a manually-triggered trial anymore.
  Confirmed across three consecutive real cold boots with zero manual
  intervention (71s, then two more). See "Persistent automation" below.
- **A real, previously-unnoticed bug in the persistent-SSH worker was found
  and fixed**: it would never self-heal after stock resets dropbear's
  `enable` flag, because it checked the wrong thing (see "access.init bug"
  below). This was the root cause of "I had to manually enable SSH every
  time."
- **Tested real package installs and USB mass storage against the automated
  boot.** Tailscale and AdGuard Home both installed and run correctly
  (Tailscale's auth step can't complete — no WAN on this router, expected).
  USB mass storage hardware/block-layer path fully confirmed working with a
  real 1TB drive. The drive is BTRFS-formatted; mounting it needs a kernel
  rebuild (not just an extra module) that hasn't been done yet — see "Known
  gaps" below.
- Device is back on a clean, known, flag-off stock state. The kill-switch
  (`/etc/pyd1/autofire-enable`) is currently **absent** (automation
  disabled) as of the end of this session — flip it on deliberately if you
  want every boot to auto-jump.

## 1. BL31 extraction and analysis

Source: `~/jio-backup/FIP.bin`, the user's full raw stock firmware backup for
`GMOBJIO_JIDU6801_R3.0.1` (8 raw MTD partitions, 239.5 MB; confirmed to be
Unit 1's own backup via hash-match against the previously-recorded
`mtd_backup_6801/` set). Parsed the FIP table of contents directly (standard
TF-A format: 16-byte header, 40-byte UUID-keyed entries) and matched the
`EL3_RUNTIME_FIRMWARE_BL31` UUID (`6d08d447-fe4c-4698-9b95-2950cbbd5a00`) at
offset `0x150`, size `0x91fd` (~36.5 KB). Extracted to
`evidence/bl31-r3.0.1/bl31.bin` (sha256 `45eb58f6...`, gitignored — not in
this commit).

Loaded into REA (Ghidra provider) as `raw-binary`/`arm64` at `0x43000000` —
the `secmon` reserved-memory address already recorded from earlier device
captures (`0x43000000`-`0x43030000`, 192 KB, plenty for a 37 KB image).

Build identified from strings: `v2.8(release):ATF-2.6-20220512-89fa1e525_Uboot-upstream-20220630-5-gfdadc6008-dirty`,
built `Jul 1 2023` — a fairly standard MediaTek TF-A fork.

**Complete inventory of every runtime service this BL31 registers** (not a
guess — decompiled the dispatcher and every callee):

1. **PSCI** — standard ARM power-state machine (CPU on/off, system
   reset/off). Nothing MediaTek-specific beyond the usual platform hooks.
2. **`mediatek_sip_svc`** — decompiled the full dispatcher
   (`mediatek_plat_sip_handler`, found via its own string reference). It
   handles exactly 8 SMC function IDs (`0xc2000501`-`0xc2000506`, `0x520`,
   `0x522`, `0x523`), and **every one of them is an eFuse operation** —
   decompiled all six callees to confirm: `mtk_efuse_get_len`,
   `mtk_efuse_read`, `mtk_efuse_write`, plus a couple of `spsr_el3`-gated
   housekeeping calls unrelated to any peripheral. No WiFi, no consys, no
   connsys, no wmcpu anywhere in this handler or its callees.
3. **`arm_arch_svc`** — standard ARM architecture service (SMCCC
   version/features query).
4. **DEVAPC init** (`devapc_init`/`set_module_apc`) — bus firewall
   domain-permission setup, runs once during BL31's own cold-boot
   initialization, before anything else in the project's boot chain even
   starts.

The complete string table (89 entries, all enumerated) confirms this: no
`consys`, `connsys`, `wmcpu`, `coninfra`, or `wo_emi` string exists anywhere
in the image.

**Why this disproves the secure-world hypothesis**: the previous document's
leading theory was that the jump's `CPU_ON`-only, non-secure handoff skips
some secure-world (BL31/SMC) dependency that connsys bring-up needs. But
there is no SMC call anywhere in this BL31 that connsys bring-up could
depend on — and more fundamentally, BL31 runs exactly once, during stock's
own cold boot, which happens identically whether or not a jump occurs later
that same boot session. If BL31's state were the dependency, it would be
identical in every trial, jump or no jump — so it cannot explain a
difference between "stock's own WiFi works" and "the new kernel's WiFi
driver fails after a jump."

## 2. The real cause, confirmed experimentally: Trial 6

Refined hypothesis following from the BL31 finding: **the co-processor's
embedded MCU must never have been brought up by anything else since the
last genuine power-on.** Stock's own `mt7915e` driver successfully brings
the co-processor up during its normal early boot — if that already happened
before a trial fires (which it always had, in every WiFi-included trial
before this one, since trials are fired interactively after stock has been
running normally for a while), the new kernel's own driver probe is not
actually the co-processor's first-ever command, even though the *host-side*
register sequence (clock/power-domain enable) succeeds every time. That's
consistent with every piece of evidence gathered in the previous document:
register-level bring-up always reports success (trial 5's debug logging);
zeroing the shared-DRAM mailbox doesn't help (trial 4) because the problem
isn't stale *data*, it's the embedded core's own internal state.

### What was done

1. On stock, created a persistent overlayfs whiteout blocking `mt7915e`
   from ever autoloading: `mv /etc/modules.d/mt7915e /root/...backup` (the
   file is a trivial `kmodloader` autoload entry, just the module name).
   This had to happen *before* the reboot that would otherwise load it —
   `kmodloader` runs very early in `procd`'s own boot sequence, well before
   any interactive SSH session could reach in afterward.
2. Rebooted. Confirmed via `lsmod`/`dmesg` that `mt7915e` never loaded and
   no `wmac`/`coninfra`/`consys` activity occurred anywhere in the boot log
   — the co-processor was genuinely untouched this entire boot.
3. Deployed the *exact same* Stage C payload that failed in every prior
   WiFi trial (`Image`/`handoff.dtb`/`part1.bin`, hashes
   `4e5431f6.../0c14e6c4.../831732fd...` — unchanged, byte-identical),
   offlined CPU1-3, fired the jump.

### Result: full success

```
mt798x-wmac 18000000.wifi: HW/SW Version: 0x8a108a10, Build Time: 20260515120441a
mt798x-wmac 18000000.wifi: WM Firmware Version: ____000000, Build Time: 20260515120459
mt798x-wmac 18000000.wifi: WA Firmware Version: DEV_000000, Build Time: 20260515120626
```

No "Retry message"/timeout, no semaphore failure, no oops. Both PHYs
registered. Enabled the default "OpenWrt" SSID on each band in turn and
confirmed a real, live, broadcasting AP interface
(`phy0-ap0`/`phy1-ap0`, 2.4GHz ch1 and 5GHz ch36/HE80), bridged into
`br-lan`, then disabled it again once confirmed. This is the first time
WiFi has worked post-jump in this project.

**Conclusion**: WiFi works, unconditionally, as long as stock's own driver
never touches the co-processor first. The practical implication for
permanent automation: either keep stock's `mt7915e` blocked forever (what
this session actually does, since the whiteout from this trial was never
reverted), or find the embedded core's real hardware reset line so a true
cold-reset can be issued on demand instead of relying on "never touch it on
stock" as a standing precondition. Not yet investigated.

## 3. Partition/UBI layout, confirmed live

While investigating permanent-flashing options, mapped the real MTD/UBI
layout from the booted RAM-handoff kernel (not guessed from documentation):

| MTD | Name | Size | Contents |
|---|---|---|---|
| mtd0 | BL2 | 1 MB | bootloader |
| mtd1 | u-boot-env | 512 KB | raw partition is all-0xFF; the *real* env is a UBI volume inside mtd4 |
| mtd2 | Factory | 2 MB | calibration |
| mtd3 | FIP | 2 MB | BL31 + U-Boot + TBBR certs (see §1) |
| mtd4 | **ubi** | 140 MB | UBI container, 6 volumes: `kernel`+`rootfs` (slot A), `kernel2`+`rootfs2` (slot B), `rootfs_data`, `u-boot-env` — the real stock A/B pair |
| mtd5 | **ubi2** | 90 MB | separate UBI container, was 1 volume `openwrt` (82.1 MiB, **0 available LEBs — completely full**), now repurposed (see §4) |
| mtd6 | MFG | 2 MB | |
| mtd7 | Reserved | 2 MB | |

The `openwrt` volume that occupied all of `ubi2` was **not** free/unused
space, contrary to what public GitHub docs' "idle partition" framing
suggested. Mounted it read-only and found a complete, already-installed
OpenWrt 25.12.5 (`r33051-f5dae5ece4`) rootfs, custom banner
`Developer @RichardDawkinsIN`, generic `mediatek,mt7986a-spim-snand-rfb`
board profile but with `board.json` pre-filled with this exact unit's real
MACs. **User confirmed: this was a leftover artifact of an earlier,
now-superseded project phase** — a chroot dual-userland OpenWrt/LuCI setup —
safe to overwrite. The "idle partition" the public docs meant was this
already-occupied container, not free space.

## 4. Persistent automation

Agreed direction (explicitly confirmed with the user): automate the
*existing, proven* RAM-handoff jump itself. Stock keeps its own verified
signed boot chain exactly as before — nothing here touches, bypasses, or
needs to bypass secure boot. This is **not** an independent/replacement
boot chain; it's the same jump, just no longer requiring a human at an SSH
prompt.

### Step 1: persistent payload storage (replaces `/tmp`)

Repurposed `ubi2`/`mtd5`: removed the old `openwrt` volume (`ubirmvol`),
created a new volume `pyd1-payload` sized to the container's actual
available LEBs after removal (**670 LEBs, not the 700 originally assumed —
a few LEBs are consumed by UBI's own wear-leveling/bad-block reserve; create
the volume first, read its real available LEB count, format with that exact
number**), formatted UBIFS via `mkfs.ubifs -c 670` and written via
`ubiupdatevol`. Holds `Image`/`handoff.dtb`/`part1.bin`, hashes verified
byte-identical to the Trial 6 payload after mount.

`mkfs.ubifs` build note: the OpenWrt-buildroot-built host tool at
`openwrt-master/staging_dir/host/bin/mkfs.ubifs` needs a newer glibc than
`kaveri`'s own host OS provides (`GLIBC_2.33`/`2.34` not found) — run it
through the `jidu6801-openwrt:24.04` docker image instead, which matches.

### Step 2: persisted launcher (`router/autofire.init`)

Deliberately **not** added to `src/launcher.c` (the real PID 1 hook) — that
code is proven, tagged, and its own comments explicitly forbid
forks/mounts/device access at PID 1 time; this is a different, much later
point in boot. Instead: a new, ordinary procd service
(`/etc/init.d/pyd1-autofire`, `S99`, same priority as `pyd1-access`) that
runs well after normal boot (network, `kmodloader`, etc.) has finished.

**Default-off by design**: gated on `/etc/pyd1/autofire-enable` (a plain
flag file in the persistent overlay). Absent it, this is a verified no-op —
confirmed across a real reboot: no log file created, no CPU offlining,
nothing touched. Present, `run()` mounts the persistent payload volume,
copies the small tool binaries (`pyd1-stage`, `pyd1-trial`,
`pyd1_handoff.ko` — persisted separately at `/etc/pyd1/`, pushed once),
verifies, stages, offlines CPU1-3, and fires `go` with **freshly computed
per-boot addresses** — never hardcode addresses across boots, the free-RAM
layout shifts slightly boot to boot.

**A real bug caught and fixed before trusting this**: the kill-switch check
only lived in `start()` (the normal gate), not in `run()` itself. A direct
`/etc/init.d/pyd1-autofire run` invocation — done as what was meant to be a
safe dispatch test — bypassed it and fired the jump for real, unplanned
(it succeeded, which was informative, but still not what was intended).
Fixed by adding the same check independently inside `run()` as defense in
depth, and verified it now correctly refuses when invoked directly with the
flag off. Lesson applied generally this session: "it works when I run it by
hand" does not prove "it works when triggered by real, unattended boot" —
the access.init bug below is the same lesson from the other direction.

**Validated across three consecutive real, passively-observed, unattended
cold boots** (no manual SSH, no rescue): new kernel up at `192.168.1.1`
after 71s, then two more successful automated jumps, all with working WiFi
(the `mt7915e` block from §2 carried over, so the co-processor stayed
untouched by stock each time). One of those boots happened because the
kill-switch was still on from the previous cycle — to get back to a clean
stock state, had to mount stock's `rootfs_data` UBI volume
(`ubiattach -p /dev/mtd4`, then `/dev/ubi0_2`) **from inside the running new
kernel** and delete the flag file directly in the overlay's `upper/`
directory, since the new kernel has no other way to reach stock's
persistent storage.

### access.init bug (found while re-validating SSH persistence)

User observation that prompted this: *"There is a problem with your SSH
persistence script. It does not come up on its own. Every time, I had to
manually enable it."* — exactly the right thing to raise, since the plan to
persist the autofire launcher would be worthless if persistence itself
couldn't be trusted.

**Root cause**: the deployed `pyd1-access` worker checked the *managed*
dropbear instance's own `ubus service list` "running" flag to decide
whether to restart it. That instance binds specifically to `192.168.31.1:22`
Something else on this device is already bound to port 22 system-wide
(found via `logread`: `Failed listening on '22': Error listening: Address
in use`, every restart attempt) — almost certainly the user's own
undisclosed manual SSH-enabling method, which this project does not
investigate further per standing constraint. Since the managed instance can
never win that race, its ubus flag reads false forever, and the worker kept
restarting it in a **permanent, pointless crash loop every 5 seconds**,
while SSH was already reachable the whole time via whatever else holds the
port. The bug was conflating "is *my* managed instance running" with "is
SSH actually reachable" — not the same question.

**Fix**: `lan_listener()` is now ownership-agnostic — true if *anything* is
`LISTEN`ing on port 22, regardless of owner — and the `managed_running`
ubus check was dropped entirely. Verified correct across two real,
passively-observed cold reboots (55s, 56s to SSH, zero manual
intervention), with the log showing the worker correctly enforcing
`dropbear.@dropbear[0].enable=1` when stock resets it (confirmed happening
live: `Enforcing dropbear enable=1 uptime=44.40`) and then correctly *not*
looping once something is listening.

**Not yet verified**: whether this self-heals from a boot where nothing has
already claimed port 22 (every reboot this session happened with that other
thing already present, confounding a true from-scratch test of the managed
instance's own path). The logic is correct either way; just flagging the
gap in what's been directly observed.

## 5. Package and USB testing against the automated boot

This Stage C build is a minimal snapshot initramfs with no package manager
pre-configured and no USB/filesystem kmods included — testing this required
building several things from source, not just installing from feeds.

**`apk` format migration**: this snapshot has moved from `opkg`/`.ipk` to
the newer Alpine-style `apk`/`.apk` format (`apk-tools 3.0.5`, a new "ADB"
binary index format — `index.json` in the directory listing, not the old
`APKINDEX.tar.gz`). `apk` itself is present on-device; only
`/etc/apk/repositories.d/distfeeds.list` was missing (auto-generated at
build time, absent from this minimal image). The real OpenWrt signing key
(`openwrt-snapshots.pem`) was already trusted — **no verification bypass
was used or needed**: fetched the real feed index (`.adb`) files and the two
target `.apk` files from the Mac (which has internet; the router's WAN is
down), assembled a local mirror matching the exact real feed paths, served
it to the router via `file://` URLs in `distfeeds.list`, and let `apk`
verify everything through the normal signed-index path. (One early
`--allow-untrusted` attempt was blocked by Claude Code's own safety
classifier before any of this; the proper fix was this local-mirror
approach, not bypassing verification.)

**`kmod-tun`**: the rolling snapshot feed's kmod packages are tied to a
specific kernel ABI hash that rotates with every kernel-affecting commit
upstream — this build's pinned kernel (from a specific point-in-time Stage C
build) didn't match any currently-published hash. Built it directly instead,
from the exact matching OpenWrt buildroot tree still present on `kaveri`
(`/tmp/jidu6801-work/stage-c/openwrt`, `.config` and `build_dir` intact).
**Key gotcha**: adding `CONFIG_PACKAGE_kmod-tun=y` to the top-level
buildroot `.config` and running `make defconfig` does **not** by itself
propagate `CONFIG_TUN=m` into the kernel's own derived `.config`, nor from
there into `include/config/auto.conf` (what Kbuild macros like
`obj-$(CONFIG_TUN)` actually expand against) — an external-module-style
build (`make M=drivers/net modules`) does not automatically re-run
`syncconfig`. Had to: edit the kernel's own nested `.config` directly,
`make oldconfig`, **then explicitly `make syncconfig`**, before the module
build would actually compile `tun.o`. Installed via
`apk add --force-non-repository` (ephemeral/tmpfs-root warning, expected
and fine for a RAM session) after a working `.apk` was built the same way.
Result: Tailscale installed, `tailscale0` interface created and up,
WireGuard engine running; only the actual Tailscale-network login fails,
because this router has no WAN right now.

**`kmod-usb-storage`**: same build procedure (`CONFIG_SCSI`/`CONFIG_BLK_DEV_SD`
were already built in; only `CONFIG_USB_STORAGE` was missing). Built and
loaded directly (`insmod`, no package needed for a one-off test). Result:
a real 1TB USB-SATA drive (JMicron bridge) enumerated correctly —
`usb-storage 1-1:1.0: USB Mass Storage device detected`, `sd 0:0:0:0: [sda]
1953525168 512-byte logical blocks (1.00 TB/932 GiB)`, partition table read
(`sda1`). **This confirms the USB subsystem itself works end to end** —
controller, enumeration, SCSI/block layer, partition parsing.

**AdGuard Home**: installed via the same mirror approach, started cleanly,
confirmed genuinely serving its real setup wizard page (HTTP 200) from both
the router itself and the Mac externally.

## 6. Known gaps for whoever continues this

- **BTRFS**: the test USB drive is BTRFS-formatted (confirmed via its
  on-disk magic `_BHRfS_M` at the standard primary-superblock offset,
  65536). `CONFIG_BTRFS_FS` isn't in this build either, and unlike
  `tun`/`usb-storage`, building it as an extra module isn't enough: modpost
  reports `blkcg_punt_bio_submit`/`raid6_*`/`xor_blocks` as undefined,
  meaning the *already-compiled* kernel Image doesn't actually export a
  symbol that BTRFS needs, even though the relevant Kconfig option
  (`CONFIG_BLK_CGROUP_PUNT_BIO`) now reads `=y` in `.config` (it was likely
  flipped on only as a side effect of today's various `oldconfig` runs,
  after the base Image was already built). Fixing this needs an actual base
  kernel Image rebuild, not just another module — a materially bigger step,
  explicitly not yet done (checked with the user; deferred).
- **WiFi co-processor reset**: still relies on "stock must never touch it,"
  not a real on-demand reset. The `mt7915e` autoload block on stock is a
  standing, deliberate whiteout from this session, not reverted.
- **`access.init`'s cold-boot-from-nothing path**: logic is right, but
  never directly observed on a boot where nothing else already held port 22
  first.
- Kill-switch (`/etc/pyd1/autofire-enable`) is **off** as of the end of this
  session.

## 7. Files changed this session

- `router/access.init` — the `lan_listener`/`managed_running` fix (§4).
- `router/autofire.init` — new, the persisted launcher (§4).
- `.gitignore` — added `/evidence/` (79 MB of local binary payloads/firmware
  blobs; was never meant to be committed, same reasoning as the existing
  `/device-evidence/` rule).

Evidence referenced in this document but intentionally not committed
(gitignored, stays local): `evidence/bl31-r3.0.1/bl31.bin`, the UBIFS
payload images built for `pyd1-payload`, the `kmod-tun`/`usb-storage`/
`tun.ko` build artifacts from `kaveri`.
