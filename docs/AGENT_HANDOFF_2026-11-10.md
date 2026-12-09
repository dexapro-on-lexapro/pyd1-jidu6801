# JIDU6801 / PYD1 — detailed agent handoff

Prepared on **10 November 2026, Asia/Kolkata**. This is a technical continuation report, not an instruction to run a previously rejected action. It captures observations, user instructions, code changes, successful and failed validation, source provenance, and planned gates. No new router operation was performed while preparing this report.

## 1. Read this first

The objective is **automatic boot of a full OpenWrt kernel and userland on the Jio JIDU6801**, using a native early PYD1 launcher after authenticated stock boot, with stock retained as recovery. A chroot or second userspace alone does not meet that objective.

At this handoff:

| Item | State |
| --- | --- |
| Installed router launcher | Verified `v0.1.0-probe` |
| Running host PID 1 | Original `/rom/sbin/procd`, after the installed probe execs it |
| SSH | Standard procd-managed Dropbear on LAN `192.168.31.1:22`, automatically restored on the verified boots |
| Hardware watchdog | Running; timeout 30 s, stock feed frequency 5 s, inherited FD 3 retained |
| New development code | `0.2.0-inspect`, committed, pushed, tagged, and available as a development prerelease |
| New code host validation | 18 tests pass; clean tracked-source build reproduces the binary, archive, and sandbox helpers |
| New code on-device validation | RAM staging, manifest/version checks and guarded upgrade preflight passed with its binary; production sandbox and host boot did not run |
| Custom-kernel handoff in PYD1 | Not implemented or executed |
| Exact stock kernel build tree / verified handoff .ko | Not recovered |
| Existing UBI data | `ubi1_0` is named `openwrt`; it is not an unused handoff payload volume |
| Immediate execution blocker | Automatic approval review content-filter restriction on the production sandbox action, despite explicit user approval |

Do not confuse the installed baseline with the new tagged inspection version. Do not infer a new kernel boot from a launcher marker, a namespace test, a chroot, a source author's report, or an accessible SSH service.

## 2. User intent, corrections, permissions and preferences

The user explicitly asked to restore the JIDU6801/PYD1 context, establish persistent SSH, proceed to the PID 1 probe, continue toward OpenWrt, and checkpoint work with Git and GitHub sync. They then requested this detailed handoff for another AI agent.

Preserve these material instructions:

1. **Separate project:** this is the JIDU6801 router, not the JCOW414 GPON O3/O5 investigation. Do not reuse JCOW414 IP, optical experiments, firmware artifacts, SSH restrictions, or kernel/build assumptions.
2. **SSH correction:** the user manually enabled SSH after each of the first three failed stock-only reboot tests, including the third. Earlier claims treating the third SSH return as automatic were wrong. Later corrected boots did return automatically and are separately evidenced.
3. **Private manual method:** the user explicitly refused authorization to disclose or investigate their manual SSH-enabling method. Do not ask for it, search for it, or reverse engineer it. The approved startup scripts and service state were sufficient to fix persistent SSH.
4. **Software-only objective:** the user rejects a soldered STM32 boot companion. Do not make an external MCU the proposed solution.
5. **Prior capability reports:** the user reports unsigned U-Boot can temporarily run through BROM, chroot/dual-userland and live kernel handoff already work, and persistent unsigned boot-chain flashing is rejected. Treat those as user-reported history until matching artifacts are obtained and validated on this unit.
6. **Recovery:** UART recovery is available according to the user, but they intended to connect it only if needed. UART was not connected during the successful baseline tests. An independent inaccessible-boot recovery procedure was not exercised.
7. **Existing approvals:** disabling jHealthCheck startup, persistent LAN-only SSH, the rc.local invocation, baseline overlay probe work, and the reviewed `0.2.0-inspect` RAM staging/sandbox/conditional upgrade/reboot validation were explicitly authorized. Do not repeatedly ask for the same permissions. Existing approval does not authorize bypassing a tool's explicit execution prohibition.
8. **Kaveri:** the user initially directed checking their Kaveri server for artifacts and said 6j01 is the same family as 6801/6401/6601/6701. After an older build directory was found, they corrected the scope: “that one is about jcow414, for tree of jidu search online.” Use online JIDU sources. The found Kaveri project is not accepted as JIDU handoff provenance.
9. **Versioning:** keep immutable baseline tags and clearly separate new behavior. Sync authorized work to the existing private repository. Do not overwrite baseline release assets to relabel an experiment as verified.
10. **Privacy:** raw firmware dumps, full device logs, private overlay backups and the personalized chat-restoration document stay local/Git-ignored. This report summarizes technical evidence and references those local files; it does not reproduce passwords, tokens, serials, MACs or the private SSH method.
11. No subagents were spawned. Applicable session instructions did not authorize proactive delegation. Recheck current instructions before using agents in a later session.

## 3. Workspace, repository, versions and exact identities

### Locations

- Workspace: `/Users/dwaipayan/Documents/Router Tinkering`
- Git repository: `/Users/dwaipayan/Documents/Router Tinkering/pyd1`
- Private device evidence: `pyd1/device-evidence/2026-11-10/`
- Private offline firmware analysis: `evidence/jidu6801/` and `evidence/jidu6801/r301/`
- Public reference clones: `evidence/jidu6801/handoff/jidu_autoboot/` and `evidence/jidu6801/handoff/jidu6801-research/`
- Shell/build host for completed launcher work: macOS, zsh, existing local Zig and native C compiler.

The workspace root is not the PYD1 Git repository. Run Git commands from `pyd1`. An `AGENTS.md` search of the task workspace did not find applicable project instructions. Third-party build dependencies can have their own instructions if later modified.

### Git/GitHub checkpoint before this report was added

Private repository: https://github.com/dexapro-on-lexapro/pyd1-jidu6801

| Checkpoint | Commit / tag | Meaning |
| --- | --- | --- |
| Verified baseline | `9818006c4575e2ce8eb1315427d1b300498f4ff8`, annotated `v0.1.0-probe` | Persistent LAN SSH, real host PID 1 pass-through, three probe warm boots, explicit stock restore/boot |
| Inspection implementation | `b5d78f7eb088d4d4cbfb4295292afed5c9b03201` | Adds bounded early snapshot, guarded predecessor upgrade, version-aware packaging/verifier, source findings |
| Inspection validation ledger | `0ca0be2f57d3ecb80e67b27e925f53c1f32f2910`, annotated `v0.2.0-inspect` | Records clean reproducibility and exact archive identity |

Current development branch: `feature/early-environment`, tracking `origin/feature/early-environment`. It was clean and 0 commits ahead/behind at the last checkpoint. `main` remains the baseline; the inspection PR is a draft and has not been merged.

- Baseline prerelease: https://github.com/dexapro-on-lexapro/pyd1-jidu6801/releases/tag/v0.1.0-probe
- Inspection prerelease: https://github.com/dexapro-on-lexapro/pyd1-jidu6801/releases/tag/v0.2.0-inspect
- Draft PR #1: https://github.com/dexapro-on-lexapro/pyd1-jidu6801/pull/1
- PR #1 is attached to this Codex chat. Attach it again if another chat is explicitly continuing that PR.

This report is a subsequent documentation change on the same branch. Identify its own commit from Git history; it cannot embed its own final commit hash without creating a circular update. Do not move either existing release tag to include the report.

### Hashes

All entries below are SHA256:

