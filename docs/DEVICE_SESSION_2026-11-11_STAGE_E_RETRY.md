# Device session — 11 November 2026: Stage E retry, first confirmed cross-kernel jump

Continuation of `docs/DEVICE_SESSION_2026-11-11.md` (same day, same chat). That
document covers the reset-recovery and backup-listener work; this one covers
the kernel-handoff retry that followed it. **Read both, in order, before
touching the router or the kaveri build host.**

## tl;dr for a resuming agent

- The RAM-handoff mechanism **works**: CPU3 executed the stub and booted an
  independent second kernel (6.18.52) that got through its own `init`/`procd`/
  ethernet/module-loading for about 18 seconds of real execution.
- It then **oopsed in the MT76/MT7915 WiFi driver** during firmware bring-up
  (`Could not release semaphore` → `mt7915_mac_reset_work` → null/read-only
  write) — a WiFi-subsystem handoff problem, not a flaw in `CPU_ON`/the stub/
  the staging mechanism.
- The device **self-recovered back to stock without a manual reset** — a
  first for this project. Whether that recovery was the hardware watchdog
  firing, or something else, is **not conclusively established** (see
  "Open question" below).
- The device is back on stock, intact, verified via SSH. Nothing pending on
  the device itself. The pending work is entirely on the build/source side:
  diagnosing and fixing the WiFi handoff, most likely by not loading the
  WiFi drivers on the next trial to isolate and confirm the rest of the new
  kernel's boot (procd, networking, dropbear) completes cleanly without that
  driver in the way.

## 1. Starting point and the bug fix that enabled this trial

The only previous real Stage E trial (10/11 Nov, documented in
`AGENT_HANDOFF_2026-11-10.md` and the original `DEVICE_SESSION_2026-11-11.md`)
hung completely and silently immediately after firing `CPU_ON`, with no
further kernel log output, and required the user to physically reset the
device. Reading `kmod/pyd1_handoff/pyd1_handoff_main.c` as fired in that
trial (preserved locally as
`device-evidence/2026-11-10/pyd1_handoff.ko`, and on the build host as
`pyd1_handoff_main.c.orig-fired-trial`, SHA256
`04aee48c1c3ddc4b28bff6c29e8cef546c917691f195ac39b29847babaf78842`) found a
likely cause: after firing `CPU_ON` for CPU3, it called the kernel's
*internal* `psci_cpu_off()` directly via a raw `kallsyms`-resolved function
pointer, on CPU0, with IRQs already disabled — completely outside the
hotplug machinery that function assumes is already set up. That call path
was removed outright; CPU0 now just parks in `WFI` after a confirmed
`CPU_ON`, with a raw-PSCI-SMC `CPU_OFF` attempt available but off by default
(`park_cpu0_off` module param). An explicit log of the `CPU_ON` return code
on both outcomes was also added, closing the one real ambiguity in the
previous trial's evidence.

This fix was committed, **marked explicitly as untested**, to
`experiment/handoff-cpu0-off-fix-UNTESTED` (local-only, never pushed) before
any attempt to try it live. This document is the record of actually trying
it. It has since been fast-forward-merged into `feature/early-environment`
(see §7) because the live trial below gives it a real result, not because
the overall handoff is complete — it is not.

## 2. Build host access (re-established this session)

Previous sessions reached the build host `kaveri` via a Tailscale jump host
alias `hamsa-ts`, which did not resolve in this session (Tailscale was not
connected). Once the user connected Tailscale, `kaveri` was reachable
**directly** at its tailnet IP, no jump host needed:

```sh
ssh dwaipa@100.110.48.24   # kaveri, direct over Tailscale
```

