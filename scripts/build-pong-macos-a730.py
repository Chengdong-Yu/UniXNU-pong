#!/usr/bin/env python3
"""Compile the Pong A730 backend and bind the macOS IOAccelerator parent."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import tomllib


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name, env in (('tree', None), ('device', 'UNIXNU_DEVICE'),
                      ('profile', 'UNIXNU_OS_PROFILE'), ('firmware', 'PONG_ADRENO_FIRMWARE')):
        default = os.environ.get(env) if env else Path(__file__).absolute().parents[1]
        parser.add_argument('--' + name, type=Path, default=default, required=default is None)
    args = parser.parse_args()
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != ('26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the 26C5035r arm64e macOS profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    tree, board = args.tree.resolve(), args.device.resolve()
    source = board/'drivers/PongAdreno'
    out = tree/'build/pong-macos-a730'
    out.mkdir(parents=True, exist_ok=True)
    # Same SM8475 register facts and binary inputs as the Pong Darwin 24 builder.
    names = set(re.findall(r'\bGEN7_[A-Z0-9_]+\b', (source/'PongAdrenoGmu.c').read_text()))
    definitions = dict(re.findall(r'^#define\s+(GEN7_[A-Z0-9_]+)\s+(0x[0-9a-fA-F]+)[uU]?\s*$',
                                  (source/'PongAdrenoCpProfile.h').read_text(), re.M))
    if not names <= definitions.keys():
        raise SystemExit(f'Missing Pong register facts: {sorted(names-definitions.keys())}')
    (out/'PongAdrenoRegisters.h').write_text(''.join(f'#define {name} {definitions[name]}u\n' for name in sorted(names)))
    generated = out/'PongAdrenoFirmware.c'
    blobs = {'GmuFirmware':'gmu_gen70000.bin','SqeFirmware':'a730_sqe.fw','ZapMdt':'a730_zap.mdt',
             'ZapCode':'a730_zap.b01','ZapSignature':'a730_zap.b02'}
    with generated.open('w') as stream:
        stream.write('#include <stdint.h>\n#include <stddef.h>\n')
        for suffix, filename in blobs.items():
            data = (args.firmware/filename).read_bytes()
            if not data:
                raise SystemExit(f'Empty Pong firmware: {filename}')
            symbol = 'PongAdreno' + suffix
            stream.write(f'const uint8_t {symbol}[] __attribute__((section("__DATA,__firmware"))) = {{\n')
            for start in range(0, len(data), 32):
                stream.write(','.join(map(str, data[start:start+32])) + ',\n')
            stream.write(f'}};\nconst size_t {symbol}Bytes = sizeof({symbol});\n')

    helper = load(tree/'scripts/build-sheng-source-drivers.py')
    target = load(tree/'scripts/kernel_target.py')
    objects = tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    recipes = {suffix: json.loads((objects/file).read_text().strip().rstrip(',')) for suffix, file in
               [('.c','osfmk/DEVELOPMENT/startup.o.json'), ('.cpp','iokit/DEVELOPMENT/IOPlatformExpert.cpo.json')]}
    paths = [source/(name+'.c') for name in ('AdrenoFirmware','PongAdrenoHfi','PongAdrenoGmu','PongAdrenoSmmu',
             'PongAdrenoPower','PongAdrenoClocks','PongAdrenoZap','submit/AdrenoPM4')]
    paths += sorted((source/'ArmSmmu4K').glob('ArmSmmu4K*.c')) + [generated]
    paths += [source/(name+'.cpp') for name in ('PongAdrenoPlatform','PongAdrenoCp','PongAdrenoNativeGlue',
             'PongAdrenoScanout','PongAdrenoAccelerator')]
    paths += [board/'package/PongMacAdrenoBoot.cpp']
    paths += [source/'submit'/(name+'.cpp') for name in (
        'NativeAdrenoBoard','NativeAdrenoClient','NativeAdrenoPublish','NativeAdrenoRing','NativeAdrenoCpInit',
        'NativeAdrenoTimer','NativeAdrenoIrq','NativeAdrenoPwrup','NativeAdrenoGpuContext','NativeAdrenoCpu',
        'NativeAdrenoMemory','NativeAdrenoSmmuMemory','NativeAdrenoSmmuContext','NativeAdrenoVm','NativeAdrenoSubmit',
        'NativeAdrenoPool','NativeAdrenoPreempt','NativeAdrenoUserClient','NativeAdrenoAccelerator')]
    includes = [word for path in (out, source, source/'submit', source/'ArmSmmu4K', board/'drivers/PongPower', tree/'.cache/xnu-work/osfmk')
                for word in ('-I', str(path))]
    members = []
    for path in paths:
        record = recipes[path.suffix]
        output = out/(path.stem+'.o')
        cmd = helper.compile_command(record, path, output, includes, [
            '-DXNU_PONG_NATIVE_PAC=1', '-O3', '-Wno-missing-designated-field-initializers'])
        if subprocess.run(cmd, cwd=record['directory']).returncode:
            raise SystemExit(f'Could not compile {path.name}')
        target.check_object(output.read_bytes(), path.name)
        members.append(output)
        print(f'Compiled {path.name}', flush=True)

    parent = json.loads((tree/'scripts/data/ioaccelerator-base-abi-26C5035r.json').read_text())
    if (parent['base_class'], parent['instance_bytes'], parent['virtual_entries'], parent['operational_overrides']) != (
            'IOAccelerator', 136, 272, []) or parent['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('UniXNU IOAccelerator ABI does not match the selected collection')
    accelerator = members.pop()
    reader = load(Path(__file__).with_name('build-pong-macos-aes.py')).read_vtable
    symbols, slots = reader(accelerator.read_bytes(), '__ZTV14AGXAccelerator', 273)
    if not all(slots[:272]) or slots[-1] is not None or any(not (value>>63 and (value>>48)&7 == 1) for _,value in slots[:272]):
        raise SystemExit('Pong accelerator does not use the 272-slot macOS authenticated layout')
    addresses = {'__ZN13IOAcceleratorC2EPK11OSMetaClass':parent['protected_compatible_constructor_aliases'][0],
                 '__ZN13IOAcceleratorD2Ev':parent['nondeleting_destructor'],
                 '__ZN13IOAccelerator10gMetaClassE':parent['metaclass']}
    imports = {name for name, kind, _ in symbols if kind == 1 and ('13IOAccelerator' in name or '15IOAcceleratorES' in name)}
    if imports != addresses.keys():
        raise SystemExit(f'Unexpected original accelerator imports: {sorted(imports)}')
    calls, absolute = ['.text\n.p2align 2'], []
    slide = int(parent['collection_slide'], 16)
    for name, addr in addresses.items():
        data = name.endswith('gMetaClassE')
        label = name if data else name+'.original'
        absolute.extend((f'.globl {label}', f'.set {label}, {int(addr,16)+slide:#x}'))
        if not data:
            calls.extend((f'.globl {name}',f'{name}:',' bti c',f' b {label}'))
    for name, lines in (('accelerator-bindings', calls), ('accelerator-addresses', absolute)):
        asm = out/(name+'.S')
        asm.write_text('\n'.join(lines)+'\n')
        output = asm.with_suffix('.o')
        subprocess.run([recipes['.cpp']['arguments'][0],'-mkernel','-target',target.TRIPLE,'-c',asm,'-o',output],check=True)
        target.check_object(output.read_bytes(), name)
        members.append(output)
    late = out/'NativeAdrenoAccelerator.late.o'
    subprocess.run(['llvm-objcopy','--remove-section=__DATA,__mod_init_func',
                    '--globalize-symbol=__GLOBAL__sub_I_NativeAdrenoAccelerator.cpp',accelerator,late],check=True)
    archive = out/'libPongMacA730.a'
    temporary = archive.with_suffix('.next.a')
    temporary.unlink(missing_ok=True)
    subprocess.run(['xcrun','ar','rcs',temporary,*members,late],check=True)
    temporary.replace(archive)
    print(f'{len(paths)} Pong A730 source objects; 272 accelerator slots; 3 original bindings: {archive}')


if __name__ == '__main__':
    main()