| Artifact | Digest |
| --- | --- |
| Baseline launcher | `b527d59c261a6bc22ded8203ba2ee6b6b1e098bbcbca17591de5cf4dc5bb2876` |
| Baseline release archive | `2cc09989aab6fa3b40f9a85465386fa07da962eab3672274eac94b217a2372af` |
| Inspection launcher | `3ecd1fbef512010aa7a551a54865c43c65316f2432352b8a64fd62788264917d` |
| Inspection release archive | `b0f138e52d029c0c7d8359fd00cf7fe4772381c3e18bb65fd85651504d20c79b` |
| Earlier inspection bundle actually staged/preflighted | `70e8a57632890f5aec10ff10a384e50af68a8b014da97200d2b0f5112c229e98` |
| ROM procd | `cbd00d8102c236d3f2ee2c56c159a9133f574477ef89efc80d2be5f4daf0a3d1` |
| ROM init | `274772c31b3ff4916806df4bd6984a8039ed001168c84651cdceb33efa94fd02` |
| ROM jDeviceHealthCheck | `d762623226e8d612f130e4e98d3749c10a037e794d3da271f46e9853d3a30e85` |
| ROM Dropbear init script | `dd2433ab0aef6d994bae954928d5f2bcba10bef42c9f5bdaef3bddca1e15433e` |
| Reviewed overlay Dropbear init script | `f48eb0f5bdb91dd596e8c5589d66634d0ce9780db42d300fd88f7f539ac1e414` |
| Final persistent SSH worker | `2415266bee1e4862f4569a73a5a8335e9b3119728640ad65754efe0affacf81b` |
| BL2 | `537dd382d2d9ce49675608ac3715074e34bdb4a4e86dfd2c2f16409e8f999070` |
| FIP | `cd204b85467f2f2f209ee41d290f582078ed8c59d34b07d0fa50e0a0cd6b208f` |
| Running stock DTB captured in latest investigation | `8e551b695196b165a860424ca926d772856774da8653c94325d8f45a31f4ccc1` |
| Production sandbox helper | `d9f095c72df990f81c955e61b190f12b44c4748535aa2c651e901150315b520c` |
| ARM64 stock test stub | `414c8f284e409df53316ebb6f2ae1f7ca5b01a4295136b5f210970e95d48370f` |

The final inspection archive differs from the staged archive because documentation/metadata were updated after the execution blocker. Its launcher and guarded shell behavior did not change. Do not assert the final archive itself was device-preflighted.

Local inspection release assets are `pyd1/dist/pyd1-0.2.0-inspect.tar.gz` and `pyd1/dist/SHA256SUMS`. GitHub confirmed both asset sizes and SHA256 digests match locally: archive 41,947 bytes; checksum file 92 bytes. `dist/` and `build/` are ignored; source rebuilds are the source of truth.

## 4. Device and boot environment

### Actual observed identity

- Router address: `root@192.168.31.1`, Mac interface EN5.
- Stock release: `GMOBJIO_JIDU6801_R3.0.1`.
- Stock revision: `r0-4a20c943b`; target `mediatek/mt7986`; userspace architecture `aarch64_cortex-a53`.
- Running kernel: **Linux 5.4.225**, AArch64, SMP, build banner dated 4 April 2025. This supersedes the earlier estimate of 5.14.
- Platform: MediaTek MT7986A/Filogic family, four Cortex-A53 CPUs, 512 MiB physical RAM. Board-family evidence supports using the 6j01 platform, but preserve board calibration/MAC/flash details.
- Stock verity-backed ROM is SquashFS mounted at `/rom`.
- Writable UBIFS `/dev/ubi0_2` is mounted at `/overlay`.
- `/` is the merged overlay, with `/overlay/upper` and `/overlay/work`.
- Earlier live storage check: `/tmp` tmpfs roughly 238.9 MiB; stock writable overlay roughly 5.7 MiB. These are observations, not guaranteed current free space. The small stock overlay is unsuitable for assuming a full kernel/rootfs payload will fit.

### Last known current state

The last live check, stored in `inspection-checkpoint-installed-state.txt`, occurred before this documentation task:

- Boot ID `9ba369f7-1a51-4035-858a-933120189919`.
- Observed uptime 2008.04 seconds; use this only as the time of that check.
- `/tmp/pyd1-probe.json` reported `version=0.1.0-probe`, `pid=1`, `ppid=0`, `mode=probe`, watchdog FD 3, close-on-exec before 0, preserved true.
- `/sbin/procd` hash was the baseline launcher hash.
- `/proc/1/exe` resolved to `/rom/sbin/procd`.
- Managed Dropbear instance was running, with an explicit `192.168.31.1:22` listener argument.
- Persistent Dropbear enable was 1.
- Watchdog API reported `running`, timeout 30, frequency 5, `magicclose=false`.

Do not treat these as current after a long pause, power cycle or external intervention. Start a resumed session with a read-only identity/state check.

### Stock MTD numbering observed on this kernel

| Stock device | Name | Size |
| --- | --- | --- |
| mtd0 | spi0.1, whole exposed flash | 0x10000000 |
| mtd1 | BL2 | 0x00100000 |
| mtd2 | u-boot-env | 0x00080000 |
| mtd3 | Factory | 0x00200000 |
| mtd4 | FIP | 0x00200000 |
| mtd5 | ubi | 0x08c00000 |
| mtd6 | ubi2 | 0x05a00000 |
| mtd7 | mfg | 0x00200000 |
| mtd8 | Jio-Reserved | 0x00200000 |

A custom kernel can expose different MTD indices because its DTS lacks the whole-flash device or uses a different layout. Discover by name and geometry; do not transfer integer indices from a guide or custom DTB to stock blindly. Preserve BL2, FIP, factory calibration, MFG and recovery storage.

### Slots and UBI: the main storage trap

Private offline parsing of the main `ubi` container identified volumes `kernel`, `rootfs`, `rootfs_data`, `u-boot-env`, `kernel2`, `rootfs2`. Both stock firmware slots are inside this main container. **The physical `ubi2` partition is not automatically “stock slot 1.”**

The saved partition-dump environment selected slot 1; the later live cmdline selected slot 0 with `kernel/rootfs`, and `kernel2/rootfs2` as upgrade names. Those are separate observations. Saved rootfs/rootfs2 release names must not be used to infer the live selection without a fresh check.

An older aligned scan found no recognizable UBI EC headers in the saved `ubi2` dump, but the data was not all erased. That never established free space. The later live inventory conclusively showed:

- `/sys/class/ubi/ubi1/mtd_num` = 6.
- `/sys/class/ubi/ubi1_0/name` = `openwrt`.
- data bytes = 86,089,728.
- reserved eraseblocks = 678.
- usable eraseblock size = 126,976.
- corrupted/update markers = 0.
- `/mnt` existed but was not mounted in the observed mount table.

The content of that OpenWrt volume has not been mounted/classified in this work. Do not format mtd6, create replacement volumes, or read it as the reference stager's handoff blob. No such write occurred.

## 5. Why the native PID 1 route was selected

### Prior offline boot findings

The inspected BL33 normal boot path overwrites `bootcmd` with `mtkboardboot`. The normal main loop did not execute a saved `preboot` command; no `preboot` string was found in the bounded whole-binary scan. The control DTB contained a required FIT signature key with `sha1,rsa2048` and `required=conf`.

Other investigated inputs did not establish an alternative persistent software boot path:

- Control-DTB `bootcmd`/`bootsecure` reads are DTB properties, not interchangeable saved environment variables.
- `fdtcontroladdr` is read early, but its relationship to environment import/relocation remained untraced; its presence is not proof of a persistent control-DTB substitution.
- Boot menu records are rebuilt from compiled-in entries in the inspected path; numeric menu delay/default parsing did not supply an arbitrary saved command.
- Normal image load used a fixed address 0x46000000; changing saved `loadaddr` was not established as effective.
- Static certificate-shaped entries/authentication behavior do not by themselves prove live fuse settings or a secure-boot bypass. Secure-boot restrictions are also user-reported and supported by the actual practical boot constraints.

