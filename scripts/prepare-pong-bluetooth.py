#!/usr/bin/env python3
"""Stage the locked QcaBluetooth sources and stock Pong HSP firmware."""

import argparse
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import zlib


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--component', type=Path, required=True)
parser.add_argument('--firmware', type=Path, required=True)
parser.add_argument('--out', type=Path, required=True)
args = parser.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, args.component / 'tools/prepare-linux.py'], check=True)
shutil.copyfile(args.component / 'src/qbt_linux.c', args.out / 'qbt_linux.c')
patch = Path(__file__).resolve().parents[1] / 'migration/macos27/qbt-pong-hsp.patch'
subprocess.run(['git', 'apply', '--recount', patch], check=True, cwd=args.out)

names = sorted(path.name for path in args.firmware.iterdir() if path.is_file() and re.fullmatch(
    r'hpbtfw2[01]\.tlv|hpnv2[01]g?\.(?:bin|b[0-9a-f]{2,3}|30[12])', path.name))
required = {'hpbtfw20.tlv', 'hpbtfw21.tlv', 'hpnv20.bin', 'hpnv21.bin'}
if missing := required.difference(names):
    raise SystemExit(f'Missing Pong Bluetooth firmware {", ".join(sorted(missing))}')

with (args.out / 'pong-bluetooth.bin').open('wb') as output:
    directory = bytearray(b'PBT1' + struct.pack('<I', len(names)))
    offset = len(directory) + 40 * len(names)
    firmware = bytearray()
    for name in names:
        blob = (args.firmware / name).read_bytes()
        if not 4 < len(blob) <= 512 * 1024 or blob[0] not in (1, 2, 4):
            raise SystemExit(f'Invalid QCA TLV header in {name}')
        if name.endswith('.tlv'):
            product, rom = struct.unpack_from('<HH', blob, 16)
            expected = 0x200 + int(name[7])
            if (blob[0], product, rom) != (1, 0x13, expected):
                raise SystemExit(f'Unexpected product or ROM in {name}')
        directory.extend(struct.pack('<32sII', name.encode(), offset + len(firmware), len(blob)))
        firmware.extend(blob)
    raw = directory + firmware
    if len(raw) > 2 * 1024 * 1024:
        raise SystemExit('Pong Bluetooth handoff exceeds 2 MiB')
    packed = zlib.compress(raw, level=9)
    output.write(b'PBTZ' + struct.pack('<I', len(raw)) + packed)
print(f'Staged {len(names)} stock Pong HSP images ({len(raw)} bytes, {len(packed) + 8} packed)')
