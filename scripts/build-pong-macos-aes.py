#!/usr/bin/env python3
"""Build UniXNU SoftwareAES with Sheng's reviewed macOS family bindings."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import tomllib


def read_vtable(data, name, count):
    commands, sections, cursor = {}, [], 32
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        command, length = struct.unpack_from('<II', data, cursor)
        if command == 0x19:  # LC_SEGMENT_64
            first = cursor + 72
            sections.extend(first + index * 80
                            for index in range(struct.unpack_from('<I', data, cursor + 64)[0]))
        commands[command] = cursor
        cursor += length
    table, size, strings, _ = struct.unpack_from('<4I', data, commands[2] + 8)
    symbols = []
    for index in range(size):
        name_offset, kind, _, _, address = struct.unpack_from('<IBBHQ', data, table + 16 * index)
        start = strings + name_offset
        symbols.append((data[start:data.index(b'\0', start)].decode(), kind, address))
    vtable = next(address for symbol, kind, address in symbols if symbol == name and kind & 0x0e)
    for section in sections:
        address, length, offset = struct.unpack_from('<QQI', data, section + 32)
        if address <= vtable < address + length:
            break
    else:
        raise ValueError(f'{name}: vtable section missing')
    relocations, nreloc = struct.unpack_from('<II', data, section + 56)
    entries = {}
    for index in range(nreloc):
        relative, bits = struct.unpack_from('<II', data, relocations + index * 8)
        if bits >> 28 == 11 and (bits >> 25) & 7 == 7:  # External authenticated 64-bit pointer.
            target = symbols[bits & 0xffffff][0]
            word = struct.unpack_from('<Q', data, offset + relative)[0]
            entries[address + relative] = target, word
    return symbols, [entries.get(vtable + 16 + 8 * index) for index in range(count)]


def bindings_for(data, abi):
    family = ('19IOCryptoAccelerator', '16IOAESAccelerator')
    owned = ('__ZN9NativeAES', '__ZNK9NativeAES')
    slide = int(abi['collection_slide'], 0)
    slots = [(int(address, 0), int(diversity, 0)) for address, diversity in abi['slots']]
    symbols, entries = read_vtable(data, '__ZTV9NativeAES', len(slots) + 1)
    if not all(entries[:-1]) or entries[-1] is not None:
        raise ValueError(f'NativeAES does not have exactly {len(slots)} authenticated slots')
    addresses = {name: int(value, 0) + slide for name, value in abi['bindings'].items()}
    used = {name for name, kind, _ in symbols if kind == 1 and any(part in name for part in family)}
    for index, ((name, word), (address, diversity)) in enumerate(zip(entries, slots)):
        if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == diversity):
            raise ValueError(f'NativeAES slot {index} ({name}): wrong pointer authentication')
        if name.startswith(owned):
            continue
        if any(part in name for part in family):
            if address == int(abi['pure_target'], 0) or addresses.setdefault(name, address + slide) != address + slide:
                raise ValueError(f'NativeAES slot {index} ({name}): wrong original family target')
            used.add(name)
        elif index >= abi['base_slots']:
            raise ValueError(f'NativeAES slot {index} ({name}): unexpected inherited method')
    if used - addresses.keys():
        raise ValueError(f'Unbound original AES imports: {sorted(used - addresses.keys())}')
    return {name: addresses[name] for name in sorted(used)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--sheng', type=Path)
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--source', type=Path)
    args = parser.parse_args()
    tree = args.tree.resolve()
    sheng = args.sheng or tree / 'refer/UniXNU-sheng'
    source = args.source or tree / 'drivers/SoftwareAES'
    if not args.profile:
        parser.error('A macOS profile is required')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the 26C5035r arm64e macOS profile')
    abi = json.loads((sheng / 'scripts/software-aes-26C5035r.json').read_text())
    if (abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256'] or
            int(abi['instance_size'], 0) != 0x120):
        raise SystemExit('Sheng AES fixture does not match the selected ABI')

    os.environ['UNIXNU_XNU_ARCH'] = profile['os']['arch']
    os.environ['UNIXNU_IOS_VERSION'] = profile['os']['ios_version']
    helper_spec = importlib.util.spec_from_file_location(
        'source_driver', tree / 'scripts/build-sheng-source-drivers.py')
    helper = importlib.util.module_from_spec(helper_spec)
    helper_spec.loader.exec_module(helper)
    target = helper.load_helper('kernel_target', tree / 'scripts/kernel_target.py')
    recipe = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    record = json.loads(recipe.read_text().strip().rstrip(','))
    out = tree / 'build/pong-software-aes'
    out.mkdir(parents=True, exist_ok=True)
    objects = []
    for path, flags in ((source / 'NativeAES.cpp', ['-DNATIVE_AES_DARWIN26=1']),
                        (sheng / 'package/SoftwareAesProbe.cpp',
                         ['-Dsheng_software_aes_probe=pong_macos_software_aes_start'])):
        output = out / (path.stem + '.o')
        command = helper.compile_command(record, path.resolve(), output, [], flags)
        subprocess.run(command, cwd=record['directory'], check=True)
        target.check_object(output.read_bytes(), path.name)
        objects.append(output)
    native, launch = objects
    bindings = bindings_for(native.read_bytes(), abi)
    calls, addresses = ['.text\n.p2align 2'], []
    for name, address in bindings.items():
        data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
        label = name if data else name + '.original'
        addresses += [f'.globl {label}', f'.set {label}, {address:#x}']
        if not data:
            calls += [f'.globl {name}', f'{name}:', ' bti c', f' b {label}']
    bound_objects = []
    for name, lines in (('aes-bindings', calls), ('aes-addresses', addresses)):
        assembly, output = out / (name + '.S'), out / (name + '.o')
        assembly.write_text('\n'.join(lines) + '\n')
        subprocess.run([record['arguments'][0], '-mkernel', '-target', target.TRIPLE,
                        '-c', assembly, '-o', output], check=True)
        target.check_object(output.read_bytes(), assembly.name)
        bound_objects.append(output)

    late = out / 'NativeAES.late.o'
    subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                    '--globalize-symbol=__GLOBAL__sub_I_NativeAES.cpp', native, late], check=True)
    symbols = subprocess.check_output(['llvm-nm', '--extern-only', '--defined-only', '-j', late], text=True)
    if '__GLOBAL__sub_I_NativeAES.cpp' not in symbols.splitlines():
        raise SystemExit('NativeAES deferred constructor is not an external symbol')
    members = [late, launch, *bound_objects]
    subtype = struct.unpack_from('<I', recipe.with_suffix('').read_bytes(), 8)[0]
    if any(struct.unpack_from('<I', member.read_bytes(), 8)[0] != subtype for member in members):
        raise SystemExit('SoftwareAES archive members disagree with the XNU kernel Mach-O subtype')
    archive, pending = out / 'libPongSoftwareAES.a', out / 'libPongSoftwareAES.next.a'
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'{archive}: {len(abi["slots"])} authenticated slots, {len(bindings)} original bindings')


if __name__ == '__main__':
    main()