These findings narrowed the route; they did not prove every unexamined recovery branch or parser path is impossible. Do not rebrand the launcher as a BL2/FIT signature bypass. It executes after stock authenticated boot.

### Actual init/procd interception evidence

Shipped R3.0.1 init disassembly showed:

1. init distinguishes PID 1.
2. It registers preinit completion callback at ELF VA 0x26c0 (registration around 0x1e30–0x1e38) and forks preinit.
3. Preinit's `80_mount_root` invokes `mount_root` before completion.
4. Completion builds `/sbin/procd` as argv[0] around 0x26dc–0x26e4.
5. It exports WDTFD around 0x2954–0x2970.
6. It executes that pathname via execvp around 0x29ec–0x29f0, without an intervening fork.

That made a writable overlay replacement at `/sbin/procd` a concrete early entry candidate. The later real host boots proved it receives PID 1 at about 7.9 seconds and execs ROM procd. This is earlier than ordinary procd-managed services, but not earlier than all preinit activity or built-in device initialization. The exact loaded-driver/DMA state remains unmeasured at that boundary.

Local static evidence: `evidence/jidu6801/r301/BOOT-MECHANISM-FINDINGS.md` and its disassembly files. Its old “not hardware tested” assertions describe that earlier offline investigation; later live results supersede them for the baseline.

## 6. Persistent SSH: exact failures and final fix

### What failed

The first three stock-only reboot tests failed to restore SSH automatically. The user manually enabled SSH each time. Early history went through these attempts:

1. Persistent access hook survived, and jHealthCheck remained disabled, but SSH did not return. A manual hook invocation worked; boot execution/readiness was unresolved.
2. After approved rc.local wiring, rc.local ran at about 26.07 s. Dropbear reported no suitable LAN IP/physical device. The hook logged exit 0 despite there being no SSH listener. A successful shell/service-start exit was therefore insufficient proof.
3. A background LAN-readiness worker and explicit `BOOT=` start call were added. The third boot still required manual SSH enabling. The recovered worker log claimed startup at 29.32 s, yet later inspection found enable=0 and no registered managed Dropbear instance, with the user's manual server supplying access. The exact actor/timing removing the managed instance was not proven.

The concrete stock policy defect was in Dropbear's `boot()` function: on vendor release/production firmware, it writes and commits `enable=0`. Runtime UCI enable deltas and a one-time process-name check were not durable against this policy.

### What was changed

- A hash-reviewed overlay copy of `/etc/init.d/dropbear` was prepared from the exact ROM script. **Only `boot()` changes**: preserve the user's enabled setting and retain normal OpenWrt `BOOT=1`/start behavior.
- Persistent UCI `dropbear.@dropbear[0].enable=1` is committed once when needed, not repeatedly rewritten every boot.
- `/etc/init.d/pyd1-access`, its `S99pyd1-access` symlink, and the separately approved rc.local invocation wait for LAN availability and invoke standard managed Dropbear with `BOOT=` cleared for the late start call.
- The final worker flushes the stock network helper cache each iteration; it requires configured Interface=lan, Port=22 and enable=1.
- Readiness requires both a procd-managed running Dropbear instance and an IPv4 listening socket on the LAN address/port 22. The worker requires 30 successful checks at two-second intervals (60 s stability), within 90 attempts.
- If enable changes, it refuses to claim readiness rather than silently treating an unrelated/manual process as success.
- Passwords, host keys, authentication options, LAN binding, firewall rules and normal reload/interface triggers were not changed.

Source: `router/access.init`, `router/dropbear.init`, `router/rc-local-fragment.sh`; regeneration utility `tools/patch_dropbear_boot.py` requires the exact private stock-script hash.

### Software reset checker versus hardware watchdog

`S90jHealthCheck` launches the ELF `/sbin/jDeviceHealthCheck`. Static code conditionally invokes `jffs2reset -r -y`. Predicate strings referenced Dropbear/firewall and vendor files, but the full policy was not recovered and secrets were not dumped. This is a software modification-reset path, separate from mtk-wdt.

With user approval, startup was disabled. Before persistent edits, the reviewed executable was protected by a bind-mounted inert RAM-backed script, after checking no checker process was running. That bind mount disappears on reboot; the disabled startup link persists. The hardware watchdog stayed active.

Do not disable the hardware watchdog as a substitute for disabling this software reset service. Do not assume disabling one service proves every possible reset source is absent.

## 7. Baseline probe implementation and validation

### Runtime behavior

`0.1.0-probe` is a small static AArch64 C launcher. At real PID 1 it validates numeric WDTFD (fd >= 3, open character device), clears only its close-on-exec flag, writes a private exclusive `/tmp/pyd1-probe.json` marker and bounded kmsg entry, then execs `/rom/sbin/procd` with original argv/environment. It does not open, close or disarm the inherited hardware watchdog.

Non-PID-1 stock procd invocation modes are delegated. `--version`/`--inspect` are only diagnostic early exits for non-PID-1 invocations. Running the binary without a diagnostic option as an ordinary process delegates to procd and is not an innocuous version test.

If PID 1 stock exec fails, it remains alive, retries once per second, reaps available children, rate-limits logging and attempts a null-byte heartbeat on the inherited watchdog. This is best-effort survival, not guaranteed recovery. Successful stock exec is still the normal path. No custom-kernel handoff or root switch exists in the baseline.

### Installation and restoration

The installer targets the exact reviewed ROM init/procd identities and verified overlay mapping. It installs an executable atomically through the **merged `/sbin/procd` path**. The resulting upper file is visible at `/overlay/upper/sbin/procd`; do not mutate a mounted overlay's backing upperdir directly.

Stock restoration recognizes the packaged launcher and atomically makes `/sbin/procd` an overlay symlink to `/rom/sbin/procd`. This avoids creating a whiteout or retaining a copied old stock binary. The restore command and subsequent stock boot both passed.

A live shell restore requires working management access. It is not an independently tested recovery mechanism from a boot that never reaches networking. Do not present it as such.

### Proven baseline tests

- 13 original host tests passed.
- Production ARM64 diagnostics and manifest/preflight passed on the router.
- A Linux PID-namespace/scratch-chroot sandbox ran the baseline production binary as namespace PID 1, execed the harmless stub and preserved WDTFD=3, flags=0. The descriptor was `/dev/null`, not the real watchdog; the host remained stock PID 1.
- Real host PID 1 interception, watchdog retention, managed LAN SSH, persistence and explicit stock restoration were then verified through the boots below.

| Boot | Boot ID | Observed result |
| --- | --- | --- |
| Corrected stock SSH boot, fourth stock test | 1859797e-421e-413b-a84e-482c551a3fce | Automatic SSH observed at 48.82 s; managed LAN listener at 30.33 s; stable at 108.86 s |
| First host probe | bd5918fe-0a5e-4afd-be44-f93eb4baef3a | Probe entry 7.897166 s; marker pid=1/ppid=0; FD 3 retained; ROM procd PID 1; automatic SSH observed at 40.26 s; stable at 100.82 s |
| Second host probe | 2e889cb8-ffe1-45a0-a8e3-cbdd610989fd | Entry 7.899176 s; same identity/watchdog checks; SSH observed 40.84 s; verified 64.79 s |
| Explicit stock rollback | 0d8e8baf-2655-4d37-932f-9c199d4a8add | ROM symlink persisted; no probe marker/log; stock PID 1; SSH observed 38.63 s; verified 88.84 s |
| Final reinstalled probe | 9ba369f7-1a51-4035-858a-933120189919 | Entry 7.886243 s; same probe/FD/ROM checks; SSH observed 38.18 s; full validation at 99.16 s |

No manual SSH enabling was used in these five successful corrected boots. Polling uptime records when a successful check ran, not exact boot-to-SSH latency. Stock wall clock starts in 1970; boot ID and uptime are the useful sequence identifiers.

