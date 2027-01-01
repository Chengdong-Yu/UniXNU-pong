#!/usr/bin/env python3
"""Build the original macOS networking subclasses and the Pong QCA6490 transport."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tomllib
import zlib

def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def original_bindings(raw, abi, legacy, read_vtable):
    family = tuple(f'{len(name)}{name}' for name in (
        'IONetworkController', 'IOEthernetController', 'IONetworkMedium',
        'IONetworkInterface', 'IOEthernetInterface', 'IOOutputQueue'))
    slide = int(legacy['collection_slide'], 16)
    pure = int(abi['pure_target'], 16)
    bindings = {name: int(address, 16) + slide for name, address in abi['bindings'].items()}
    used = set()
    for name, base, field in (
        ('PongMacEthernet', 'IOEthernetController', 'slots'),
        ('PongMacWifiInterface', 'IOEthernetInterface', 'interface_slots'),
    ):
        prefix = f'{len(name)}{name}'
        owned = ('__ZN' + prefix, '__ZNK' + prefix)
        slots = [(int(address, 16), int(diversity, 16)) for address, diversity in abi[field]]
        symbols, entries = read_vtable(raw, '__ZTV' + prefix, len(slots) + 1)
        if not all(entries[:-1]) or entries[-1] is not None:
            raise ValueError(f'{name}: expected exactly {len(slots)} authenticated slots')
        used.update(symbol for symbol, kind, _ in symbols if kind == 1 and any(part in symbol for part in family))
        overrides = {}
        for index, ((symbol, word), (address, diversity)) in enumerate(zip(entries, slots)):
            if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == diversity):
                raise ValueError(f'{name} slot {index} ({symbol}): unexpected pointer authentication')
            member = next((symbol[len(part):] for part in owned if symbol.startswith(part)), None)
            if member:
                overrides[member] = address
            elif any(part in symbol for part in family):
                if address == pure or bindings.setdefault(symbol, address + slide) != address + slide:
                    raise ValueError(f'{name} slot {index} ({symbol}): unexpected original entry')
                used.add(symbol)
            elif address == pure or index >= legacy['base_slots']:
                raise ValueError(f'{name} slot {index} ({symbol}): unexpected kernel entry')
        base_prefix = f'{len(base)}{base}'
        for symbol in used - bindings.keys():
            member = next((symbol[len(part):] for part in ('__ZN' + base_prefix, '__ZNK' + base_prefix)
                           if symbol.startswith(part)), None)
            if member in overrides and overrides[member] != pure:
                bindings[symbol] = overrides[member] + slide
    missing = used - bindings.keys()
    if missing:
        raise ValueError(f'Unbound original networking imports: {sorted(missing)}')
    return {name: bindings[name] for name in sorted(used)}


def place_radio_constants(raw, move_const=True):
    data = bytearray(raw)
    offset = 32
    moved = set()
    sections = {b'__cstring': b'__wifi_strings'}
    if move_const:
        sections[b'__const'] = b'__wifi_const'
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        command, length = struct.unpack_from('<II', data, offset)
        if command == 0x19:
            count, = struct.unpack_from('<I', data, offset + 64)
            for index in range(count):
                section = offset + 72 + 80 * index
                name, segment = struct.unpack_from('<16s16s', data, section)
                key = name.rstrip(b'\0')
                if segment.rstrip(b'\0') != b'__TEXT' or key not in sections:
                    continue
                flags, = struct.unpack_from('<I', data, section + 64)
                expected_flags = 2 if key == b'__cstring' else 0
                if flags != expected_flags or key in moved:
                    raise ValueError(f'Unexpected ath11k constant section {key!r}')
                struct.pack_into('<16s16s', data, section, sections[key], b'__DATA_CONST')
                moved.add(key)
        offset += length
    if moved != sections.keys():
        raise ValueError('Missing ath11k constant sections')
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path, default=os.environ.get('UNIXNU_DEVICE'))
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--sheng', type=Path)
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    if not args.profile or not args.device:
        parser.error('A macOS profile and Pong checkout are required')
    tree, device = args.tree.resolve(), args.device.resolve()
    tools = device / 'scripts'
    sys.path.insert(0, str(tools))
    from pong_native_inputs import input_path

    profile = tomllib.loads(args.profile.read_text())
    build = profile['ipsw']['build']
    if (build, profile['os']['target'], profile['os']['arch']) != ('26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the macOS 27.3 26C5035r arm64e profile')

    sheng = args.sheng.resolve() if args.sheng else tree / 'refer/UniXNU-sheng'
    abi = json.loads((sheng / f'scripts/net-ether-{build}.json').read_text())
    legacy = json.loads((sheng / f'scripts/legacy-display-{build}.json').read_text())
    if abi['kernelcache_sha256'] != legacy['kernelcache_sha256'] or abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('Sheng networking ABI does not match the selected kernel collection')

    headers = input_path('networking_source')
    shared = input_path('wifi_shared')
    if not (headers / 'IOEthernetController.h').is_file():
        parser.error('Prepare the pinned IONetworkingFamily public headers')
    out = args.out.resolve() if args.out else tree / 'build/pong-macos-network'
    includes = out / 'include/IOKit'
    includes.mkdir(parents=True, exist_ok=True)
    network = includes / 'network'
    if network.is_symlink() and network.resolve() != headers:
        network.unlink()
    if not network.exists():
        network.symlink_to(headers, target_is_directory=True)
    abi_src = (shared / 'include/nw_abi.h').read_text()
    if abi_src.count('uint8_t ie[384];') != 1:
        raise RuntimeError('nw_abi.h ie buffer differs')
    (out / 'include/nw_abi.h').write_text(abi_src.replace('uint8_t ie[384];', 'uint8_t ie[2048];'))

    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    target = load(tree / 'scripts/kernel_target.py')
    reader = load(tools / 'build-pong-macos-aes.py').read_vtable
    pack, firmware_count = load(tools / 'build-pong-wifi-native.py').prepare_inputs(
        out, input_path('wifi_firmware'))
    firmware = out / 'PongWifiFirmware.z'
    raw_firmware = pack.read_bytes()
    firmware.write_bytes(struct.pack('<4sI', b'PWFZ', len(raw_firmware)) + zlib.compress(raw_firmware, 9))
    record_path = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    record = json.loads(record_path.read_text().strip().rstrip(','))
    macsdk = Path(subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip())
    sdk_headers = macsdk / 'System/Library/Frameworks/Kernel.framework/Headers'
    clang = record['arguments'][0]
    flags = ['-I', str(out / 'include'), '-I', str(out), '-I', str(shared / 'include'),
             '-I', str(sheng / 'package'), '-I', str(device / 'drivers/PongPower'),
             '-I', str(device / 'drivers/NativeUfs'), '-I', str(tree / '.cache/xnu-work/osfmk')]
    defines = ['-DPONG_WIFI_MACOS=1', '-DPONG_WIFI_EXTERNAL_FIRMWARE=0',
               f'-DPONG_ETHERNET_CONTROLLER_SIZE={abi["instance_size"]}',
               f'-DPONG_ETHERNET_INTERFACE_SIZE={abi["interface_instance_size"]}',
               '-Wno-deprecated-anon-enum-enum-conversion',
               '-Wno-missing-designated-field-initializers', '-idirafter', str(sdk_headers)]
    members = []
    for stem in ('PongMacEthernet', 'PongWifiNet', 'PongWifiPlatform', 'PongMacWifiFirmware'):
        source = device / 'drivers/PongWifi' / (stem + '.cpp')
        obj = out / (stem + '.o')
        warnings = ['-Wno-unused-but-set-variable'] if stem == 'PongWifiNet' else []
        command = helper.compile_command(record, source, obj, flags, defines + warnings)
        subprocess.run(command, cwd=record['directory'], check=True)
        target.check_object(obj.read_bytes(), source.name)
        obj.write_bytes(place_radio_constants(obj.read_bytes(), move_const=False))
        if stem in ('PongMacEthernet', 'PongWifiNet'):
            late = obj.with_suffix('.late.o')
            subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                            f'--globalize-symbol=__GLOBAL__sub_I_{source.name}', obj, late], check=True)
            obj = late
        members.append(obj)

    bindings = original_bindings((out / 'PongMacEthernet.o').read_bytes(), abi, legacy, reader)
    calls, addresses = ['.text', '.p2align 2'], []
    for name, address in bindings.items():
        data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
        label = name if data else name + '.original'
        addresses.extend((f'.globl {label}', f'.set {label}, {address:#x}'))
        if not data:
            calls.extend((f'.globl {name}', f'{name}:', ' bti c', f' b {label}'))
    for stem, lines in (('network-bindings', calls), ('network-addresses', addresses)):
        assembly = out / (stem + '.S')
        assembly.write_text('\n'.join(lines) + '\n')
        obj = assembly.with_suffix('.o')
        subprocess.run([clang, '-mkernel', '-target', target.TRIPLE, '-c', assembly, '-o', obj], check=True)
        target.check_object(obj.read_bytes(), assembly.name)
        members.append(obj)

    backend = out / 'ath11k'
    subprocess.run([sys.executable, tools / 'build-pong-ath11k.py', '--macos-profile', args.profile.resolve(),
                    '--output-dir', backend], check=True)
    backend_object = backend / 'PongAth11k-linked.o'
    target.check_object(backend_object.read_bytes(), backend_object.name)
    placed = out / 'PongAth11kMac.o'
    placed.write_bytes(place_radio_constants(backend_object.read_bytes()))
    members.append(placed)

    archive = out / 'libPongMacNetwork.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'{archive}: {len(bindings)} original bindings, {firmware_count} Pong firmware files '
          f'in {firmware.stat().st_size} compressed boot bytes')


if __name__ == '__main__':
    main()
