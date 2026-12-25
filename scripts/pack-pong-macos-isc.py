#!/usr/bin/env python3
"""Wrap a freshly formatted, owned APFS iSC container in a packed GPT disk."""
import argparse
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import tempfile


ISC_TYPE = '69646961-6700-11AA-AA11-00306543ECAC'
CONTAINER_SIZE = 2 << 30
PARTITION_OFFSET = 1 << 20


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('container', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--darwinboot', required=True, type=Path)
    args = parser.parse_args()
    if not args.container.is_file() or args.container.stat().st_size != CONTAINER_SIZE:
        parser.error('Input must be the fresh 2 GiB regular APFS container')
    if args.output.exists():
        parser.error('Use a new output path')

    packed = runpy.run_path(args.darwinboot / 'Test/packed_ramdisk.py')
    with tempfile.TemporaryDirectory(prefix='pong-isc-', dir=args.output.parent) as directory:
        disk = Path(directory) / 'isc.raw'
        with args.container.open('rb') as source, disk.open('xb') as target:
            header = source.read(4096)
            if header[32:36] != b'NXSB' or struct.unpack_from('<IQ', header, 36) != (4096, CONTAINER_SIZE // 4096):
                parser.error('Input is missing the expected APFS container geometry')
            target.truncate(CONTAINER_SIZE + 2 * PARTITION_OFFSET)
            for start, end in packed['data_ranges'](source, CONTAINER_SIZE):
                source.seek(start)
                target.seek(PARTITION_OFFSET + start)
                while start < end:
                    chunk = source.read(min(1024 * 1024, end - start))
                    if not chunk:
                        raise ValueError('APFS extent ended early')
                    target.write(chunk)
                    start += len(chunk)
        first = PARTITION_OFFSET // 512
        last = first + CONTAINER_SIZE // 512 - 1
        subprocess.run(['sgdisk', f'--new=1:{first}:{last}', f'--typecode=1:{ISC_TYPE}',
                        '--change-name=1:Pong iSC', str(disk)], check=True)
        subprocess.run(['sgdisk', '--verify', str(disk)], check=True)
        seed = Path(directory) / 'isc.dbr'
        packed['pack'](disk, seed)
        with seed.open('rb') as source, args.output.open('xb') as target:
            shutil.copyfileobj(source, target)


if __name__ == '__main__':
    main()