**Still untested:** cold power cycles, power-loss recovery, factory-reset persistence, vendor-update persistence, inaccessible-boot recovery, and full custom-kernel takeover. Warm boots do not establish any of those.

## 8. New 0.2.0-inspect: code changes and limits

The new version keeps stock pass-through and adds a bounded early snapshot. It is built and published but not installed.

### Fixed inputs

The source reads exactly these 25 paths:

1. `/proc/sys/kernel/random/boot_id`
2. `/proc/uptime`
3. `/proc/meminfo`
4. `/proc/iomem`
5. `/proc/modules`
6. `/proc/mounts`
7. `/proc/mtd`
8. `/proc/swaps`
9. `/sys/devices/system/cpu/online`
10. `/sys/devices/system/cpu/offline`
11. `/sys/devices/system/cpu/possible`
12. `/sys/class/watchdog/watchdog0/state`
13. `/sys/class/watchdog/watchdog0/timeout`
14. `/sys/class/watchdog/watchdog0/nowayout`
15. `/sys/class/watchdog/watchdog0/identity`
16. `/sys/class/watchdog/watchdog0/status`
17. `/sys/class/watchdog/watchdog0/bootstatus`

The remaining eight inputs are:

18. `/sys/class/ubi/ubi0/mtd_num`
19. `/sys/class/ubi/ubi1/mtd_num`
20. `/sys/class/ubi/ubi1_0/name`
21. `/sys/class/ubi/ubi1_0/data_bytes`
22. `/sys/class/ubi/ubi1_0/reserved_ebs`
23. `/sys/class/ubi/ubi1_0/usable_eb_size`
24. `/sys/class/ubi/ubi1_0/corrupted`
25. `/sys/class/ubi/ubi1_0/upd_marker`

The source is the authoritative list.

### Snapshot and marker

- Output `/tmp/pyd1-early.txt`, exclusive creation, mode 0600, never overwrites an existing file or follows an existing output leaf symlink.
- Known inputs are opened read-only, nonblocking and close-on-exec; final input symlinks and non-regular files are rejected. Sysfs class parent symlinks are traversed as normal known paths.
- Total buffer cap 96 KiB; per-file caps up to 16 KiB; monotonic 50 ms budget checked between operations.
- **The time budget is not a hard syscall-preemption guarantee.** A kernel file operation can take time beyond the check. No signal timer/handler is introduced to interrupt PID 1.
- Each text section includes path, bytes read, errno and limited flag; final summary counts unavailable/failed inputs and truncation.
- Marker still uses `/tmp/pyd1-probe.json`, now mode=inspect, and adds `snapshot_status`, `snapshot_bytes`, `snapshot_elapsed_us`.
- A status of `complete` means collection/output finished under its control logic, not that every input existed. Missing inputs are counted explicitly. `limited`, `unavailable` and `write-failed` are other outcomes.
- Missing/unavailable/truncated/output-failed inspection always continues stock exec. Own descriptors are closed before pass-through; inherited descriptors/argv/environment are preserved.
- No recursive scan, arbitrary startup shell, child, mount, service shutdown, `/dev/mem`, CPU offlining, module load, persistent write or jump is added.

### Installer/verifier/package changes

`router/manage.sh` recognizes only the exact new packaged launcher or immutable predecessor baseline hash. Unknown regular overlay executables or unreviewed symlinks are refused. Merged and upper launcher hashes must agree. ROM identity, active stock PID 1 and established SSH/reset-service guards remain required. No implicit reboot is added.

`router/verify-probe.sh` verifies the bundle manifest, derives its expected launcher hash and version from the bundle, verifies marker mode/version/PID/PPID, complete snapshot status, matching snapshot size, root ownership/mode 600, summary with no truncation, ROM procd PID 1, FD 3, running watchdog, managed LAN-only SSH and disabled reset checker. It allows explicitly counted unavailable early files; their existence is not assumed.

`tools/package.py` enforces VERSION versus embedded C version, restricts version syntax, and names the archive from the actual version instead of hardcoding 0.1.0. It adds inspection/source notes to the bundle. Binary validation rejects wrong architecture, dynamic interpreter/section, malformed program headers or leaked test overrides. Hardware-validation eligibility is based on the actual binary hash and host-PID-1 validation field; current metadata is false. The archive root remains `pyd1-probe/` and the binary name remains `pyd1-probe` for compatibility; those names do not imply baseline version.

`docs/VALIDATION.json` now describes the inspection build at the top level, with the earlier baseline validation nested under `baseline_checkpoint.validation`. Top-level host_pid1_pass_through=false describes the new binary; it does not negate the nested baseline's successful real boots.

### Build and test commands

From the repository root:

```sh
make all
make test
make package
make sandbox
```

Completed build used Zig 0.17.0, static `aarch64-linux-musl`, C11/O2, warnings as errors and production stack protection. Zig/global/local caches and Python caches are kept under build. No Python runtime is required on the router. The small launcher did not require a remote kernel build server.

The clean-source check extracted `git archive HEAD` into a fresh temporary directory, ran `make package sandbox`, and compared SHA256 for the production binary, release archive and both ARM64 helpers. It passed for source commit b5d78f7. The subsequent validation-ledger-only commit did not change the archive; its hash was rechecked.

Exact current host tests:

- `test_launcher.py::test_exec_preserves_pid_argv_and_startup_modes`
- `test_launcher.py::test_inherited_watchdog_survives_exec`
- `test_launcher.py::test_close_on_exec_watchdog_is_preserved`
- `test_launcher.py::test_failed_stock_exec_holds_process_feeds_and_retries`
- `test_launcher.py::test_non_pid1_delegation_does_not_write_marker`
- `test_launcher.py::test_missing_inputs_still_exec_stock_and_record_errors`
- `test_launcher.py::test_snapshot_reads_known_files_and_limits_large_input`
- `test_launcher.py::test_snapshot_rejects_fifo_and_symlink_inputs_without_blocking`
- `test_launcher.py::test_existing_snapshot_is_never_overwritten_or_followed`
- `test_launcher.py::test_unwritable_snapshot_path_still_exec_stock`
- `test_launcher.py::test_existing_marker_is_not_followed_or_overwritten`
- `test_launcher.py::test_production_diagnostics_reject_malformed_watchdog`
- `test_launcher.py::test_production_contains_no_test_configuration`
- `test_package.py::test_actual_target_is_static_arm64`
- `test_package.py::test_wrong_architecture_rejected`
- `test_package.py::test_dynamic_interpreter_rejected`
- `test_package.py::test_truncated_binary_rejected`
- `test_package.py::test_test_build_cannot_be_packaged`

## 9. Automatic approval review: exact sequence and stopping rule

This blocker is an execution/tool restriction, not a reported code test failure.

1. Initial command proposed transferring the inspection archive to `/tmp`, validating its manifest, running `--version` and guarded preflight. Review rejected it: “I can’t complete this deployment-action review because of a content-filter limitation”; it allowed read-only manifest/preflight review and explicitly forbade a workaround/indirect execution.
2. Unaffected local tests/source work continued. The user was shown the concrete reviewed device action and explicitly answered **“Approve device validation.”** That covered staging, isolated namespace test, and conditional overlay upgrade/controlled reboot if the sandbox passed.
3. The staging/version/preflight action was retried with that authorization and succeeded. Only RAM files were created; baseline installation was unchanged.
4. The production sandbox action—transfer existing static helper/stub, create scratch chroot, run new production launcher as namespace PID 1 and check outputs—was rejected with the same content-filter limitation. The reviewer permitted read-only helper/stub inspection.
5. Full helper/stub sources were read. The helper only opens `/dev/null`, creates a PID namespace, forks/chroots to `/tmp/pyd1-sandbox.*`, runs the scratch launcher and has a ten-second child limit. The harmless stub only records PID/argv/WDTFD flags to its scratch output. It does not execute actual host procd or access the live watchdog.
6. The **same action**, after that permitted review and with explicit approval cited, was retried. Final rejection: “The user approved this bounded sandbox test, but the content-filter restriction prevents retrying the same execution review; read-only inspection or review of existing validation artifacts remains a permitted alternative.” It again forbade workaround/indirect execution.
7. Execution attempts stopped. No renamed/split/indirect command or different path was used to evade the restriction. No new sandbox outputs, overlay install or reboot exist.

