#!/usr/bin/env python3
"""Build local Pong SLPI firmware (PSLZ) and sensor registry seed (ZSF1/PFSZ).

Reads vendor/persist/soc0 files directly from a user-supplied local directory
(no proprietary calibration data or Qualcomm firmware is stored in git).
"""
import argparse
from pathlib import Path
import struct
import zlib

SOC0_FILES = (
    'hw_platform',
    'machine',
    'platform_subtype',
    'platform_subtype_id',
    'platform_version',
    'revision',
    'soc_id',
)


def pack_zblob(magic: bytes, raw: bytes) -> bytes:
    assert len(magic) == 4
    return magic + struct.pack('<I', len(raw)) + zlib.compress(raw, 9)


def build_seed(persist_dir: Path, vendor_dir: Path, soc0_dir: Path | None,
               soc0_defaults: dict[str, str]) -> bytes:
    entries: list[tuple[str, bytes]] = []

    for name in SOC0_FILES:
        src = (soc0_dir / name) if soc0_dir else None
        if src and src.is_file():
            data = src.read_bytes()
        elif name in soc0_defaults:
            data = (soc0_defaults[name].rstrip('\n') + '\n').encode('ascii')
        else:
            continue
        entries.append((f'/sys/devices/soc0/{name}', data))

    cfg_dir = vendor_dir / 'config'
    if cfg_dir.is_dir():
        for p in sorted(cfg_dir.iterdir()):
            if p.is_file():
                entries.append((f'/vendor/etc/sensors/config/{p.name}', p.read_bytes()))

    reg_cfg = vendor_dir / 'sns_reg_config'
    if reg_cfg.is_file():
        entries.append(('/vendor/etc/sensors/sns_reg_config', reg_cfg.read_bytes()))

    sensors_root = persist_dir / 'sensors'
    if not sensors_root.is_dir():
        raise SystemExit(f'Missing sensors directory: {sensors_root}')
    for p in sorted(sensors_root.rglob('*')):
        if p.is_file():
            rel = p.relative_to(persist_dir).as_posix()
            entries.append((f'/mnt/vendor/persist/{rel}', p.read_bytes()))

    out = bytearray(b'ZSF1' + struct.pack('<I', len(entries)))
    for path, data in entries:
        pb = path.encode('utf-8')
        if not pb or len(pb) >= 160:
            raise SystemExit(f'Seed path out of ZizhanSlpiStd limit (1..159): {path}')
        out += struct.pack('<HHI', len(pb), 0, len(data)) + pb + data
    return bytes(out)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--persist', type=Path, required=True,
                        help='Local persist dump root containing sensors/')
    parser.add_argument('--vendor', type=Path, required=True,
                        help='Local vendor/etc/sensors directory containing sns_reg_config and config/')
    parser.add_argument('--soc0', type=Path,
                        help='Optional directory containing /sys/devices/soc0/* files')
    parser.add_argument('--slpi-mbn', type=Path,
                        help='Optional slpi.mbn firmware to pack as PongSlpiFirmware.z (PSLZ)')
    parser.add_argument('--out', type=Path, required=True,
                        help='Output directory for PongSensorsSeed.{bin,z} and optional PongSlpiFirmware.z')
    args = parser.parse_args()

    defaults = {
        'hw_platform': 'MTP',
        'machine': 'CAPE',
        'platform_subtype': 'Unknown',
        'platform_subtype_id': '0',
        'platform_version': '65536',
        'revision': '1.0',
        'soc_id': '530',
    }
    seed = build_seed(args.persist, args.vendor, args.soc0, defaults)
    args.out.mkdir(parents=True, exist_ok=True)
    seed_bin = args.out / 'PongSensorsSeed.bin'
    seed_z = args.out / 'PongSensorsSeed.z'
    seed_bin.write_bytes(seed)
    seed_z.write_bytes(pack_zblob(b'PFSZ', seed))
    print(f'Wrote {seed_bin} ({len(seed)} bytes) and {seed_z} ({seed_z.stat().st_size} bytes)')

    if args.slpi_mbn:
        raw = args.slpi_mbn.read_bytes()
        fw_z = args.out / 'PongSlpiFirmware.z'
        fw_z.write_bytes(pack_zblob(b'PSLZ', raw))
        print(f'Wrote {fw_z} ({fw_z.stat().st_size} bytes from {len(raw)} bytes)')


if __name__ == '__main__':
    main()
