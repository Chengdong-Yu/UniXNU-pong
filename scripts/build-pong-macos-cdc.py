#!/usr/bin/env python3
"""Build the Pong USB CDC console with the selected XNU compile recipes."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tomllib


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--tree', type=Path, default=Path(__file__).absolute().parents[1])
parser.add_argument('--out', type=Path)
args = parser.parse_args()
tree = args.tree.resolve()
device = Path(os.environ['UNIXNU_DEVICE'])
profile = tomllib.loads(Path(os.environ['UNIXNU_OS_PROFILE']).read_text())
if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != ('26C5035r', 'macosx', 'arm64e'):
    raise SystemExit('Select the Pong arm64e macOS 27.3 profile')
os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
target = load(tree/'scripts/kernel_target.py')
helper = load(tree/'scripts/build-sheng-source-drivers.py')
objects = tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
references = {
    '.c': objects/'osfmk/DEVELOPMENT/startup.o.json',
    '.cpp': objects/'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json',
}
records = {kind: json.loads(path.read_text().strip().rstrip(',')) for kind, path in references.items()}
shared = Path(os.environ.get('PONG_SHENG_ROOT', tree/'refer/UniXNU-sheng'))/'package'
power = device/'drivers/PongPower'
usb = device/'drivers/PongUsb'
sources = [shared/'QcomRpmh.c']
sources.extend(power/name for name in (
    'GeniI2c.c', 'QcomGlink.c', 'QcomMdt.c', 'QcomQmp.c', 'QcomSmem.c', 'QcomSmp2p.c', 'PongAdsp.cpp'))
sources.extend(usb/name for name in ('PongUsbCdc.cpp', 'PongUsbUcsi.cpp', 'PongUsbAdspFirmware.cpp'))
sources.extend(power/name for name in ('ShengBattmgr.c', 'PongBattery.cpp', 'PongBacklight.cpp', 'PongAw20036Device.cpp', 'ProledBacklightCompat.cpp', 'ZizhanSlpiPower.c', 'PongSlpi.cpp'))
out = args.out.resolve() if args.out else tree/'build/pong-macos-cdc'
out.mkdir(parents=True, exist_ok=True)
audio_container = os.environ.get('PONG_AUDIO_CONTAINER')
if audio_container:
    subprocess.run(['python3', device/'scripts/prepare-pong-audio.py', '--container',
                    audio_container, '--output', out/'PongAmpProfiles.h'], check=True)
    sources.extend(power/name for name in (
        'ShengGpr.c', 'ShengAudioReach.c', 'PongAudio.cpp', 'PongMacAudioService.cpp'))
members = []
for source in sources:
    destination = out/(source.stem + '.o')
    record = records[source.suffix]
    flags = ['-DPONG_USB_ADSP_BOOT_FIRMWARE=1', '-Wno-missing-designated-field-initializers']
    if source.name == 'PongUsbCdc.cpp':
        flags.append('-Os')
    if source.name == 'PongAdsp.cpp':
        flags.extend(('-Wno-unused-but-set-global', '-Wno-unused-const-variable',
                      '-Wno-unused-function', '-Wno-unused-variable'))
    if source.name == 'PongAudio.cpp':
        flags.extend(('-DPONG_AUDIO_MACOS=1', '-Wno-unused-function', '-Wno-unused-variable',
                      '-Wno-deprecated-anon-enum-enum-conversion'))
    if source.name == 'PongBattery.cpp':
        flags.extend(('-DPONG_BATTERY_MACOS=1', '-Oz'))
    if source.name == 'PongSlpi.cpp':
        flags.extend(('-Os', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-deprecated-anon-enum-enum-conversion'))
    command = helper.compile_command(record, source, destination, ['-I', str(power), '-I', str(device/'drivers/NativeUfs'), '-I', str(shared), '-I', str(out)],
                                     flags)
    subprocess.run(command, cwd=record['directory'], check=True)
    target.check_object(destination.read_bytes(), source.name)
    if source.name in ('PongMacAudioService.cpp', 'PongBattery.cpp', 'PongBacklight.cpp', 'ProledBacklightCompat.cpp'):
        lazy = destination.with_suffix('.late.o')
        subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                        f'--globalize-symbol=__GLOBAL__sub_I_{source.name}', destination, lazy], check=True)
        destination = lazy
    members.append(destination)
archive = out/'libPongMacCdc.a'
pending = archive.with_suffix('.next.a')
pending.unlink(missing_ok=True)
subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
pending.replace(archive)
slpi_env = os.environ.get('PONG_SLPI_DIR', '').strip()
if slpi_env:
    slpi_dir = Path(slpi_env).expanduser()
    if not slpi_dir.is_dir():
        raise SystemExit(f'PONG_SLPI_DIR not found: {slpi_dir}')
    for fw_name in ('PongSlpiFirmware.z', 'PongSensorsSeed.z'):
        fw_src = slpi_dir / fw_name
        if fw_src.is_file():
            (out / fw_name).write_bytes(fw_src.read_bytes())
else:
    print('PONG_SLPI_DIR unset; skipping PongSlpiFirmware.z / PongSensorsSeed.z staging')
print(f'Built {archive} from {len(members)} arm64e objects')
