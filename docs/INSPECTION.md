# 0.2.0-inspect: early environment checkpoint

## Behavior

At real PID 1 entry, the launcher preserves the inherited watchdog descriptor,
reads 25 fixed proc/sys paths, exclusively creates /tmp/pyd1-early.txt with mode
0600, records the result in /tmp/pyd1-probe.json, and execs ROM procd. Stock
PID, argv, environment and inherited descriptors are retained. Inspection's
own descriptors use close-on-exec. Non-PID-1 invocation modes still delegate;
--version and --inspect remain non-PID-1 diagnostics.

The snapshot records boot ID/uptime, memory availability/reservations, loaded
modules, mounts, MTD/UBI availability, CPU masks and watchdog attributes. Each
section records bytes read, errno and truncation. A complete collection can
contain unavailable inputs: check the missing_or_failed summary.

Output is capped at 96 KiB, with per-file limits and a 50 ms monotonic budget
checked between operations. Known proc/sys files are opened nonblocking and
must be regular files; leaf symlinks/special files are rejected. Kernel file
operations are not forcibly preempted: this is not a guaranteed 50 ms deadline.
No signal handler or timer is changed. Collection/output failures continue
stock exec. No recursive walk, child, arbitrary startup shell, device-node
access, module loading, CPU offlining, service shutdown, persistent write or
kernel jump is added.

## Validation on 10 November 2026

- Eighteen host tests pass: PID/argv retention, inherited and close-on-exec
  watchdog preservation, failed-exec retry, missing/large inputs, FIFO/symlink
  rejection, unwritable output and exclusive marker/snapshot creation.
- Static AArch64 Linux artifact, without interpreter or test overrides;
  shell syntax and diff whitespace checks pass.
- Binary SHA256: 3ecd1fbef512010aa7a551a54865c43c65316f2432352b8a64fd62788264917d.
- Bundle transfer to /tmp, manifest checks, --version, and guarded upgrade
  preflight passed on the connected JIDU6801 R3.0.1 unit using this binary.
  That staging bundle had SHA256
  70e8a57632890f5aec10ff10a384e50af68a8b014da97200d2b0f5112c229e98.
  The final checkpoint archive updates documentation/metadata and is not the
  exact earlier staged archive; launcher and guarded shell behavior are unchanged.
- Production sandbox execution did **not** run. Automatic approval review
  rejected it because of a content-filter limitation, including a retry after
  direct source review and explicit user approval. The final rejection forbade
  retrying the same execution review. No workaround was attempted.
- No new overlay installation or reboot occurred. Host PID 1 execution,
  early snapshot timing/contents, watchdog behavior and SSH return for this
  binary remain unverified. Archive metadata marks hardware_validated=false.

## Installed baseline and next gate

The last read-only check confirmed boot ID
9ba369f7-1a51-4035-858a-933120189919 and installed v0.1.0-probe hash
b527d59c261a6bc22ded8203ba2ee6b6b1e098bbcbca17591de5cf4dc5bb2876.
Baseline boot/SSH/watchdog/rollback results remain in
DEVICE_SESSION_2026-11-10.md. The new bundle is only staged in volatile /tmp.
Raw snapshots, DTB/DTS captures and private logs remain Git-ignored.

Finish the production scratch PID-namespace test, then install and validate
a controlled stock pass-through warm boot. Read the early snapshot before
rebooting again, compare it with the handoff prerequisites, and only then
advance to staging a reviewed OpenWrt payload with a stock-compatible module.
Successful host tests or preflight do not establish early device execution.
