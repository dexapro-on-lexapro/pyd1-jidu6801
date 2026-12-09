# Install OpenWrt 25.12.6 on a stock JIDU6801

Use this installer on a JIDU6801 running stock
`GMOBJIO_JIDU6801_R3.0.1` with an existing root shell. The installer
includes the PYD1 tools and the matching OpenWrt images. At least 520 free
eraseblocks are needed in the `ubi2` container to create its dedicated
volume. An existing volume's contents are preserved.

1. Download the installer archive and its SHA-256 file from the GitHub
   prerelease. Verify the archive on your computer, then copy it to `/tmp`
   on the router using the root access you already have. Keep the router on
   a private wired LAN during setup.
   [Installer and checksum](https://github.com/dexapro-on-lexapro/pyd1-jidu6801/releases/tag/pyd1-openwrt-25.12.6-preview.1)
2. From the router's stock root shell, extract the archive and run the installer.

   ```sh
   cd /tmp
   tar -xzf pyd1-jidu6801-openwrt-25.12.6-stock.tar.gz
   sh pyd1-install/install-stock.sh
   ```

   Add `--check` to the last command to check the board and bundle
   before installation.
3. After it reboots, open [OpenWrt LuCI](http://192.168.1.1/cgi-bin/luci/)
   and set a root password. The first boot verifies the NAND root, LAN
   services, Wi-Fi drivers and watchdog before making later boots automatic.
   If the trial does not confirm, the next reboot stays on stock. Stock
   LAN recovery uses `192.168.31.1`.

The script sets up the existing PYD1 stock-assisted boot path and reserves
its own NAND volume for OpenWrt. The stock Wi-Fi driver stays off while the
handoff is enabled so OpenWrt can initialize the radios. The installer keeps
stock LAN SSH available for recovery. A device with an occupied `ubi2`
container may need its storage reviewed before installation.

The NAND image has booted on an already prepared R3.0.1 unit. The new
single-script path for a fresh stock unit still needs a hardware run.
[Technical details and recovery](DEPLOYMENT.md#nand-backed-openwrt-root)

## Build the installer archive

On the build host, prepare the NAND bundle using the
[persistent-root recipe](DEPLOYMENT.md#nand-backed-openwrt-root), and build
the PYD1 userspace tools with `make all`. Package those files with the
hardware-verified R3.0.1 handoff module and distribute the archive alongside
the SHA-256 printed by the packer.

```sh
bash openwrt/package-stock.sh "$persistent_bundle" "$stock_module" \
    dist/pyd1-jidu6801-openwrt-25.12.6-stock.tar.gz
```
