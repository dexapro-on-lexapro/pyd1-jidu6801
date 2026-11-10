# JIDU6801: automatic SSH and host PID 1 probe

Device session on 10 November 2026, Asia/Kolkata. User-authorized router:
192.168.31.1 on EN5; stock JIDU6801 R3.0.1, Linux 5.4.225, AArch64.

## Result and current state

Automatic managed LAN SSH, three real host PID 1 probe boots, and an explicit
stock rollback boot are verified. The router is left with the tested probe
installed: it receives PID 1 and then execs stock /rom/sbin/procd. SSH is managed
by stock procd and bound to 192.168.31.1:22. No manual SSH enabling was used in
these five successful boots. No custom-kernel handoff or root takeover is
implemented.

## What failed previously

The user manually enabled SSH after each of the first three stock-only reboot
tests. The third boot's worker log claimed startup at uptime 29.32 seconds,
but subsequent inspection found enable=0, no registered managed Dropbear
service, and the user's manually started server. A process-name match was
therefore insufficient to establish reliable automatic access. The exact
actor/timing that removed the third boot's service was not proven.

The stock Dropbear boot function explicitly writes and commits enable=0 on
release/production firmware. A runtime enable delta and one-shot process
check did not provide durable managed SSH in the previous tests.

## Implemented SSH fix

- Hash-guarded overlay copy of /etc/init.d/dropbear. Only boot() changes:
  preserve the user's enable setting and retain normal OpenWrt BOOT/start
  behavior. Authentication, host keys, service management, LAN binding,
  configuration triggers and interface reload triggers remain stock code.
- Commit enable=1 once if necessary. No repeated boot-time UCI config rewrite.
- The existing approved S99pyd1-access and rc.local call wait for LAN and
  invoke the standard managed service with BOOT cleared for its start call.
- Readiness requires both procd reporting a running instance and an IPv4
  listener on the LAN address, port 22. A bounded stability window follows.
- User-approved jHealthCheck startup stays disabled. An inert RAM bind mount
  guards its reviewed executable before persistent edits and expires on reboot.
  The mtk-wdt hardware watchdog remains active under stock procd control.
- No password, key, auth setting or firewall changes were made. The user's
  private manual SSH method was not requested or investigated.

## Verified boots

| Test | Boot ID | Evidence / outcome |
|---|---|---|
| Corrected stock SSH boot (fourth stock test) | 1859797e-421e-413b-a84e-482c551a3fce | Automatic authenticated SSH return at observed uptime 48.82 s; managed LAN listener at 30.33 s; stable at 108.86 s; stock procd unchanged. |
| First real host PID 1 probe | bd5918fe-0a5e-4afd-be44-f93eb4baef3a | Probe entry at 7.897166 s; marker pid=1, ppid=0, watchdog FD 3 preserved; /rom/sbin/procd became PID 1; automatic SSH return at observed uptime 40.26 s; stable at 100.82 s. |
| Second host probe warm boot | 2e889cb8-ffe1-45a0-a8e3-cbdd610989fd | Probe entry at 7.899176 s; same PID 1/watchdog marker and ROM pass-through; automatic SSH return at observed uptime 40.84 s; verified at 64.79 s. |
| Explicit stock rollback boot | 0d8e8baf-2655-4d37-932f-9c199d4a8add | Overlay ROM symlink persisted; no probe marker or kernel entry log; stock ROM procd ran as PID 1; automatic SSH returned at observed uptime 38.63 s; verified at 88.84 s. |
| Final reinstalled probe boot | 9ba369f7-1a51-4035-858a-933120189919 | Probe entry at 7.886243 s; PID 1 marker and watchdog preservation passed; automatic SSH returned at observed uptime 38.18 s; full final validation at 99.16 s including the completed listener stability window. |

Host polling uptime is the time at which the successful check ran, not an
exact boot-to-SSH benchmark. Router wall-clock time starts in 1970; use boot
IDs and uptime for these comparisons.

## Identities and evidence

Original ROM procd SHA256:
cbd00d8102c236d3f2ee2c56c159a9133f574477ef89efc80d2be5f4daf0a3d1

Installed probe binary SHA256:
b527d59c261a6bc22ded8203ba2ee6b6b1e098bbcbca17591de5cf4dc5bb2876

Patched overlay Dropbear startup script SHA256:
f48eb0f5bdb91dd596e8c5589d66634d0ce9780db42d300fd88f7f539ac1e414

SSH worker SHA256:
2415266bee1e4862f4569a73a5a8335e9b3119728640ad65754efe0affacf81b

BL2 and FIP matched the preinstallation hashes after the first probe boot:

- BL2: 537dd382d2d9ce49675608ac3715074e34bdb4a4e86dfd2c2f16409e8f999070
- FIP: cd204b85467f2f2f209ee41d290f582078ed8c59d34b07d0fa50e0a0cd6b208f

Device evidence is in ../device-evidence/2026-11-10. Read:
ssh-third-boot-investigation.txt, ssh-fix-install.txt,
ssh-stock-reboot4-validation.txt,
ssh-stock-reboot4-stable-and-probe-preflight.txt,
pid1-probe-install.txt, pid1-probe-reboot1-validation.txt and
pid1-probe-reboot1-stability.txt, pid1-probe-reboot2-validation.txt and
pid1-probe-restore-stock.txt, pid1-probe-rollback-boot-validation.txt and
pid1-probe-final-reinstall.txt and pid1-probe-final-boot-validation.txt.

The final read-only verifier was adjusted to accommodate the stock network
library's intentional unset cache variables; the corrected verifier passed on
the final live boot. No launcher or router startup code changed for that repair.

Private overlay backups before SSH and probe installation are stored there
with restrictive file permissions. They are not deployment-bundle content.

The package used for first probe installation had SHA256
1d357a2173f3dd1a77583a091f4a03600e543c7ead48e8b579b983f1e08efeb4.
Its metadata was generated before the hardware boot test. Later packages and
the final validation ledger may have newer documentation/metadata hashes while
retaining the exact same tested launcher binary.

## Limits and next phase

Warm boot tests do not establish cold-power-cycle behavior, power-loss recovery,
factory-reset persistence or preservation through vendor firmware updates.
UART was available per the user but was not connected; no independent recovery
procedure was exercised. A shell restore command requires working management
access and is not recovery from an inaccessible boot.

The probe only logs entry and execs stock procd. It does not yet quiesce DMA,
handoff hardware/watchdog ownership to another kernel, switch roots, select
payload slots or confirm a custom system boot. Those require a separately
reviewed next version after pass-through and restoration validation.
