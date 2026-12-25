#!/usr/bin/env python3
"""Build the Pong xHCI provider against Sheng's macOS 26C5035r ABI fixture."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tomllib
import zlib

from importlib import import_module


SERVICE_OVERRIDES = (
    'void free() override;',
    'bool init(OSDictionary *properties=nullptr) override;',
    'IOReturn setProperties(OSObject *) override;',
    'bool didTerminate(IOService *,IOOptionBits,bool *) override;',
    'void systemWillShutdown(IOOptionBits) override;',
    'void registerService(IOOptionBits options=0) override;',
    'bool start(IOService *) override;',
    'void stop(IOService *) override;',
    'bool open(IOService *,IOOptionBits options=0,void *arg=nullptr) override;',
    'void close(IOService *,IOOptionBits options=0) override;',
    'bool handleOpen(IOService *,IOOptionBits,void *) override;',
    'void handleClose(IOService *,IOOptionBits) override;',
    'bool handleIsOpen(const IOService *) const override;',
    'bool terminate(IOOptionBits options=0) override;',
    'bool matchPropertyTable(OSDictionary *,SInt32 *) override;',
    'bool attach(IOService *) override;',
    'IOWorkLoop *getWorkLoop() const override;',
    'IOReturn message(UInt32,IOService *,void *arg=nullptr) override;',
    'void PMstop() override;',
    'IOReturn setPowerState(unsigned long,IOService *) override;',
    'unsigned long maxCapabilityForDomainState(IOPMPowerFlags) override;',
    'unsigned long initialPowerStateForDomainState(IOPMPowerFlags) override;',
    'IOReturn powerStateWillChangeTo(IOPMPowerFlags,unsigned long,IOService *) override;',
    'IOReturn powerStateDidChangeTo(IOPMPowerFlags,unsigned long,IOService *) override;',
)

BOARD_OVERRIDES = {
    188: '15registerServiceEj',
    190: '5startEP9IOService',
    191: '4stopEP9IOService',
    259: '13setPowerStateEmP9IOService',
    260: '27maxCapabilityForDomainStateEm',
    276: '16opaque276_105669EP11thread_call',
    360: '16opaque360_127335Ev',
    398: '12ringDoorbellEjj',
}

REGISTERED_THREAD_CALL = 276
INHERITED_POWER_REGISTRATION = 251
CREATE_PORTS = 360


def header(abi):
    size = abi['instance_size']
    lines = [
        '#pragma once',
        '#include <IOKit/IOService.h>',
        '#include <kern/thread_call.h>',
        'class IOInterruptEventSource;',
        '#define XHCI_REGISTERED_THREAD_CALL opaque276_105669',
    ]
    for slot, macro in abi['macros'].items():
        lines.append(f'#define {macro} {abi["methods"][slot]["name"]}')
    lines.extend((
        'class AppleUSBXHCI : public IOService {',
        '    OSDeclareAbstractStructors(AppleUSBXHCI)',
        f'    unsigned char nativePrivate[{size}-sizeof(IOService)];',
        'public:',
    ))
    lines.extend(f'    {declaration}' for declaration in SERVICE_OVERRIDES)
    for slot in range(abi['base_slots'], len(abi['slots'])):
        if slot == REGISTERED_THREAD_CALL:
            lines.append('    virtual void XHCI_REGISTERED_THREAD_CALL(thread_call_t);')
            continue
        method = abi['methods'][str(slot)]
        if slot == CREATE_PORTS:
            lines.extend((f'#define XHCI_CREATE_PORTS {method["name"]}',
                          '    virtual IOReturn XHCI_CREATE_PORTS();'))
            continue
        lines.append(f'    virtual {method["returns"]} {method["name"]}({method["parameters"]});')
    lines.extend(('};', f'static_assert(sizeof(AppleUSBXHCI) == {size});', ''))
    return '\n'.join(lines)


def original_bindings(raw, abi, read_vtable):
    slots = [(int(address, 16), int(pac, 16)) for address, pac in abi['slots']]
    symbols, entries = read_vtable(raw, '__ZTV11PongUsbXhci', len(slots) + 1)
    if not all(entries[:-1]) or entries[-1] is not None:
        raise ValueError(f'Pong xHCI must declare exactly {len(slots)} authenticated slots')
    slide = int(abi['collection_slide'], 16)
    kernel_text = range(*(int(address, 16) for address in abi['kernel_text']))
    pure = int(abi['pure_target'], 16)
    originals = {name: int(address, 16) + slide for name, address in abi['bindings'].items()}
    owned = {int(slot) for slot in abi['macros']}
    for index, ((name, word), (address, pac)) in enumerate(zip(entries, slots)):
        if not (word >> 63 and (word >> 48) & 7 == 1 and (word >> 32) & 0xffff == pac):
            raise ValueError(f'xHCI slot {index}, {name}: pointer authentication differs')
        if index in owned:
            if '11PongUsbXhci' not in name:
                raise ValueError(f'xHCI slot {index}, {name}: board override missing')
        elif index in BOARD_OVERRIDES:
            method = BOARD_OVERRIDES[index]
            if name != '__ZN11PongUsbXhci' + method or address in kernel_text or address == pure:
                raise ValueError(f'xHCI slot {index}, {name}: expected native service override')
            originals['__ZN12AppleUSBXHCI' + method] = address + slide
        elif index == INHERITED_POWER_REGISTRATION:
            if name != '__ZN11PongUsbXhci19registerPowerDriverEP9IOServiceP14IOPMPowerStatem' or address not in kernel_text:
                raise ValueError(f'xHCI slot {index}, {name}: expected inherited IOKit power registration')
        elif '12AppleUSBXHCI' in name:
            if address == pure or originals.setdefault(name, address + slide) != address + slide:
                raise ValueError(f'xHCI slot {index}, {name}: native target differs')
        elif '11PongUsbXhci' in name:
            if index not in (0, 1, 7):
                raise ValueError(f'xHCI slot {index}, {name}: unexpected board override')
        elif index >= abi['base_slots'] or (address not in kernel_text and index not in (0, 1, 7)):
            raise ValueError(f'xHCI slot {index}, {name}: native override missing')
    imports = {name for name, kind, _ in symbols if kind == 1 and '12AppleUSBXHCI' in name}
    if imports - originals.keys():
        raise ValueError(f'Unbound xHCI imports: {sorted(imports - originals.keys())}')
    return {name: originals[name] for name in sorted(imports)}


def prepare_firmware(source, output):
    limit = 40 * 1024**2
    if source.is_dir():
        metadata = (source / 'adsp.mdt').read_bytes()
        if len(metadata) < 52 or metadata[:6] != b'\x7fELF\x01\x01':
            raise ValueError('Expected the Pong 32-bit little-endian ADSP MDT')
        offset, = struct.unpack_from('<I', metadata, 28)
        width, count = struct.unpack_from('<HH', metadata, 42)
        if width != 32 or not 0 < count <= 64 or offset + width * count > len(metadata):
            raise ValueError('Invalid Pong ADSP program header table')
        pieces = []
        for index in range(count):
            _, start, _, _, size, _, _, _ = struct.unpack_from('<8I', metadata, offset + width * index)
            if not size:
                continue
            if start + size > limit:
                raise ValueError(f'ADSP segment {index} outside packed size limit')
            piece = metadata[:size] if index == 0 else (source / f'adsp.b{index:02d}').read_bytes()
            if len(piece) != size or (index == 0 and (start or size < offset + width * count)):
                raise ValueError(f'ADSP segment {index} does not match the MDT')
            pieces.append((start, piece))
        image = bytearray()
        for start, piece in sorted(pieces):
            if start < len(image):
                raise ValueError('Overlapping ADSP segments')
            image.extend(bytes(start - len(image)))
            image.extend(piece)
    else:
        if not source.is_file() or not 52 <= source.stat().st_size <= limit:
            raise ValueError('The signed Pong adsp.mbn is missing or outside the size limit')
        image = source.read_bytes()
    if len(image) < 52 or image[:6] != b'\x7fELF\x01\x01':
        raise ValueError('Invalid Pong ADSP firmware')
    pending = output.with_suffix('.next.z')
    pending.write_bytes(struct.pack('<4sI', b'PADZ', len(image)) + zlib.compress(image, 9))
    pending.replace(output)
    print(f'{output}: {len(image)} ADSP bytes, {output.stat().st_size} compressed bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).absolute().parents[1])
    parser.add_argument('--device', type=Path,
                        default=os.environ.get('UNIXNU_DEVICE') or Path(__file__).resolve().parents[1])
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--sheng', type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--boot-firmware', action='store_true')
    args = parser.parse_args()
    if not args.profile:
        parser.error('A macOS profile is required')
    tree, device = args.tree.resolve(), args.device.resolve()
    firmware = os.environ.get('PONG_ADSP_FIRMWARE')
    local = device / 'local.toml'
    if args.boot_firmware and not firmware and local.is_file():
        firmware = tomllib.loads(local.read_text()).get('pong_build', {}).get('adsp_firmware')
    if args.boot_firmware and not firmware:
        parser.error('Set PONG_ADSP_FIRMWARE to Pong’s signed adsp.mbn or its split firmware directory')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the 26C5035r arm64e macOS profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    load = import_module('build-pong-macos-display').load
    fixture = device / 'configs/usb-xhci-26C5035r.json'
    if not fixture.is_file():
        sheng = args.sheng or tree / 'refer/UniXNU-sheng'
        fixture = sheng / 'scripts/usb-xhci-26C5035r.json'
    abi = json.loads(fixture.read_text())
    if abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']:
        raise SystemExit('The Sheng xHCI fixture does not match the selected kernel collection')
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    target = load(tree / 'scripts/kernel_target.py')
    reader = import_module('build-pong-macos-aes').read_vtable
    record_path = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    record = json.loads(record_path.read_text().strip().rstrip(','))
    out = args.out.resolve() if args.out else tree / 'build/pong-macos-usb-host'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'OriginalPongUsbXhciABI.h').write_text(header(abi))
    source = device / 'drivers/PongUsb/PongUsbHost.cpp'
    native = out / 'PongUsbHost.o'
    command = helper.compile_command(record, source, native, ['-I', str(out)],
                                     ['-Wno-missing-designated-field-initializers'])
    if subprocess.run(command, cwd=record['directory']).returncode:
        raise SystemExit(f'Could not compile {source.name}')
    raw = native.read_bytes()
    target.check_object(raw, source.name)
    bindings = original_bindings(raw, abi, reader)

    calls, addresses = ['.text', '.p2align 2'], []
    for name, address in bindings.items():
        data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
        label = name if data else name + '.original'
        addresses.extend((f'.globl {label}', f'.set {label}, {address:#x}'))
        if not data:
            calls.extend((f'.globl {name}', f'{name}:', ' bti c', f' b {label}'))
    members = []
    for stem, lines in (('xhci-bindings', calls), ('xhci-addresses', addresses)):
        assembly, output = out / (stem + '.S'), out / (stem + '.o')
        assembly.write_text('\n'.join(lines) + '\n')
        subprocess.run([record['arguments'][0], '-mkernel', '-target', target.TRIPLE,
                        '-c', assembly, '-o', output], check=True)
        target.check_object(output.read_bytes(), assembly.name)
        members.append(output)
    late = out / 'PongUsbHost.late.o'
    initializer = '__GLOBAL__sub_I_PongUsbHost.cpp'
    subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                    f'--globalize-symbol={initializer}', native, late], check=True)
    names = subprocess.check_output(['llvm-nm', '--defined-only', '--extern-only', '-j', late], text=True)
    if initializer not in names.splitlines():
        raise SystemExit('Missing deferred xHCI initializer')
    archive, pending = out / 'libPongMacUsbHost.a', out / 'libPongMacUsbHost.next.a'
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, late, *members], check=True)
    pending.replace(archive)
    print(f'{archive}: {len(abi["slots"])} authenticated slots and {len(bindings)} original bindings')
    if args.boot_firmware:
        prepare_firmware(device / Path(firmware).expanduser(), out / 'PongUsbAdspFirmware.z')


if __name__ == '__main__':
    main()