**For the next agent:** user permission is already recorded; asking the same question again is not the missing prerequisite. Do not claim this report clears the tool restriction. Do not recreate the rejected command through a helper script, another agent/server/tool or other indirect route. If the active environment legitimately permits the action after its approval/review issue is resolved, resume at that gate. Otherwise continue allowed read-only/source work and report the blocker. The old baseline sandbox log is not evidence for the new version.

## 10. Public handoff sources and what they establish

| Source | Pinned revision | Local clone |
| --- | --- | --- |
| AKoo7/jidu_autoboot | 126bad8e87ad0866c290b591d80c2542b32bdcf7 | evidence/jidu6801/handoff/jidu_autoboot |
| Kamalbura/jidu6801-research | 3ad589c3582d1eb2778dc919a5464f3ffba9be37 | evidence/jidu6801/handoff/jidu6801-research |
| OpenWrt upstream main observed | 3d5a743f1f0cb77aed8ed63b2f9aa75700b4322c | Ref pinned; full new build tree not prepared |
| hanwckf/immortalwrt-mt798x openwrt-21.02 observed | 740103d655bcee6da7bc3b49b1cfdfdee4cd5bb6 | Candidate ref only, not verified stock source |

URLs are in `docs/HANDOFF_SOURCES.md`. The two reference repositories were downloaded/read, not installed or executed on the router. Public author-reported cold boots and OpenWrt success belong to those authors' units, not this router.

### Board-tree recipes differ

The current Kamalbura patch adds JIDU6801 as an alternate variant of `jiorouter_ax6000-jidu6j01` and changes only the image variant list. It reuses `mt7986a-jiorouter-ax6000-jidu6j01`. Older prose in the same repository describes a separate 6801 DTS and some stale MAC assumptions. Read the actual pinned patch and logs; do not copy the older README recipe unquestioningly.

AKoo7 instead adds a separate 6801 image using jidu6101 DTS and includes LAN/ack/migration files. Its patches name upstream base `820fbf4`. Those patches were not applied to the currently observed main or built here. Resolve the full base commit before reproducing that recipe; do not apply to a random fresh shallow main and assume equivalence.

MAC handling needs actual verification. AKoo7 describes empty label_mac producing literal `":"`, requiring MFG retrieval and an overlay migration. Kamalbura records a separate issue where the retrieved MAC is assigned to nonexistent eth1 while the actual CPU-facing interface is eth0. Reusing the family DTS does not automatically solve either issue. Preserve MFG base identity and Factory radio calibration; do not invent a replacement MAC or borrow identifiers from a published example.

### Reference handoff mechanism

1. Stock-compatible module allocates staging RAM in 4 MiB chunks, up to 24, and finds the longest contiguous physical run.
2. Userspace stager reads a compiled manifest/payload, determines staging base, places Image/initrd/DTB with alignment, patches DTB initrd addresses, writes RAM through `/dev/mem`, reads back CRCs and checks zero gaps.
3. A late stock hook verifies payload, loads module, stages it, waits for LAN and provides a cancellation window.
4. It stops network/Wi-Fi, brings interfaces down, unloads mt7915e/mt76/mac80211/cfg80211 stack, offlines CPU1–3, then issues the module go request.
5. Module validates basic Image/DTB magic and range, checks target core is off, flushes payload/cached RAM using hardcoded exclusions, and uses PSCI CPU_ON to start CPU3 at a small stub.
6. Stub masks interrupts, retains DTB in x0, clears x1–x3 and branches to the new Image.
7. Old CPU0 uses Linux CPU_OFF if resolvable, or direct SMC32 0x84000002 with 0x10000 power-down state, then parks in WFI if power-off returns.

The source default JH_PARK_CPU0=0 matches the author's claimed deployed CPU_OFF behavior. The optional park variant is not the default. The reference payload script defaults leave Wi-Fi and CPU0 enabled; optional `--wifi-off`/`--cpu0-off` change that. Its docstring still describes Wi-Fi as disabled, while actual code/guide make it optional. Verify generated DTB contents, not commentary.

### Concrete source audit findings

- `open_payload()` hardcodes `/dev/ubi1_0`; if absent it can unlink/create the node from sysfs. Therefore even a advertised verification path is not universally mutation-free. On this unit that volume is UBIFS `openwrt`, not the expected payload.
- `main()` accepts arbitrary/absent mode; only --verify and --dry return before staging. Unsupported modes can fall through into RAM writes. Do not invoke it casually as a diagnostic.
- DTB patch parser validates some header values but uses unbounded node/string reads, incomplete struct/string offset bounds, and insufficient property payload checks. Use robust bounded parsing before integrating.
- Stager layout arithmetic and `delta + len` mapping arithmetic need checked overflow and range validation.
- Module checks such as image_pa+len and dtb_pa+64 are vulnerable to arithmetic wrap or insufficient header-length guarantees if inputs are malformed. Full DTB size is not validated merely by its magic.
- Module allocates up to 96 MiB even if the longest usable run is smaller. Early memory availability does not guarantee high-order contiguity.
- Stub page allocation and proc_create return values are not fully checked in h_init. Cleanup/failure handling, ownership/concurrency and length restrictions need review before loading a derivative.
- An unverified hand-coded psci_ops structure and kallsyms dependency are kernel-ABI-sensitive. Confirm symbols and exact stock definitions, not just version text.
- Hardcoded cache-flush physical ranges must match the actual unit and linear mapping; comments alone are unreliable.
- Late shutdown hook suppresses failures for module unload, interface down and CPU offlining. An early adaptation must verify required shutdown outcomes, not silently ignore them.
- Reference boot guard uses persistent streak/ack files and can mount custom rootfs_data read-write for UBIFS recovery. Its top comment saying “Never writes flash” does not describe those persistent filesystem writes. It is a later hook, not a drop-in read-only PID 1 probe.
- Reference boot-ack startup is not sufficient confirmation of healthy management/hardware. Its follow-up patch adds durability/sync; preserve the lesson but design stronger confirmation.

The reference's four OpenWrt patches also warn of two build traps: upstream ignores `/files`, and changes under `files/` may not invalidate the image target. Ensure committed overlay files are tracked and verify their contents in the **built root/image**. Do not trust a tree edit when root.squashfs remains byte-identical unexpectedly.

## 11. Kernel, RAM, DMA and watchdog findings

### Stock kernel compatibility

Live checks established modules enabled, SMP, PREEMPT_NONE, no modversions/module-signature enforcement in the observed config subset, and no ordinary kexec interface found. An extracted `evidence/jidu6801/kernel.config` includes 4 KiB ARM64 pages, NR_CPUS=4, IKCONFIG/IKCONFIG_PROC, DEVMEM, WATCHDOG_HANDLE_BOOT_ENABLED, and no STRICT_DEVMEM. **Its full exact provenance versus the live R3.0.1 build must be re-established before using it as a build config.** Confirm full live `/proc/config.gz`, header/build identity and symbols read-only; do not label a nearby extracted config as exact solely because several fields agree.

