#!/usr/bin/env python3
"""Read-only SSH polling against an explicitly selected and pinned router."""
import argparse
from pathlib import Path
import subprocess
import time

p = argparse.ArgumentParser()
p.add_argument("--host", required=True)
p.add_argument("--known-hosts", required=True, type=Path)
p.add_argument("--previous-boot-id", required=True)
p.add_argument("--output", required=True, type=Path)
p.add_argument("--timeout", type=int, default=150)
a = p.parse_args()
if a.host != "192.168.31.1":
    p.error("this device session is scoped to 192.168.31.1")
known = a.known_hosts.resolve(strict=True)
command = ["ssh", "-F", "/dev/null", "-o", "ProxyCommand=none", "-o", "ProxyJump=none",
           "-o", "BatchMode=yes", "-o", "ConnectTimeout=3", "-o", "StrictHostKeyChecking=yes",
           "-o", f'UserKnownHostsFile="{known}"', f"root@{a.host}",
           "cat /proc/sys/kernel/random/boot_id; cat /proc/uptime; readlink /proc/1/exe"]
deadline = time.monotonic() + a.timeout
last = None
while time.monotonic() < deadline:
    try:
        r = subprocess.run(command, capture_output=True, text=True, timeout=7)
        lines = r.stdout.splitlines()
        if r.returncode == 0 and lines and lines[0] != a.previous_boot_id:
            a.output.write_text(r.stdout)
            print("Rebooted router returned over SSH:\n" + r.stdout, flush=True)
            break
        state = "old boot still active" if r.returncode == 0 else next(
            (line for line in reversed(r.stderr.splitlines()) if line.startswith("ssh:")),
            "SSH not ready")
    except subprocess.TimeoutExpired:
        state = "SSH connection timed out"
    if state != last:
        print(state, flush=True)
        last = state
    time.sleep(3)
else:
    raise SystemExit(f"SSH did not return from a new boot within {a.timeout}s")
