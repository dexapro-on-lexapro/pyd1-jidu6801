# Stage F — two-region RAM handoff, and a working full OpenWrt build with USB tethering

Continues from `docs/DEVICE_SESSION_2026-11-12.md` (persistent automation, Trial
6 WiFi fix). This document covers, in order: the real engineering problem that
appeared once the payload needed to carry real packages instead of a
diagnostic-only initramfs, the kernel module and userspace changes that fixed
it, and two separate, unrelated bugs that had to be found and fixed before a
bigger package set would actually boot.

## tl;dr for a resuming agent

- **The single-region staging design (`kmod/pyd1_handoff`) could never have
  carried a real package set.** Its proven ceiling was ~72-96 MiB *total*,
  and that's not one knob to turn up: `MAX_CHUNKS` is a compile-time array
  bound, chunks are individual 4 MiB `alloc_pages` calls with no guarantee of
  physical adjacency, and the original allocation loop silently gave up
  after the *first* failed chunk request (fixed, see below). None of this is
  a CMA/`alloc_contig_range` situation either -- stock's kernel
  (`linux-5.4.225`) has `CONFIG_CMA` **off**, confirmed by inspecting its
  `.config` directly, so that whole class of fix is unavailable at staging
  time (staging happens from *stock's* kernel context, not the new one).
- **The real fix: two independent contiguous regions, not one.** The arm64
  boot protocol doesn't require the initrd to be physically adjacent to the
  kernel Image -- only the DTB's `/chosen/linux,initrd-start`+`-end`
  properties need to be correct, and those can point anywhere in RAM. Image
  (small, easy to find a span for) and initrd (potentially much larger) now
  get placed in two separately-found spans. This required coordinated
  changes across three files -- see §1.
- **A real live-device safety finding**: the kernel module's default
  `max_chunks` (raised to 72 during this work) was enough to destabilize the
  *running stock system* badly enough to trigger a hardware watchdog reset
  -- during staging alone, before `go` was ever written. Lowered the
  default to 45 (180 MiB requested) after confirming on-device that this
  stays responsive. This is a real, load-bearing safety constraint for
  whoever tunes this further: check `/proc/meminfo`'s `MemFree` before
  raising it, and prefer testing with a background ping running so
  instability is caught immediately rather than discovered after the fact.
- **Two unrelated bugs found and fixed after the region-split proved
  correct**, each requiring its own real debugging, not just "payload too
  big": an early (~0.035s) kernel oops in `do_populate_rootfs`'s cpio
  unpacking, tied to the bulk/complexity of a larger initramfs (not any one
  package -- confirmed by removing Tailscale alone and seeing the identical
  crash); and a later (~8s) NULL-pointer oops in `nf_defrag_ipv6`'s
  `nf_ct_net_init`, which turned out to be a **leftover kernel Kconfig
  cascade** from this same session's earlier BTRFS/USB-storage module
  experiments (Kconfig options like `CONFIG_RAID6_PQ`/`CONFIG_XOR_BLOCKS`/
  `CONFIG_BLK_CGROUP_PUNT_BIO` that got flipped on via `make oldconfig`
  accepting defaults, and never cleanly reverted after the packages that
  needed them were deselected) -- fixed by deleting the entire kernel
  `build_dir` and forcing a fully fresh kernel config regeneration from
  current package selection only.
- **End state: a genuinely working build** -- WiFi (via the Trial 6 fix,
  `mt7915e` still blocked on stock) plus the complete USB
  tethering/networking stack (`rndis_host`, `ipheth`, `qmi_wwan`,
  `cdc_mbim`/`cdc_ncm`/`huawei_cdc_ncm`, `cdc_ether`, `ax88179_178a`/`asix`,
  `rtl8150`/`r8152`, `usbserial`/`ftdi_sio`/`option`/`usb_wwan`) -- and
  nothing else. Confirmed booting clean, no new errors, on real hardware.
  AdGuard Home, Tailscale, Samba4, filesystem kmods (NTFS3/exFAT/BTRFS/ext4),
  Wireguard, and the terminal/monitoring/printing extras were all tried in
  this session and all removed again -- see §4 for why, if someone wants to
  revisit any of them.

## 1. Two-region staging: the actual fix

### Kernel module (`kmod/pyd1_handoff/pyd1_handoff_main.c`)

- `MAX_CHUNKS` raised 24 → 80 (so more 4 MiB chunks *can* be requested; see
  below for why the actual default is much lower than the max).
- `find_contiguous_run()` renamed in behavior, not name: now finds the best
  **and second-best** maximal runs of physically-adjacent chunks (`run_pa`/
  `run_size` and the new `run2_pa`/`run2_size`), not just the single best
  one. Two maximal runs found this way are, by construction, either the
  same span or fully disjoint.
- New `/proc/pyd1_stage_mem2` device (a near-duplicate of the existing
  `pyd1_stage_mem`, deliberately *not* refactored into a shared
  parameterized implementation -- each pair references its own
  `run_va`/`run_size`/open-busy flag directly, so a bug in one can't
  silently cross-wire into the other).
- `go_write()`'s command format extended: `go <cpu> <image_pa> <dtb_pa>
  <len> [<initrd_pa> <initrd_len>]` -- the original 4-field form still
  works (everything in one region, for small payloads); the new 6-field
  form places the initrd in the second region.
- **The subtle bug that actually blocked the first real fire attempt**:
  which physical span the kernel calls "run1" (the larger one) versus
  "run2" is decided purely by size, with no idea in advance which role
  userspace will want for which span. Userspace's own `pyd1-stage` picks
  whichever arrangement actually fits (see below) -- meaning `image_pa` can
  legitimately equal *either* `run_pa` or `run2_pa` depending on which one
  happened to come out larger on a given boot. The first version of
  `go_write()` still hardcoded `image_pa != run_pa` as a hard requirement,
  silently rejecting (`-ERANGE`, no hang, no crash -- just an instant
  rejected write) exactly the cases where userspace had correctly picked the
  smaller region for the image. Fixed by resolving which kernel-side region
  matches `image_pa` first, then using *that* region's actual
  `va`/`size` for every subsequent step (magic checks, cache flush, dtb
  offset math) -- see the `img_region_pa`/`img_region_va`/
  `img_region_size`/`initrd_region_va`/`initrd_region_size` locals.
- **A second, more serious bug found via a live, loud failure**: the
  original allocation loop in `pyd1_handoff_init()` called
  `__get_free_pages()` in a simple `for` loop and `break`'d on the very
  first failed attempt, even though a failed order-10 allocation does not
  mean no further 4 MiB blocks exist anywhere in RAM. This silently capped
  real runs well below what was actually obtainable (observed: stopping at
  57 of a requested 80, identically across two separate `insmod` attempts,
  with no code path that ever tried past that point). Fixed to keep
  attempting (bounded to `limit * 4`, capped at 4096) until either the
  requested chunk count is reached or the attempt budget runs out, rather
  than giving up on the first miss.

### Userspace (`src/stager.c`)

- `MAX_FILE_SIZE` raised 64 MiB → 256 MiB (a completely separate,
  previously-undiscovered ceiling specific to this tool -- a 79.9 MB initrd
  tripped `digest_file()`'s own sanity check well before anything
  kernel-module-related was even reached).
- `read_stage_info()` now also parses `run2_phys`/`run2_size` from
  `/proc/pyd1_stage` (optional fields -- absent/zero just means "no second
  region available this boot," same as before this change existed at all).
- **Fit-based region assignment, not fixed-by-label**: Image+DTB need only
  a few MiB; an initrd can be far larger than either region. The tool now
  checks both possible arrangements (`run1` for image for `run2` for
  initrd, or swapped) and picks whichever one actually fits, rather than
  assuming the kernel's "run1" is always the right one for the image. If
  neither arrangement fits, it fails loudly with both sizes shown, instead
  of guessing.
- Because of that, which `/proc/pyd1_stage_mem*` file gets which content
  also has to be chosen dynamically (`image_mem_path`/`initrd_mem_path`,
  driven by the same `regions_swapped` flag) -- the kernel's own
  `pyd1_stage_mem` is *always* bound to its own `run1` (the physically
  larger span) regardless of which logical role userspace has assigned it.
  Getting this half right (correct PA bookkeeping) but not the other half
  (which proc file to actually write through) was a real mistake caught
  only by testing, not by inspection -- worth remembering as a category of
  bug to watch for in any further change here.

### Validated, in order, on real hardware

1. `verify`/`layout`/`stage` (no jump) -- confirmed correct region
   assignment and fit logic for several different real run1/run2 size
   pairings, including both the "no swap needed" and "swap needed" cases.
2. A real fire that correctly got rejected (`-ERANGE`, not a hang) by the
   *old* `go_write()`'s rigid `image_pa==run_pa` check -- this is what
   surfaced the bug above; dmesg showed `go_write entry` logged with
   correct values but no further progress, which is what made the bug
   obvious rather than mysterious.
3. A real fire that correctly hung (the expected symptom of `CPU_ON`
   actually firing) and produced `CPU_ON returned rc=0` in the recovered
   pstore log, confirming the jump mechanism itself works end to end with
   two separate regions.

## 2. A real safety finding: staging alone can destabilize stock

While validating larger `max_chunks` values, the live stock system went
fully unresponsive (ping, SSH, and HTTP all stopped answering) purely from
the module **holding** memory during staging -- before `go` was ever
written. The hardware watchdog caught it and the device came back up on
its own as fresh stock, confirming the watchdog is a real safety net even
for problems that happen before the jump, not only for a jump that goes
wrong.

Root cause: at the time, the default was 72 chunks (288 MiB requested).
This device's free RAM is typically ~250-340 MiB depending on uptime
(fragmentation grows with time since boot -- confirmed directly:
`MemFree` was 250 MB after 39 minutes of uptime versus 309 MB on a fresh
boot). Holding the vast majority of free RAM, even briefly, is not safe for
a system that needs to keep running its own services throughout staging.

**Fixed by lowering the default to 45** (180 MiB requested), and validated
with a background ping monitor running throughout a full staging cycle this
time -- stayed responsive, if with a tight final margin (`MemFree` dropped
to ~27-30 kB free... no, ~27-30 **MB** free at the tightest point, not kB;
still responsive via SSH at that point, confirmed). Whoever raises this
again should check `/proc/meminfo` first and watch system responsiveness
throughout, not just at the end.

## 3. Two unrelated bugs, found by elimination, not guessing

Once the region-split mechanism was proven correct, the actual *package*
payload (built to include everything in the user's requested list) still
failed -- but in ways that needed their own separate diagnosis, not just
"make it smaller."

### Bug 1: early cpio-unpack oops, tied to bulk/complexity, not one package

With the full package list (AdGuard Home + Tailscale + Samba4 + filesystem
kmods + USB everything + terminal/monitoring tools), the new kernel oopsed
at ~0.035s, inside `do_populate_rootfs`'s async cpio-unpacking worker,
specifically in `do_symlink` → `clean_path` → `init_stat` → `kern_path` →
`__d_lookup_rcu`, reading an unmapped/garbage-looking address. Removing
AdGuard Home and Samba4 (dropped to a 90.7 MB payload) didn't change it.
**Removing Tailscale too (dropping to a 52 MB payload) produced the
identical crash, at the identical offset** -- which is what rules out any
*specific* package as the cause. The common factor across every failing
build was the sheer bulk/file-count/symlink-count of the larger package
set, not any one file's content.

**Fixed by trimming to just the USB tethering/networking category** (plus
whatever baseline packages were never touched) -- down to a 45.4 MB
initrd. That build got cleanly past this crash point entirely, reaching
real late-boot steps (`kmodloader` loading actual drivers).

This was never root-caused at the kernel-internals level (e.g., a specific
known race in `do_populate_rootfs` under RCU/async-work timing during this
project's non-standard `CPU_ON`-based boot path) -- only empirically
bounded: somewhere between 52 MB (crashes) and 27.3 MB (the original,
long-proven-safe Trial 6 payload) there is a real threshold. 45.4 MB turned
out to be safely under it. Whoever wants to add more packages back in
should expect to re-discover roughly where that line is, probably by
testing sizes between 30-50 MB rather than assuming any one package is the
culprit.

### Bug 2: `nf_defrag_ipv6` NULL deref -- a kernel *config* regression, not a package or size issue

With the trimmed (USB-only) build, booting got much further (~8s, past
`kmodloader` loading real modules) but then oopsed in `nf_ct_net_init`
(`net/ipv4/inet_fragment.c`'s `fqdir_init()` succeeding, but the
`nf_frag->fqdir` pointer it's supposed to populate reading back as
NULL -- `Unable to handle kernel access ... at virtual address
0000000000000048`, which lines up exactly with `struct fqdir`'s
`high_thresh` field offset).

**Isolation test that found the real cause**: paired *today's* freshly
built kernel Image with the *original*, unmodified, long-proven-good Trial
6 `part1.bin` (hash-verified identical to the file used in every successful
trial since Trial 1). This combination also crashed, identically. Since
the original kernel+initrd pairing (the actual Trial 3/6 artifacts) had
*never* hit this, and the original initrd *already contains and autoloads*
`nf_defrag_ipv6.ko` (confirmed directly: `/etc/modules.d/nf-conntrack` is
present in the original build too, so this was never a new addition) --
the only thing that changed was the kernel binary itself. This pointed at a
kernel-level regression, not a packaging/size issue.

**Root cause, confirmed**: this session's earlier, unrelated work (testing
whether BTRFS/USB-storage kernel modules could be added -- see
`docs/DEVICE_SESSION_2026-11-12.md` §5) had run `make oldconfig` against
this exact same persistent build tree (`/tmp/jidu6801-work/stage-c/openwrt`
on `kaveri`) multiple times, accepting defaults for newly-revealed Kconfig
options each time (`CONFIG_RAID6_PQ`, `CONFIG_XOR_BLOCKS`,
`CONFIG_BLK_CGROUP_PUNT_BIO`, and others). Deselecting the packages that
originally needed those options (`kmod-fs-btrfs`, `kmod-usb-storage`, etc.)
does **not** revert kernel-internal Kconfig options that got flipped on as
a side effect along the way -- they just sit there, unused but still
compiled in, until something explicitly resets them.

**Fixed** by deleting the kernel's entire build directory
(`build_dir/target-aarch64_cortex-a53_musl/linux-mediatek_filogic`, via a
root-owned docker container since the files were root-owned from earlier
builds) and rebuilding `world` again -- forcing a fully fresh kernel
`.config` generation from the *current* package selection only, with zero
manual residue. This is a full kernel recompile (slower than the
file-count/package-swap rebuilds elsewhere in this session), but it's the
only way to be sure nothing is left over from ad hoc `.config` surgery.
**Confirmed fixed**: the exact same (trimmed, USB-only) payload that hit
this crash before now boots completely clean.

**Lesson for whoever continues this**: any time this project does manual
kernel `.config` edits + `oldconfig` outside the normal package-selection
flow (as the BTRFS/USB-storage/tun module experiments did), treat that
build tree's kernel config as contaminated for any *other* purpose until
it's been through a clean `build_dir` wipe + rebuild. Don't assume
deselecting a package cleanly reverts everything that selecting it once
touched.

## 4. What's in the final, working build

**Included**: the WiFi fix (Trial 6's `mt7915e`-blocked-on-stock approach,
unchanged), plus the full USB tethering/networking category:
`kmod-usb-core`/`kmod-usb2`/`kmod-usb3` (controllers), `kmod-usb-net` +
`-rndis` + `-cdc-ether` + `-cdc-ncm` + `-cdc-mbim` + `-qmi-wwan` +
`-huawei-cdc-ncm` + `-ipheth` + `-asix` + `-asix-ax88179` + `-rtl8150` +
`-rtl8152`, `kmod-usb-serial` + `-option` + `-ftdi`, `usb-modeswitch`,
`uqmi`, `umbim`. Final payload: ~15.1 MB Image + ~45.4 MB initrd, well
within the two-region staging budget.

**Tried and removed again this session** (all for real, evidenced reasons
above, not arbitrarily): AdGuard Home, Tailscale, Samba4 (all three:
contributed to the bulk that caused Bug 1 -- Tailscale alone was ruled out
as the *specific* cause, but was dropped anyway as part of the overall
trim), the filesystem kmods (NTFS3/exFAT/BTRFS/ext4/`block-mount`/
`fitblk`/`kmod-usb-storage`/`kmod-usb-storage-uas` -- also the direct cause
of Bug 2 via their Kconfig residue), Wireguard (`wireguard-tools`/
`kmod-wireguard`/`luci-proto-wireguard`), and the terminal/monitoring/
printing extras (`ttyd`, `btop`/`htop`, `nlbwmon`, `iperf3`, `tcpdump`,
`ethtool`, `nano`, `curl`, `watchcat`, `p910nd`, `kmod-usb-printer`,
`sqm-scripts`/`kmod-sched-cake`, `ffmpeg`/`minidlna`/`libdrm`/`lame`,
`luci-ssl`/`luci-app-attendedsysupgrade`/etc.).

None of these are proven *impossible* to add back -- AdGuard Home/Tailscale
specifically were shown to not be the Bug-1 cause by themselves; the actual
constraint is the **collective** initramfs size/complexity budget (somewhere
between 27-52 MB, not yet precisely bounded) combined with needing a
**clean** kernel rebuild (no Kconfig residue) every time. Re-adding
anything should go through the same discipline: rebuild from a known-clean
kernel config, test the resulting size against the empirically-unsafe
range already established here, and test live with a background liveness
monitor before trusting it.

## 5. Build artifacts and locations

- Build tree: `kaveri:/tmp/jidu6801-work/stage-c/openwrt` (persistent;
  treat its kernel `.config` as suspect after any future manual Kconfig
  edit -- see §3).
- Final working payload (local, gitignored):
  `pyd1/evidence/jidu6801/stage-c-cleankernel/{Image,handoff.dtb,part1.bin}`.
- Fixed kernel module source: `kmod/pyd1_handoff/pyd1_handoff_main.c`
  (committed). Built `.ko` copies under `pyd1/device-evidence/` are
  gitignored, not committed -- rebuild from source against
  `kaveri:/tmp/jidu6801-work/stage-b/pyd1_handoff_mod/` (sibling
  `linux-5.4.225/` kernel source, matching stock's vermagic exactly) if
  resuming.
- Fixed userspace tool source: `src/stager.c` (committed); rebuild via
  `make build/pyd1-stage` (aarch64 target) and `build/pyd1-stage-host`
  (host, for quick local testing without touching the device).

## 6. Automated/unattended fire: done and validated

`router/autofire.init` has since been updated (and committed, `a1cf251`) to
parse the new `initrd_pa`/`initrd_len` layout fields and fire the 6-field
`go` command. The persisted payload volume (`ubi2`'s `pyd1-payload`) was
replaced in place (files swapped on the existing, already-right-sized UBIFS
volume -- no need to rebuild/resize it, the new 60.5 MB payload fits
comfortably in the existing ~81 MB volume) with the final working build
(WiFi + full USB tethering stack) from §4, hash-verified identical after
copy. The persisted tool binaries at `/etc/pyd1/` (`pyd1-stage`,
`pyd1_handoff.ko`) were updated to the final fixed versions from this
document.

**Validated on real hardware, kill-switch flipped on, fully unattended,
zero manual intervention**: two consecutive automated cold-boot jumps into
this new build, 78s and 135s respectively. Both confirmed via `uname -a`/
`dmesg` to be the real new kernel with WiFi (`mt798x-wmac` loading real
firmware) and the complete USB-net stack (`rndis_host`, `ipheth`,
`qmi_wwan`, etc.) all present and loaded, no new errors. Kill-switch then
turned back off (same technique as before: mount stock's `rootfs_data` from
inside the running new kernel, delete the flag file, reboot) and confirmed
device is back to a clean, known stock state.

## 7. Not yet done

- The actual safe-size threshold for Bug 1 (between 27.3 MB and 52 MB) was
  never precisely bounded -- only shown to be crossed somewhere in that
  range.
- `max_chunks=45`'s margin has now been validated across a few real
  boots/fires (including the two consecutive automated ones above), but
  not stress-tested across many boots or longer uptimes.
