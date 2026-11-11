# mt76 diagnostic patches

Not part of this repo's own build. These apply to the `mt76` driver source
used by the Stage C jump-target OpenWrt build
(`evidence/jidu6801/stage-c-akoo7/`), on the build host (`kaveri`), against
commit `be5ce7910521492d4a2e4ce7ee3843680a46c047`
(`https://github.com/openwrt/mt76`, as pinned by
`package/kernel/mt76/Makefile`'s `PKG_SOURCE_VERSION` in the OpenWrt tree
used for that build).

## 999-pyd1-debug-wmac-logging.patch

Adds two `dev_err()` calls with no other behavior change, to make the
WiFi-bring-up investigation in
`docs/DEVICE_SESSION_2026-11-11_STAGE_E_WIFI_INVESTIGATION.md` observable
without live UART: the return value of `mt7986_wmac_enable()` (previously
discarded at its call site in `mt7915_wfsys_reset()`), and the return value
of `mt798x_wmac_coninfra_check()` (a `read_poll_timeout()` that fails
completely silently on timeout). Both already land in `console-ramoops`/
`dmesg-ramoops` via the existing `dev_err` → kmsg → pstore path, the same
mechanism already proven in earlier trials to survive a reset.

Applying it, from an OpenWrt tree with this `package/kernel/mt76` present:

```sh
cp 999-pyd1-debug-wmac-logging.patch <openwrt>/package/kernel/mt76/patches/
cd <openwrt>
make package/kernel/mt76/{clean,compile} V=s
```

**Known buildroot gotcha, hit while developing this patch**: editing the
already-extracted source directly under `build_dir/.../mt76-<rev>/` does
NOT survive a `compile` invocation on a package whose `build_dir` checkout
isn't already stamped "prepared" — `compile` re-triggers `Prepare`, which
re-extracts pristine source over any such edit silently. The patch must go
through `package/kernel/mt76/patches/` (applied by `Prepare`) to persist
across a build, exactly like the two traps `evidence/jidu6801/handoff/
jidu_autoboot/README.md` already documents for `files/` overlay edits in
the main OpenWrt tree -- this is the same class of problem, a different
package.

Result when fired on real hardware (full detail in the device-session
doc): both patched lines returned `0` (success) — the entire register-level
WiFi subsystem bring-up completes cleanly every time. The actual failure is
one layer deeper: the co-processor's embedded MCU never responds to its
first command, a fixed ~5 second timeout later, regardless. This patch
narrowed the problem; it does not fix it.
