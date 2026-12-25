#!/usr/bin/env python3
"""Package the standalone Pong NativeAdrenoMetalV2 bundle and append its trust module."""
import argparse
import hashlib
import json
import plistlib
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib


def append_record(body, path, content, executable=False):
    name = path.encode('ascii') + b'\0'
    if len(name) > 160:
        raise SystemExit(f'Addon path is too long: {path}')
    packed = zlib.compress(content, 9)
    body += struct.pack('<IIQQ', len(name), 0o755 if executable else 0o644, len(content), len(packed))
    for field in (name, packed):
        body += field + bytes(-len(field) % 8)


def macho_cdhash_4k(path):
    data = path.read_bytes()
    magic, _, _, _, nc, _, _, _ = struct.unpack_from('<IIIIIIII', data, 0)
    if magic != 0xfeedfacf:
        raise SystemExit(f'Expected 64-bit Mach-O: {path}')
    off = 32
    cs = None
    for _ in range(nc):
        cmd, cmdsize = struct.unpack_from('<II', data, off)
        if cmd == 0x1d:
            cs = struct.unpack_from('<II', data, off + 8)
            break
        off += cmdsize
    if cs is None:
        raise SystemExit(f'Missing LC_CODE_SIGNATURE: {path}')
    cs_off, cs_size = cs
    sm, _, scnt = struct.unpack_from('>III', data, cs_off)
    if sm != 0xfade0cc0:
        raise SystemExit(f'Unexpected SuperBlob magic in {path}: {sm:#x}')
    for i in range(scnt):
        stype, soff = struct.unpack_from('>II', data, cs_off + 12 + 8 * i)
        if stype == 0:
            base = cs_off + soff
            bm, blen, _, _, hashoff, _, _, ncode, codelim, hashsize, hashtype, _, pagesz, _ = struct.unpack_from(
                '>IIIIIIIIIBBBBI', data, base)
            if bm != 0xfade0c02 or hashtype != 2 or hashsize != 32 or pagesz not in (12, 14):
                raise SystemExit(f'Expected SHA-256 4 KiB or 16 KiB CodeDirectory in {path}')
            pg = 1 << pagesz
            h_off = base + hashoff
            for page in range(ncode):
                start = page * pg
                end = min(start + pg, codelim)
                if hashlib.sha256(data[start:end]).digest() != data[h_off + page * 32:h_off + (page + 1) * 32]:
                    raise SystemExit(f'CodeDirectory page {page} hash mismatch in {path}')
            return hashlib.sha256(data[base:base + blen]).hexdigest()[:40]
    raise SystemExit(f'Missing CodeDirectory in {path}')


