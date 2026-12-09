# JIDU6801 handoff source investigation

## Source provenance

Use online JIDU sources. Kaveri's route recovered after an initial timeout,
but the user excluded its older project and directed online JIDU tree discovery.
No Kaveri image/module/source is accepted as handoff provenance here. This work
is separate from JCOW414. Public sources were inspected without running their
installers, stagers or modules.

| Source | Pinned revision | Role |
| --- | --- | --- |
| [AKoo7/jidu_autoboot](https://github.com/AKoo7/jidu_autoboot) | 126bad8e87ad0866c290b591d80c2542b32bdcf7 | JIDU6801 PSCI RAM-handoff module/stub, stager and OpenWrt patches naming upstream base 820fbf4. |
| [Kamalbura/jidu6801-research](https://github.com/Kamalbura/jidu6801-research) | 3ad589c3582d1eb2778dc919a5464f3ffba9be37 | Board evidence; current patch adds 6801 as an alternate variant of shared jidu6j01. |
| [OpenWrt upstream](https://github.com/openwrt/openwrt) | 3d5a743f1f0cb77aed8ed63b2f9aa75700b4322c (main observed) | Candidate build source, not yet prepared/built for this milestone. |
| [hanwckf/immortalwrt-mt798x](https://github.com/hanwckf/immortalwrt-mt798x) | 740103d655bcee6da7bc3b49b1cfdfdee4cd5bb6 (openwrt-21.02 observed) | Candidate MediaTek vendor family, not an identified JIDU6801 stock build. |

The current Kamalbura patch changes only the image variant list and reuses
mt7986a-jiorouter-ax6000-jidu6j01. Older prose describes a separate 6801 DTS;
prefer the actual pinned patch. AKoo7 instead adds a separate device using
jidu6101 plus LAN/boot-ack files. These are distinct source recipes. Shared
6801/6401/6601/6701 hardware supports the 6j01 platform basis, while the 6801's
authenticated stock boot still requires the RAM handoff approach.

## Stock-kernel dependency

The reference module targets vendor Linux 5.4.225, matching the running stock
version, but does not ship the author's stock kernel tree or tested .ko.
Exact headers, config, vendor patches, symbol ABI and build identity must be
recovered before loading a module: version/vermagic alone are insufficient.
The MediaTek tree above is a candidate, not a verified substitute. No exact
stock build tree or tested handoff module was located in this checkpoint.

## Read-only comparison with this unit

The running stock DTB was read through /sys/firmware/fdt and decoded with dtc.
DTB SHA256: 8e551b695196b165a860424ca926d772856774da8653c94325d8f45a31f4ccc1.
It defines RAM [0x40000000, 0x60000000), PSCI 0.2 with the SMC conduit, and:

| Reservation | Start | Exclusive end | no-map |
| --- | --- | --- | --- |
| ramoops | 0x42ff0000 | 0x43000000 | absent |
| secmon | 0x43000000 | 0x43030000 | present |
| wmcpu | 0x4fc00000 | 0x4fd00000 | present |
| wocpu0 | 0x4fd00000 | 0x4fd40000 | present |
| wocpu1 | 0x4fd40000 | 0x4fd80000 | present |
| wocpu data | 0x4fd80000 | 0x4ffc0000 | present |

The reference's numeric cache-flush ranges avoid these observed reservations.
Its middle range starts at 0x43040000, leaving an extra 64 KiB after secmon,
and ends at 0x4fc00000; one comment disagrees with the numeric start. This
comparison does not prove allocation/cache/DMA safety, CPU transition or
watchdog takeover. Early driver state still needs the inspection boot.

Live storage checks established mtd6 is attached as ubi1, with ubi1_0 named
**openwrt** and 86,089,728 data bytes. It is not the reference handoff blob,
despite having the same /dev/ubi1_0 device name. No mount/content write was
performed. Do not format it or invoke the reference stager against it.

## Findings before reuse

- Stager: hardcoded payload device, incomplete DTB bounds checks, and unsupported
  argument modes that can fall through into staging writes.
- Module: up to 24 allocations of 4 MiB; payload overflow/bounds handling and
  proc/stub allocation cleanup require review/hardening.
- Late hook: stock Wi-Fi unloading and CPU1-3 offlining are required in the
  reported working path. Early entry may reduce shutdown but must be measured.
- Watchdog: the old descriptor cannot become a live descriptor in a new kernel;
  the replacement must take over hardware within the actual timeout.
- Trial confirmation: the reference's startup token is insufficient for our
  goal; confirmation must require healthy management and required hardware.

Next: finish inspection validation, identify the actual stock build dependency,
prepare a pinned 6j01-based RAM-root diagnostic image with correct MAC/calibration
handling, then validate staging without jumping. The one-shot handoff and
durable failure-to-stock latch remain later roadmap gates.
