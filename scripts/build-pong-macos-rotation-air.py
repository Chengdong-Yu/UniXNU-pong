#!/usr/bin/env python3
"""Build a rotated variant of Sheng's BGRA and half-float scanout kernels."""

import argparse
from pathlib import Path
import subprocess


def rotated_source(source):
    original = '  %srow = mul i64 %y64, %ss64\n'
    rotated = (
        '  %lastx = sub i32 %w, 1\n'
        '  %sy = sub i32 %lastx, %x\n'
        '  %sy64 = zext i32 %sy to i64\n'
        '  %srow = mul i64 %sy64, %ss64\n'
    )
    expected = ('  %x2 = shl i64 %x64, 1\n', '  %si = add i64 %srow, %x64\n')
    if source.count(original) != 2 or any(source.count(line) != 1 for line in expected):
        raise ValueError('Sheng scanout AIR source access differs from the selected layout')
    return (source.replace(original, rotated)
            .replace(expected[0], '  %x2 = shl i64 %y64, 1\n')
            .replace(expected[1], '  %si = add i64 %srow, %y64\n'))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--header', type=Path)
    parser.add_argument('--llvm-as', default='llvm-as')
    args = parser.parse_args()
    source = rotated_source(args.source.read_text())
    subprocess.run([args.llvm_as, '-o', args.output, '-'], input=source, text=True, check=True)
    if args.header:
        air = args.output.read_bytes()
        rows = (','.join(f'0x{byte:02x}' for byte in air[index:index + 16])
                for index in range(0, len(air), 16))
        args.header.write_text('#pragma once\nstatic const unsigned char pong_macos_rotation_air[] = {\n'
                               + ',\n'.join(rows) + '\n};\n')


if __name__ == '__main__':
    main()
