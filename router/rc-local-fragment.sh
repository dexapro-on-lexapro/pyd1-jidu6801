# PYD1-LAN-ACCESS-BEGIN
printf 'rc.local entry uptime=' > /tmp/pyd1-access-boot.log
cut -d ' ' -f 1 /proc/uptime >> /tmp/pyd1-access-boot.log
/etc/init.d/pyd1-access start >> /tmp/pyd1-access-boot.log 2>&1
pyd1_access_status=$?
printf 'access exit=%s\n' "$pyd1_access_status" >> /tmp/pyd1-access-boot.log
# PYD1-LAN-ACCESS-END
