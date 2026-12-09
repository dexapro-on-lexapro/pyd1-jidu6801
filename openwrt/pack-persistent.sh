#!/bin/bash
set -euo pipefail

# Run inside the existing PYD1 build container on the Linux build host.
# /base holds the verified RAM bundle, /recipe the build recipe, /out the new bundle.
cd /base
sha256sum -c SHA256SUMS
cp Image handoff.dtb packages.manifest packages.requested /out/
unsquashfs -processors 2 -d /persistent-root root.squashfs

# The PYD1 bootstrap owns the root mounts. Generic OpenWrt NAND upgrade and
# reset tooling targets the stock layout on the inherited JIDU6101 profile.
cat > /persistent-root/sbin/mount_root <<'GUARD'
#!/bin/sh
exit 0
GUARD
for command in sysupgrade factoryreset; do
    cat > "/persistent-root/sbin/$command" <<'GUARD'
#!/bin/sh
printf '%s\n' 'This PYD1 installation uses its own update and recovery procedure.' >&2
exit 1
GUARD
done
touch -r /persistent-root/etc/openwrt_release /persistent-root/sbin/{mount_root,sysupgrade,factoryreset}
mksquashfs /persistent-root /out/root.squashfs -noappend -comp xz -b 262144 -processors 2

cd /persistent-root
cp /recipe/persistent-init.sh init
cpio --quiet -i --to-stdout init ./init < /base/part1.bin > pyd1-ram-init
test -s pyd1-ram-init
chmod 755 init pyd1-ram-init
(cd /out && sha256sum root.squashfs) > pyd1-rootfs.sha256
touch -r etc/openwrt_release init pyd1-ram-init pyd1-rootfs.sha256
find . -print0 | LC_ALL=C sort -z | cpio --quiet --null --create --format=newc --reproducible > /out/part1.bin

cd /out
sha256sum Image handoff.dtb part1.bin root.squashfs packages.manifest packages.requested > SHA256SUMS
