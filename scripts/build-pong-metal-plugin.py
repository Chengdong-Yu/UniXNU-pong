#!/usr/bin/env python3
"""Build the selected guest's Metal discovery bundle; no phone run."""
import argparse
import json
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import pong_paths
from pong_native_inputs import native_arch
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--bridge-directory',type=Path,required=True)
p.add_argument('--guest-build',choices=('20G81','22H374','22G100'),default='20G81')
p.add_argument('--turnip-library',type=Path,required=True)
p.add_argument('--output-dir',type=Path,required=True)
p.add_argument('--clients',help='comma-separated process names, or * for system-wide native discovery')
p.add_argument('--prime-list',type=Path,help='Actual guest metallib paths, embedded for the idle shader-cache worker')
p.add_argument('--developer-dir',type=Path,default=pong_paths.developer_dir())
a=p.parse_args()
# The upstream catalog separates hardware support from the selected OS ABI.
# Do not link a 22H374 discovery bundle against a cached 20G81 object bridge.
bridge_report_path=a.bridge_directory/'build-report.json'
bridge=json.loads(bridge_report_path.read_text())
bridge_guest=bridge.get('guest')
if bridge_guest is None and bridge.get('device_extent')==528 and bridge.get('deployment') in ('iOS16.6.1','16.6.1'):
    bridge_guest='20G81'  # original Pong build reports predate the guest field
darwin24=a.guest_build in ('22H374','22G100')
arch='arm64e' if a.guest_build=='22G100' else 'arm64'
expected_extent=600 if darwin24 else 528
if bridge_guest!=a.guest_build or bridge.get('device_extent')!=expected_extent:
    raise SystemExit('Metal plugin/bridge OS ABI mismatch; build the bridge for '+a.guest_build)
if a.guest_build=='22G100' and bridge.get('arch')!='arm64e':
    raise SystemExit('Use the actual arm64e22G100 bridge, not a renamed arm64 binary')
out=a.output_dir.resolve();bundle=out/'PongAdrenoMetal.bundle';bundle.mkdir(parents=True,exist_ok=True)
env=dict(os.environ,DEVELOPER_DIR=str(a.developer_dir))
sdk=subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
minimum='18.0' if darwin24 else '16.6.1'
from pong_scanout_shader import prepare as prepare_scaler, protocol_version
prepare_scaler(out)
command=['xcrun','clang++','-target',arch+'-apple-ios'+minimum,'-isysroot',sdk,
    *(['-DPONG_GUEST_DARWIN24=1','-DPONG_GUEST_'+a.guest_build+'=1'] if darwin24 else []),
    '-std=c++17','-fobjc-arc','-fblocks','-Os','-Wall','-Wextra','-Werror',
    '-Wno-deprecated-declarations','-I'+str(ROOT/'drivers/PongMetal'),'-I'+str(out),
    '-I'+str(ROOT/'drivers/PongAdreno/submit'),
    '-dynamiclib',str(ROOT/'drivers/PongMetal/PongMetalPlugin.mm'),
    str(a.bridge_directory/'PongMetalBridge.dylib'),
    '-framework','Foundation','-framework','CoreFoundation','-framework','Metal',
    '-Wl,-rpath,@loader_path','-Wl,-install_name,@rpath/PongAdrenoMetal.bundle/PongAdrenoMetal',
    '-o',str(bundle/'PongAdrenoMetal')]
if a.prime_list:
    if not a.prime_list.is_file():raise SystemExit('metallib path list missing')
    command+=['-Wl,-sectcreate,__DATA,__primelist,'+str(a.prime_list.resolve())]
subprocess.run(command,env=env,check=True)
shutil.copyfile(a.bridge_directory/'PongMetalBridge.dylib',bundle/'PongMetalBridge.dylib')
shutil.copyfile(a.turnip_library,bundle/'libvulkan_freedreno.dylib')
for source,destination in ((a.bridge_directory/'PongMetalBridge.dylib',bundle/'PongMetalBridge.dylib'),
                           (a.turnip_library,bundle/'libvulkan_freedreno.dylib')):
    destination.chmod(source.stat().st_mode & 0o777)
if a.prime_list:shutil.copyfile(a.prime_list,bundle/'PongAdrenoMetal.primelist')
# Native22G100's matching bridge/Turnip inputs are signed build products.
# Preserve them while retaining the older targets' existing signing recipe.
sign_binaries=(['PongAdrenoMetal'] if a.guest_build=='22G100' else
               ['PongAdrenoMetal','PongMetalBridge.dylib','libvulkan_freedreno.dylib'])
for binary in sign_binaries:
    subprocess.run(['codesign','--force','--sign','-','--pagesize','4096',str(bundle/binary)],check=True)
with (bundle/'Info.plist').open('wb') as f:
    plistlib.dump(dict(CFBundleIdentifier='dev.unixnu.pong.Metal',CFBundleName='PongAdrenoMetal',
        CFBundleExecutable='PongAdrenoMetal',CFBundlePackageType='BNDL',CFBundleVersion='1',
        NSPrincipalClass='PongAdrenoMetalDevice',MinimumOSVersion=minimum,
        CFBundleSupportedPlatforms=['iPhoneOS']),f)
clients=['backboardd', 'SpringBoard', 'CollectionsPoster', 'WidgetRenderer_Default', 'PosterBoard', 'Weather', 'WeatherPoster', 'GradientPosterExtension']
if darwin24:
    # Actual 22H374 executable names from the supplied restore Info.plists.
    clients+=['Preferences','LegacyPoster','MercuryPosterExtension','Unity2025Poster','PridePosterExtension']
if a.clients is not None:
    clients=[x.strip() for x in a.clients.split(',') if x.strip()]
elif darwin24:
    clients=['*']
if not clients or any('\n' in x or '\r' in x or len(x)>79 for x in clients):
    raise SystemExit('Invalid Metal client selection')
(out/'PongAdrenoMetal.clients').write_text('\n'.join(clients)+'\n')
(out/'PongAdrenoMetal.publish').write_text('1\n')
(out/'build-report.json').write_text(json.dumps(dict(bundle=str(bundle),command=command,
    guest=a.guest_build,arch=arch,chip_id='0x07030002',discovery='IOAcceleratorES -> MetalPluginName -> NSBundle principal class',
    bridge=dict(report=str(bridge_report_path.resolve()),guest=bridge_guest,device_extent=expected_extent),
    scanout_protocol=protocol_version(),bundle_assembled=True,
    dependency_signatures=('preserved from matching signed input libraries' if a.guest_build=='22G100'
                           else 'generated by legacy bundle recipe'),
    clients=clients,
    required_properties=['PongAdrenoCPReady','PongMetal'+a.guest_build+'Enabled'],
    activation='pong_metal=1; native CP fences; '+a.guest_build+' ABI/protocols; Vulkan device creation',
    hardware_acceleration_confirmed=False,
    remaining=['Pong hardware CP/fence result','actual '+a.guest_build+' render-server IOSurface submissions/presentation'],
    image_verification='skipped by request'),indent=2)+'\n')
print(bundle)
