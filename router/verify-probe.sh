#!/bin/sh
# Read-only verification after an actual host probe boot.
set -eu
STOCK=cbd00d8102c236d3f2ee2c56c159a9133f574477ef89efc80d2be5f4daf0a3d1
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
BUNDLE=$(dirname "$DIR")
hash() { sha256sum "$1" | awk '{print $1}'; }
(cd "$BUNDLE" && sha256sum -c SHA256SUMS)
PROBE=$(hash "$BUNDLE/bin/pyd1-probe")
VERSION=$(jsonfilter -i "$BUNDLE/metadata.json" -e '@.version')
cat /proc/sys/kernel/random/boot_id
cat /proc/uptime
cat /tmp/pyd1-probe.json
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.pid')" = 1 ]
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.ppid')" = 0 ]
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.version')" = "$VERSION" ]
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.mode')" = inspect ]
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.snapshot_status')" = complete ]
[ "$(wc -c < /tmp/pyd1-early.txt | tr -d ' ')" = "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.snapshot_bytes')" ]
[ "$(stat -c '%a' /tmp/pyd1-early.txt)" = 600 ]
[ "$(stat -c '%u' /tmp/pyd1-early.txt)" = 0 ]
grep -q "^PYD1 early environment version=$VERSION pid=1 ppid=0$" /tmp/pyd1-early.txt
grep -q '^\[summary missing_or_failed=[0-9][0-9]* limited=0 ' /tmp/pyd1-early.txt
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.watchdog_fd')" = 3 ]
[ "$(jsonfilter -i /tmp/pyd1-probe.json -e '@.watchdog_preserved')" = true ]
[ "$(hash /proc/1/exe)" = "$STOCK" ]
[ "$(hash /rom/sbin/procd)" = "$STOCK" ]
[ "$(hash /sbin/procd)" = "$PROBE" ]
[ "$(hash /overlay/upper/sbin/procd)" = "$PROBE" ]
readlink /proc/1/exe
readlink /proc/1/fd/3
cat /proc/1/fdinfo/3
ubus call system watchdog
[ "$(ubus call system watchdog | jsonfilter -e '@.status')" = running ]
[ "$(uci -q get dropbear.@dropbear[0].enable)" = 1 ]
[ "$(uci -q get dropbear.@dropbear[0].Interface)" = lan ]
ubus call service list '{"name":"dropbear"}'
ubus call service list '{"name":"dropbear"}' | \
    jsonfilter -e '@.dropbear.instances.*.running' | grep -qx true
# Stock network helpers intentionally read unset cache variables.
set +u
. /lib/functions/network.sh
network_get_ipaddr lan_ip lan
set -u
address=$(printf '%s\n' "$lan_ip" | awk -F. 'NF == 4 {printf "%02X%02X%02X%02X", $4, $3, $2, $1}')
awk -v address="$address:0016" '$2 == address && $4 == "0A" {found=1} END {exit !found}' /proc/net/tcp
test ! -e /etc/rc.d/S90jHealthCheck
if pidof jDeviceHealthCheck >/dev/null 2>&1; then exit 1; fi
cat /tmp/pyd1-access-boot.log /tmp/pyd1-access-worker.log
dmesg | sed -n '/PYD1/p'
sha256sum /dev/mtd1 /dev/mtd4
printf 'PASS: host PID 1 entry, stock pass-through, watchdog, overlay and managed LAN SSH\n'
