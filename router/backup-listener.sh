#!/bin/sh
# Standalone, RAM-only backup SSH listener.
#
# Purpose: stand up a second, independent way into the router BEFORE doing
# anything that could affect the primary port-22 Dropbear listener (restart,
# a targeted kill of its PID, a boot-policy change). If the primary listener
# ends up down for any reason, this one is still reachable and can be used
# to fix it -- without waiting for physical/console access.
#
# Everything here lives under /tmp. Nothing is written to flash, nothing is
# persisted across a reboot, and stopping it (or a reboot) leaves no trace.
#
# Why the symlink dance: /usr/sbin/dropbear on this firmware is a
# dropbearmulti combined binary. It decides which personality to run (server,
# client, keygen, scp) by inspecting the basename of argv[0]. A plain copy
# under an unrelated name just prints the dropbearmulti usage banner and
# exits -- it has to be invoked through a path whose last component is
# literally "dropbear".
set -eu
PORT=2222
BIN_DIR=/tmp/pyd1-backup
COPY=/tmp/pyd1-backup-sshd
LINK="$BIN_DIR/dropbear"
PIDFILE=/tmp/pyd1-backup-sshd.pid
STOCK_DROPBEAR=/usr/sbin/dropbear
HOSTKEY=/etc/dropbear/dropbear_rsa_host_key

fail() { printf 'PYD1-BACKUP: %s\n' "$*" >&2; exit 1; }

identity() {
    [ "$(id -u)" = 0 ] || fail 'root is required'
    [ "$(uname -m)" = aarch64 ] || fail 'expected AArch64'
    grep -q 'GMOBJIO_JIDU6801_' /rom/etc/openwrt_release || fail 'stock release is not JIDU6801'
}

running_pid() {
    [ -r "$PIDFILE" ] || return 1
    pid=$(cat "$PIDFILE") 2>/dev/null || return 1
    kill -0 "$pid" 2>/dev/null || return 1
    printf '%s' "$pid"
}

case "${1:-status}" in
    start)
        identity
        [ -x "$STOCK_DROPBEAR" ] || fail 'stock dropbear binary unavailable'
        [ -s "$HOSTKEY" ] || fail 'expected existing RSA host key is missing'
        if pid=$(running_pid); then
            printf 'Backup listener already running (pid %s) on port %s\n' "$pid" "$PORT"
            exit 0
        fi
        mkdir -p "$BIN_DIR"
        if [ ! -x "$COPY" ]; then
            cp "$STOCK_DROPBEAR" "$COPY"
            chmod 0755 "$COPY"
        fi
        ln -sf "$COPY" "$LINK"
        rm -f "$PIDFILE"
        # Reuse the existing host key (not a fresh ephemeral one) so the
        # presented fingerprint matches what is already pinned for port 22,
        # confirming this is the same device rather than training a new trust
        # relationship blind.
        start-stop-daemon -S -b -m -p "$PIDFILE" -x "$LINK" -- \
            -p "192.168.31.1:${PORT}" -r "$HOSTKEY"
        sleep 1
        grep -q ":08AE " /proc/net/tcp || fail 'backup listener did not reach LISTEN state'
        printf 'Backup SSH listener up on 192.168.31.1:%s (RAM-only; gone on reboot)\n' "$PORT"
        ;;
    stop)
        identity
        if pid=$(running_pid); then
            kill "$pid" 2>/dev/null || true
            rm -f "$PIDFILE"
            printf 'Backup SSH listener on port %s stopped\n' "$PORT"
        else
            printf 'Backup listener was not running\n'
        fi
        ;;
    status)
        if pid=$(running_pid); then
            printf 'Backup listener running, pid %s, port %s\n' "$pid" "$PORT"
        else
            printf 'Backup listener not running\n'
        fi
        ;;
    *) fail 'usage: backup-listener.sh start|stop|status' ;;
esac
