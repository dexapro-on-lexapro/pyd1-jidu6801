#!/usr/bin/env python3
"""Validate an actual static AArch64 ELF and package the probe reproducibly."""
import gzip
import hashlib
import io
import json
import re
from pathlib import Path
import struct
import tarfile

ROOT = Path(__file__).resolve().parents[1]


def validate_elf(data):
    if len(data) < 64 or data[:6] != b"\x7fELF\x02\x01":
        raise ValueError("expected little-endian ELF64")
    header = struct.unpack_from("<16sHHIQQQIHHHHHH", data)
    if header[1] != 2 or header[2] != 183:
        raise ValueError("expected an AArch64 executable")
    offset, stride, count = header[5], header[9], header[10]
    if stride != 56 or count == 0 or offset + stride * count > len(data):
        raise ValueError("invalid program-header table")
    types = [struct.unpack_from("<I", data, offset + stride * i)[0] for i in range(count)]
    if 1 not in types or 3 in types or 2 in types:
        raise ValueError("expected a static ELF with no interpreter or dynamic section")
    if b"PYD1_TEST_" in data:
        raise ValueError("test configuration leaked into release")


def main():
    version = (ROOT / 'VERSION').read_text().strip()
    source = (ROOT / 'src/launcher.c').read_text()
    embedded_version = re.search(r'^#define VERSION "([^"]+)"$', source, re.M)
    if not embedded_version or embedded_version.group(1) != version:
        raise ValueError('VERSION and launcher source version disagree')
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+-[a-z0-9]+', version):
        raise ValueError('invalid package version')
    binary = (ROOT / "build/pyd1-probe").read_bytes()
    validate_elf(binary)
    entries = {
        "bin/pyd1-probe": (binary, 0o755),
        "router/manage.sh": ((ROOT / "router/manage.sh").read_bytes(), 0o755),
        "router/inspect.sh": ((ROOT / "router/inspect.sh").read_bytes(), 0o755),
        "router/access.init": ((ROOT / "router/access.init").read_bytes(), 0o755),
        "router/dropbear.init": ((ROOT / "router/dropbear.init").read_bytes(), 0o755),
        "router/verify-probe.sh": ((ROOT / "router/verify-probe.sh").read_bytes(), 0o755),
        "router/reset-guard.sh": ((ROOT / "router/reset-guard.sh").read_bytes(), 0o755),
        "router/rc-local-fragment.sh": ((ROOT / "router/rc-local-fragment.sh").read_bytes(), 0o644),
        "DEPLOYMENT.md": ((ROOT / "docs/DEPLOYMENT.md").read_bytes(), 0o644),
        "DEVICE_SESSION_2026-11-10.md": ((ROOT / "docs/DEVICE_SESSION_2026-11-10.md").read_bytes(), 0o644),
        "INSPECTION.md": ((ROOT / "docs/INSPECTION.md").read_bytes(), 0o644),
        "HANDOFF_SOURCES.md": ((ROOT / "docs/HANDOFF_SOURCES.md").read_bytes(), 0o644),
    }
    validation = json.loads((ROOT / "docs/VALIDATION.json").read_text())
    binary_digest = hashlib.sha256(binary).hexdigest()
    same_validated_binary = validation.get("probe_binary_sha256") == binary_digest
    metadata = {
        "project": "PYD1", "version": version, "phase": "early environment inspection and stock pass-through",
        "architecture": "aarch64-linux-musl", "static": True,
        "hardware_validated": same_validated_binary and validation.get("host_pid1_pass_through") is True,
        "hardware_validation_scope": (
            "R3.0.1 warm boot pass-through; custom kernel and cold boot untested"
            if same_validated_binary and validation.get("host_pid1_pass_through") is True
            else "This binary has not been executed on the device; host tests only"),
        "automatic_reboot": False,
        "source_sha256": hashlib.sha256((ROOT / "src/launcher.c").read_bytes()).hexdigest(),
        "binary_sha256": binary_digest,
    }
    entries["metadata.json"] = ((json.dumps(metadata, indent=2) + "\n").encode(), 0o644)
    manifest = "".join(f"{hashlib.sha256(data).hexdigest()}  {name}\n"
                       for name, (data, _) in sorted(entries.items()))
    entries["SHA256SUMS"] = (manifest.encode(), 0o644)
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w", format=tarfile.USTAR_FORMAT) as archive:
        for name, (data, mode) in sorted(entries.items()):
            item = tarfile.TarInfo("pyd1-probe/" + name)
            item.size, item.mode, item.mtime = len(data), mode, 0
            archive.addfile(item, io.BytesIO(data))
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    target = dist / f"pyd1-{version}.tar.gz"
    with target.open("wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0) as compressed:
            compressed.write(stream.getvalue())
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    (dist / "SHA256SUMS").write_text(f"{digest}  {target.name}\n")
    print(f"Packaged {target}\nSHA256 {digest}")


if __name__ == "__main__":
    main()