def signed_hash(path):
    if path.is_file():
        return macho_cdhash_4k(path)
    subprocess.run(['codesign', '--verify', '--strict', str(path)], check=True)
    detail = subprocess.run(['codesign', '--display', '--verbose=4', str(path)],
                            check=True, capture_output=True, text=True).stderr
    match = re.search(r'^CDHash=([0-9a-f]{40})$', detail, re.M)
    if not match or not re.search(r'^Page size=(4096|16384)$', detail, re.M):
        raise SystemExit(f'Expected a 4 KiB or 16 KiB code signature: {path}')
    return match[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('core', 'bundle', 'stock-trust', 'out'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--prefix', default='pong-a730-nativemetal',
                        help='Output filename stem for .gpuaddon and -trust.bundle')
    parser.add_argument('--absentd', type=Path, default=None,
                        help='Optional unixnu-absentd binary for deny-exec Mach service refusal')
    parser.add_argument('--bluetooth-userland', type=Path, default=None,
                        help='Optional QcaBluetooth macOS 27.3 userland dir containing bin/ and lib/')
    parser.add_argument('--audio-hal', type=Path, default=None,
                        help='Optional PongAudio.driver bundle directory for /Library/Audio/Plug-Ins/HAL')
    args = parser.parse_args()
    bundle = args.bundle
    archive = args.out / f'{args.prefix}.gpuaddon'
    trust = args.out / f'{args.prefix}-trust.bundle'
    if archive.exists() or trust.exists():
        raise SystemExit('Select a new output directory for the matching addon and trust bundle')
    if bundle.name != 'NativeAdrenoMetal.bundle' or bundle.is_symlink():
        raise SystemExit('Select the built macOS NativeAdrenoMetal.bundle')
    binaries = {'Contents/MacOS/NativeAdrenoMetal'}
    required = binaries | {
        'Contents/Info.plist',
        'Contents/_CodeSignature/CodeResources',
        'Contents/Resources/gpu-build.json',
    }
    entries = list(bundle.rglob('*'))
    if any(p.is_symlink() or not (p.is_dir() or p.is_file()) for p in entries):
        raise SystemExit('Unexpected link or special file in GPU bundle')
    files = {p.relative_to(bundle).as_posix(): p for p in entries if p.is_file()}
    missing = required - files.keys()
    if missing:
        raise SystemExit(f'Missing required bundle contents: {sorted(missing)}')
    if any(k.endswith('.dylib') or 'vulkan' in k.lower() or 'turnip' in k.lower() for k in files):
        raise SystemExit(f'Forbidden Vulkan/Turnip dylib in standalone NativeAdrenoMetal bundle: {sorted(files)}')
    extras = {k for k in files.keys() - required if not k.startswith('Contents/Resources/air-cache/')}
    if extras:
        raise SystemExit(f'Unexpected bundle contents: {sorted(extras)}')
    info = plistlib.loads(files['Contents/Info.plist'].read_bytes())
    if (info.get('CFBundleExecutable'), info.get('NSPrincipalClass')) != ('NativeAdrenoMetal', 'NativeAdrenoMetalDevice'):
        raise SystemExit('Wrong Metal discovery contract')
    meta = json.loads(files['Contents/Resources/gpu-build.json'].read_text())
    if meta.get('m2v_runtime') is not False or meta.get('turnip_runtime') is not False:
        raise SystemExit(f'Bundle gpu-build.json must disable m2v/turnip runtimes: {meta}')
    if meta.get('driver') != 'NativeAdrenoMetalV2':
        raise SystemExit(f'Unexpected GPU driver in gpu-build.json: {meta.get("driver")}')
    hashes = [signed_hash(bundle)]
    body = bytearray()
    for name, path in sorted(files.items()):
        append_record(body, f'GPUBundles/{bundle.name}/{name}', path.read_bytes(), name in binaries)
    append_record(body, 'GPUBundles/NativeAdrenoMetal.publish', b'1\n')
    total = len(files) + 1
    if args.absentd is not None:
        hashes.append(signed_hash(args.absentd))
        append_record(body, 'bin/unixnu-absentd', args.absentd.read_bytes(), True)
        total += 1
    if args.bluetooth_userland is not None:
        bt_root = args.bluetooth_userland
        bt_files = [
            ('bluetooth-lib/QcaBTType0.dylib', bt_root / 'lib/QcaBTType0.dylib', True, True),
            ('bluetooth-bin/BlueTool', bt_root / 'bin/BlueTool', True, True),
            ('bluetooth-bin/bluetoothd', bt_root / 'bin/bluetoothd', True, True),
            ('bluetooth-bin/QcaBluetooth.runtime', bt_root / 'bin/QcaBluetooth.runtime', False, False),
        ]
        for dst, src, is_exec, add_trust in bt_files:
            if not src.is_file():
                raise SystemExit(f'Missing Bluetooth userland file: {src}')
            if add_trust:
                hashes.append(signed_hash(src))
            append_record(body, dst, src.read_bytes(), is_exec)
            total += 1
    if args.audio_hal is not None:
        driver = args.audio_hal.resolve()
        exe = driver / 'Contents/MacOS/PongAudio'
        plist = driver / 'Contents/Info.plist'
        if not exe.is_file() or not plist.is_file():
            raise SystemExit(f'Incomplete audio HAL bundle: {driver}')
        hashes.append(signed_hash(exe))
        append_record(body, 'Library/Audio/Plug-Ins/HAL/PongAudio.driver/Contents/MacOS/PongAudio', exe.read_bytes(), True)
        append_record(body, 'Library/Audio/Plug-Ins/HAL/PongAudio.driver/Contents/Info.plist', plist.read_bytes(), False)
        total += 2
    args.out.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, args.core / 'scripts/trust-append-module.py', args.stock_trust,
                    trust, *hashes], check=True)
    archive.write_bytes(b'NGPUADD2' + struct.pack('<IIQ', total, 0, 24 + len(body)) + body)
    print(f'{archive}: {total} owned files (NativeAdrenoMetalV2 standalone); {trust}: {len(hashes)} added CDHash')


if __name__ == '__main__':
    main()
