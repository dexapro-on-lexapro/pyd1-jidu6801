# Device session — 11 November 2026 (continued): first full OpenWrt boot, then the WiFi investigation

Direct continuation of `docs/DEVICE_SESSION_2026-11-11_STAGE_E_RETRY.md`, same
day, same chat. That document covers the `psci_cpu_off()` fix and the first
live retry (WiFi present, oops in the MT76 driver). This document covers
three further trials run immediately after it. **Read the prior document
first.**

## tl;dr for a resuming agent

- **Trial 3 (WiFi stripped from the initramfs): full, clean, stable boot of
  the target OpenWrt build, for the first time in this project.** Real
  networking (DHCP, DNS, bridge, SSH, LuCI), 3 of 4 CPUs online, ~17 minutes
  of stable uptime before it was deliberately rebooted back to stock. This
  is the actual milestone this project has been working toward.
- The one CPU that didn't come up (physical CPU0) is fully explained and not
  a new problem: it's the direct, understood consequence of the
  `park_cpu0_off=0` default from the previous fix (CPU0 is left "ON" from
  firmware's perspective, so the new kernel's own `CPU_ON` for it is
  correctly refused). Fixable later by setting that module param.
- **Trial 4 (WiFi present, co-processor shared-memory regions zeroed via
  `/dev/mem` before firing): identical crash**, down to near-identical
  millisecond timestamps. This disproves the "stale shared-memory content"
  hypothesis from the previous document.
- **Trial 5 (WiFi present, mt76 driver patched with explicit debug logging
  at the two places that could fail silently): both returned 0 (success).**
  The entire register-level WiFi subsystem hardware bring-up completes
  cleanly every time. This disproves the "hardware bring-up sequence fails
  silently" hypothesis. The real failure is one layer deeper: the
  co-processor's own embedded MCU never responds to its first command, a
  fixed ~5-second timeout later, every single trial, regardless of what
  else is tried.
- **Leading open hypothesis, not yet investigated**: this smells like a
  secure-world (ATF/BL31) dependency. Our jump only resets non-secure
  Linux/EL1 state (`CPU_ON` for one core); it never touches BL31 or the
  secure monitor. If part of this subsystem's real cold-boot sequence is
  gated by secure-world state that only transitions once per physical power
  cycle, stock's own earlier initialization may have already "spent" it in
  a way nothing we do can reset.
- Device is back on stock, intact, confirmed via SSH, after every trial in
  this document. Nothing pending on the device itself.

## Operational notes for whoever continues this

- **`/tmp` on the stock router gets swept by something periodically**,
  independent of anything this project does (not jHealthCheck — that stays
  disabled across these trials; something else, vendor housekeeping most
  likely). Files deployed to `/tmp/pyd1-fire/` and the RAM-only backup
  listener at `/tmp/pyd1-backup*` have both been found gone after sitting
  untouched for roughly 20–30 minutes on an otherwise-undisturbed boot.
  Redeploy everything fresh before each trial; don't assume a previous
  session's files are still there.
