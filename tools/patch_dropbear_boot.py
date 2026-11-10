#!/usr/bin/env python3
"""Prepare one reviewed stock Dropbear script's overlay boot-policy change."""
import hashlib
import argparse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('stock_script', type=Path, help='private stock script with the reviewed SHA256')
parser.add_argument('--output', type=Path, default=ROOT / 'router/dropbear.init')
args = parser.parse_args()
source = args.stock_script
data = source.read_bytes()
expected = "dd2433ab0aef6d994bae954928d5f2bcba10bef42c9f5bdaef3bddca1e15433e"
if hashlib.sha256(data).hexdigest() != expected:
    raise SystemExit("Unreviewed stock Dropbear script")
text = data.decode()
begin = text.index("boot()\n{\n")
end = text.index("\nstart_service()\n", begin)
replacement = '''boot()
{
	# PYD1: preserve the user's enabled LAN SSH setting across stock boot.
	# The late access hook starts the service after LAN has an address.
	BOOT=1
	start "$@"
}
'''
output = text[:begin] + replacement + text[end:]
args.output.write_text(output)
print("Prepared overlay Dropbear script; only boot() changed")
