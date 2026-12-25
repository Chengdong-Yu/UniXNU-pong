#!/usr/bin/env python3
"""Assemble a verified SHNGROOT v2 image from the exact raw Apple restore members."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import tomllib
import uuid

ALIGN = 1024 * 1024
BLOCK = 4096


def align(value):
    return (value + ALIGN - 1) // ALIGN * ALIGN


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('profile', 'board', 'raw-dir', 'sheng-policies', 'library', 'out', 'policy-output'):
        parser.add_argument('--' + name, required=True, type=Path)
    args = parser.parse_args()
    profile = tomllib.loads(args.profile.read_text())
    board = tomllib.loads(args.board.read_text())
    if profile['ipsw']['build'] != '26C5035r' or board['board']['name'] != 'pong':
        parser.error('Select the Pong macOS 27.3 configuration')
    spec = importlib.util.spec_from_file_location('pong_root_policies',
        Path(__file__).with_name('prepare-pong-macos-root-policies.py'))
    assert spec and spec.loader
    policies = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(policies)
    import ctypes
    native = ctypes.CDLL(str(args.library.resolve()))
    for method in (native.vr_host_open, native.vr_host_open_header):
        method.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_uint64, ctypes.POINTER(policies.View)]
    native.vr_host_block.argtypes = [ctypes.POINTER(policies.View), ctypes.c_uint64, ctypes.c_char_p, ctypes.c_size_t]
    inputs = {'OS': '141-22233-021.dmg', 'SystemOS': '141-22145-021.dmg', 'App': '141-22106-021.dmg'}
    geometry = board['userdata']
    capacity = (geometry['last_lba'] - geometry['first_lba'] + 1) * geometry['lba_bytes']
    args.out.mkdir(parents=True, exist_ok=True)
    args.policy_output.mkdir(parents=True, exist_ok=True)
    install = args.out / 'userdata-root.img'
    receipt = args.out / 'userdata-root.json'
    root = profile['root']
    with tempfile.TemporaryDirectory(prefix='pong-root-', dir=args.out) as tmp:
        pending = Path(tmp) / install.name
        cursor = ALIGN
        windows, objects, anchors = [], [], set()
        with pending.open('w+b') as output:
            for role, member in inputs.items():
                source = args.raw_dir / member
                size = source.stat().st_size
                with source.open('rb') as stream:
                    magic = stream.read(BLOCK)[32:40]
                if len(magic) != 8 or magic[:4] != b'NXSB' or struct.unpack_from('<I', magic, 4)[0] != BLOCK or size % BLOCK:
                    raise ValueError(f'{role}: require a raw 4 KiB APFS image')
                row = dict(name=role, offset=0, size=size, sha256=root[role.lower() + '_image_sha256'])
                dest = args.policy_output / ('verified-root-' + role)
                print('Verifying', role, size, 'bytes', flush=True)
                anchor = policies.recover(native, source, row, args.sheng_policies / role, dest,
                    uuid.UUID(root[role.lower() + '_volume_uuid']), row['sha256'])
                anchors.add(anchor)
                output.seek(cursor)
                digest = hashlib.sha256()
                for chunk in policies.chunks(source, 0, size, 8 * ALIGN):
                    digest.update(chunk)
                    output.write(chunk)
                if digest.hexdigest() != row['sha256']:
                    raise ValueError(f'{role}: source image changed after verification')
                windows.append({**row, 'offset': cursor})
                cursor = align(cursor + size)
            if len(anchors) != 1:
                raise ValueError('Restore windows must share the pinned owner key')
            for role in inputs:
                data = (args.policy_output / ('verified-root-' + role) / 'hashes.bin').read_bytes()
                output.seek(cursor)
                output.write(data)
                objects.append(dict(name=role + '.vroot', offset=cursor, size=len(data), sha256=hashlib.sha256(data).hexdigest()))
                cursor = align(cursor + len(data))
            store_reserve = (board['payload']['runtime']['data_gib'] + 1) * 2**30 + 4 * ALIGN
            if cursor > capacity - store_reserve:
                raise ValueError('Stock roots, policy tables and the reserved Data store do not fit in Pong userdata')
            header = bytearray(BLOCK)
            struct.pack_into('<8sIIQ', header, 0, b'SHNGROOT', 2, len(windows) + len(objects), cursor)
            rows = [(row, 512, 1) for row in windows] + [(row, BLOCK, 3) for row in objects]
            for index, (row, block, flags) in enumerate(rows):
                struct.pack_into('<32sQQII32s40x', header, 24 + index * 128, row['name'].encode(), row['offset'],
                                 row['size'], block, flags, bytes.fromhex(row['sha256']))
            header[4064:] = hashlib.sha256(header[:4064]).digest()
            output.seek(0)
            output.write(header)
            output.truncate(cursor)
        with pending.open('rb') as stream:
            image_hash = hashlib.file_digest(stream, 'sha256').hexdigest()
        result = dict(image_bytes=cursor, image_sha256=image_hash, manifest_sha256=hashlib.sha256(header).hexdigest(),
                      windows=windows, objects=objects, userdata_bytes=capacity, hardware_tested=False)
        proof = Path(tmp) / receipt.name
        proof.write_text(json.dumps(result, indent=2) + '\n')
        pending.replace(install)
        proof.replace(receipt)
    print(install, cursor, 'bytes; all three original images authenticated', flush=True)


if __name__ == '__main__':
    main()