- **Getting back to stock after a trial**: a plain `reboot` issued from the
  *new* kernel (once it's up) is cleaner and more reliable than relying on
  the old kernel's own CPU0-park mechanism, and was used between trials 3
  and 4. The signed boot chain is unaffected either way; nothing in flash
  changes.
- **Persistent SSH can take several minutes** to come back automatically
  after a reboot on this unit, sometimes long enough that it looks stuck.
  In this session the user's own separate manual method was used once
  (undisclosed, not investigated, per standing project constraint); on
  other occasions it came back on its own within a few minutes. Don't
  assume a stuck-looking boot is actually stuck — the `pyd1-access` worker
  retries indefinitely (see `router/access.init`).
- The backup SSH listener on port 2222 (`router/backup-listener.sh`)
  protects against mistakes during port-22 operations, same kernel
  instance. **It is not a safety net against the jump itself** — it shares
  fate with everything else on the kernel that fires it, and dies the
  instant that kernel's networking is torn down, same as the primary
  listener.

## Trial 3: WiFi stripped — full OpenWrt boot

### What was changed

Started from the exact same payload as the original failed trial
(`evidence/jidu6801/stage-c-akoo7/{Image,handoff.dtb}`, unchanged). The
initramfs (`part1.bin`) was rebuilt locally by extracting the cpio archive,
deleting the five WiFi kernel modules and their autoload entry, and
repacking:

```sh
cpio -idm < part1.bin                          # extract
rm etc/modules.d/mt7915e
rm lib/modules/6.18.52/{mt7915e,mt76,mt76-connac-lib,mac80211,cfg80211}.ko
find . -mindepth 1 | cpio -o -H newc -R 0:0 > part1-nowifi.cpio
```

(`-R 0:0` on macOS's `bsdcpio` forces root ownership in the output archive
even when extraction happened as a non-root local user, who cannot
otherwise produce root-owned files; the original cpio format is `070701`
newc, confirmed via the header bytes.) Left alone deliberately: netifd's
`lib/wifi/mac80211.uc` / `lib/netifd/wireless/mac80211.sh` and other
WiFi-adjacent config/metadata files that reference a driver that's no
longer present — harmless with no driver to configure.

Result: `part1-nowifi.cpio` SHA256
`412109d4da19e5fa09ab9353fe2c11c3df3f3006d40d2c886b40d256c8b2e15a`, 2MB
smaller than the original. `pyd1-stage verify` confirmed it still parses as
a valid uncompressed cpio archive. Patched DTB SHA256
`d9779abdbf6614531ff6fdf09b0955d7d8486601475c3b47b7775659baa919f9`. Fired as
`stage_e_trial_03_nowifi`, `go 3 49000000 4ba00000 2a053c2` (a smaller 60MiB
contiguous RAM run was available this boot than the 96MiB of the first
trial — plenty for the ~42MB payload either way).

### Result

Full, clean boot. Confirmed directly over SSH on the new kernel:

```
Linux OpenWrt 6.18.52 #0 SMP Tue Nov 10 18:00:18 2026 aarch64
DISTRIB_DESCRIPTION='OpenWrt SNAPSHOT r0-2322e07'
```

(`r0-2322e07` matches the Stage C build revision recorded in
`docs/STAGE_BC_BUILD.md`.) `br-lan` came up with both `192.168.1.1/24`
(OpenWrt's stock default, kept deliberately as a failsafe by the
`99-jidu6801-lan` uci-default) and `192.168.31.1/24` (the custom address).
`dnsmasq`, `dropbear`, `uhttpd`/LuCI, `odhcpd`, `firewall`, and 14 other
`procd`-managed services all running and healthy. `MemTotal 494448 kB`,
`MemFree 400040 kB`, load average `0.00`. Root is `tmpfs` — genuinely
running from RAM, nothing touched on flash. No `mt76`/WiFi messages
anywhere in `dmesg` (confirms the strip worked).

CPU topology: `online: 0,2-3` — 3 of 4 cores. Early boot banner: `Booting
Linux on physical CPU 0x0000000003` (the new kernel's logical CPU0 is
physical CPU3, exactly where the handoff parks it). `dmesg` showed `psci:
failed to boot CPU1 (-22)` at `t=0.067s` — this is the new kernel's own SMP
bring-up trying to `CPU_ON` its logical CPU1, which maps to **physical
CPU0**. That's the exact core our own fix leaves parked in a plain `WFI`
loop (`park_cpu0_off=0` by default) without ever telling PSCI firmware it's
"OFF" — so firmware correctly refuses a fresh `CPU_ON` for a core it still
considers running. Physical CPU1 and CPU2 (cleanly offlined via standard
Linux hotplug before firing, which *does* tell firmware they're off) came
back fine as the new kernel's logical CPU2/CPU3. **This is not a new
problem and not mysterious** — setting `park_cpu0_off=1` on a future trial
(using the raw-PSCI-SMC `CPU_OFF` path already in the fixed module, not the
removed kernel-internal call) should let the new kernel claim all 4 cores;
untested.

Ran stably for ~17 minutes (`uptime` reached `1016.88s`) before being
deliberately rebooted back to stock via a plain `reboot` command to proceed
to the next trial.

## Trial 4: WiFi restored, co-processor shared memory zeroed first

### Hypothesis under test

The original failed trial's oops happens inside `mt7915_mac_reset_work`
(triggered by the co-processor's own internal WM/WA watchdog firing during
runtime, traced from the actual `mt76` driver source on the Stage C build
host — see the prior document's analysis). Leading hypothesis at the start
of this trial: the co-processor's firmware is left reading stale ring
pointers / session state in its shared DRAM regions
(`wmcpu-reserved@4fc00000`, both `wo-emi@...`, `wo-data@...`, contiguous
`0x4fc00000`–`0x4ffc0000`, from stock's own actively-running WiFi session
that was never cleanly torn down before the jump), causing it to crash
shortly after a nominally-successful bring-up.

### What was done

Original (unmodified) `part1.bin` redeployed. Right before offlining
CPU1-3 and firing, the full `0x3c0000`-byte range was zeroed via a new
mmap-based tool (`src/memzero.c` — needed because plain `dd`/read-write on
`/dev/mem` returns `EFAULT` for this range: it's marked `no-map` in the
device tree and excluded from the kernel's normal direct map; `mmap()` goes
through a different kernel path, `remap_pfn_range`, that can still reach
it). Verified non-zero, structured data present before zeroing (confirming
the region genuinely held live session state), and confirmed fully zeroed
at the start, middle, and end of the range afterward.

Fired as `stage_e_trial_04_wifi_emi_zero`, `go 3 49000000 4bc00000 2c053c2`.

### Result: hypothesis disproven

Identical crash. Compare timestamps directly against the original trial
(from the prior document):

| | Original trial | This trial |
|---|---|---|
| `Retry message` | `12.943817s` | `12.943952s` |
| `timeout` | `17.983812s` | `17.983950s` |
| Faulting PC | `mt76_txq_schedule_pending+0x78/0x23c` | same |

Within a millisecond, every time, regardless of shared-memory content. That
consistency itself is the useful finding: this is not data-dependent
behavior recovering or half-working differently depending on buffer
contents — it's a fixed ~5.04-second MCU command timeout firing
deterministically. The co-processor is not "confused by old data"; it is
not responding to MCU commands via this mechanism at all, this trial or the
original one.

## Trial 5: debug-instrumented mt76 driver

### Hypothesis under test

Reading the actual `mt76` driver source on the build host (pinned commit
`be5ce7910521492d4a2e4ce7ee3843680a46c047`) found that `mt798x_wmac_probe()`
already runs a disable→enable hardware reset of the whole WiFi subsystem on
every probe (`mt7986_wmac_disable()` then `mt7986_wmac_enable()`, driving
the SoC's `consys` reset-controller line, GPIO/pinctrl, a `coninfra`
bus-arbitration poll, clock setup, analog front-end setup, subsystem
power-up) — but `mt7986_wmac_enable()`'s return value is **discarded** at
its call site, and the specific poll inside it
(`mt798x_wmac_coninfra_check()`, a `read_poll_timeout()`) **fails
completely silently** on timeout, with no log line at all. Hypothesis: one
of these steps silently fails in the post-jump context (register state the
real cold-boot sequence assumes isn't actually present), and probe
proceeds anyway with the co-processor only partially brought up.

### What was done

Patch added (`mt76-patches/999-pyd1-debug-wmac-logging.patch`, see its
README for the exact buildroot gotcha hit while developing it — editing
`build_dir` source directly does not survive a `compile` invocation; it has
to go through `package/kernel/mt76/patches/`): explicit `dev_err()` of the
return value of `mt7986_wmac_enable()`, and of `mt798x_wmac_coninfra_check()`
specifically. Rebuilt via `make package/kernel/mt76/{clean,compile}` on
`kaveri`, patched `mt7915e.ko` spliced into a fresh extraction of the
original (WiFi-included) initramfs, repacked
(`part1-wifi-debug.cpio`, SHA256
`31313b3d5db85aef32781ef2d3617a1523c9742816383655f1e71c2b3c165dd0`). Patched
DTB SHA256 `63b54943af35fe5b4a88fab79a3a3c0c6110fbef2faffae07b2ce1cea8b086ed`.
Fired as `stage_e_trial_05_debug_logging`, `go 3 49000000 4bc00000 2c053c2`.

### Result: hypothesis disproven, failure point narrowed

From the recovered `dmesg-ramoops` dump:

```
[7.805073] mt798x-wmac 18000000.wifi: PYD1-DEBUG: coninfra_check=0
[7.893128] mt798x-wmac 18000000.wifi: PYD1-DEBUG: wmac_enable=0
[13.014057] mt798x-wmac 18000000.wifi: Retry message 00000010 (seq 1)
[18.054053] mt798x-wmac 18000000.wifi: Message 00000010 (seq 1) timeout
```

**Both return 0 — full success.** The entire register-level hardware
bring-up genuinely completes cleanly, every time. This rules out "the
driver's own reset sequence silently fails" as the cause. The real failure
is one layer deeper and ~5 seconds later: the very first MCU command sent
to the co-processor's embedded microcontroller (message `00000010`,
whatever that corresponds to in the firmware's own protocol — not yet
identified) gets no response at all, for the full fixed timeout, every
single trial.

### What this points toward

The host-visible, register-level power/clock/reset sequence succeeding
while the embedded core underneath never actually executes is consistent
with a **secure-world (ATF/BL31) dependency** this project's jump cannot
reach: our `CPU_ON`-based handoff resets only non-secure Linux/EL1 state on
one core. It never touches BL31 or the secure monitor. MediaTek SoCs
commonly gate certain connectivity-subsystem power/clock transitions behind
SMC calls into secure firmware rather than plain registers; if part of this
subsystem's genuine cold-boot sequence depends on secure-world state that
transitions once per physical power cycle, and stock's own earlier
initialization already consumed that transition, nothing done from
non-secure Linux — ours or the new kernel's own driver — can re-arm it.
**This is not verified**, only the most plausible explanation surviving two
specific, now-disproven alternatives. Confirming it would mean examining
BL31's own SMC handling for this subsystem, a materially larger
undertaking than anything tried so far.

## Where this leaves the project

The actual milestone — a custom OpenWrt build, auto-booting from a stock,
secure-boot-locked JIDU6801 via RAM handoff, with full working networking
and SSH, no UART needed anywhere in the diagnosis — is demonstrated and
reproducible (trial 3). WiFi is the one remaining gap, now narrowed to a
specific, well-evidenced layer (secure-world-gated co-processor bring-up),
with two alternative explanations already ruled out by direct experiment
rather than guesswork. This is a real decision point for whoever continues:
pursue the BL31/secure-world angle (materially harder, unexplored), or
treat WiFi as a known, separable limitation and focus on finishing the rest
of the migration (persistent/non-RAM root, the 4th-core fix, MAC/board
calibration already confirmed correct in trial 3).
