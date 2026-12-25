#!/usr/bin/env python3
"""Build the standard Sheng-style HAL consumer of Pong's native IOAudio2.

No process injection, image patching, diagnostic rebinding or device action.
"""
import argparse,os,plistlib,struct,subprocess,tempfile
from pathlib import Path
from pong_native_inputs import build_env,native_target
ROOT=Path(__file__).resolve().parents[1]

def build(out, macos_sdk=None, linker=None, signer=None):
 out=Path(out);out.mkdir(parents=True,exist_ok=True)
 bundle=out/'PongNativeAudio.driver';bundle.mkdir(exist_ok=True)
 env=build_env()
 contents=bundle/'Contents' if macos_sdk else bundle
 executable=contents/'MacOS/PongNativeAudio' if macos_sdk else bundle/'PongNativeAudio'
 executable.parent.mkdir(parents=True,exist_ok=True)
 target='arm64e-apple-macos27.0' if macos_sdk else native_target('18.0')
 with tempfile.TemporaryDirectory(prefix='hal-headers-',dir=out) as tmp:
  flags=[]
  if macos_sdk:
   sdk=macos_sdk.resolve()
   flags+=['-DPONG_AUDIO_MACOS=1']
   if linker:
    flags += [f'--ld-path={linker.absolute()}','-mlinker-version=956',
              '-fno-constant-cfstrings','-Wl,-no_adhoc_codesign']
  else:
   sdk=subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
   mac=subprocess.check_output(['xcrun','--sdk','macosx','--show-sdk-path'],env=env,text=True).strip()
   headers=Path(tmp)/'CoreAudio';headers.mkdir()
   for name in ('AudioServerPlugIn.h','AudioHardwareBase.h','AudioHardware.h'):
    (headers/name).symlink_to(Path(mac)/'System/Library/Frameworks/CoreAudio.framework/Headers'/name)
   flags+=['-I',tmp]
  command=['xcrun','clang','-target',target,'-isysroot',sdk]
  source=ROOT/'drivers/PongPower/hal/PongNativeAudio.c'
  frameworks=['-framework','CoreFoundation','-framework','IOKit']
  compile_flags=['-Os','-Wall','-Wextra','-Werror','-fvisibility=hidden']
  if linker:
   obj=Path(tmp)/'PongNativeAudio.o'
   subprocess.run(command+['-DPONG_AUDIO_MACOS=1','-fno-constant-cfstrings',*compile_flags,
                           '-c',source,'-o',obj],env=env,check=True)
   subprocess.run(command+flags+['-bundle',*frameworks,obj,'-o',executable],env=env,check=True)
   header=struct.unpack_from('<4I',obj.read_bytes())
   data=bytearray(executable.read_bytes())
   linked=struct.unpack_from('<4I',data)
   if (header[:2]!=(0xfeedfacf,0x0100000c) or header[2]&0xffffff!=2 or header[3]!=1 or
       linked[:2]!=header[:2] or linked[3]!=8 or linked[2] not in (0,header[2])):
    raise ValueError('Unexpected arm64e HAL object or linked bundle header')
   struct.pack_into('<I',data,8,header[2])
   executable.write_bytes(data)
  else:
   subprocess.run(command+flags+compile_flags+['-bundle',*frameworks,source,'-o',executable],
                  env=env,check=True)
 factory='E03628CC-DF70-478C-A740-BE975ACB5642'
 info=dict(CFBundleDevelopmentRegion='en',CFBundleExecutable='PongNativeAudio',
  CFBundleIdentifier='org.unixnu.pong.native-audio',CFBundleName='PongNativeAudio',CFBundlePackageType='BNDL',
  CFBundleVersion='1',CFBundleShortVersionString='1.0',CFBundleSupportedPlatforms=['iPhoneOS'],MinimumOSVersion='18.0',
  CFPlugInDynamicRegistration=False,CFPlugInFactories={factory:'PongNativeAudio_Create'},
  CFPlugInTypes={'443ABAB8-E7B3-491A-B985-BEB9187030DB':[factory]})
 if macos_sdk:
  del info['MinimumOSVersion']
  info.update(CFBundleSupportedPlatforms=['MacOSX'], LSMinimumSystemVersion='27.0')
 (contents/'Info.plist').write_bytes(plistlib.dumps(info,fmt=plistlib.FMT_BINARY))
 if signer:
  subprocess.run([signer,'sign','--binary-identifier',info['CFBundleIdentifier'],bundle],check=True)
 else:
  subprocess.run(['codesign','--force','--sign','-','--pagesize','4096','--identifier',info['CFBundleIdentifier'],str(bundle)],check=True)
 print(bundle)
 return bundle

if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--out',required=True,type=Path)
 p.add_argument('--macos-sdk',type=Path)
 p.add_argument('--linker',type=Path)
 p.add_argument('--signer',type=Path)
 args=p.parse_args()
 if args.linker and (not args.macos_sdk or not args.signer):
  p.error('--linker requires --macos-sdk and --signer')
 build(args.out,args.macos_sdk,args.linker,args.signer)
