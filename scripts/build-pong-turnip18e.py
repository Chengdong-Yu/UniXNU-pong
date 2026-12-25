#!/usr/bin/env python3
"""Build the current Pong Mesa implementation for native iPhone17,2/22G100.

Use the working driver's Meson feature selections and a separate arm64e build
directory. Never relabel an arm64 library or change the rollback build cache.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'scripts'))
from pong_native_inputs import build_env


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--mesa', type=Path, required=True)
    p.add_argument('--reference-build', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    ref = a.reference_build.resolve()
    report = json.loads((ref/'build-report.json').read_text())
    setup = report['commands'][0]
    meson = setup[0]
    env = build_env()
    # The reference recipe keeps native shader-generation tools alongside its
    # virtualenv; these execute on the Mac, not on the arm64e target.
    host_tools = Path(meson).parent.parent.parent/'tools'
    bison = Path('/Volumes/PongDev/tools/bison-parity114/install/bin/bison')
    if not bison.is_file():
        raise RuntimeError('Modern host Bison is required for the Mesa parser')
    env['PATH'] = str(bison.parent)+':'+str(host_tools)+':'+str(Path(meson).parent) + ':/opt/local/bin:' + env['PATH']
    for key in list(env):
        if key.startswith(('IR3_', 'FD_MESA_', 'NIR_', 'MESA_SHADER_', 'TU_')):
            env.pop(key)
    sdk = subprocess.check_output(['xcrun', '--sdk', 'iphoneos', '--show-sdk-path'], env=env, text=True).strip()
    flags = ['-target', 'arm64e-apple-ios18.0', '-isysroot', sdk, '-fstack-protector-strong']
    config_dir = out.parent/(out.name+'-config')
    config_dir.mkdir(parents=True,exist_ok=True)
    cross = config_dir/'pong-22G100-arm64e.cross'
    cross.write_text('[binaries]\n' + ''.join(
        name+' = '+repr(subprocess.check_output(['xcrun', '--sdk', 'iphoneos', '--find', tool],env=env,text=True).strip())+'\n'
        for name,tool in [('c','clang'),('cpp','clang++'),('objc','clang'),('ar','ar'),('strip','strip')]) +
        "pkg-config = '/usr/bin/false'\n[host_machine]\nsystem = 'darwin'\ncpu_family = 'aarch64'\ncpu = 'arm64e'\nendian = 'little'\n"
        '[properties]\nneeds_exe_wrapper = true\n[built-in options]\n' + ''.join(
            key+' = '+repr(flags)+'\n' for key in ('c_args','cpp_args','objc_args','c_link_args','cpp_link_args','objc_link_args')))
    selections = {x['name']:x['value'] for x in json.loads((ref/'meson-info/intro-buildoptions.json').read_text())}
    options = [x for x in setup if x.startswith('-D')]
    options = [x for x in options if not x.startswith(('-Dtu-darwin-abi-dir=', '-Dshader-cache='))]
    options += ['-Dtu-darwin-abi-dir='+str(ROOT/'drivers/PongAdreno/submit'),
                '-Dshader-cache='+selections['shader-cache']]
    native = config_dir/'pong-build-tools.ini'
    native.write_text('[binaries]\nbison = '+repr(str(bison))+'\n')
    configure = [meson,'setup',*(['--wipe'] if (out/'build.ninja').exists() else []),
        str(out),str(a.mesa.resolve()),'--wrap-mode=nodownload','--cross-file',str(cross),
        '--native-file',str(native)] + options
    for label,cmd in [('configure',configure),('build',['/opt/local/bin/ninja','-C',str(out),'-j6'])]:
        log = out.parent/(out.name+'-'+label+'.log')
        with log.open('w') as f:
            result = subprocess.run(cmd,env=env,stdout=f,stderr=subprocess.STDOUT)
        if result.returncode:
            raise SystemExit(label+' failed; see '+str(log))
    library = out/'src/freedreno/vulkan/libvulkan_freedreno.dylib'
    (out/'build-report.json').write_text(json.dumps(dict(guest='22G100',arch='arm64e',
        library=str(library),deployment='18.0',cpu_page_bytes=4096,chip_id='0x07030002',
        reference_build=str(ref),commands=[configure,['/opt/local/bin/ninja','-C',str(out),'-j6']],
        shader_cache=selections['shader-cache'],hardware_executed=False),indent=2)+'\n')
    print(library)


if __name__ == '__main__':
    main()
