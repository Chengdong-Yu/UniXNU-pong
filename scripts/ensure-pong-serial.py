#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Ensure a persistent per-build random serial number and MLB exist in local/device-serial.json."""
import argparse
import json
import os
from pathlib import Path
import secrets

ALPHABET = '0123456789ABCDEFGHJKLMNPQRSTUVWXYZ'  # 0-9, A-Z without I and O
SERIAL_CHARS = 10
MLB_CHARS = 17
FIELD_BYTES = 32


def generate_token(length):
    return ''.join(secrets.choice(ALPHABET) for _ in range(length))


def load_or_create(path, *, regenerate=False):
    path = Path(path)
    if not regenerate and path.is_file():
        data = json.loads(path.read_text())
        serial = str(data.get('serial_number', '')).strip().upper()
        mlb = str(data.get('mlb_serial_number', '')).strip().upper()
        if (len(serial) == SERIAL_CHARS and all(c in ALPHABET for c in serial) and
                len(mlb) == MLB_CHARS and all(c in ALPHABET for c in mlb)):
            return {'serial_number': serial, 'mlb_serial_number': mlb}, False
    data = {
        'serial_number': generate_token(SERIAL_CHARS),
        'mlb_serial_number': generate_token(MLB_CHARS),
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix('.tmp')
    tmp.write_text(json.dumps(data, indent=2) + '\n')
    try:
        os.chmod(tmp, 0o600)
    except OSError:
        pass
    tmp.replace(path)
    return data, True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--path', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'local/device-serial.json')
    parser.add_argument('--regenerate', action='store_true')
    args = parser.parse_args()
    data, created = load_or_create(args.path, regenerate=args.regenerate)
    state = 'GENERATED' if created else 'EXISTING'
    print(f'{state} serial_number={data["serial_number"]} mlb_serial_number={data["mlb_serial_number"]} path={args.path}')


if __name__ == '__main__':
    main()
