#!/bin/sh
# Read-only. Prints everything available about the most recent kernel-handoff
# trial after a reset, in one place, instead of hunting through /sys/fs/pstore
# and /overlay/pyd1 by hand.
#
# This exists because there is no live UART on this unit (unsoldered pads),
# so console-ramoops -- a reserved, no-map RAM region the kernel's console
# log is mirrored into, which survives a reset -- is the only post-mortem
# available. It only captures what was actually logged before the hang, not
# what the kernel was doing at the instant it stopped.
set -eu

echo "== pstore =="
if [ -d /sys/fs/pstore ]; then
    ls -la /sys/fs/pstore
    for f in /sys/fs/pstore/*; do
        [ -f "$f" ] || continue
        echo "--- $f ---"
        cat "$f"
        echo
    done
else
    echo "/sys/fs/pstore does not exist (pstore not mounted or nothing captured)"
fi

echo "== trial state latch (/overlay/pyd1) =="
if [ -d /overlay/pyd1 ]; then
    ls -la /overlay/pyd1
    for f in /overlay/pyd1/*; do
        [ -f "$f" ] || continue
        echo "--- $f ---"
        cat "$f"
        echo
    done
else
    echo "/overlay/pyd1 does not exist"
fi

echo "== watchdog bootstatus (nonzero typically means a watchdog-caused reset) =="
cat /sys/class/watchdog/watchdog0/bootstatus 2>/dev/null || echo "unavailable"

echo "== current boot identity, for correlating against the above =="
printf 'boot_id='; cat /proc/sys/kernel/random/boot_id 2>/dev/null || echo unavailable
printf 'uptime='; cat /proc/uptime 2>/dev/null || echo unavailable
