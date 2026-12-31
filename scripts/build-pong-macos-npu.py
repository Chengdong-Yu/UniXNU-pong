#!/usr/bin/env python3
"""Build Pong SM8475 CDSP (Hexagon HTP v69), FastRPC, and PianoAne (Apple ANE IOKit interface)."""
import argparse
import importlib.util
import json
import os
import subprocess
import tomllib
from pathlib import Path

# Pinned macOS 27.3 (26C5035r) com.apple.iokit.IOSurface exports (collection_slide = 0x1f000000000).
IOSURFACE_KC_SHA256 = 'd1003b5143ffd88439b4d45b6017f587171cfe6855660bed05370a2ea5db9fe9'
IOSURFACE_SLIDE = 0x1f000000000
IOSURFACE_BINDINGS = {
    '__ZN13IOSurfaceRoot13lookupSurfaceEjP4task': 0xfffffe000aef3e80,
    '__ZN9IOSurface11lockSurfaceEjPj': 0xfffffe000aee0c8c,
    '__ZN9IOSurface13unlockSurfaceEjPj': 0xfffffe000aee11d8,
    '__ZN9IOSurface17deviceLockSurfaceEj': 0xfffffe000aee5b9c,
    '__ZN9IOSurface19deviceUnlockSurfaceEj': 0xfffffe000aee5bfc,
    '__ZNK9IOSurface19getMemoryDescriptorEv': 0xfffffe000aee2648,
    '__ZNK9IOSurface12getAllocSizeEv': 0xfffffe000aedf3d8,
    '__ZNK9IOSurface8getWidthEv': 0xfffffe000aee275c,
    '__ZNK9IOSurface9getHeightEv': 0xfffffe000aee2768,
    '__ZNK9IOSurface14getBytesPerRowEv': 0xfffffe000aee2780,
    '__ZNK9IOSurface18getBytesPerElementEv': 0xfffffe000aee278c,
    '__ZNK9IOSurface13getBaseOffsetEv': 0xfffffe000aee2774,
    '__ZNK9IOSurface14getPixelFormatEv': 0xfffffe000aee2744,
    '__ZNK9IOSurface13getPlaneCountEv': 0xfffffe000aee27b0,
    '__ZN20IOSurfaceSharedEvent14retainFromTaskEP4taskj': 0xfffffe000aed74a8,
    '__ZN20IOSurfaceSharedEvent14notifyListenerEP28IOSurfaceSharedEventListeneryyP8OSObjectPFvS3_PS_yyE': 0xfffffe000aed7d2c,
    '__ZN20IOSurfaceSharedEvent15signalCompletedEy': 0xfffffe000aed67c8,
    '__ZNK20IOSurfaceSharedEvent17getCompletedValueEv': 0xfffffe000aed7584,
    '__ZN28IOSurfaceSharedEventListener8listenerE22thread_call_priority_t': 0xfffffe000aed5354,
}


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
    if profile['kernel']['prelink']['kernelcache_sha256'] != IOSURFACE_KC_SHA256:
        raise SystemExit('Pinned PianoAne IOSurface ABI differs from the selected kernel collection')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    target = load(tree / 'scripts/kernel_target.py')
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    objects = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    c_rec = json.loads((objects / 'osfmk/DEVELOPMENT/startup.o.json').read_text().strip().rstrip(','))
    bsd_rec = json.loads((objects / 'bsd/DEVELOPMENT/sys_ecc.o.json').read_text().strip().rstrip(','))
    cpp_rec = json.loads((objects / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(','))

    npu = device / 'drivers/PongNpu'
    frpc = npu / 'fastrpc'
    ane = npu / 'ane'
    power = device / 'drivers/PongPower'
    shared = Path(os.environ.get('PONG_SHENG_ROOT', tree / 'refer/UniXNU-sheng')) / 'package'
    out = args.out.resolve() if args.out else tree / 'build/pong-macos-npu'
    out.mkdir(parents=True, exist_ok=True)

    includes = ['-I', str(npu), '-I', str(frpc), '-I', str(ane), '-I', str(power), '-I', str(shared), '-I', str(out)]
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
        ane / 'PianoAne.cpp',
        ane / 'PianoAneTrace.cpp',
        ane / 'PongAneHost.cpp',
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
        flags = list(common_flags)
        if src.parent == ane and src.name != 'PongAneHost.cpp':
            flags.append('-Wframe-larger-than=384')
        cmd = helper.compile_command(cpp_rec, src, obj, includes, flags)
        subprocess.run(cmd, cwd=cpp_rec['directory'], check=True)
        target.check_object(obj.read_bytes(), src.name)
        members.append(obj)

    # Emit arm64e branch trampolines for com.apple.iokit.IOSurface (same pattern as build-pong-macos-display.py).
    entries = ['.text\n.p2align 2']
    addresses = []
    for name, address in sorted(IOSURFACE_BINDINGS.items()):
        label = name + '.original'
        addresses.extend((f'.globl {label}', f'.set {label}, {address + IOSURFACE_SLIDE:#x}'))
        entries.extend((f'.globl {name}', f'{name}:', ' bti c', f' b {label}'))
    for name, lines in [('ane-iosurface-bindings', entries), ('ane-iosurface-addresses', addresses)]:
        assembly, output = out / (name + '.S'), out / (name + '.o')
        assembly.write_text('\n'.join(lines) + '\n')
        subprocess.run([cpp_rec['arguments'][0], '-mkernel', '-target', target.TRIPLE,
                        '-c', assembly, '-o', output], check=True)
        target.check_object(output.read_bytes(), assembly.name)
        members.append(output)

    archive = out / 'libPongMacNpu.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'Built {archive} from {len(members)} arm64e objects ({len(IOSURFACE_BINDINGS)} IOSurface bindings)')


if __name__ == '__main__':
    main()