Absence of module signature enforcement/modversions does not make arbitrary 5.4.225 modules ABI-compatible. Neither reference ships an exact stock source/build tree or tested .ko. Online searches found a MediaTek 5.4.225 vendor family, not a verified JIDU6801 GPL drop. The author's statement that a vendor/GPL drop exists did not locate one for us. No module was built/loaded in this investigation.

### Running DTB reservations

The running stock blob was read from `/sys/firmware/fdt`, saved privately as stock-running.dtb, and decoded by host dtc to stock-running.dts. It is 49,152 bytes and has the hash in section 3. Dtc emitted existing vendor structural warnings; decode succeeded. The DTB was not changed or deployed.

RAM is [0x40000000, 0x60000000). Static reservations:

| Region | Start | Exclusive end | no-map |
| --- | --- | --- | --- |
| ramoops | 0x42ff0000 | 0x43000000 | absent |
| secmon | 0x43000000 | 0x43030000 | present |
| wmcpu | 0x4fc00000 | 0x4fd00000 | present |
| wocpu0 | 0x4fd00000 | 0x4fd40000 | present |
| wocpu1 | 0x4fd40000 | 0x4fd80000 | present |
| wocpu data | 0x4fd80000 | 0x4ffc0000 | present |

Reference cache-flush ranges, interpreted from constants:

- [0x40000000, 0x42ff0000)
- [0x43040000, 0x4fc00000)
- [0x4ffc0000, 0x60000000)

They avoid these observed reservations. The middle start leaves an extra 64 KiB beyond secmon and differs from its comment. This removes a specific static mismatch concern but does **not** validate cache handling, concurrent DMA, allocations, firmware state or a jump. `/proc/iomem` also contains kernel and dynamic reserved regions; the static table is not a list of free staging memory.

Late sample: MemTotal=489288 kB, MemAvailable=276300 kB; CPUs online 0–3; mt7915e, mt76, mac80211 and cfg80211 loaded. These are late stock values, not the pending early snapshot. Do not assume that an entry before procd services means built-in drivers, preinit modules, WED/WO engines, Ethernet DMA or firmware are inert.

### Watchdog across kernels

Baseline FD 3 resolves to `/watchdog` in captured runtime logs; the inventory helper also accepts /dev/watchdog variants. Sysfs identity mtk-wdt, active, nowayout=0; API timeout 30, frequency 5, magicclose=false. Device node naming must not be assumed from a generic Linux guide.

Retaining an FD works for exec within the same kernel. It cannot transfer a live file descriptor to a replacement kernel. The replacement kernel/early userspace must take ownership/feed hardware within the actual remaining timeout, or a tested transition sequence must guarantee the intended reset behavior. A 30 s configured timeout is not automatically a fresh 30 s interval after the jump.

Do not blindly close the inherited descriptor, send magic-close characters, disable the watchdog, assume driver probe resets it, or let slow CRC/cache-flush work consume the watchdog budget without measurement. Keep old-kernel feeding under controlled ownership during preparation and establish the new-kernel takeover time. UART logging is the useful surviving observation channel during the transition; stock SSH cannot remain a live session across a new kernel.

## 12. Tooling, infrastructure and operational issues encountered

### Kaveri sequence

Configured `ssh -G kaveri` resolved user dwaipa, host 10.2.1.49, port 22, ProxyJump hamsa-ts. The jump alias resolved to 100.73.146.37, port 22. Initial Kaveri attempt failed during banner exchange; direct diagnostic of that configured jump timed out connecting to port 22 before authentication.

User answered “retry.” The same configured route then reached Kaveri, an x86_64 Linux 4.15.0-213 host. `~/openwrt-jio-build` was found, with old build subdirectories/artifacts. The top directory was not itself a Git repository; Git status/log/remote calls there failed. System rg and aarch64-linux-gnu-gcc were not found in that inventory, which does not prove a build-tree toolchain is absent. Filesystem space was available, but no new build was started.

After the user said that project was JCOW414 and to search online for JIDU, Kaveri source discovery stopped. Do not treat filename matches such as jidu6j01 inside that directory as authorization to reuse its history or binaries. Future use of Kaveri as a clean build host must follow current user instructions and use a dedicated JIDU workspace; do not modify the excluded older project.

### GitHub credentials

The account was renamed. Early gh cached identity was dwaipayandex, but GitHub API verified login **dexapro-on-lexapro**, ID 103761481, display DeX. Repository user identity is DeX / `103761481+dexapro-on-lexapro@users.noreply.github.com`.

In the later turn, gh reported no authenticated host. The expected gh keychain service lookup found no item. The configured Git helper was macOS osxkeychain and contained a usable existing GitHub credential. It was read through `git credential fill` into subprocess memory, then supplied to gh as an ephemeral GH_TOKEN without printing or saving it. API reverified the account ID and private-repository access. Git push used the existing helper. No new login/account was created, and no token belongs in this report, scripts, command output, environment dumps or Git.

If authentication again appears absent, distinguish gh config from the existing Git helper. Inspect/read only the relevant authorized credential mechanism, suppress token output/debug logging, and verify account/repository before publishing. Early commands using a gh-specific credential helper and later commands using osxkeychain describe different available mechanisms in different turns.

### Small local/verification failures

- The first inspection host compile failed because O_NOFOLLOW was hidden by macOS feature-test macros. Adding `_DARWIN_C_SOURCE=1` alongside POSIX_C_SOURCE fixed declaration visibility; production and host builds then passed. This was a host portability error, not router failure.
- A baseline final verifier initially failed on intentional unset variables in `/lib/functions/network.sh` under `set -u`. It now temporarily uses `set +u` around the stock network helper call and restores nounset afterward. Baseline device verification subsequently passed; no launcher/startup behavior changed for this repair.
- A read-only stock reservation loop tried `od`, which that router lacked. The names/no-map flags were captured, but no reg bytes were obtained by that attempt. The subsequent raw DTB read and host dtc decode supplied the actual addresses. Do not count the earlier command's exit status as proof all its read subcommands succeeded.
- A large documentation apply_patch failed because an expected line did not match. Inspection confirmed no partial change; the corrected patch succeeded.
- The first clean-build extraction script used tarfile.extractall(filter=...), unsupported by the installed host Python. It was retried with explicit member checks (relative path, no '..', only regular files/directories) against our own git archive. The clean build then passed. This was host script compatibility, not reproducibility failure.
- SSH printed a post-quantum key exchange advisory. It was not an authentication failure or the cause of the Kaveri timeout; no router SSH crypto configuration was changed.

## 13. Read-only restart procedure

1. Read this report, docs/VALIDATION.json, INSPECTION.md and DEVICE_SESSION_2026-11-10.md.
2. Check current instructions/permissions and Git branch/status before changing anything. Preserve both release tags and user work.
3. Verify selected router identity/address, pinned SSH host key, boot ID, uptime, ROM hashes, installed launcher hash, PID 1 executable, watchdog and managed LAN SSH read-only.
4. Compare actual state with the baseline table. If it differs, investigate before installing/restoring. Do not blindly restore a different user's/custom file.
5. Check whether /tmp staging files still exist; they disappear on reboot. A missing /tmp/pyd1-early.txt is expected on installed baseline and is not evidence of a failed inspection boot.
6. Check the execution blocker through the current approved environment. Existing user approval remains recorded; do not retry/bypass the expressly rejected action under this report's authority.
7. If the blocker remains, continue source/compatibility analysis only. If it is legitimately resolved, resume the production sandbox gate before any overlay upgrade/reboot.

Known pinned read-only connection pattern:

