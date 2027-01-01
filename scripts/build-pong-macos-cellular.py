#!/usr/bin/env python3
"""Build generic CellularEthernet + PongBaseband (CommCenter-free) and cellulard for macOS 27.3."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tomllib


def load(path: Path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def validate_vtables(raw: bytes, abi: dict, legacy: dict, read_vtable):
    family = tuple(f'{len(name)}{name}' for name in (
        'IONetworkController', 'IOEthernetController', 'IONetworkMedium',
        'IONetworkInterface', 'IOEthernetInterface', 'IOOutputQueue'))
    slide = int(legacy['collection_slide'], 16)
    pure = int(abi['pure_target'], 16)
    bindings = {name: int(address, 16) + slide for name, address in abi['bindings'].items()}
    used = set()
    for name, base, field in (
        ('CellularEthernet', 'IOEthernetController', 'slots'),
        ('CellularEthernetInterface', 'IOEthernetInterface', 'interface_slots'),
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


def resolve_cellular_dir(tree: Path, device: Path) -> Path:
    """Prefer flat CoW mount under tree/drivers/ethernet-celluar-common (or legacy EthernetCellular), else device/cellular."""
    candidates = (
        tree / 'drivers/ethernet-celluar-common',
        tree / 'drivers/EthernetCellular',
        device / 'cellular',
    )
    for candidate in candidates:
        if (candidate / 'kernel/CellularMacEthernet.cpp').is_file():
            return candidate
    raise SystemExit(
        'Missing ethernet-celluar-common sources; checked '
        + ', '.join(str(c) for c in candidates)
    )


def main():
    if os.environ.get('XNU_PONG_CELLULAR', '1') == '0':
        print('ethernet-celluar-common disabled (XNU_PONG_CELLULAR=0)')
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path, default=os.environ.get('UNIXNU_DEVICE'))
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--sheng', type=Path)
    parser.add_argument('--baseband-shared', type=Path)
    parser.add_argument('--networking-headers', type=Path)
    parser.add_argument('--sdk', type=Path)
    parser.add_argument('--out', type=Path)
    parser.add_argument('--emit-bindings', action='store_true',
                        help='Emit standalone IONetworkingFamily bindings (omit when linked with libPongMacNetwork.a)')
    parser.add_argument('--skip-userland', action='store_true')
    args = parser.parse_args()
    if not args.profile or not args.device:
        parser.error('--profile (or UNIXNU_OS_PROFILE) and --device (or UNIXNU_DEVICE) are required')

    tree, device = args.tree.resolve(), args.device.resolve()
    cellular_dir = resolve_cellular_dir(tree, device)
    cellular_kernel = cellular_dir / 'kernel'
    cellular_daemon = cellular_dir / 'daemon'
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
    if (abi['kernelcache_sha256'] != legacy['kernelcache_sha256'] or
            abi['kernelcache_sha256'] != profile['kernel']['prelink']['kernelcache_sha256']):
        raise SystemExit('Sheng networking ABI does not match the selected kernel collection')

    headers = args.networking_headers.resolve() if args.networking_headers else input_path('networking_source')
    if not (headers / 'IOEthernetController.h').is_file():
        parser.error(f'Missing IONetworkingFamily headers at {headers}')

    bb_shared = args.baseband_shared.resolve() if args.baseband_shared else None
    if bb_shared is None:
        for candidate in (
            tree / 'drivers/QcomBaseband/baseband',
            device.parent / 'UniXNU/drivers/QcomBaseband/baseband',
        ):
            if (candidate / 'coachz_bb_data.h').is_file():
                bb_shared = candidate
                break
    if bb_shared is None or not (bb_shared / 'coachz_bb_data.h').is_file():
        parser.error('Missing coachz_bb_data.h; pass --baseband-shared <dir>')

    out = args.out.resolve() if args.out else tree / 'build/pong-macos-cellular'
    out.mkdir(parents=True, exist_ok=True)
    includes = out / 'include/IOKit'
    includes.mkdir(parents=True, exist_ok=True)
    network = includes / 'network'
    if network.is_symlink() and network.resolve() != headers:
        network.unlink()
    if not network.exists():
        network.symlink_to(headers, target_is_directory=True)

    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    target = load(tree / 'scripts/kernel_target.py')
    reader = load(tools / 'build-pong-macos-aes.py').read_vtable
    objects = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    records = {
        '.c': json.loads((objects / 'osfmk/DEVELOPMENT/startup.o.json').read_text().strip().rstrip(',')),
        '.cpp': json.loads((objects / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(',')),
    }
    macsdk = args.sdk.resolve() if args.sdk else Path(
        subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip())
    sdk_headers = macsdk / 'System/Library/Frameworks/Kernel.framework/Headers'
    clang = records['.cpp']['arguments'][0]

    common_inc = [
        '-I', str(out / 'include'),
        '-I', str(cellular_kernel),
        '-I', str(device / 'drivers/PongBaseband'),
        '-I', str(device / 'drivers/PongPower'),
        '-I', str(device / 'drivers/NativeUfs'),
        '-I', str(sheng / 'package'),
        '-I', str(bb_shared),
        '-I', str(tree / '.cache/xnu-work/osfmk'),
    ]
    defines = [
        '-DPONG_MODEM_NO_COMMCENTER=1',
        f'-DCELLULAR_ETHERNET_CONTROLLER_SIZE={abi["instance_size"]}',
        f'-DCELLULAR_ETHERNET_INTERFACE_SIZE={abi["interface_instance_size"]}',
        '-Wno-deprecated-anon-enum-enum-conversion',
        '-Wno-missing-designated-field-initializers',
        '-Wno-unused-function',
        '-Wno-unused-variable',
        '-Wno-unused-const-variable',
        '-idirafter', str(sdk_headers),
    ]

    sources = [
        cellular_kernel / 'CellularEthShim.c',
        cellular_kernel / 'CellularQmi.c',
        cellular_kernel / 'CellularMacEthernet.cpp',
        sheng / 'package/QcomQrtr.c',
        device / 'drivers/PongBaseband/PongModemQrtr.cpp',
        device / 'drivers/PongBaseband/PongModemControl.cpp',
        device / 'drivers/PongBaseband/PongModemRuntime.cpp',
        device / 'drivers/PongBaseband/PongModemBoard.cpp',
    ]

    objcopy = str(Path(clang).parent / 'llvm-objcopy')
    if not Path(objcopy).is_file():
        objcopy = 'llvm-objcopy'
    members = []
    for source in sources:
        obj = out / (source.stem + '.o')
        record = records[source.suffix]
        extra = list(defines)
        if source.parent.name == 'PongBaseband':
            extra.append('-Wno-missing-field-initializers')
        if source.name == 'PongModemRuntime.cpp':
            extra.append('-Wno-unused-but-set-variable')
        command = helper.compile_command(record, source, obj, common_inc, extra)
        subprocess.run(command, cwd=record['directory'], check=True)
        target.check_object(obj.read_bytes(), source.name)
        if source.name == 'CellularMacEthernet.cpp':
            late = obj.with_suffix('.late.o')
            subprocess.run([objcopy, '--remove-section=__DATA,__mod_init_func',
                            f'--globalize-symbol=__GLOBAL__sub_I_{source.name}', obj, late], check=True)
            obj = late
        members.append(obj)

    bindings = validate_vtables((out / 'CellularMacEthernet.o').read_bytes(), abi, legacy, reader)
    print(f'Vtable check OK: CellularEthernet + CellularEthernetInterface ({len(bindings)} bindings)')

    # Emit any IONetworkingFamily base-class bindings not already provided by libPongMacNetwork.a
    existing_bindings = set()
    if not args.emit_bindings:
        net_addr = tree / 'build/pong-macos-network/network-addresses.S'
        if net_addr.is_file():
            for line in net_addr.read_text().splitlines():
                if line.startswith('.globl '):
                    sym = line[len('.globl '):].strip()
                    if sym.endswith('.original'):
                        sym = sym[:-len('.original')]
                    existing_bindings.add(sym)
    emit_map = bindings if args.emit_bindings else {k: v for k, v in bindings.items() if k not in existing_bindings}
    if emit_map:
        print(f'Emitting {len(emit_map)} delta IONetworkingFamily bindings: {sorted(emit_map)}')
        calls, addresses = ['.text', '.p2align 2'], []
        for name, address in emit_map.items():
            data = name.endswith('10gMetaClassE') or name.startswith('__ZTV')
            label = name if data else name + '.original'
            addresses.extend((f'.globl {label}', f'.set {label}, {address:#x}'))
            if not data:
                calls.extend((f'.globl {name}', f'{name}:', ' bti c', f' b {label}'))
        for stem, lines in (('cellular-net-bindings', calls), ('cellular-net-addresses', addresses)):
            assembly = out / (stem + '.S')
            assembly.write_text('\n'.join(lines) + '\n')
            obj = assembly.with_suffix('.o')
            subprocess.run([clang, '-mkernel', '-target', target.TRIPLE, '-c', assembly, '-o', obj], check=True)
            target.check_object(obj.read_bytes(), assembly.name)
            members.append(obj)

    archive = out / 'libPongMacCellular.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'{archive}: {len(members)} members built')

    if not args.skip_userland:
        user_sdk = args.sdk.resolve() if args.sdk else macsdk
        if not (user_sdk / 'System/Library/Frameworks/Foundation.framework/Headers/Foundation.h').is_file():
            for root in (device.parent, *tree.parents):
                matches = sorted(root.glob('toolchain/apple-clt-*/Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk'))
                found = next((m for m in matches if (m / 'System/Library/Frameworks/Foundation.framework/Headers/Foundation.h').is_file()), None)
                if found:
                    user_sdk = found
                    break
        user_bin = out / 'cellulard'
        ld_candidates = [
            Path(clang).parent / 'ld64.lld',
            tree.parents[3] / 'toolchain/userland-cctools/usr/bin/ld',
            tree.parents[3] / 'toolchain/cctools-prefix/usr/bin/ld',
        ]
        # Walk up from device/tree to find toolchain/userland-cctools/usr/bin/ld safely
        for root in (device.parent, *tree.parents):
            cand = root / 'toolchain/userland-cctools/usr/bin/ld'
            if cand.is_file():
                ld_candidates.insert(0, cand)
                break
        ld_flags = []
        for cand in ld_candidates:
            if cand.is_file():
                ld_flags = [f'--ld-path={cand}']
                break
        cmd = [
            clang, '-target', 'arm64e-apple-macos26.0',
            '-isysroot', str(user_sdk),
            '-O2', '-Wall', '-Wextra', '-fobjc-arc',
            *ld_flags,
            '-I', str(cellular_kernel),
            str(cellular_daemon / 'cellulard.mm'),
            str(cellular_kernel / 'CellularQmi.c'),
            '-framework', 'Foundation',
            '-framework', 'IOKit',
            '-framework', 'SystemConfiguration',
            '-lc++',
            '-o', str(user_bin),
        ]
        subprocess.run(cmd, check=True)
        print(f'{user_bin}: built arm64e macOS daemon')


if __name__ == '__main__':
    main()
