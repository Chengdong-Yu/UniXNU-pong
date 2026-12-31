#!/usr/bin/env python3
"""Compile GopFramebuffer against Sheng's exact macOS 27.3 Legacy family ABI."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import tomllib

from pong_macos_legacy_abi import header_for


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def original_bindings(obj, abi, read_vtable):
    slots = [(int(address, 16), int(diversity, 16)) for address, diversity in abi['slots']]
    vtable = '__ZTV19NativeLegacyDisplay'
    names, compiled = read_vtable(obj, vtable, len(slots) + 1)
    if not all(compiled[:-1]) or compiled[-1] is not None:
        raise ValueError(f'{vtable}: expected exactly {len(slots)} authenticated slots')
    slide = int(abi['collection_slide'], 16)
    family = range(*(int(value, 16) for value in abi['family_text']))
    pure = int(abi['pure_target'], 16)
    bind = {name: int(value, 16) + slide for name, value in abi['bindings'].items()}
    owned = 0
    for index, ((name, word), (address, diversity)) in enumerate(zip(compiled, slots)):
        if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == diversity):
            raise ValueError(f'{vtable} slot {index}: wrong pointer-authentication discriminator ({name})')
        if name.startswith(('__ZN19NativeLegacyDisplay', '__ZNK19NativeLegacyDisplay')):
            owned += 1
        elif '25IOMobileFramebufferLegacy' in name:
            if address == pure or bind.setdefault(name, address + slide) != address + slide:
                raise ValueError(f'{vtable} slot {index}: mismatched original implementation ({name})')
        elif address == pure or index >= abi['base_slots'] or address in family:
            raise ValueError(f'{vtable} slot {index}: unqualified kernel inheritance ({name})')
    undefined = {name for name, kind, _ in names if kind == 1 and '25IOMobileFramebufferLegacy' in name}
    if undefined - bind.keys():
        raise ValueError(f'Unbound framebuffer imports: {sorted(undefined - bind.keys())}')
    return bind, owned


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path, default=os.environ.get('UNIXNU_DEVICE'))
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    args = parser.parse_args()
    if not args.profile or not args.device:
        parser.error('A macOS profile and Pong checkout are required')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['arch'], profile['os']['target']) != ('26C5035r', 'arm64e', 'macosx'):
        parser.error('Select the macOS 27.3 26C5035r arm64e profile')
    tree = args.tree.resolve()
    fixture = args.device.resolve()/'configs/legacy-display-26C5035r.json'
    if not fixture.is_file():
        fixture = tree/'refer/UniXNU-sheng/scripts/legacy-display-26C5035r.json'
    abi = json.loads(fixture.read_text())
    if abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('The pinned Sheng display ABI differs from the selected kernel collection')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    helper = load(tree/'scripts/build-sheng-source-drivers.py')
    target = load(tree/'scripts/kernel_target.py')
    reader = load(Path(__file__).with_name('build-pong-macos-aes.py')).read_vtable
    out = tree/'build/native-legacy-display'
    out.mkdir(parents=True, exist_ok=True)
    (out/'OriginalLegacyFramebufferABI.h').write_text(header_for(abi, fixture.name))
    record_path = tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    record = json.loads(record_path.read_text().strip().rstrip(','))
    upstream = tree/'drivers/GopFramebuffer/NativeLegacyDisplay.cpp'
    source = out/upstream.name
    source.write_bytes(upstream.read_bytes())
    for name in ('gop-pong-9c23b50.patch',):
        patch = args.device.resolve()/'migration/macos27'/name
        subprocess.run(['git', 'apply', str(patch)], cwd=out, check=True)
    obj = out/'NativeLegacyDisplay.o'
    flags = ['-I', str(out), '-I', str(upstream.parent), '-I', str(args.device.resolve()/'package'), '-I', str(args.device.resolve()/'drivers/PongAdreno/ArmSmmu4K'),
             '-I', str(tree/'.cache/xnu-work/osfmk')]
    if subprocess.run(helper.compile_command(record, source, obj, flags, ['-O3']), cwd=record['directory']).returncode:
        raise SystemExit(f'Could not compile {source.name}')
    target.check_object(obj.read_bytes(), source.name)
    bind, owned = original_bindings(obj.read_bytes(), abi, reader)
    slide = int(abi['collection_slide'], 16)
    for alias, address in {
        '_pong_surface_plane_base': 0xfffffe000aee2810,
        '_pong_surface_plane_stride': 0xfffffe000aee2da4,
        '_pong_surface_plane_element': 0xfffffe000aee2e70,
    }.items():
        bind[alias] = address + slide
    entries = ['.text\n.p2align 2']
    addresses = []
    for name, address in sorted(bind.items()):
        data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
        label = name if data else name + '.original'
        addresses.extend((f'.globl {label}', f'.set {label}, {address:#x}'))
        if not data:
            entries.extend((f'.globl {name}', f'{name}:', ' bti c', f' b {label}'))
    members = []
    for name, lines in [('original-bindings', entries), ('original-addresses', addresses)]:
        assembly, output = out/(name+'.S'), out/(name+'.o')
        assembly.write_text('\n'.join(lines)+'\n')
        subprocess.run([record['arguments'][0], '-mkernel', '-target', target.TRIPLE,
                        '-c', assembly, '-o', output], check=True)
        target.check_object(output.read_bytes(), assembly.name)
        members.append(output)
    late = out/'NativeLegacyDisplay.late.o'
    init = '__GLOBAL__sub_I_NativeLegacyDisplay.cpp'
    subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func', f'--globalize-symbol={init}', obj, late], check=True)
    names = subprocess.check_output(['llvm-nm', '--defined-only', '--extern-only', '-j', late], text=True)
    if init not in names.splitlines():
        raise SystemExit('Display metaclass initializer is not visible for late registration')
    for name in ('PongMacGop.cpp', 'PongMacGopSurface.cpp', 'PongMacDpu.cpp', 'PongMacUpstreamHooks.cpp'):
        source, obj = args.device.resolve()/'package'/name, out/(Path(name).stem + '.o')
        defines = ['-O3', f'-DPONG_LEGACY_PARENT_SIZE={abi["instance_size"]}']
        if name == 'PongMacGop.cpp':
            defines.append('-DPONG_MACOS_BLUETOOTH=1')
        if subprocess.run(helper.compile_command(record, source, obj, flags, defines), cwd=record['directory']).returncode:
            raise SystemExit(f'Could not compile {source.name}')
        target.check_object(obj.read_bytes(), source.name)
        members.append(obj)
    archive = out/'libPongMacDisplay.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, late, *members], check=True)
    pending.replace(archive)
    print(f'{len(abi["slots"])} authenticated slots ({owned} owned), {len(bind)} original bindings: {archive}')


if __name__ == '__main__':
    main()