The existing build tree was found at
`/tmp/jidu6801-work/stage-b/pyd1_handoff_mod/` on that host (kernel source at
the sibling `linux-5.4.225/`, matching the stock `/proc/config.gz`), with the
`jidu6801-kbuild:20.04` Docker image already present (`docker images`, not a
running container — it's invoked per build). The exact rebuild:

```sh
# on kaveri, after scp'ing the fixed pyd1_handoff_main.c into place
# (go_stub.S and the Makefile were not changed)
cd /tmp/jidu6801-work/stage-b/pyd1_handoff_mod
rm -f pyd1_handoff.ko pyd1_handoff.stripped.ko pyd1_handoff_main.o pyd1_handoff.o pyd1_handoff.mod* *.cmd modules.order Module.symvers
docker run --rm -v /tmp/jidu6801-work/stage-b:/work -w /work/pyd1_handoff_mod jidu6801-kbuild:20.04 \
  make KDIR=/work/linux-5.4.225 ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -C /work/linux-5.4.225 M=/work/pyd1_handoff_mod modules
```

Built clean, no warnings beyond the expected missing-`Module.symvers` notice.
`vermagic: 5.4.225 SMP mod_unload aarch64` — matches the live device exactly.
Fixed module SHA256: `ffbf6d2f47345e093ea0cc76a386cb2fd8aa75caa991e43f578bbe966b7a4adf`
(local copy: `device-evidence/2026-11-11/pyd1_handoff-fixed.ko`; evidence
files are git-ignored, see `router/README`/`.gitignore`).

A safe load/unload-only test (no write to `/proc/pyd1_go`) was run on the
real device first and passed cleanly: `insmod`, read `/proc/pyd1_stage`
(same `psci_cpu_off` kallsyms address as before, `0xffffffc010632ab8`,
confirming stable resolution), `rmmod` — clean release, no residue.

## 3. The actual retry, exact sequence

All payload files are the same ones from the original trial (never changed):
`evidence/jidu6801/stage-c-akoo7/{Image,part1.bin,handoff.dtb}`, SHA256
`4e5431f6...`/`831732fd...`/`0c14e6c4...` respectively (full hashes in the
original `AGENT_HANDOFF_2026-11-10.md`). Deployed alongside the fixed
module, `pyd1-stage` and the new `pyd1-trial` binary (built locally via
`make build/pyd1-trial`, zig cross-compile — this was previously
uncommitted source, see §6) to `/tmp/pyd1-fire/` on the router.

```sh
./pyd1-stage verify  --image Image --dtb handoff.dtb --initrd part1.bin
insmod pyd1_handoff.ko
./pyd1-stage layout  --image Image --dtb handoff.dtb --initrd part1.bin
./pyd1-stage stage   --image Image --dtb handoff.dtb --initrd part1.bin
# -> layout: image_pa=0x49000000 initrd_pa=0x4a000000 dtb_pa=0x4bc00000
# -> patched_dtb sha256=c6b1b0b36960b80a23954309800a8f70b069040ccb5d435e9e22e711bfc711de
./pyd1-trial arm     --trial-id stage_e_trial_02_fixed --image-sha 4e5431f6... --dtb-sha c6b1b0b3... --initrd-sha 831732fd...
./pyd1-trial consume --trial-id stage_e_trial_02_fixed --image-sha 4e5431f6... --dtb-sha c6b1b0b3... --initrd-sha 831732fd...
```

**First fire attempt was deliberately/accidentally a dry run**, and this is
worth recording precisely because it demonstrates the new logging working
exactly as designed:

```sh
printf 'go 3 49000000 4bc00000 2c053c2' > /proc/pyd1_go
# returned immediately, rc=1
```

`dmesg` showed exactly why, in full detail from the new logging:

```
PYD1-HANDOFF: go_write entry cpu=3 image_pa=0x49000000 dtb_pa=0x4bc00000 len=0x2c053c2
PYD1-HANDOFF: image/dtb magic and size validation passed
PYD1-HANDOFF: cpu3 not OFF (affinity_info=0)
```

The module itself only *checks* that CPU3 is already offline before firing
— it does not offline it. The previous trial's operator did that as a
separate prerequisite step, which was missed on this first attempt. Nothing
was disturbed; all 4 CPUs were confirmed still online afterward. This was
then done correctly:

```sh
for c in 1 2 3; do echo 0 > /sys/devices/system/cpu/cpu$c/online; done
# dmesg: IRQ 126 no longer affine to CPU1 / CPU1: shutdown / psci: CPU1 killed (polled 0 ms)
#        (same for CPU2, CPU3) -- matches the original trial's pattern exactly
```

**The real fire:**

```sh
printf 'go 3 49000000 4bc00000 2c053c2' > /proc/pyd1_go
# this one hung -- no return within 120+ seconds, SSH session dead.
# This is the expected outward symptom whether the fix helped or not.
```

## 4. What was observed from outside during the hang

With no UART (unsoldered pads — see the project's standing constraint), the
only visibility was polling from outside:

- ICMP ping to `192.168.31.1` never stopped responding at any point checked.
- A **fresh DHCP lease** was observed on the polling Mac partway through
  (`ipconfig getpacket`, `lease_time`/`ACK` from `server_identifier
  192.168.31.1`) — a live DHCP server came up.
- Port 22: `Connection refused` (not a timeout) throughout — something is up
  and actively not listening on SSH, a different signal than "still booting"
  or "fully hung."
- Port 2222 (the RAM-only backup SSH listener from earlier in the day):
  refused — expected and uninformative on its own, since that listener lived
  on the *old* kernel instance and cannot survive either a jump or a reboot.
  **A backup listener like this cannot protect against the jump itself** —
  it shares fate with everything else on the kernel that fires it.
- Port 80 (HTTP) answered with `Last-Modified: Fri, 04 Apr 2025 04:07:10
  GMT` — the exact stock-firmware build timestamp — and a `Date` header
  using an epoch-based clock (`Thu, 01 Jan 1970 00:0X:XX GMT`) that was
  observed incrementing in real time across repeated requests. Response body
  was the stock Jio vendor web app. This conclusively identified the system
  answering as **stock, freshly booted** (no RTC yet), not the new kernel
  staying up.
- SSH did not come up automatically within the ~9 minutes it was polled.
  This is anomalously slow compared to the 5 previously-validated ordinary
  boots (which all got managed SSH within under a minute of LAN readiness).
  The user brought SSH up through their own separate, undisclosed manual
  method (by their explicit choice, not investigated or asked about here —
  see the project's standing privacy constraint). **Whether the automated
  `pyd1-access`/managed-Dropbear path would eventually have succeeded on its
  own is not known** — this is an open item, not a confirmed regression.

## 5. Reading the actual result back: the pstore evidence

Once back in over SSH: boot ID `63c5f001-fbf9-410b-ac31-b12a6a5ed1ae` (fresh,
different from the pre-fire boot), `/tmp/pyd1-probe.json` present with
`pid:1, ppid:0, watchdog_preserved:true` — **confirms `v0.1.0-probe` took
real PID 1 again on this boot and handed off to stock `procd` correctly**,
independent proof the baseline survived the whole cycle intact. CPU online
mask `0-3` (normal for a fresh boot). Watchdog `bootstatus`: `0` — see the
open question below; this field alone does not resolve it.

`/sys/fs/pstore/` contained exactly one file, of a **different kind** than
the previous trial's: `dmesg-ramoops-0.enc.z` rather than
`console-ramoops-0`. A `dmesg-ramoops` record specifically means the
kernel's **kmsg dumper fired** (triggered by panic/oops/restart, not a live
console mirror) — itself informative before even reading the contents.
Decompressed with raw deflate (`zlib.decompressobj(-15)` in Python; no
`lzo`/`lz4` needed):

```python
import zlib
out = zlib.decompressobj(-15).decompress(open('dmesg-ramoops-0.enc.z','rb').read())
```

6756 bytes, labeled `Oops#1 Part1`. Full content saved locally as
`device-evidence/2026-11-11/stage-e-trial02-new-kernel-oops.txt` (git-ignored
per project convention; this document carries the load-bearing excerpt):

```
Run /init as init process
procd: - early -  -> - watchdog - -> - ubus - -> - init -
kmodloader: loading kernel modules from /etc/modules.d/*
urngd: v1.0.2 started.
mt798x-wmac 18000000.wifi: Retry message 00000010 (seq 1)
mt798x-wmac 18000000.wifi: Message 00000010 (seq 1) timeout
mt798x-wmac 18000000.wifi: Could not release semaphore
mt798x-wmac 18000000.wifi: Failed to get patch semaphore
Unable to handle kernel write to read-only memory at virtual address 0000000000000008
...
Internal error: Oops: 0000000096000045 [#1]  SMP
Modules linked in: mt7915e(O+) mt76_connac_lib(O) mt76(O) mac80211(O) cfg80211(O) ...
CPU: 3 UID: 0 PID: 12 Comm: kworker/u16:0 Tainted: G O 6.18.52
Hardware name: JioRouter AX6000 JIDU6101 (DT)
Workqueue: mt76 mt7915_mac_reset_work [mt7915e]
pc : mt76_txq_schedule_pending+0x78/0x23c [mt76]
Call trace:
 mt76_txq_schedule_pending [mt76] (P)
 mt76_txq_schedule_all [mt76]
 mt7915_mac_reset_work [mt7915e]
 process_one_work -> worker_thread -> kthread -> ret_from_fork
```

**This is unambiguously the new kernel's own boot log, not stock's.** Kernel
version `6.18.52` and `Hardware name: JioRouter AX6000 JIDU6101` match
nothing about the stock identity (`Linux 5.4.225`,
`GMOBJIO_JIDU6801_R3.0.1`) and match exactly what the Stage C build produces.
It got through `init`, `procd`'s early/watchdog/ubus/init phases, module
loading, and `urngd` — real, independent execution on CPU3 for roughly 18
seconds by its own internal timestamps — before the WiFi driver's firmware
handshake timed out and its reset-recovery workqueue oopsed on a
null/read-only write.

This also validates something hoped for but not previously confirmed: the
jump-target DTS (`evidence/jidu6801/stage-c-akoo7/handoff.dts`) already
defines a `ramoops@42ff0000` node at the exact same physical address as
stock, and that build does have working pstore/oops capture — the new
kernel's own crash landed in the same durable, reset-surviving log we
already had proof stock could write to. No live UART needed for this.

**No `console-ramoops-0` file was present this time**, only the
`dmesg-ramoops` oops dump. It's possible the earlier `pr_emerg` lines from
CPU0 (confirmed live via `dmesg` at fire time, in §3) were captured into a
console-ramoops record that was later overwritten by the new kernel's own
console usage of the same physical region, since both kernels' DTS specify
an identical `ramoops` node without separate `console-size`/`pmsg-size`
subdivisions. This is not confirmed, just the most likely explanation; it
does not change anything about the Oops#1 finding, which is self-contained
and unambiguous.

## 6. Open question: what actually triggered the reboot back to stock?

**Not conclusively established.** Plausible candidates, not mutually
exclusive:

1. The new kernel's oops happened inside a kworker thread, which does not
   necessarily crash the whole system immediately on its own
   (`CONFIG_PANIC_ON_OOPS` is not known to be set for this build) — but if
   nothing in the new kernel took over feeding the hardware watchdog cleanly
   before or after this, the existing ~30s timeout would eventually fire and
   reset the SoC, which (since nothing in flash was touched) naturally comes
   back up as stock. This is the leading hypothesis but is **not verified**
   — the new kernel's own watchdog-driver behavior across this handoff has
   not been examined.
2. Something later than what's captured in this one pstore record also went
   wrong (the oops is not necessarily the terminal event, just the last
   *captured* one).
3. `watchdog bootstatus=0` on the post-recovery boot does not rule out a
   watchdog-caused reset — the exact same field read `0` after the
   *original* (definitely-not-watchdog-recovered, manually-reset) trial too,
   so this driver's bootstatus reporting cannot be trusted to distinguish
   the two cases on this hardware.

Whoever continues this should not assume either way. If it matters (e.g.,
to judge whether the watchdog can be relied on as a backstop for future
trials), it would need the new kernel's own watchdog-handling code reviewed,
or a deliberately engineered test that isolates oops-with-watchdog-starved
from oops-with-watchdog-fed.

## 7. Repository state after this session

- `experiment/handoff-cpu0-off-fix-UNTESTED` (the bug-fix commit,
  `1dacc10`) was fast-forward-merged into `feature/early-environment`
  **because the fix has now actually been tried live and the result is
  recorded here** — not because the overall handoff is complete; it is not.
  The local-only `UNTESTED` branch was deleted after the merge (its one
  commit is reachable from `feature/early-environment`, nothing lost).
- `src/trial.c` and `tests/test_trial.py` (the arm/consume one-shot fire
  latch used in §3, previously sitting uncommitted from an earlier session)
  are committed properly as of this session, along with the `Makefile`
  additions for the `pyd1-trial`/`pyd1-trial-host` build targets they
  require. These are real, now-used tools, not speculative WIP.
- **`router/access.init` still has an uncommitted, unreviewed regression**
  from a prior session (unbounded retry loop instead of the reviewed
  bounded one; unconditional UCI writes every poll instead of conditional)
  — flagged in the previous document, still not committed, still not
  reverted, still the user's call. It was **not involved** in this
  session's trial (the device's installed `access.init` is the reviewed
  committed version; this uncommitted copy only exists in the working
  tree).

## 8. Suggested next step (not started here)

The most direct next experiment: remove or blacklist the WiFi kernel
modules (`mt7915e`, `mt76_connac_lib`, `mt76`, `mac80211`, `cfg80211`) from
the jump-target initramfs for the next trial, to confirm the rest of the new
kernel's boot — networking, `procd`, `dropbear` — completes and stays up
without that driver's firmware handshake in the way. If that boots clean and
SSH comes up on the new kernel, the WiFi semaphore/firmware-handoff problem
becomes an isolated, independently fixable follow-up rather than a blocker
for proving the rest of the mechanism end-to-end.
