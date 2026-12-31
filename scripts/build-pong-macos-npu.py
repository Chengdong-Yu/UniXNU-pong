#!/usr/bin/env python3
"""Build Pong SM8475 CDSP (Hexagon HTP v69) + vendored FastRPC static archive."""
import argparse
import importlib.util
import json
import os
import subprocess
import tomllib
from pathlib import Path


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).absolute().parents[1])
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    tree = args.tree.resolve()
    device = Path(os.environ['UNIXNU_DEVICE']).resolve()
    profile = tomllib.loads(Path(os.environ['UNIXNU_OS_PROFILE']).read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != ('26C5035r', 'macosx', 'arm64e'):
        raise SystemExit('Select the Pong arm64e macOS 27.3 profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    target = load(tree / 'scripts/kernel_target.py')
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    objects = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    c_rec = json.loads((objects / 'osfmk/DEVELOPMENT/startup.o.json').read_text().strip().rstrip(','))
    bsd_rec = json.loads((objects / 'bsd/DEVELOPMENT/sys_ecc.o.json').read_text().strip().rstrip(','))
    cpp_rec = json.loads((objects / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(','))

    npu = device / 'drivers/PongNpu'
    frpc = npu / 'fastrpc'
    power = device / 'drivers/PongPower'
    shared = Path(os.environ.get('PONG_SHENG_ROOT', tree / 'refer/UniXNU-sheng')) / 'package'
    out = args.out.resolve() if args.out else tree / 'build/pong-macos-npu'
    out.mkdir(parents=True, exist_ok=True)

    includes = ['-I', str(npu), '-I', str(frpc), '-I', str(power), '-I', str(shared), '-I', str(out)]
    c_sources = [
        frpc / 'FatVolume.c',
        frpc / 'DspVolume.c',
        frpc / 'PianoFastrpcPlan.c',
        frpc / 'PianoFastrpcPool.c',
        frpc / 'PianoFastrpcWire.c',
        frpc / 'PianoFastrpcFiles.c',
        frpc / 'PianoFastrpcVfs.c',
    ]
    cpp_sources = [
        npu / 'PongCdsp.cpp',
        frpc / 'PianoFastrpcDma.cpp',
        frpc / 'PianoFastrpcProcess.cpp',
        frpc / 'PianoFastrpcUserClient.cpp',
        frpc / 'PianoFastrpc.cpp',
    ]
    common_flags = [
        '-O2',
        '-Wno-missing-designated-field-initializers',
        '-Wno-unused-function',
        '-Wno-unused-variable',
        '-Wno-unused-const-variable',
        '-Wno-unused-parameter',
        '-Wno-sign-compare',
        '-Wno-deprecated-anon-enum-enum-conversion',
        '-Wno-format',
        '-DKERNEL=1',
    ]
    members = []
    for src in c_sources:
        obj = out / (src.stem + '.o')
        rec = bsd_rec if src.name == 'PianoFastrpcVfs.c' else c_rec
        cmd = helper.compile_command(rec, src, obj, includes, common_flags)
        subprocess.run(cmd, cwd=rec['directory'], check=True)
        target.check_object(obj.read_bytes(), src.name)
        members.append(obj)
    for src in cpp_sources:
        obj = out / (src.stem + '.o')
        cmd = helper.compile_command(cpp_rec, src, obj, includes, common_flags)
        subprocess.run(cmd, cwd=cpp_rec['directory'], check=True)
        target.check_object(obj.read_bytes(), src.name)
        members.append(obj)
    archive = out / 'libPongMacNpu.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'Built {archive} from {len(members)} arm64e objects')


if __name__ == '__main__':
    main()
