#!/usr/bin/env python3
"""Recover the block tables for Sheng's signed macOS policy headers from stock media."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import tomllib
import uuid


class View(ctypes.Structure):
    _fields_ = [('hashes', ctypes.c_void_p), ('image_bytes', ctypes.c_uint64),
                ('block_count', ctypes.c_uint64), ('generation', ctypes.c_uint64),
                ('volume_uuid', ctypes.c_uint8 * 16), ('image_sha256', ctypes.c_uint8 * 32)]


def chunks(path, offset, length, size):
    with path.open('rb') as stream:
        stream.seek(offset)
        while length:
            amount = min(size, length)
            block = stream.read(amount)
            if len(block) != amount:
                raise ValueError('Short read of the declared root window')
            yield block
            length -= amount


def recover(native, image, row, source, destination, expected_uuid, expected_digest):
    anchor = (source / 'trusted-key.bin').read_bytes()
    header = (source / 'manifest.header.bin').read_bytes()
    if len(anchor) != 395 or len(header) != 544:
        raise ValueError(f'{row["name"]}: invalid signed header or public key')
    view = View()
    if native.vr_host_open_header(header, len(header), anchor, 1, ctypes.byref(view)):
        raise ValueError(f'{row["name"]}: the signed header did not authenticate')
    if (bytes(view.volume_uuid) != expected_uuid.bytes or bytes(view.image_sha256).hex() != expected_digest or
        view.image_bytes != row['size'] or row['sha256'] != expected_digest):
        raise ValueError(f'{row["name"]}: restore window does not match the selected profile and signed policy')
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        tmp = Path(tmp)
        table_path = tmp / 'hashes.bin'
        image_hash = hashlib.sha256()
        with table_path.open('wb') as out:
            for batch in chunks(image, row['offset'], row['size'], 8 * 1024 ** 2):
                image_hash.update(batch)
                out.write(b''.join(hashlib.sha256(batch[i:i + 4096]).digest() for i in range(0, len(batch), 4096)))
        if image_hash.hexdigest() != expected_digest:
            raise ValueError(f'{row["name"]}: actual raw image SHA-256 mismatch')
        envelope = header + table_path.read_bytes()
        if native.vr_host_open(envelope, len(envelope), anchor, 1, ctypes.byref(view)):
            raise ValueError(f'{row["name"]}: reconstructed ordered hash table did not authenticate')
        index = 0
        for batch in chunks(image, row['offset'], row['size'], 8 * 1024 ** 2):
            for i in range(0, len(batch), 4096):
                block = batch[i:i + 4096]
                if native.vr_host_block(ctypes.byref(view), index, block, len(block)):
                    raise ValueError(f'{row["name"]}: physical block {index} did not authenticate')
                index += 1
        if index != view.block_count:
            raise ValueError(f'{row["name"]}: signed block count mismatch')
        (tmp / 'manifest.bin').write_bytes(envelope)
        (tmp / 'manifest.header.bin').write_bytes(header)
        (tmp / 'trusted-key.bin').write_bytes(anchor)
        report = dict(image_bytes=view.image_bytes, blocks_verified=index, image_sha256=expected_digest,
                      volume_uuid=str(expected_uuid).upper(), generation=view.generation,
                      trusted_key_sha256=hashlib.sha256(anchor).hexdigest(),
                      real_c_signature_and_block_verification=True, original_image_modified=False,
                      host_only=True, boot_root_authenticated=False, hardware_tested=False)
        (tmp / 'verification.json').write_text(json.dumps(report, indent=2) + '\n')
        destination.mkdir(exist_ok=True)
        for entry in tmp.iterdir():
            entry.replace(destination / entry.name)
    print(row['name'], index, 'original blocks and owner signature verified', flush=True)
    return anchor


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('image', 'layout', 'profile', 'sheng-policies', 'library', 'out'):
        parser.add_argument('--' + name, required=True, type=Path)
    args = parser.parse_args()
    profile = tomllib.loads(args.profile.read_text())
    if profile['ipsw']['build'] != '26C5035r':
        parser.error('Select the pinned macOS 27.3 restore profile')
    layout = json.loads(args.layout.read_text())
    with args.image.open('rb') as stream:
        directory = stream.read(4096)
    if (len(directory) != 4096 or directory[:8] != b'SHNGROOT' or
        hashlib.sha256(directory[:4064]).digest() != directory[4064:] or
        hashlib.sha256(directory).hexdigest() != layout['manifest_sha256'] or
        struct.unpack_from('<Q', directory, 16)[0] != args.image.stat().st_size):
        parser.error('The raw root image and SHNGROOT layout receipt disagree')
    native = ctypes.CDLL(str(args.library.resolve()))
    for method in (native.vr_host_open, native.vr_host_open_header):
        method.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_uint64, ctypes.POINTER(View)]
    native.vr_host_block.argtypes = [ctypes.POINTER(View), ctypes.c_uint64, ctypes.c_char_p, ctypes.c_size_t]
    windows = {row['name']: row for row in layout['windows']}
    if len(layout['windows']) != 3 or set(windows) != {'OS', 'SystemOS', 'App'}:
        parser.error('Require exactly the original macOS System, SystemOS and App windows')
    args.out.mkdir(parents=True, exist_ok=True)
    anchors = set()
    for name in ('OS', 'SystemOS', 'App'):
        root = profile['root']
        anchors.add(recover(native, args.image, windows[name], args.sheng_policies / name,
                            args.out / ('verified-root-' + name), uuid.UUID(root[name.lower() + '_volume_uuid']),
                            root[name.lower() + '_image_sha256']))
    if len(anchors) != 1:
        parser.error('The three Sheng headers must share one owner key')


if __name__ == '__main__':
    main()
