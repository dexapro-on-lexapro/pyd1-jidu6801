# Stage D: Hardened Staging Without Jumping

## Scope and Design

Stage D implements a bounded staging-only interface between kernel and userspace without `/dev/mem`, without CPU offlining, and without any jump/`go` path:

- **Kernel staging module ([`kmod/pyd1_stage/pyd1_stage.c`](../kmod/pyd1_stage/pyd1_stage.c)):**
  - Compiled against `linux-5.4.225` + live `/proc/config.gz` (`gcc 8.4.0`), SHA256 `0c98d0a26db1287ff27f8b96f514bbb2264a827bc463bc23d0984104d1cce239`.
  - Allocates contiguous `4 MiB` order-10 pages (`max_chunks=24`) with `GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN | __GFP_RETRY_MAYFAIL`.
  - Exposes mode-`0600` `/proc/pyd1_stage` (status + `"zero"` command) and mode-`0600` `/proc/pyd1_stage_mem` (`open`/`release` single-opener mutex guard, bounds-checked `llseek`/`read`/`write` strictly restricted to `[0, run_size)`).
  - Zeroes and frees all pages on `rmmod` or initialization failure.
- **Hardened userspace stager ([`src/stager.c`](../src/stager.c)):**
  - Static AArch64 ELF (`build/pyd1-stage`, SHA256 `8e5d11a9a202aab4effa7cd29930fe36ae6dd469131567e66a82c35737e55422`).
  - Explicit subcommands `verify`, `layout`, `stage`; unknown modes/flags exit `2` with no side effects.
  - Validates board identity (`/rom/etc/openwrt_release`), `key=value` manifest lengths/SHA256, ARM64 `Image` magic (`ARMd`), `text_offset`, `image_size` footprint, plain CPIO `initrd` magic (`070701`/`070702`/`070707`), and DTB bounds (`totalsize`, struct/strings/rsvmap subtraction-checked offsets, NUL-terminated names, `/chosen` 8-byte `linux,initrd-start`/`end`).
  - Checks `run_pa` 2 MiB alignment, RAM window `[0x40000000, 0x60000000)`, non-overlap with static `ramoops/secmon` and `wmcpu/wocpu` reservations, and overflow-safe payload fit.
  - Writes `Image`, zeroes gap 1, writes `initrd`, zeroes gap 2, patches DTB in memory, writes DTB, and reads back the full staged range from `/proc/pyd1_stage_mem` to verify SHA256, CRC32, and all zero-gap bytes.

## Verification

- **Host tests (`make test`):** 24/24 tests pass (18 launcher/package tests + 6 stager suites in [`tests/test_stager.py`](../tests/test_stager.py) covering round-trip patching, unknown mode/flag rejection, truncated/bad Image/initrd/FDT bounds, manifest/board mismatches, unaligned `run_pa`, reserved overlap, and insufficient `run_size`).
- **Live JIDU6801 R3.0.1 validation:**
  - Staged the Stage C `AKoo7` payload (`Image` `15,061,000` bytes, `part1.bin` `27,330,560` bytes, `handoff.dtb` `21,442` bytes) into `/tmp/pyd1-stage-d/`.
  - `pyd1_stage.ko` allocated `96 MiB` (`0x6000000`) contiguous at `run_phys=0x49400000`.
  - `pyd1-stage layout` placed `Image` at `0x49400000`, `initrd` at `0x4a400000`, `dtb` at `0x4c000000` (`total=0x2c053c2`).
  - `pyd1-stage --go` rejected (`unknown mode: --go`).
  - `pyd1-stage stage` completed write, DTB patch (`patched_dtb sha256=8d1b29393122f4fd2d5f66bfa8fac1574105117f515864dd2ff6f3c42e0a645b crc32=e358c96e`), and full readback SHA256/CRC32/zero-gap verification in ~11.3 s (`dmesg` `3424.326 s` -> `3435.668 s`), followed by clean `rmmod pyd1_stage`, unchanged host PID 1 `/rom/sbin/procd`, and running `mtk-wdt` watchdog.

## Next Gate (Stage E)

One explicitly armed OpenWrt initramfs trial (UART serial capture, durable consumed-attempt latch on `/overlay`, verified driver/IRQ/DMA/CPU quiesce sequence, and cross-kernel `mtk-wdt` watchdog takeover timing).
