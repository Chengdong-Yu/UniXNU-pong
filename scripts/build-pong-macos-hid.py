#!/usr/bin/env python3
"""Bind Pong's native HID reports to Sheng's reviewed 26C5035r IOHIDDevice ABI."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tomllib


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    p.add_argument('--device', type=Path, default=os.environ.get('UNIXNU_DEVICE'))
    p.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    a = p.parse_args()
    if not a.device or not a.profile:
        p.error('A Pong device checkout and a macOS profile are required')
    profile = tomllib.loads(a.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        p.error('Select the 26C5035r arm64e macOS profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    tree, device = a.tree.resolve(), a.device.resolve()
    abi = json.loads((tree/'refer/UniXNU-sheng/scripts/hid-device-26C5035r.json').read_text())
    if abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('The Sheng HID fixture does not match the selected kernel collection')
    source_hid = tree/'refer/IOHIDFamily'
    revision = next(ref['commit'] for ref in profile['source'] if ref['name'] == 'IOHIDFamily')
    load(tree/'scripts/prepare-storage-headers.py').pinned_source(source_hid, revision)
    helper = load(tree/'scripts/build-sheng-source-drivers.py')
    target = load(tree/'scripts/kernel_target.py')
    read_vtable = load(Path(__file__).with_name('build-pong-macos-aes.py')).read_vtable
    out = tree/'build/pong-macos-hid'
    out.mkdir(parents=True, exist_ok=True)
    include = out/'include'
    for relative, dest in (('IOHIDFamily', 'hid'), ('IOHIDSystem/IOKit/hidsystem', 'hidsystem')):
        destination = include/'IOKit'/dest
        destination.mkdir(parents=True, exist_ok=True)
        for header in sorted((source_hid/relative).glob('*.h')):
            shutil.copyfile(header, destination/header.name)
    sdk = Path(subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip())
    shutil.copyfile(sdk/'usr/include/TargetConditionals.h', include/'TargetConditionals.h')
    inputs = device/'kits/PongPlatform24/input'
    includes = ['-I', str(include), '-I', str(inputs), '-I', str(device/'drivers/PongPower'),
                '-I', str(tree/'.cache/xnu-work/osfmk'),
                '-idirafter', str(sdk/'System/Library/Frameworks/Kernel.framework/Versions/A/Headers')]
    extra_kernel_hdr = os.environ.get('PONG_MACOS_KERNEL_HEADERS')
    if extra_kernel_hdr:
        includes += ['-idirafter', extra_kernel_hdr]
    objects = tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    cpp_recipe = objects/'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    c_recipe = objects/'bsd/DEVELOPMENT/bsd_init.o.json'
    cpp, c = (json.loads(path.read_text().strip().rstrip(',')) for path in (cpp_recipe,c_recipe))
    sources = [inputs/'NativeHidInput.cpp', inputs/'PongMacButtons.c', inputs/'PongMacGoodix.c', inputs/'PongInputTransport.c',
               device/'package/PongMacHidStart.cpp']
    # This compile-time check qualifies the source layout before any original-family calls.
    size = int(abi['instance_size'], 0)
    size_check = out/'hid-size.h'
    size_check.write_text(f'#include <IOKit/hid/IOHIDDevice.h>\nstatic_assert(sizeof(IOHIDDevice) == {size});\n')
    members = []
    for source in sources:
        record = c if source.suffix == '.c' else cpp
        output = out/(source.stem+'.o')
        flags = ['-Wno-missing-designated-field-initializers']
        if source.name == 'NativeHidInput.cpp':
            flags.extend(('-include', str(size_check)))
        command = helper.compile_command(record, source, output, includes, flags)
        if subprocess.run(command, cwd=record['directory']).returncode:
            raise SystemExit(f'Could not compile {source.name}')
        target.check_object(output.read_bytes(), source.name)
        members.append(output)

    native = members[0]
    family = '11IOHIDDevice'
    slide = int(abi['collection_slide'], 0)
    pure = int(abi['pure_target'], 0)
    slots = [(int(address, 0), int(diversity, 0)) for address, diversity in abi['slots']]
    symbols, entries = read_vtable(native.read_bytes(), '__ZTV14NativeHidInput', len(slots) + 1)
    if not all(entries[:-1]) or entries[-1] is not None:
        raise SystemExit(f'Pong HID must declare exactly {len(slots)} authenticated slots')
    bindings = {name: int(address, 0) + slide for name, address in abi['bindings'].items()}
    for i, ((name, word), (address, diversity)) in enumerate(zip(entries, slots)):
        if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == diversity):
            raise SystemExit(f'IOHIDDevice slot {i}, {name}: pointer authentication differs')
        if family in name and (address == pure or bindings.setdefault(name, address + slide) != address + slide):
            raise SystemExit(f'IOHIDDevice slot {i}, {name}: original entry does not match')
    imports = {name for name, kind, _ in symbols if kind == 1 and family in name}
    if imports - bindings.keys():
        raise SystemExit(f'Unbound original HID imports: {sorted(imports - bindings.keys())}')
    branches, addresses = ['.text\n.p2align 2'], []
    for name in sorted(imports):
        data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
        label = name if data else name + '.original'
        addresses += [f'.globl {label}', f'.set {label}, {bindings[name]:#x}']
        if not data:
            branches += [f'.globl {name}', f'{name}:', ' bti c', f' b {label}']
    for name, lines in (('hid-bindings', branches), ('hid-addresses', addresses)):
        asm, output = out/(name+'.S'), out/(name+'.o')
        asm.write_text('\n'.join(lines)+'\n')
        subprocess.run([cpp['arguments'][0],'-mkernel','-target',target.TRIPLE,'-c',asm,'-o',output],check=True)
        target.check_object(output.read_bytes(), asm.name)
        members.append(output)
    late = out/'NativeHidInput.late.o'
    initializer = '__GLOBAL__sub_I_NativeHidInput.cpp'
    subprocess.run(['llvm-objcopy','--remove-section=__DATA,__mod_init_func',f'--globalize-symbol={initializer}',
                    native,late],check=True)
    names = subprocess.check_output(['llvm-nm','--defined-only','--extern-only','-j',late],text=True)
    if initializer not in names.splitlines():
        raise SystemExit('Missing deferred HID initializer')
    members[0] = late

    # Build built-in AppleVendor ALS IOHIDEventService (0xFF00/0x04) against Sheng's 26C5035r ABI fixture
    als_abi_env = os.environ.get('PONG_HID_EVENT_SERVICE_ABI')
    if not als_abi_env:
        raise SystemExit('Set PONG_HID_EVENT_SERVICE_ABI to hid-event-service-26C5035r.json')
    als_abi_path = Path(als_abi_env)
    als_abi = json.loads(als_abi_path.read_text())
    if als_abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('The Sheng ALS HID fixture does not match the selected kernel collection')
    als_src = device/'package/ShengAlsHidService.cpp'
    als_obj = out/'ShengAlsHidService.o'
    als_inc = out/'als-hid-include'
    als_inc_hid = als_inc/'IOKit/hid'
    als_inc_hid.mkdir(parents=True, exist_ok=True)
    # Public IOHIDFamily source drops omit IOKit/hid/IOHIDEventTypes.h; supply the Apple ABI typedefs
    # and ALS event enum needed by IOHIDEvent.h / IOHIDEventService.h (PAC-checked below).
    (als_inc_hid/'IOHIDEventTypes.h').write_text(
        '#ifndef _IOKIT_HID_IOHIDEVENTTYPES_H\n'
        '#define _IOKIT_HID_IOHIDEVENTTYPES_H\n'
        '#include <stdint.h>\n'
        'typedef uint32_t IOHIDEventType;\n'
        'typedef uint32_t IOHIDEventField;\n'
        'typedef uint32_t IOHIDEventOptionBits;\n'
        'typedef uint8_t IOHIDEventPhaseBits;\n'
        'typedef uint32_t IOHIDEventTimestampType;\n'
        'typedef uint32_t IOHIDBiometricEventType;\n'
        'typedef uint32_t IOHIDDigitizerTransducerType;\n'
        'typedef uint32_t IOHIDUnicodeEncodingType;\n'
        'typedef uint32_t IOHIDGenericGestureType;\n'
        'typedef uint32_t IOHIDMotionType;\n'
        'typedef uint32_t IOHIDMotionPath;\n'
        'typedef uint32_t IOHIDPowerType;\n'
        'typedef uint32_t IOHIDPowerSubType;\n'
        'typedef uint32_t IOHIDProximityDetectionMask;\n'
        'typedef double IOHIDDouble;\n'
        'typedef double IOHIDFloat;\n'
        'enum { kIOHIDEventTypeNULL = 0, kIOHIDEventTypeAmbientLightSensor = 12 };\n'
        'enum { kIOHIDEventOptionNone = 0, kIOHIDEventOptionContinuousTime = (1u << 23) };\n'
        '#endif\n'
    )
    als_size = int(als_abi['instance_size'], 0)
    als_size_hdr = out/'als-hid-size.h'
    als_size_hdr.write_text(f'#include <IOKit/hid/IOHIDEventService.h>\nstatic_assert(sizeof(IOHIDEventService) == {als_size});\n')
    als_cmd = helper.compile_command(cpp, als_src, als_obj, includes + ['-I', str(als_inc), '-I', str(device/'package')],
                                     ['-Oz', '-Wno-missing-designated-field-initializers', '-include', str(als_size_hdr)])
    if subprocess.run(als_cmd, cwd=cpp['directory']).returncode:
        raise SystemExit('Could not compile ShengAlsHidService.cpp')
    target.check_object(als_obj.read_bytes(), als_src.name)
    als_slots = [(int(a, 0), int(d, 0)) for a, d in als_abi['slots']]
    als_pure = {idx for idx, (a, _) in enumerate(als_slots) if a == pure}
    als_raw = als_obj.read_bytes()
    als_syms, als_entries = read_vtable(als_raw, '__ZTV18ShengAlsHidService', len(als_slots) + 1)
    if not all(als_entries[:-1]) or als_entries[-1] is not None:
        raise ValueError(f'ShengAlsHidService must declare exactly {len(als_slots)} authenticated slots')
    als_bindings = {k: int(v, 0) + slide for k, v in als_abi['bindings'].items()}
    als_imports = set()
    als_owned = 0
    for idx, ((nm, word), (addr, div)) in enumerate(zip(als_entries, als_slots)):
        if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == div):
            raise ValueError(f'ALS HID slot {idx} ({nm}): PAC mismatch (expected {div:#x})')
        if '18ShengAlsHidService' in nm:
            als_owned += 1
        elif '17IOHIDEventService' in nm:
            if idx in als_pure:
                raise ValueError(f'ALS HID slot {idx} ({nm}): unexpected pure target')
            if als_bindings.setdefault(nm, addr + slide) != addr + slide:
                raise ValueError(f'ALS HID slot {idx} ({nm}): original entry mismatch')
    nm_undef = subprocess.check_output(['llvm-nm', '--undefined-only', '-j', als_obj], text=True).splitlines()
    for nm in nm_undef:
        if nm in als_bindings:
            als_imports.add(nm)
        elif '17IOHIDEventService' in nm:
            raise ValueError(f'Unbound original ALS HID import: {nm}')
    als_data_syms = {'__ZN17IOHIDEventService10gMetaClassE', '__ZTV17IOHIDEventService'}
    als_calls, als_addrs = ['.text', '.p2align 2'], []
    for nm in sorted(als_imports):
        if nm in imports or nm in ('__ZTV11IOHIDDevice', '__ZN11IOHIDDevice10gMetaClassE'):
            continue
        va = als_bindings[nm]
        if nm in als_data_syms:
            als_addrs.extend((f'.globl {nm}', f'.set {nm}, {va:#x}'))
        else:
            lbl = nm + '.original'
            als_addrs.extend((f'.globl {lbl}', f'.set {lbl}, {va:#x}'))
            als_calls.extend((f'.globl {nm}', f'{nm}:', ' bti c', f' b {lbl}'))
    for stem, lines in (('als-hid-bindings', als_calls), ('als-hid-addresses', als_addrs)):
        if not lines:
            continue
        asm, output = out/(stem+'.S'), out/(stem+'.o')
        asm.write_text('\n'.join(lines)+'\n')
        subprocess.run([cpp['arguments'][0], '-mkernel', '-target', target.TRIPLE, '-c', asm, '-o', output], check=True)
        target.check_object(output.read_bytes(), asm.name)
        members.append(output)
    als_late = out/'ShengAlsHidService.late.o'
    als_init = '__GLOBAL__sub_I_ShengAlsHidService.cpp'
    subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func', f'--globalize-symbol={als_init}', als_obj, als_late], check=True)
    if als_init not in subprocess.check_output(['llvm-nm', '--defined-only', '--extern-only', '-j', als_late], text=True).splitlines():
        raise SystemExit('Missing deferred ALS HID initializer')
    members.append(als_late)
    print(f'ALS HID: {len(als_slots)} authenticated slots ({als_owned} owned), {len(als_imports)} bindings')

    subtype = struct.unpack_from('<I', cpp_recipe.with_suffix('').read_bytes(), 8)[0]
    if any(struct.unpack_from('<I', member.read_bytes(), 8)[0] != subtype for member in members):
        raise SystemExit('HID archive members disagree with the XNU kernel ABI')
    archive, temporary = out/'libPongMacHid.a', out/'libPongMacHid.next.a'
    temporary.unlink(missing_ok=True)
    subprocess.run(['xcrun','ar','rcs',temporary,*members],check=True)
    temporary.replace(archive)
    print(f'{archive}: {len(slots)} authenticated slots and {len(imports)} original bindings')


if __name__ == '__main__':
    main()
