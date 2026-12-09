# Device session — 11 November 2026

## Context

Continuation of the JIDU6801/PYD1 work, in a new chat, after the
10 November 2026 handoff. The device's Dropbear RSA host key no longer
matched the one pinned from that session. The user confirmed this was
expected (a reset/reflash since then), so the new key was captured to a
throwaway `known_hosts` file for this session rather than overwriting the
pinned evidence copy, and used to connect.

## Live state found

A direct, read-only check (not a reread of prior notes) showed the device
fully reset to stock `GMOBJIO_JIDU6801_R3.0.1`:

- `/sbin/procd` SHA256 matched the stock ROM hash exactly (`cbd00d81...`) —
  the `v0.1.0-probe` launcher was not installed.
- `/proc/1/exe` was the stock procd; no `/tmp/pyd1-probe.json` existed.
- `S90jHealthCheck` was enabled again (the reset-watchdog service).
- `dropbear.@dropbear[0].enable` read `0`, yet two unmanaged `dropbear`
  processes were already running and serving SSH.
- Kernel config, read live: `CONFIG_MODULE_SIG` unset, `CONFIG_MODVERSIONS`
  unset, `CONFIG_STRICT_DEVMEM` unset, `CONFIG_KEXEC_FILE` unset,
  `kptr_restrict=0`, and `/proc/kallsyms` readable with real addresses,
  including a live `psci_cpu_on`. This narrows the eventual kernel-handoff
  work: an out-of-tree module only needs a forced vermagic match, not an
  exact vendor source tree, and the one function a CPU_ON-based handoff
  needs can be resolved from live kallsyms without that tree either.

## Actions taken

1. **`router/manage.sh prepare-access`** — re-neutralized `jHealthCheck`
   (bind-mounted the inert RAM guard, disabled its startup link) and
   persisted `dropbear.@dropbear[0].enable=1`. No reboot.
2. **`router/manage.sh wire-access`** then **`install-probe`** — the latter
   initially refused: it requires a `ubus`-registered, running managed
   Dropbear instance, and the two Dropbear processes already on the box
   were started outside `procd` (parent `ppid=1`, not tracked by the
   service manager), so `ubus call service list` showed nothing.
3. Before touching the existing listener, traced the actual process tree
   for the live SSH session to know exactly what a fix could and couldn't
   safely kill:

   ```
   PID 1 (init) -> dropbear 11978 (listener, started outside procd)
                     -> dropbear 26925 (forked for this one connection)
                        -> shell (26927)
   ```

   `killall dropbear` (what the init script's `shutdown()` hook uses) would
   have killed the in-use session handler (`26925`) along with everything
   else. A targeted `kill 11978` — the listener only — does not; an
   already-accepted child keeps running independently of its parent.

4. **Added `router/backup-listener.sh`** (this session) and started it
   *before* touching port 22: a second, independent Dropbear instance on
   `192.168.31.1:2222`, entirely under `/tmp`, reusing the existing RSA host
   key so its presented fingerprint could be checked against the one
   already pinned for port 22 (confirms same device, not a blind new trust
   decision). Verified end-to-end with a fresh, separate connection before
   relying on it.

   Dropbear on this firmware is a `dropbearmulti` combined binary that
   dispatches on the basename of `argv[0]`; a plain copy under another name
   just prints the usage banner. The script copies the binary once, then
   invokes it through a symlink literally named `dropbear` to get the
   server personality.

5. `kill 11978` — confirmed the active session (`26925`/shell) survived.
6. A **fresh connection to port 22 then failed** (`Connection refused`) —
   the old listener was gone and nothing had replaced it yet; the prior
   automatic restart attempts had already exhausted `procd`'s respawn
   retries while port 22 was still held, so nothing was retrying on its own.
   This is exactly the situation the backup listener existed for. Used it
   to run `/etc/init.d/dropbear stop` then `start`; the managed instance
   bound successfully (`ubus service list` → `running: true`). Verified
   again with a fresh connection on port 22 (host key matched the pinned
   one, no warning) before treating this as resolved.
7. **`router/manage.sh install-probe`** then succeeded:
   `/overlay/upper/sbin/procd` now holds the verified `v0.1.0-probe` hash
   (`b527d59c...`). `/proc/1/exe` reports `/sbin/procd (deleted)` — expected,
   since the currently *running* PID 1 still references the old, now
   unlinked stock inode; the installed probe only takes over on the next
   boot. No reboot was performed.

The backup listener on port 2222 was left running at the user's explicit
request, as a standing safety net for further testing. It requires no
cleanup: it is RAM-only and disappears on the next reboot.

## A correction made during this session

While reviewing `router/access.init` locally to explain a log line seen on
the device (`Starting managed LAN SSH attempt=N uptime=...`), that text did
not appear to match either file version first checked, raising a concern
that something outside this project's own scripts might be writing to the
same log path. Checked properly: the text is produced verbatim by the
correctly committed, reviewed `router/access.init` (git `HEAD`, hash
`2415266b...`), which is exactly what was packaged into the deployed
`v0.1.0-probe` bundle. The mismatch was against a different,
locally-modified-but-uncommitted copy of the same file sitting in the
working tree at the time — unrelated to what was actually installed on the
router. No unreviewed code reached the device.

## Found, not touched

The working tree had pre-existing uncommitted changes unrelated to this
session: a modified `Makefile`, a modified `router/access.init` (a
regression from the reviewed version — an unbounded retry loop instead of
the bounded 90-attempt one, and unconditional UCI writes on every poll
instead of conditional ones), and untracked `kmod/pyd1_handoff/`
(`pyd1_handoff_main.c`, `go_stub.S`), `src/trial.c`, `tests/test_trial.py`.
These look like in-progress kernel-handoff exploration from an earlier
session. None of it was committed, reverted, or otherwise acted on here;
it is flagged for the user's own review.

## Remaining open items

- Cold power cycle and inaccessible-boot recovery for `v0.1.0-probe` are
  still untested on this (freshly reset) unit.
- The backup listener is a manual tool for risky live operations, not a
  permanent access path; it is not installed anywhere persistent and isn't
  meant to be.
- The uncommitted working-tree changes above still need the user's
  decision (keep, fix, or discard).
