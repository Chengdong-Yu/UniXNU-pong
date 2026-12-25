#!/usr/bin/env python3
"""Build the cumulative Pong Metal implementation for native22G100 arm64e.

The PAC callback boundary follows UniXNU's arm64e implementation, with iOS18
deployment and the measured22G100 object layout. No arm64 Rust archive is reused.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from pong_native_inputs import build_env

ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--translator', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    p.add_argument('--unixnu', required=True, type=Path)
    p.add_argument('--mesa', required=True, type=Path)
    p.add_argument('--layout', required=True, type=Path)
    p.add_argument('--rust-only', action='store_true')
    a = p.parse_args()
    layout = json.loads(a.layout.read_text())
    if layout.get('system') != 'iOS18.6.2/22G100' or layout['device']['instance_size'] != 600:
        raise RuntimeError('Use the actual22G100 _MTLDevice metadata')
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    env = build_env()
    env.update(RUSTC_BOOTSTRAP='1', IPHONEOS_DEPLOYMENT_TARGET='18.0',
               NMB_RUNTIME_ID='pong22G100-arm64e-darwin24',
               RUSTFLAGS='-C link-arg=-miphoneos-version-min=18.0')
    env['PATH'] = str(Path.home()/'.cargo/bin')+os.pathsep+env['PATH']
    env['SDKROOT'] = subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
    air = out/'scanout_convert.air'
    subprocess.run(['/opt/local/bin/llvm-as-mp-18', str(ROOT/'drivers/PongMetal/shaders/scanout_convert.ll'),
                    '-o', str(air)], check=True)
    env['NMB_SCANOUT_AIR'] = str(air)
    manifest = out/'Cargo.toml'
    manifest.write_text('\n'.join([
        '[package]', 'name="pong-metal-bridge"', 'version="0.1.0"', 'edition="2024"', '[workspace]',
        '[lib]', 'crate-type=["staticlib"]', 'path='+json.dumps(str(ROOT/'drivers/PongMetal/bridge/lib.rs')),
        '[features]', 'ipados18=[]', '[dependencies]',
        'metal2vulkan={path='+json.dumps(str(a.translator/'crates/metal2vulkan'))+',features=["ash"]}',
        'metal2vulkan-runtime={path='+json.dumps(str(a.translator/'crates/metal2vulkan-runtime'))+'}',
        'libc="0.2"', 'sha2={version="0.10",features=["asm"]}',
        '[profile.release]', 'panic="unwind"', 'debug=0', 'lto="fat"', 'codegen-units=1', '']))
    cargo = ['cargo','-Z','build-std=std,panic_unwind','build','--release',
             '--manifest-path',str(manifest),'--target','arm64e-apple-ios',
             '--target-dir',str(out/'target'),'--features','ipados18']
    with (out/'rust-build.log').open('w') as log:
        result = subprocess.run(cargo, env=env, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode:
        raise SystemExit('arm64e Rust build failed: '+str(out/'rust-build.log'))
    archive = out/'target/arm64e-apple-ios/release/libpong_metal_bridge.a'
    if a.rust_only:
        print(archive)
        return
    renames = {'_pthread_create':'_nmb_pac_pthread_create', '__tlv_atexit':'_nmb_pac_tlv_atexit',
               '_atexit':'_nmb_pac_atexit', '__dyld_register_func_for_add_image':'_nmb_pac_dyld_register_func_for_add_image',
               '__Unwind_Backtrace':'_nmb_pac_Unwind_Backtrace', '_dlsym':'_nmb_pac_dlsym'}
    pac_archive = out/'libpong_metal_bridge_pac.a'
    rename = ['/opt/local/bin/llvm-objcopy-mp-18',
              *['--redefine-sym='+k+'='+v for k,v in renames.items()],str(archive),str(pac_archive)]
    subprocess.run(rename,check=True)
    base = ['xcrun','clang','-target','arm64e-apple-ios18.0','-isysroot',env['SDKROOT'],'-O3']
    boundary = out/'RustPacBoundary.o'
    boundary_command = [*base,'-std=c11','-I'+str(a.mesa/'include'),'-c',
                        str(ROOT/'drivers/PongMetal/bridge/RustPacBoundary.c'),'-o',str(boundary)]
    subprocess.run(boundary_command,env=env,check=True)
    front = out/'PongMetalFrontend.o'
    cpp = ['xcrun','clang++',*base[2:],'-std=c++17','-fobjc-arc','-fblocks',
           '-DPONG_GUEST_DARWIN24=1','-DPONG_GUEST_22G100=1',
           '-Wno-deprecated-declarations','-I'+str(ROOT/'drivers/PongMetal')]
    frontend_command = [*cpp,'-c',str(ROOT/'drivers/PongMetal/NativeBridgeMetalFrontend.mm'),'-o',str(front)]
    subprocess.run(frontend_command,env=env,check=True)
    library, linkmap = out/'PongMetalBridge.dylib', out/'PongMetalBridge.map'
    link = [*cpp,'-dynamiclib','-Wl,-install_name,@rpath/PongMetalBridge.dylib',str(front),str(boundary),
            '-Wl,-force_load,'+str(pac_archive),'-Wl,-map,'+str(linkmap),
            '-framework','Foundation','-framework','Metal','-framework','IOSurface',
            '-framework','QuartzCore','-framework','CoreGraphics','-liconv','-lresolv','-o',str(library)]
    subprocess.run(link,env=env,check=True)
    pac_command = [sys.executable,str(a.unixnu/'scripts/rust-pac-rewrite.py'),str(library),str(linkmap),pac_archive.name]
    sign_command = ['codesign','--force','--sign','-','--pagesize','4096',str(library)]
    subprocess.run(pac_command,check=True)
    subprocess.run(sign_command,check=True)
    # The report is also used to prepare frontend-only relinks. Record the
    # mandatory rewrite before signing, rather than advertising a link-only
    # recipe that produces a library with unauthenticated Rust calls.
    report = dict(guest='22G100',arch='arm64e',device_extent=600,
                  commands=[cargo,rename,boundary_command,frontend_command,link,pac_command,sign_command],
                  library=str(library),archive=str(pac_archive),pac_callback_boundary=True,
                  hardware_acceleration=False, image_verification='skipped by request')
    (out/'build-report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(library)


if __name__ == '__main__':
    main()
