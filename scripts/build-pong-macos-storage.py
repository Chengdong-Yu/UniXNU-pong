#!/usr/bin/env python3
"""Build the arm64e Pong storage archive with Sheng's signed root handoff."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tomllib
import uuid


def module(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    assert spec and spec.loader
    selected = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(selected)
    return selected


def read_policies(root, profile, out):
    anchor = None
    headers = []
    for role in ('OS', 'SystemOS', 'App'):
        part = root / role
        header = (part / 'manifest.header.bin').read_bytes()
        key = (part / 'trusted-key.bin').read_bytes()
        proof = json.loads((part / 'verification.json').read_text())
        identity = uuid.UUID(profile['root'][role.lower() + '_volume_uuid'])
        digest = profile['root'][role.lower() + '_image_sha256']
        if (len(header) != 544 or len(key) != 395 or header[40:56] != identity.bytes or
                header[56:88].hex() != digest or (anchor is not None and key != anchor) or
                proof.get('image_sha256') != digest or proof.get('volume_uuid') != str(identity).upper() or
                proof.get('real_c_signature_and_block_verification') is not True or
                proof.get('original_image_modified') is not False or
                proof.get('trusted_key_sha256') != hashlib.sha256(key).hexdigest()):
            raise SystemExit(f'{role}: signed root policy does not match the verified stock window')
        anchor = key
        headers.append(header)
    offset = 32 + 16 * len(headers)
    entries = bytearray()
    for header in headers:
        entries += struct.pack('<QQ', offset, len(header))
        offset += len(header)
    bundle = struct.pack('<8sQQQ', b'VROOTB01', 1, len(headers), offset) + entries + b''.join(headers)
    (out / 'root-policies.bin').write_bytes(bundle)
    key_source = out / 'RootAnchor.c'
    assert anchor is not None
    key_source.write_text('#include <stdint.h>\nconst uint8_t verified_root_key[395] = {' +
                          ','.join(map(str, anchor)) + '};\n')
    return key_source


def build_parent(storage, out):
    # Same deferred source parent as UniXNU's Sheng builder. The original family
    # still matches against its own published metaclass.
    source = (storage / 'IOBlockStorageDevice.cpp').read_text()
    marker = 'OSDefineMetaClassAndAbstractStructors(IOBlockStorageDevice,IOService)'
    if source.count(marker) != 1:
        raise SystemExit('Pinned IOBlockStorageDevice registration changed')
    parent = out / 'IOBlockStorageDevice.cpp'
    parent.write_text(source.replace(marker, '''
extern "C" const OSMetaClass *native_source_storage_parent(void);
OSDefineMetaClassWithInit(IOBlockStorageDevice, IOService, )
IOBlockStorageDevice::MetaClass::MetaClass()
    : OSMetaClass("UniXNUBlockStorageDevice", native_source_storage_parent(), sizeof(IOBlockStorageDevice)) {}
OSDefineAbstractStructors(IOBlockStorageDevice, IOService)
OSDefineOperatorMethods(IOBlockStorageDevice)
'''))
    return parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path, default=os.environ.get('UNIXNU_DEVICE'))
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--policies', type=Path)
    parser.add_argument('--isc-seed', type=Path, default=os.environ.get('PONG_MACOS_ISC_SEED'))
    parser.add_argument('--setup-fixture', type=Path, default=os.environ.get('PONG_MACOS_SETUP_FIXTURE'))
    parser.add_argument('--objects-only', action='store_true', help='compile without emitting a deployable archive or root policy')
    args = parser.parse_args()
    if os.environ.get('XNU_SOURCE_STORAGE') != '1' and not args.objects_only:
        return
    if not args.device or not args.profile:
        parser.error('Select the Pong device and macOS profile')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        parser.error('Use the macOS 27.3 arm64e profile')
    os.environ['UNIXNU_XNU_ARCH'] = profile['os']['arch']
    os.environ['UNIXNU_IOS_VERSION'] = profile['os']['ios_version']
    tree, device = args.tree.resolve(), args.device.resolve()
    out = tree / 'build/pong-source-storage'
    out.mkdir(parents=True, exist_ok=True)
    if not args.objects_only:
        receipt = args.policies or tree / 'build/verified-root-26C5035r'
        key_source = read_policies(receipt, profile, out)
    core = (tree / 'package').resolve().parent
    helper = module(tree / 'scripts/build-sheng-source-drivers.py')
    target = module(tree / 'scripts/kernel_target.py')
    storage = tree / 'refer/IOStorageFamily'
    storage_pin = next(entry['commit'] for entry in profile['source'] if entry['name'] == 'IOStorageFamily')
    module(tree / 'scripts/prepare-storage-headers.py').prepare(storage, storage_pin, out / 'headers')
    base = build_parent(storage, out)
    macos = out / 'macos-target.h'
    macos.write_text('#include <TargetConditionals.h>\n#undef TARGET_OS_OSX\n#define TARGET_OS_OSX 1\n')
    verified = tree / 'kits/VerifiedRoot' if (tree / 'kits/VerifiedRoot').is_dir() else core / 'kits/VerifiedRoot'
    transport = device / 'drivers/NativeUfs'
    resources = device / 'drivers/PongPower/PongPlatformResources.cpp'
    package = device / 'package'
    ramblock = tree / 'drivers/RamBlock'
    ramblock_source = out / 'NativeRamBlock.cpp'
    for name in ('NativeRamBlock.cpp', 'PersistOverlay.h', 'DirectDisk.h'):
        (out / name).write_bytes((ramblock / name).read_bytes())
    for patch in ('ramblock-pong-volatile-data.patch', 'ramblock-pong-require-persistent.patch'):
        subprocess.run(['git', 'apply', '--recount', str(device / 'migration/macos27' / patch)],
                       cwd=out, check=True)
    sources = [base, transport / 'NativeUfs.cpp', transport / 'PongUfsTransport.cpp',
               resources, ramblock_source, package / 'PongSourceStorage.cpp',
               device / 'kits/PongPlatform24/watchdog/PongWatchdog.cpp',
               package / 'SourceRootBinding.cpp', package / 'SourceRootPolicies.cpp',
               package / 'PongMacLaunchdPolicy.c',
               verified / 'src/verified_root.c', verified / 'adapters/xnu_crypto.c']
    if args.setup_fixture:
        if args.setup_fixture.name != 'PongMacSetupFixture.h' or not args.setup_fixture.is_file():
            parser.error('Select a generated PongMacSetupFixture.h')
        sources.append(package / 'PongMacSetupAccount.c')
    if not args.objects_only:
        sources.append(key_source)
    flags = ['-include', str(macos), '-DPONG_MACOS_STORAGE=1', '-DNATIVE_VERIFIED_POLICY_HANDOFF=1',
             '-Wno-missing-designated-field-initializers',
             '-O3', '-DXNU_PONG_UFS_DATA=0', '-DXNU_PONG_EARLY_TRACE=0']
    for role in ('os', 'systemos', 'app'):
        identity = str(uuid.UUID(profile['root'][role + '_volume_uuid'])).upper()
        flags.append(f'-DPONG_UFS_{role.upper()}_UUID="{identity}"')
    includes = ['-I', str(out / 'headers/include'), '-I', str(verified / 'include'),
                '-I', str(tree / 'drivers/VirtioMmioBlock' if (tree / 'drivers/VirtioMmioBlock').is_dir() else core / 'drivers/VirtioMmioBlock'), '-I', str(tree / '.cache/xnu-work/osfmk'),
                '-I', str(package), '-I', str(ramblock)]
    late = {'IOBlockStorageDevice.cpp', 'NativeUfs.cpp', 'PongUfsTransport.cpp', 'NativeRamBlock.cpp', 'PongWatchdog.cpp'}
    if args.isc_seed:
        firmware_tools = module(tree / 'drivers/DarwinBoot/Test/packed_ramdisk.py' if (tree / 'drivers/DarwinBoot/Test/packed_ramdisk.py').is_file() else core / 'drivers/DarwinBoot/Test/packed_ramdisk.py')
        seed = args.isc_seed.read_bytes()
        logical, _ = firmware_tools.regions(seed)
        if logical != (2 << 30) + (2 << 20) or len(seed) > 8 << 20:
            parser.error('iSC seed must be a packed 2 GiB GPT/APFS disk within the 8 MiB input limit')
        seed_source = out / 'PongIscSeed.c'
        with seed_source.open('w') as stream:
            stream.write('#include <stdint.h>\nconst uint8_t pong_isc_seed[] = {\n')
            for offset in range(0, len(seed), 24):
                stream.write('    ' + ', '.join(str(value) for value in seed[offset:offset + 24]) + ',\n')
            stream.write('};\nconst uint32_t pong_isc_seed_size = sizeof(pong_isc_seed);\n')
        sources.extend((package / 'PongIscDisk.cpp', seed_source))
        late.add('PongIscDisk.cpp')
        flags.append('-DPONG_MACOS_ISC=1')
    obj = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    cpp = json.loads((obj / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(','))
    c = json.loads((obj / 'osfmk/DEVELOPMENT/startup.o.json').read_text().strip().rstrip(','))
    objects = []
    for source in sources:
        output = out / (source.stem + '.o')
        record = c if source.suffix == '.c' else cpp
        source_includes = includes
        if source.name == 'PongMacLaunchdPolicy.c':
            record = json.loads((obj / 'bsd/DEVELOPMENT/kern_exec.o.json').read_text().strip().rstrip(','))
        elif source.name == 'PongMacSetupAccount.c':
            record = json.loads((obj / 'bsd/DEVELOPMENT/kern_exec.o.json').read_text().strip().rstrip(','))
            source_includes = [*includes, '-I', str(args.setup_fixture.resolve().parent)]
        command = helper.compile_command(record, source, output, source_includes, flags)
        if source == base:
            command.append('-Wno-error')
        (out / (source.stem + '.command.json')).write_text(json.dumps(command, indent=2) + '\n')
        result = subprocess.run(command, cwd=record['directory'], text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (out / (source.stem + '.log')).write_text(result.stdout)
        if result.returncode:
            raise SystemExit(result.stdout[-6000:])
        target.check_object(output.read_bytes(), source.name)
        if source.name in late:
            deferred = output.with_suffix('.late.o')
            subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                            f'--globalize-symbol=__GLOBAL__sub_I_{source.name}', output, deferred], check=True)
            output = deferred
        objects.append(output)
        print('Compiled', source.name, flush=True)
    if args.objects_only:
        return
    archive = out / 'libPongSourceStorage.a'
    pending = out / 'libPongSourceStorage.next.a'
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *objects], check=True)
    pending.replace(archive)
    print(archive, flush=True)


if __name__ == '__main__':
    main()
