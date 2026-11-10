# Evidence and current state

Source: privately retained JIDU6801 partition dumps and offline boot analysis.
Raw dumps and the full analysis ledger remain local. Relevant binary identities
and control-flow evidence are summarized below; the dated device-session report
records live verification. Firmware dumps and device secrets are not copied
into the deployment bundle or Git repository.

| Artifact | SHA256 |
|---|---|
| FIP | cd204b85467f2f2f209ee41d290f582078ed8c59d34b07d0fa50e0a0cd6b208f |
| R3.0.1 /sbin/init | 274772c31b3ff4916806df4bd6984a8039ed001168c84651cdceb33efa94fd02 |
| R3.0.1 /sbin/procd | cbd00d8102c236d3f2ee2c56c159a9133f574477ef89efc80d2be5f4daf0a3d1 |

In init's ELF virtual address space, 0x1e30–0x1e38 registers the preinit
completion callback at 0x26c0. The callback prepares `/sbin/procd` as argv[0]
at 0x26dc–0x26e4, exports WDTFD at 0x2954–0x2970, and calls execvp at
0x29ec–0x29f0. Preinit's 80_mount_root hook calls mount_root first.

S90jHealthCheck starts a binary that conditionally invokes
`jffs2reset -r -y`. An early procd interception should precede that service,
and the live service was disabled with the user's approval. Stock procd owns
mtk-wdt FD 3, feeding every five seconds with a 30-second timeout. The actual
probe boot preserved that descriptor and returned to stock procd.

## Validation ledger

- Static init sequence: observed in shipped AArch64 instructions.
- Native host tests: run by `make test`; evidence is process/descriptor behavior.
- Static ARM64 artifact: built and checked by `make package`.
- Actual Linux ARM64 execution: passed on the connected R3.0.1 unit.
- Overlay interception as real PID 1: passed; kernel entry at 7.897 seconds,
  marker pid=1/ppid=0, watchdog preserved, /rom/sbin/procd as the resulting PID 1.
- Automatic managed LAN SSH: passed after the overlay boot-policy correction.
- Warm boot persistence: three real probe boots passed, with automatic managed
  LAN SSH and watchdog continuity.
- Explicit stock restoration: command and actual stock boot passed; probe was
  reinstalled and its final boot verified. See the dated device-session ledger.
- Cold power cycles and independent recovery: not tested in this session.
- Early custom-kernel handoff: not implemented in this phase.