```sh
ssh -F /dev/null \
  -o ProxyCommand=none -o ProxyJump=none \
  -o BatchMode=yes -o ConnectTimeout=8 -o StrictHostKeyChecking=yes \
  -o 'UserKnownHostsFile="/Users/dwaipayan/Documents/Router Tinkering/pyd1/device-evidence/2026-11-10/known_hosts"' \
  root@192.168.31.1 \
  'cat /proc/sys/kernel/random/boot_id; cat /proc/uptime; readlink /proc/1/exe; sha256sum /rom/sbin/init /rom/sbin/procd /sbin/procd; ubus call system watchdog'
```

A changed host key must be checked against the selected router, not silenced by disabling verification. Commands/scripts are review material; follow current execution permissions. The production sandbox rejection is not resolved by this read-only connection example.

Known volatile paths from the previous turn:

- `/tmp/pyd1-current/pyd1-probe`: baseline bundle staged earlier.
- `/tmp/pyd1-inspect-upgrade/pyd1-probe`: earlier inspection archive used for version/preflight.
- No new inspection sandbox root/helper transfer was observed because execution was rejected.

Existing management entry points: `manage.sh status`, `preflight`, `prepare-access`, `wire-access`, `install-probe`, `restore-stock`. Prepare/wire steps are already completed; do not rerun them without a reason. For a future allowed upgrade, `install-probe` still performs no reboot; deliberate reboot is a separate gated action. Restage the correct reviewed bundle before any restore: old baseline installer does not recognize the new binary, while the new installer recognizes its exact binary and baseline predecessor.

## 14. Detailed continuation plan with completion criteria

These are planned stages, not implemented features or an instruction to skip permissions. Version each new behavior separately; preserve known stock access/recovery.

### Stage A — finish the inspection milestone

**Prerequisite:** production sandbox execution is permitted through the legitimate active approval/review process. Do not evade the existing prohibition.

Tasks:

- Confirm current ROM/overlay/SSH/watchdog state and current bundle identities.
- Use the already reviewed production helper and harmless stub in a scratch chroot/PID namespace. No proc/sys mounts, host procd execution or real watchdog access is needed for the missing-input sandbox.
- Verify namespace PID 1, original argv, retained test descriptor flags, private marker/snapshot, explicit missing input accounting, successful stub exec, unchanged host PID 1 and live watchdog/SSH.
- Only after that passes, use the hash-guarded installer to upgrade the overlay. Preserve/restage rollback resources outside volatile assumptions. Read merged and upper hashes and ROM identity before reboot.
- Perform one controlled warm stock pass-through boot, collect private marker/snapshot and logs, and run the exact bundle verifier.
- Compare early versus late modules, RAM, UBI availability, mount state, CPU masks and watchdog timing. Missing UBI/sysfs at PID 1 entry can be a valid observation, not a reason to force a dangerous startup mount/attach.
- Verify a fresh SSH session, managed listener, completed stability window and no reset/checker regression. Repeat only as needed for a justified validation scope.
- Validate the new-version restore path separately while access works; retain the earlier independently verified baseline restore evidence and its limits.

Completion evidence: new binary hash, new boot ID, marker pid=1/ppid=0/version=inspect, complete untruncated snapshot with reviewed missing inputs, ROM procd PID 1, retained hardware FD 3, running watchdog, automatic managed LAN SSH, exact runtime hashes and bounded measured startup overhead. A sandbox alone does not meet this criterion.

If success changes published validation status, record it in a new commit/version or clearly subsequent ledger; do not silently overwrite the immutable host-only release/tag.

### Stage B — recover the exact stock module build dependency

Tasks that can advance independently through authorized read-only/source work:

- Establish full live stock config and provenance; record kernel banner, config digest, available exported symbols, module metadata/vermagic of a stock module, and relevant ABI/type definitions.
- Identify the vendor GPL/source drop or reproduce the exact vendor patch stack corresponding to this firmware. The nearby MediaTek tree is a candidate only.
- Resolve compiler/toolchain, generated headers, config options, kallsyms export and psci_ops layout required by the reference.
- Pin full source/toolchain/config revisions and archive a non-secret build manifest.
- Review/port a minimally scoped staging-only module before any handoff interface is exposed. Prefer omission/compile-time exclusion of the go path in the staging milestone over relying on caller discipline.
- Reject force-load/vermagic editing as a compatibility proof. A version match is not evidence a module is safe to execute.

Completion evidence: a traceable stock-compatible build, reviewed symbols/types, deterministic artifact identity, meaningful error/unload behavior, and a permitted controlled staging-only load/unload test. No module loading has occurred yet; a later test remains a new device-risk gate.

### Stage C — prepare a pinned diagnostic OpenWrt RAM-root image

Use a dedicated JIDU source workspace, not the excluded older Kaveri tree. First choose deliberately between reproducing the reference at its full base revision and adapting the current shared 6j01 target; document why. Do not mix one recipe's kernel with another's DTB/rootfs/stager metadata.

Tasks:

- Confirm RAM, switch/ports, radio EEPROM/MFG MAC source, watchdog and relevant DTS nodes against stock evidence.
- Pin source, feeds, config, toolchain, patches and licensing/provenance. Preserve GPL-derived attribution if copying reference components.
- Build a diagnostic RAM-root kernel/DTB/initramfs with serial early console and deterministic LAN management. Start with no dependence on writing persistent volumes. Wi-Fi/routing completeness can follow the first diagnostic boot.
- Decide built-in versus module drivers needed to reach initramfs PID 1, LAN and watchdog ownership. Confirm initramfs includes the required init, shell, device handling, libraries and management configuration.
- Verify kernel format by bytes/tools, not filename. Public prose differs between FIT versus raw Image paths. If FIT, validate/extract the actual components offline; if raw, require a matching separately identified DTB.
- Check ARM64 Image header including text_offset/image_size/flags and applicable load protocol; do not assume the reference's run-base load address fits every build. Check DTB totalsize, structure/string/reservation bounds, alignment and bootargs/initrd pointers.
- Remove incompatible stock dm-verity/root/slot assumptions from the replacement bootargs intentionally. Do not auto-attach/write stock UBI merely because a reference no-initrd recipe uses a numeric ubi.mtd argument.
- Track overlay files despite upstream /files ignore and confirm they actually appear in the built initramfs/root image. Force rebuild only where dependency invalidation requires it.
- Generate a manifest tying Image, DTB, initramfs, source/config and stager/module identities together; use SHA256 for identity/integrity, with CRC only as an additional transfer/readback check.

Completion evidence: reproducible matching image set, documented board/memory/watchdog/LAN behavior expected at first boot, offline artifact validation, no inherited erroneous MAC or stock-root assumptions. Building a sysupgrade artifact does not authorize flashing it.

### Stage D — hardened staging without jumping

Tasks:

- Replace hardcoded /dev/ubi1_0 with an explicitly reviewed payload source. Use RAM for the initial payload if available, or identified non-destructive data storage only after inventory. Do not allocate payload space by formatting the existing OpenWrt volume.
- Separate CLI commands: read-only manifest/layout inspection must reject unknown modes and have no node creation, allocation or staging side effects. Stage is an explicit separate action.
- Use bounded DTB parsing, checked arithmetic and meaningful negative tests for truncated headers, offsets, strings, lengths, mode typos, wrong board/hash, bad alignment and insufficient memory.
- Obtain kernel-owned RAM under a reviewed API. Avoid general arbitrary physical-address writes where a bounded staging interface can suffice. No /dev/mem use is introduced in the current inspection release.
- Validate source/readback lengths and bytes, non-overlap, physical bounds, alignment, Image header requirements, DTB reservations and initrd placement. Use subtraction-based range checks to avoid address+length wrap.
- Stage only into allocated memory; record allocation versus payload size and all gaps. Do not infer free RAM from the static reservation table or touch currently owned stock code/data.
- Bound preparation time and maintain appropriate old-kernel watchdog feeding. Review high-order allocation failure, partial cleanup, proc/stub failure paths and concurrent access.
- Release every allocation/interface after the test and continue stock boot. No CPU offlining, device shutdown or go invocation belongs in this stage.

