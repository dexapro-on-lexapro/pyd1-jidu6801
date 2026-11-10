# Stage B & Stage C Build and Verification Record

## Stage B: Stock-ABI Kernel Module (`pyd1_stage.ko`)

- **Target kernel:** `Linux version 5.4.225 (sipjosd01@npe1bjosdevel04) (gcc version 8.4.0 (OpenWrt GCC 8.4.0 r0-4a20c943b)) #0 SMP Fri Apr 4 04:07:10 2025`
- **Build host & environment:** `kaveri` (`jidu6801-kbuild:20.04` container, `aarch64-linux-gnu-gcc (Ubuntu/Linaro 8.4.0-3ubuntu1) 8.4.0`), upstream `linux-5.4.225.tar.xz` with live `/proc/config.gz` (`2d1ffe08e202143f85f87bf885d7cab93f1ea541e8b1ee6160f1ac2c11b4ea56`).
- **Source:** `kmod/pyd1_stage/pyd1_stage.c` and `kmod/pyd1_stage/Makefile` (staging-only contiguous page allocator + read-only `/proc/pyd1_stage`; no `go` interface, no `psci_smc`, no cache flush, no `/dev/mem`).
- **Stripped module SHA256:** `7091b3cc67e9c1884cecf4b639792cde43bd6d42e096c8869f89847a29dc64c0` (`11K`).
- **ABI verification against stock `/lib/modules/5.4.225/leds-gpio.ko`:**
  - `vermagic=5.4.225 SMP mod_unload aarch64` (no `modversions`, no `retpoline`).
  - `.gnu.linkonce.this_module` size `0x340` (`832` bytes), align `64`, `.note.Linux` size `0x18` (`24` bytes).
  - Relocations match stock offsets: `init_module` at `+0x150`, `cleanup_module` at `+0x318`.
- **Controlled live load/unload test on JIDU6801 R3.0.1:**
  - `insmod /tmp/pyd1_stage.ko max_chunks=2`: allocated `8 MiB` contiguous at `pa=0x4ec00000`, `va=0xffffff800ec00000`; `rmmod` cleanly released 2 chunks.
  - `insmod /tmp/pyd1_stage.ko max_chunks=24`: allocated `96 MiB` (`0x6000000`) contiguous at `pa=0x49400000`, `va=0xffffff8009400000`; confirmed `psci_ops=0x0` (expected without `CONFIG_KALLSYMS_ALL`) and `psci_cpu_off=0xffffffc010632ab8`; `rmmod` cleanly released 24 chunks and returned `MemAvailable` to `275116 kB`.

## Stage C: Diagnostic OpenWrt RAM-Root Image (`AKoo7` base)

- **Upstream OpenWrt commit:** `820fbf4a9f74fc264b099778367e83518d0b7410`
- **Applied patches (`AKoo7/jidu_autoboot` `126bad8e87ad0866c290b591d80c2542b32bdcf7`):** `0001`–`0004` (`Device/jiorouter_ax6000-jidu6801`, `board.d/02_network` JIDU6801 `MFG` offset-`0` MAC fix, `99-jidu6801-lan` keeping `192.168.31.1/24`, `handoff-ack`, and `99-jidu6801-fix-macaddr`), with `files/` force-added and image targets touched before build.
- **Feeds:**
  - `packages`: `029728e7cb4f548a49897fee894e7a6632208dd0`
  - `luci`: `a7614a633e88274373e61c28262a2736f1446a7b`
  - `routing`: `ea8633da9c461a9bdc62a0323439d31180762e03`
  - `telephony`: `9bcb6d71db03377ff49ccb099be763add9a5b059`
  - `video`: `92f51f0f3fffa718fc9d3717a5e852e8ddb2b1e7`
- **Build host & output:** `kaveri` (`jidu6801-openwrt:24.04`), build version `r0-2322e07`, archive under `~/jidu6801-build/stage-c-akoo7/` and local `evidence/jidu6801/stage-c-akoo7/`.
- **Artifacts & SHA256:**
  - FIT (`openwrt-mediatek-filogic-jiorouter_ax6000-jidu6801-initramfs-kernel.bin`, `9.6M`): `cda262f36d731376c9d9c15ae6fc9e59d351a61816ed8c2cf50154d67a7a89d5`
  - `Image` (`15,061,000` bytes, magic `ARMd`, `text_offset=0x0`, `image_size=0xec0000`, `flags=0xa`): `4e5431f647c450d0174833d0d94a3962b064fc075bc8dd5610a5db1ea293b975`
  - `part1.bin` (uncompressed plain CPIO initrd, `27,330,560` bytes): `831732fd8166a8448d660ee1cb92a8213b76e42ba96650f3c0b1e91130cfe355`
  - `handoff.dtb` (`21,442` bytes, `totalsize=21442`, `chosen/bootargs` with `loglevel=7 earlycon=uart8250,mmio32,0x11002000`, `linux,initrd-start/end` placeholders, `wifi@18000000` and `watchdog@1001c000` enabled, `MFG` partition label): `0c14e6c4844c0069b810b3541630b9bdb8812da76bc059e30d55e7f10c1fbce4`
- **Offline verification:** `cpio -it < part1.bin` confirmed `init`, `sbin/procd`, `usr/sbin/dropbear`, `etc/board.d/02_network` (`JIDU6801` branch), `etc/uci-defaults/99-jidu6801-lan`, `etc/uci-defaults/99-jidu6801-fix-macaddr`, `etc/init.d/handoff-ack`, and `etc/rc.d/S99handoff-ack` are present inside the built initramfs.
- **Total uncompressed payload size:** `Image + part1.bin + handoff.dtb` ≈ `42.4 MiB`, within the `96 MiB` contiguous RAM run demonstrated by `pyd1_stage.ko`.

## Next Gate (Stage D)

Build and validate a hardened userspace stager and bounded kernel staging interface (Stage D) without any `go` / CPU-offline / jump path, verifying CRC/SHA256 readback, range/alignment/header checks, and clean memory release before stock pass-through.
