#!/usr/bin/env python3
"""Build SM8475 ADSP/GLINK, Nothing battery protocol and audio GPR for Darwin24.
No private firmware is embedded in the archive. No phone I/O or image audits.
"""
import argparse,os,json,struct,subprocess,importlib.util
import sys
from pathlib import Path
from pong_native_inputs import build_env, input_path, native_target, native_arch, native_kernel_flags, native_release
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import pong_paths
def late_init(obj, filename, symbol):
 raw=bytearray(obj.read_bytes());at=32;sym=None
 for _ in range(struct.unpack_from('<I',raw,16)[0]):
  kind,length=struct.unpack_from('<II',raw,at)
  if kind==0x19:
   for i in range(struct.unpack_from('<I',raw,at+64)[0]):
    sc=at+72+80*i
    if raw[sc:sc+16].rstrip(b'\0')==b'__mod_init_func':
     raw[sc:sc+16]=b'__pong_init'.ljust(16,b'\0');v=struct.unpack_from('<I',raw,sc+64)[0];struct.pack_into('<I',raw,sc+64,v&~255)
  elif kind==2:sym=at
  at+=length
 if sym is None:raise RuntimeError('Battery object has no symbol table')
 so,count,st,size=struct.unpack_from('<4I',raw,sym+8)
 if st+size!=len(raw):raise RuntimeError('Unexpected owned battery object layout')
 for i in range(count):
  at=so+16*i;p=st+struct.unpack_from('<I',raw,at)[0];z=raw.index(0,p)
  if raw[p:z]==('__GLOBAL__sub_I_'+filename).encode():
   new=('_'+symbol+'\0').encode();struct.pack_into('<I',raw,at,size);raw[at+4]|=1;raw.extend(new);struct.pack_into('<I',raw,sym+20,size+len(new));break
 else:raise RuntimeError('Battery initializer missing')
 dest=obj.with_suffix('.late.o');dest.write_bytes(raw);return dest

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--tree',type=Path,required=True)
 p.add_argument('--abi-root',type=Path);p.add_argument('--native-kernel',type=Path);p.add_argument('--unixnu',type=Path)
 a=p.parse_args()
 if native_release()[1]=='22G100' and not all((a.abi_root,a.native_kernel,a.unixnu)):
  raise RuntimeError('22G100 power requires fresh native ABI inputs')
 out=a.tree/'build/pong-power';out.mkdir(parents=True,exist_ok=True)
 framework=a.tree/'.cache/fakeroot/System/Library/Frameworks/Kernel.framework/Versions/A'
 env=build_env()
 sdk=subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
 shared=input_path('sheng_source')/'package'
 flags=['-target',native_target('18.0'),'-isysroot',sdk,'-mkernel','-ffreestanding','-fno-builtin','-fno-stack-protector','-mgeneral-regs-only','-fblocks','-O2',*native_kernel_flags(),'-DKERNEL=1','-DKERNEL_PRIVATE=1','-DXNU_KERNEL_PRIVATE=1','-DARM64_BOARD_CONFIG_PONG=1','-I'+str(framework/'PrivateHeaders'),'-I'+str(framework/'Headers'),'-I'+str(ROOT/'drivers/PongPower'),'-I'+str(out),'-I'+str(shared),'-Wno-deprecated-declarations']
 subprocess.run([os.sys.executable,str(ROOT/'scripts/prepare-pong-audio.py'),'--container',str(input_path('audio_container')),'--output',str(out/'PongAmpProfiles.h')],check=True)
 subprocess.run([os.sys.executable,str(ROOT/'scripts/derive-pong-audio-clock18e.py'),'--cache-directory',str(input_path('audio_clock_source')),'--output-directory',str(out)],check=True)
 objects=[]
 flags+=['-I'+str(input_path('baseband_source')/'baseband')]
 for name in ('QcomRpmh.c','QcomQrtr.c','QcomSmem.c','QcomSmp2p.c','QcomGlink.c','QcomMdt.c','QcomQmp.c','ShengBattmgr.c','ShengGpr.c','ShengAudioReach.c','GeniI2c.c','PongFirmware.c','PongAdsp.cpp','PongBattery.cpp','PongAudio.cpp','PongAudioService.cpp','PongGlyph.cpp','PongPlatformResources.cpp','PongPower.cpp','PongBacklight.cpp','../PongBaseband/PongModemControl.cpp','../PongBaseband/PongModemQrtr.cpp','../PongBaseband/PongModemRuntime.cpp','../PongBaseband/PongBasebandService.cpp','../../kits/PongPlatform24/watchdog/PongWatchdog.cpp'):
  source=(shared if name in ('QcomRpmh.c','QcomQrtr.c') else ROOT/'drivers/PongPower')/name;obj=out/(source.stem+'.o');cpp=source.suffix=='.cpp'
  cmd=['xcrun','clang++' if cpp else 'clang',*flags,*(['-std=gnu++17','-fno-exceptions','-fno-rtti'] if cpp else []),'-c',str(source),'-o',str(obj)]
  r=subprocess.run(cmd,env=env,capture_output=True,text=True);(out/(source.stem+'.log')).write_text(r.stdout+r.stderr)
  if r.returncode:raise SystemExit(r.stderr)
  if name=='PongBattery.cpp':obj=late_init(obj,name,'PongBatteryStaticInit')
  if name=='PongAudioService.cpp':obj=late_init(obj,name,'PongAudioServiceStaticInit')
  if name=='PongBacklight.cpp':obj=late_init(obj,name,'PongBacklightStaticInit')
  if source.name=='PongBasebandService.cpp':obj=late_init(obj,source.name,'PongBasebandServiceStaticInit')
  if source.name=='PongWatchdog.cpp':obj=late_init(obj,source.name,'PongWatchdogStaticInit')
  objects.append(obj)
 # Kernel input owns the actual Goodix/PMIC-to-IOHIDDevice route. Its
 # parent is independently derived from this exact arm64e kernelcache.
 if native_release()[1]=='22G100':
  hid_spec=importlib.util.spec_from_file_location('pong_hid18e',ROOT/'scripts/build-pong-hid18e.py')
  hid=importlib.util.module_from_spec(hid_spec);hid_spec.loader.exec_module(hid)
  objects.extend(hid.build(a.tree,a.abi_root,a.native_kernel,a.unixnu,a.tree/'build/pong-kernel-hid'))
 if native_release()[1]=='22G100':
  usb_spec=importlib.util.spec_from_file_location('pong_usb18e',ROOT/'scripts/build-pong-usb18e.py')
  usb=importlib.util.module_from_spec(usb_spec);usb_spec.loader.exec_module(usb)
  objects.extend(usb.build(a.tree,a.abi_root,a.native_kernel,a.unixnu,a.tree/'build/pong-native-usb'))
 # Generic upstream AES provider, with parent methods derived from22H374.
 # Its class constructor runs only after IOCryptoAcceleratorFamily loads.
 from importlib.util import spec_from_file_location,module_from_spec
 guest=native_release()[1]
 if guest=='22G100':
  crypto_spec=spec_from_file_location('pong_crypto18e',ROOT/'scripts/build-pong-crypto18e.py')
  crypto=module_from_spec(crypto_spec);crypto_spec.loader.exec_module(crypto)
  objects.extend(crypto.build(a.tree,a.abi_root/'storage-arm64e/compile-command.json',
      a.abi_root/'parent-references/IOAESAccelerator.json',a.native_kernel,a.unixnu,a.tree/'build/pong-crypto18e'))
 else:
  crypto_spec=spec_from_file_location('pong_crypto18',ROOT/'scripts/build-pong-crypto18.py')
  crypto=module_from_spec(crypto_spec);crypto_spec.loader.exec_module(crypto)
  objects.extend(crypto.build(a.tree))
 archive=out/'libPongPower.a';archive.unlink(missing_ok=True)
 subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
 (out/'build-report.json').write_text(json.dumps(dict(board='SM8475 Pong',guest=guest,adsp_pas=1,adsp_carveout=[0x85700000,0x2800000],ipcc=0xed18000,smem=0x80900000,battery='Nothing standard PMIC GLINK, single pack, read only',audio='adsp_apps APM graphs, SID1801, TFA9873 stereo PCM ring; no microphone endpoint',firmware='Local Pong inputs: adsp.mbn and optional modem.mbn',modem=dict(pas=4,carveout=[0x8bc00000,0x13200000],runtime_owner='pong_modem=1',metadata='UEFI owned below4GiB',protocol='SMEM/SMP2P/GLINK/QRTR',ABM_published=False),runtime_observed=False),indent=2)+'\n')
 print(archive)
if __name__=='__main__':main()
