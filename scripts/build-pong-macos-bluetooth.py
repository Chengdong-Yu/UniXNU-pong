#!/usr/bin/env python3
"""Build libPongMacBluetooth.a (PongMacBluetooth + QcaBluetooth + qbt_tty + HSP) and stage firmware."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tomllib
from importlib import import_module


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path,
                        default=os.environ.get('UNIXNU_DEVICE') or Path(__file__).resolve().parents[1])
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--component', type=Path)
    parser.add_argument('--firmware', type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--boot-firmware', action='store_true')
    args = parser.parse_args()
    if not args.profile:
        parser.error('A macOS profile is required')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the 26C5035r arm64e macOS profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    tree, device = args.tree.resolve(), args.device.resolve()
    component_arg = args.component or os.environ.get('PONG_QCA_BLUETOOTH_DIR')
    firmware_arg = args.firmware or os.environ.get('PONG_BT_FIRMWARE')
    if not component_arg or not firmware_arg:
        parser.error('Provide --component/--firmware or set PONG_QCA_BLUETOOTH_DIR and PONG_BT_FIRMWARE')
    component = Path(component_arg).resolve()
    firmware = Path(firmware_arg).resolve()
    out = (args.out or tree / 'build/pong-macos-bluetooth').resolve()
    out.mkdir(parents=True, exist_ok=True)
    staged = out / 'staged'
    if staged.exists():
        import shutil
        shutil.rmtree(staged)
    subprocess.run([sys.executable, device / 'scripts/prepare-pong-bluetooth.py',
                    '--component', component, '--firmware', firmware, '--out', staged], check=True)
    if args.boot_firmware:
        import shutil
        shutil.copyfile(staged / 'pong-bluetooth.bin', out / 'pong-bluetooth.bin')

    load = import_module('build-pong-macos-display').load
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    target = load(tree / 'scripts/kernel_target.py')
    cpp_rec_path = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    c_rec_path = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/bsd/DEVELOPMENT/kern_exec.o.json'
    import json
    cpp_rec = json.loads(cpp_rec_path.read_text().strip().rstrip(','))
    c_rec = json.loads(c_rec_path.read_text().strip().rstrip(','))

    shared = Path(os.environ.get('PONG_SHENG_ROOT', tree / 'refer/UniXNU-sheng')) / 'package'
    includes = [
        '-I', str(shared),
        '-I', str(device / 'package'),
        '-I', str(device / 'drivers/PongPower'),
        '-I', str(component / 'include'),
        '-I', str(component / 'src'),
        '-I', str(component / 'shim'),
        '-I', str(component / 'out/linux'),
    ]
    sources = [
        (device / 'package/PongMacBluetooth.cpp', cpp_rec, ['-Wno-missing-designated-field-initializers']),
        (component / 'src/qbt_core.c', c_rec, ['-Wno-sign-compare', '-Wno-missing-designated-field-initializers']),
        (component / 'src/qbt_geni.c', c_rec, ['-Wno-sign-compare', '-Wno-missing-designated-field-initializers']),
        (component / 'src/qbt_tty.c', c_rec, ['-Wno-sign-compare', '-Wno-missing-designated-field-initializers']),
        (staged / 'qbt_linux.c', c_rec, ['-Wno-sign-compare', '-Wno-missing-designated-field-initializers']),
        (component / 'out/linux/btqca.c', c_rec, ['-Wno-sign-compare', '-Wno-missing-designated-field-initializers']),
    ]
    members = []
    for source, record, extra in sources:
        obj = out / (source.stem + '.o')
        cmd = helper.compile_command(record, source, obj, includes, extra)
        result = subprocess.run(cmd, cwd=record['directory'])
        if result.returncode:
            raise SystemExit(f'Could not compile {source}')
        target.check_object(obj.read_bytes(), source.name)
        members.append(obj)

    archive = out / 'libPongMacBluetooth.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'Built {archive} from {len(members)} arm64e objects (qbt_tty + Pong HSP)')


if __name__ == '__main__':
    main()
