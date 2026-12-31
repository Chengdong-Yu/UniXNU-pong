#!/usr/bin/env python3
"""Build UniXNU AppleKeyStoreState with Pong's software keybag probe and auth telemetry sysctls."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import tomllib


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--device', type=Path,
                        default=os.environ.get('UNIXNU_DEVICE') or Path(__file__).resolve().parents[1])
    parser.add_argument('--profile', type=Path, default=os.environ.get('UNIXNU_OS_PROFILE'))
    parser.add_argument('--source', type=Path)
    args = parser.parse_args()
    tree = args.tree.resolve()
    device = Path(args.device).resolve()
    source = (args.source or tree / 'drivers/AppleKeyStoreState').resolve()
    if not args.profile:
        parser.error('A macOS profile is required')
    profile = tomllib.loads(args.profile.read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != (
            '26C5035r', 'macosx', 'arm64e'):
        parser.error('Select the 26C5035r arm64e macOS profile')
    os.environ['UNIXNU_XNU_ARCH'] = profile['os']['arch']
    os.environ['UNIXNU_IOS_VERSION'] = profile['os']['ios_version']

    helper_spec = importlib.util.spec_from_file_location(
        'source_driver', tree / 'scripts/build-sheng-source-drivers.py')
    helper = importlib.util.module_from_spec(helper_spec)
    helper_spec.loader.exec_module(helper)
    target = helper.load_helper('kernel_target', tree / 'scripts/kernel_target.py')

    cpp_recipe = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    c_recipe = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/bsd/DEVELOPMENT/kern_sysctl.o.json'
    cpp_record = json.loads(cpp_recipe.read_text().strip().rstrip(','))
    c_record = json.loads(c_recipe.read_text().strip().rstrip(','))

    out = tree / 'build/pong-keystore'
    out.mkdir(parents=True, exist_ok=True)
    includes = ['-I', str(source), '-I', str(device / 'package')]
    extra = ['-O2']

    events_src = source / 'NativeKeyStoreEvents.cpp'
    events_obj = out / 'NativeKeyStoreEvents.o'
    events_late = out / 'NativeKeyStoreEvents.late.o'
    cmd = helper.compile_command(cpp_record, events_src, events_obj, includes, extra)
    subprocess.run(cmd, cwd=cpp_record['directory'], check=True)
    target.check_object(events_obj.read_bytes(), events_src.name)
    subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                    '--globalize-symbol=__GLOBAL__sub_I_NativeKeyStoreEvents.cpp',
                    events_obj, events_late], check=True)
    syms = subprocess.check_output(['llvm-nm', '--extern-only', '--defined-only', '-j', events_late], text=True)
    if '__GLOBAL__sub_I_NativeKeyStoreEvents.cpp' not in syms.splitlines():
        raise SystemExit('NativeKeyStoreEvents deferred constructor is not an external symbol')

    probe_src = device / 'package/PongKeyStoreProbe.cpp'
    probe_obj = out / 'PongKeyStoreProbe.o'
    cmd = helper.compile_command(cpp_record, probe_src, probe_obj, includes, extra)
    subprocess.run(cmd, cwd=cpp_record['directory'], check=True)
    target.check_object(probe_obj.read_bytes(), probe_src.name)

    fp_src = device / 'package/PongFairPlayIdentity.cpp'
    fp_obj = out / 'PongFairPlayIdentity.o'
    cmd = helper.compile_command(cpp_record, fp_src, fp_obj, includes, extra)
    subprocess.run(cmd, cwd=cpp_record['directory'], check=True)
    target.check_object(fp_obj.read_bytes(), fp_src.name)

    diag_src = device / 'package/PongAuthDiag.c'
    diag_obj = out / 'PongAuthDiag.o'
    cmd = helper.compile_command(c_record, diag_src, diag_obj, includes, extra)
    subprocess.run(cmd, cwd=c_record['directory'], check=True)
    target.check_object(diag_obj.read_bytes(), diag_src.name)

    pager_src = device / 'package/FairPlayPager.c'
    pager_obj = out / 'FairPlayPager.o'
    cmd = helper.compile_command(c_record, pager_src, pager_obj, includes, extra + ['-Wno-unused-function'])
    subprocess.run(cmd, cwd=c_record['directory'], check=True)
    target.check_object(pager_obj.read_bytes(), pager_src.name)

    members = [events_late, probe_obj, fp_obj, diag_obj, pager_obj]
    subtype = struct.unpack_from('<I', cpp_recipe.with_suffix('').read_bytes(), 8)[0]
    if any(struct.unpack_from('<I', m.read_bytes(), 8)[0] != subtype for m in members):
        raise SystemExit('KeyStore archive members disagree with the XNU kernel Mach-O subtype')

    archive = out / 'libPongKeyStore.a'
    pending = out / 'libPongKeyStore.next.a'
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', pending, *members], check=True)
    pending.replace(archive)
    print(f'{archive}: AppleKeyStoreState + PongKeyStoreProbe + PongFairPlayIdentity + PongAuthDiag + FairPlayPager built cleanly')


if __name__ == '__main__':
    main()