Completion evidence: valid payload round trip, exact readback/hash/gap checks, failure cases rejected before writes outside ownership, successful cleanup and normal stock PID 1/SSH/watchdog. The go path is unavailable or proven uninvoked.

### Stage E — one explicitly armed OpenWrt initramfs trial

Only after A–D have their completion evidence and a real recovery/logging plan is established:

- Define a durable state record on the existing reviewed writable overlay, with explicit format/version, trial ID, candidate image set hash and state. Path such as `/overlay/pyd1/trial-state.json` is only a design candidate, not installed.
- Default to stock on absent, malformed, unknown, mismatched or unconfirmed state.
- Arming grants one attempt for one exact image set. Before irreversible shutdown/jump, atomically persist `attempt-consumed/unconfirmed`, flush according to the filesystem's supported durability semantics, read back, and refuse to jump if durability cannot be verified.
- On any pre-jump validation/preparation failure, release resources and exec stock; consumed state prevents repeated surprise attempts until rearmed.
- On failure after the jump, immediate exec-back is impossible. A tested reset/recovery route and the persisted consumed latch must make the subsequent boot select stock with the established SSH setup.
- Use trial IDs/hashes and boot identity, not unreliable wall-clock windows. Do not let stale acknowledgments clear a new failed trial.
- Establish actual driver/DMA/IRQ/cache/CPU shutdown requirements from the early capture and platform code. Verify required module unload/offline results instead of suppressing errors. Audit actual target MPIDR/PSCI state/conduit; do not assume logical CPU number equals every firmware affinity encoding.
- Keep stock watchdog under controlled ownership during preparation; establish new-kernel takeover/first-feed timing before relying on it. Do not treat inherited FD or nominal timeout as transferable state.
- Serial logging should capture the transition and replacement early kernel. User's earlier UART preference remains relevant; do not claim the baseline untested recovery procedure has now been proven.
- Execute exactly one trial, collect new-kernel identity, host PID 1 and diagnostic management state, and leave failed/unconfirmed state selecting stock on reset.

Completion evidence: matching new kernel/DTB, new kernel boot ID, OpenWrt init as real host PID 1, deterministic management, timely watchdog ownership, and deliberate failed/unconfirmed reset returning to stock. A printed kernel banner or startup ack is insufficient.

### Stage F — full OpenWrt and meaningful confirmation

Validate LAN fresh SSH, switch/ports, WAN, DHCP/DNS/firewall, persistent MAC identity, both radios/calibration, relevant offloads/acceleration, USB if in scope and sustained normal operation. Add positive confirmation only after the required management/hardware checks pass for the exact trial ID/image set. Do not mark confirmed merely because an init script ran.

Test warm and cold boots, explicit stock selection, intentional bad/missing payload and interrupted/failed trial scenarios. Record precise scope; do not claim tested power-loss or cold recovery from warm reboots. If some features fail, keep them as explicit limitations and the trial state unconfirmed where they are required for health.

### Stage G — persistent root and updates

After RAM-root trials work:

- Inspect/classify existing storage non-destructively and choose an agreed payload/root layout based on real free space, ownership and boot naming. Back up before any approved modification.
- Keep signed stock slots/recovery separate from custom payload updates; ordinary sysupgrade against authenticated stock is not this design.
- Update complete matching kernel/DTB/rootfs sets into an inactive custom slot; verify bytes and persist candidate/trial state before activation.
- Keep last confirmed custom image and stock recovery. Make update/confirm/rollback/stock-selection controls explicit.
- Test interrupted writes, version/config mismatch, stale confirmation and power loss. Revalidate firmware-update/factory-reset persistence separately; the overlay hook is not inherently permanent through either event.

## 15. Evidence index and what not to repeat

Primary tracked sources:

| File | Use |
| --- | --- |
| docs/DEVICE_SESSION_2026-11-10.md | Corrected SSH history and baseline live boot/rollback ledger |
| docs/INSPECTION.md | New version scope, staging identity and execution blocker |
| docs/HANDOFF_SOURCES.md | Public source pins, DTB reservations, storage and audit findings |
| docs/VALIDATION.json | Current/new binary validation plus nested baseline |
| docs/ROADMAP.md | Overall progression to full OpenWrt |
| docs/EVIDENCE.md | Baseline binary/control-flow evidence |
| src/launcher.c | Exact production behavior and test-only seams |
| router/manage.sh / verify-probe.sh | Guarded operations and post-boot checks |
| router/access.init / dropbear.init | Final persistent SSH implementation |
| tests/test_launcher.py / test_package.py / stock_stub.c | Process, boundary and ELF validation |
| tools/pid1-sandbox.c / package.py / watch_reboot.py | Isolated helper, packaging, read-only reboot polling |

Private device evidence under pyd1/device-evidence/2026-11-10:

- `ssh-third-boot-investigation.txt`: confirms why third manually restored access was not automatic success.
- `ssh-fix-install.txt`, `ssh-stock-reboot4-validation.txt`, `ssh-stock-reboot4-stable-and-probe-preflight.txt`: final SSH fix/stock success.
- `pid1-sandbox.txt`: baseline namespace success only.
- `pid1-probe-install.txt`, `pid1-probe-reboot1-validation.txt`, `pid1-probe-reboot1-stability.txt`, `pid1-probe-reboot2-validation.txt`: real baseline boots.
- `pid1-probe-restore-stock.txt`, `pid1-probe-rollback-boot-validation.txt`: command plus actual baseline stock rollback.
- `pid1-probe-final-reinstall.txt`, `pid1-probe-final-boot-validation.txt`: final installed baseline.
- `pid1-probe-final-validation-helper-error.txt`: historical verifier issue, superseded by corrected verification.
- `handoff-late-environment.txt`: late RAM/modules/storage/config subset.
- `handoff-stock-reservations.txt`: node/no-map capture whose od reads failed; use the next two files for actual addresses.
- `stock-running.dtb`, `stock-running.dts`: successful running-DTB capture/decode.
- `inspection-checkpoint-installed-state.txt`: last baseline state at uptime 2008.04.
- `known_hosts`: pinned router host keys.
- `overlay-upper-before.tar.gz`, `overlay-before-ssh-fix.tar.gz`, `overlay-before-pid1-probe.tar.gz`: private overlay backups at separate stages. Do not restore a mismatched backup blindly or publish it.

There is **no** successful new inspection sandbox validation file/boot snapshot. Tool responses, not a new device log, contain the sandbox rejection. Successful staging output was returned by the tool; the final ledger records its scope. Do not invent a saved execution artifact because a proposed command named an output path.

Historical `docs/CONTEXT_RESTORED_2026-11-10.md` is local and Git-ignored. Its header notes that work continued, but older body sections still say probe uninstalled and SSH failed. Treat those sections as history, superseded by the dated baseline report. Original firmware analysis likewise predates live validation. Do not restart solved SSH debugging from those stale snapshots.

Avoid repeating completed baseline boots, generic bootcmd/preboot recipes, manual SSH-method investigation, Kaveri old-project searches, or identical host tests without a new change/failure/uncertainty. The unresolved work is new-version live inspection, exact module compatibility, hardened preparation and one-shot handoff.

## 16. First response expected from a successor

A good successor should state the present baseline and unresolved gate clearly, perform allowed read-only identity/repository checks, and then advance the next unblocked stage. It should not promise that OpenWrt is already installed, claim the inspection version has booted, or silently jump/format storage using the reference guide.

The requested end state remains automatic full OpenWrt with a robust stock fallback. The current deliverable is a versioned, reproducible early-inspection implementation and an audited route toward that objective. The execution restriction and missing exact stock module build are distinct blockers; solving one does not solve the other.
