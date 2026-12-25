#!/usr/bin/env python3
"""Fetch selected original Apple restore members using resumable HTTP ranges.

No image hashes or readback comparisons. The ZIP directory and build identity
select the native components; private restore contents remain local inputs.
"""
import argparse
import importlib
import io
import json
from pathlib import Path
import plistlib
import struct
import sys
import time
import urllib.request
import zipfile
import zlib


def fetch(a):
    sys.path.insert(0, str(a.unixnu.resolve() / 'scripts'))
    RangeFile = importlib.import_module('unixnu.ipsw').RangeFile
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    stream = RangeFile(a.url)
    archive = zipfile.ZipFile(stream)
    def small(name):
        with archive.open(name) as f:
            f._expected_crc = None  # Image verification was explicitly disabled.
            return f.read()
    manifest_bytes = small('BuildManifest.plist')
    manifest = plistlib.loads(manifest_bytes)
    if (manifest['ProductVersion'], manifest['ProductBuildVersion']) != (a.version, a.build):
        raise RuntimeError('The restore is not the selected OS release')
    if a.product not in manifest['SupportedProductTypes']:
        raise RuntimeError('The restore does not support the selected native product')
    (out / 'BuildManifest.plist').write_bytes(manifest_bytes)
    identities = [i for i in manifest['BuildIdentities']
                  if i['Info'].get('RestoreBehavior') == 'Erase'
                  and i['Info'].get('Variant') == 'Customer Erase Install (IPSW)'
                  and (not a.device_class or i['Info']['DeviceClass'] == a.device_class)]
    if len(identities) != 1:
        options = [(i['Info'].get('DeviceClass'), i['Info'].get('RestoreBehavior'),
                    i['Info'].get('Variant')) for i in manifest['BuildIdentities']]
        raise RuntimeError('Select one Erase identity with --device-class: ' + repr(options))
    identity = identities[0]
    (out / 'BuildManifest.plist').write_bytes(manifest_bytes)
    (out / 'Restore.plist').write_bytes(small('Restore.plist'))
    report = dict(product=a.product, version=a.version, build=a.build,
                  device_class=identity['Info']['DeviceClass'],
                  chip_id=identity['ApChipID'], board_id=identity['ApBoardID'],
                  url=a.url, components={}, image_verification='skipped by request')
    for key, component in identity['Manifest'].items():
        name = component.get('Info', {}).get('Path')
        if name and name in archive.namelist():
            entry = archive.getinfo(name)
            report['components'][key] = dict(member=name, bytes=entry.file_size,
                                             compressed_bytes=entry.compress_size,
                                             compression=entry.compress_type)
    (out / 'restore-inputs.json').write_text(json.dumps(report, indent=2) + '\n')
    print('Native restore', a.product, a.version, a.build, report['device_class'], flush=True)
    for kind in a.component:
        item = report['components'][kind]
        name = item['member']
        entry = archive.getinfo(name)
        destination = out / 'components' / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        receipt = destination.with_name(destination.name + '.download.json')
        if destination.exists() and receipt.exists() and json.loads(receipt.read_text()).get('complete'):
            print('Retained downloaded', kind, flush=True)
            continue
        stream.seek(entry.header_offset)
        header = stream.read(30)
        if header[:4] != b'PK\x03\x04':
            raise RuntimeError('Invalid ZIP member header')
        name_size, extra_size = struct.unpack_from('<HH', header, 26)
        offset = entry.header_offset + 30 + name_size + extra_size
        partial = destination.with_name(destination.name + '.partial')
        # Stored images resume directly. Deflated small members restart, since
        # a compression state cannot be reconstructed from an output offset.
        done = partial.stat().st_size if partial.exists() and entry.compress_type == 0 else 0
        if done > entry.compress_size:
            raise RuntimeError('Partial member exceeds its network extent')
        decoder = zlib.decompressobj(-15) if entry.compress_type == 8 else None
        if entry.compress_type not in (0, 8):
            raise RuntimeError('Unsupported restore member compression')
        with partial.open('ab' if done else 'wb') as target:
            while done < entry.compress_size:
                count = min(8 << 20, entry.compress_size - done)
                request = urllib.request.Request(a.url, headers={
                    'Range': f'bytes={offset + done}-{offset + done + count - 1}'})
                for attempt in range(5):
                    try:
                        with urllib.request.urlopen(request, timeout=60) as response:
                            if response.status != 206:
                                raise RuntimeError('Server must honor the requested range')
                            data = response.read()
                        if len(data) != count:
                            raise OSError('Incomplete HTTP range')
                        break
                    except OSError:
                        if attempt == 4:
                            raise
                        time.sleep(1 << attempt)
                target.write(decoder.decompress(data) if decoder else data)
                done += count
                if done == entry.compress_size or done % (128 << 20) == 0:
                    print(kind, done >> 20, '/', entry.compress_size >> 20, 'MiB', flush=True)
            if decoder:
                target.write(decoder.flush())
        partial.rename(destination)
        receipt.write_text(json.dumps(dict(component=kind, member=name, url=a.url,
                                          complete=True, bytes=entry.file_size), indent=2) + '\n')
    print('Selected native restore components downloaded', flush=True)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for key in ('unixnu', 'out'):
        p.add_argument('--' + key, required=True, type=Path)
    for key in ('url', 'version', 'build', 'product'):
        p.add_argument('--' + key, required=True)
    p.add_argument('--device-class')
    p.add_argument('--component', action='append', default=[])
    fetch(p.parse_args())
