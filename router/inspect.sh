#!/bin/sh
# Read-only inventory. Does not open /dev/watchdog or read credentials.
set -u
printf 'PYD1 device inventory v1\n'
uname -a
for file in /rom/etc/openwrt_release /etc/openwrt_release /proc/mtd /proc/cmdline; do
    printf '\nFILE %s\n' "$file"
    cat "$file" 2>/dev/null || true
done
printf '\nRoot/overlay mounts\n'
awk '$2 == "/" || $2 == "/rom" || $2 == "/overlay" {print}' /proc/mounts
printf '\nPID 1 executable\n'
readlink /proc/1/exe
printf '\nExecutable identities\n'
for file in /rom/sbin/init /rom/sbin/procd /sbin/procd /proc/1/exe /sbin/jDeviceHealthCheck; do
    sha256sum "$file" 2>/dev/null || true
done
printf '\nReset monitor\n'
ls -l /etc/rc.d/*jHealthCheck* 2>/dev/null || true
pidof jDeviceHealthCheck 2>/dev/null || true
printf '\nWatchdog descriptors held by PID 1\n'
for fd in /proc/1/fd/*; do
    link=$(readlink "$fd" 2>/dev/null) || continue
    case "$link" in
        /dev/watchdog*|/watchdog)
            printf '%s -> %s\n' "$fd" "$link"
            awk '/^flags:/ {print}' "/proc/1/fdinfo/${fd##*/}" 2>/dev/null || true
            ;;
    esac
done
printf '\nWatchdog sysfs (read-only)\n'
for dir in /sys/class/watchdog/watchdog*; do
    [ -d "$dir" ] || continue
    for name in identity nowayout timeout timeleft state status bootstatus; do
        [ -r "$dir/$name" ] || continue
        printf '%s/%s: ' "$dir" "$name"
        cat "$dir/$name" 2>/dev/null || true
    done
done
printf '\nProbe marker\n'
if [ -r /tmp/pyd1-probe.json ]; then cat /tmp/pyd1-probe.json; fi
