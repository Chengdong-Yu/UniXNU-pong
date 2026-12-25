#!/usr/bin/env python3
"""Build SM8475 GMU/CP/native-BO support and its pong_adreno_start=1 entry.
Hardware startup is attempted only by the kernel boot-arg entry. The native
client is published only after real CP init and authenticated nonsecure fences.
This compiler does not access a phone or run image verification.
"""
from pong_native_inputs import native_target, native_arch, native_kernel_flags
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import struct
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import pong_paths

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--reference-dir',type=Path,
        help='regenerate hardware facts from the matching vendor gen7_reg.h')
    p.add_argument('--output-dir',required=True,type=Path)
    p.add_argument('--guest-build',choices=('20G81','22H374','22G100'),default='20G81')
    p.add_argument('--tree',type=Path,default=pong_paths.build_tree(name='Pong-iOS16-v45-high-scratch'))
    p.add_argument('--firmware-dir',type=Path,
        help='local REC-extracted Adreno730 firmware; defaults to this guest branch output')
    p.add_argument('--developer-dir',type=Path,default=pong_paths.developer_dir())
    p.add_argument('--parent-abi',type=Path,help='Fresh arm64e IOAcceleratorES PAC metadata')
    p.add_argument('--native-kernel',type=Path,help='Selected native arm64e kernelcache')
    p.add_argument('--unixnu',type=Path,help='Selected fileset prelink implementation')
    a=p.parse_args();out=a.output_dir.resolve();out.mkdir(parents=True,exist_ok=True)
    if a.firmware_dir is None:
        # PONG_ADRENO_FIRMWARE wins. Otherwise the guest's existing output path.
        # build-xnu-ipados18.sh does not pass --firmware-dir.
        found=pong_paths.adreno_firmware()
        a.firmware_dir=found if found is not None else ROOT/('out/ipados18' if a.guest_build in ('22H374','22G100') else 'out')/'firmware/adreno730'
    for name in ('gmu_gen70000.bin','a730_sqe.fw','a730_zap.mdt','a730_zap.b01','a730_zap.b02'):
        if not (a.firmware_dir/name).is_file():
            raise RuntimeError('Actual Pong firmware missing: '+str(a.firmware_dir/name))
    source=ROOT/'drivers/PongAdreno'
    target=native_target('18.0') if a.guest_build in ('22H374','22G100') else 'arm64-apple-ios16.0'
    regs=(a.reference_dir/'gen7_reg.h').read_text() if a.reference_dir else (source/'PongAdrenoCpProfile.h').read_text()
    needed=sorted(set(re.findall(r'\bGEN7_[A-Z0-9_]+\b',(source/'PongAdrenoGmu.c').read_text())))
    values={}
    for name in needed:
        match=re.search(r'^#define\s+'+name+r'\s+(0x[0-9a-fA-F]+)[uU]?\s*$',regs,re.M)
        if not match:raise RuntimeError('Missing actual Pong register '+name)
        values[name]=int(match[1],16)
    header='/* Register facts from NothingOSS SM8475 gen7_reg.h. Dword offsets. */\n'
    header+='\n'.join('#define '+name+' '+hex(value)+'u' for name,value in values.items())+'\n'
    (out/'PongAdrenoRegisters.h').write_text(header)
    env=dict(os.environ,DEVELOPER_DIR=str(a.developer_dir))
    sdk=subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
    commands=[];objects=[]
    sources=['AdrenoFirmware','PongAdrenoHfi','PongAdrenoGmu','PongAdrenoSmmu',
             'PongAdrenoPower','PongAdrenoClocks','PongAdrenoZap']
    sources+=['submit/AdrenoPM4']
    # Darwin24 links one helper archive for GPU/Wi-Fi/audio. Preserve the
    # standalone iOS16 recipe, whose linker has no shared archive entry.
    if a.guest_build not in ('22H374','22G100'):
        sources+=['ArmSmmu4K/'+name for name in ['ArmSmmu4K','ArmSmmu4KContext',
            'ArmSmmu4KProgram','ArmSmmu4KStreams','ArmSmmu4KAudit',
            'ArmSmmu4KLive','ArmSmmu4KTableMemory','ArmSmmu4KMmio']]
    for name in sources:
        obj=out/(Path(name).name+'.o')
        cmd=['xcrun','clang','-target',target,'-isysroot',sdk,
             '-mkernel','-ffreestanding','-fno-builtin','-fno-stack-protector','-mgeneral-regs-only',
             '-fno-asynchronous-unwind-tables','-Os',
             '-Wall','-Wextra','-Werror','-I'+str(out),'-I'+str(source),
             '-I'+str(source/'ArmSmmu4K'),
             '-c',str(source/(name+'.c')),'-o',str(obj)]
        subprocess.run(cmd,env=env,check=True);commands.append(cmd);objects.append(obj)
    # Embed only the actual captured GMU firmware for cold startup. No hashes,
    # board substitution, optional diagnostic payload or dummy firmware.
    data=out/'PongAdrenoFirmware.generated.c'
    embedded='#include <stddef.h>\n#include <stdint.h>\n'
    for name,file in [('PongAdrenoGmuFirmware','gmu_gen70000.bin'),
        ('PongAdrenoSqeFirmware','a730_sqe.fw'),('PongAdrenoZapMdt','a730_zap.mdt'),
        ('PongAdrenoZapCode','a730_zap.b01'),('PongAdrenoZapSignature','a730_zap.b02')]:
        firmware=(a.firmware_dir/file).read_bytes()
        embedded+='const uint8_t '+name+'[]={\n'+''.join(
            ','.join(str(x) for x in firmware[i:i+32])+',\n' for i in range(0,len(firmware),32))
        embedded+='};\nconst size_t '+name+'Bytes=sizeof('+name+');\n'
    data.write_text(embedded)
    obj=out/'PongAdrenoFirmware.generated.o'
    cmd=commands[0].copy();cmd[cmd.index('-c')+1]=str(data);cmd[-1]=str(obj)
    subprocess.run(cmd,env=env,check=True);commands.append(cmd);objects.append(obj)
    framework=a.tree/'.cache/fakeroot/System/Library/Frameworks/Kernel.framework/Versions/A'
    obj=out/'PongAdrenoPlatform.o'
    cmd=['xcrun','clang++','-target',target,'-isysroot',sdk,
        '-mkernel','-ffreestanding','-fno-builtin','-fno-stack-protector','-mgeneral-regs-only',
        '-fno-exceptions','-fno-rtti','-fno-stack-check','-std=gnu++17','-fblocks','-Os',
        *native_kernel_flags(),'-DKERNEL=1','-DKERNEL_PRIVATE=1','-DXNU_KERNEL_PRIVATE=1','-DARM64_BOARD_CONFIG_PONG=1',
        *(['-DPONG_GUEST_DARWIN24=1','-DPONG_GUEST_'+a.guest_build+'=1'] if a.guest_build in ('22H374','22G100') else []),
        '-I'+str(framework/'PrivateHeaders'),'-I'+str(framework/'Headers'),
        '-I'+str(out),'-I'+str(source),'-I'+str(source/'ArmSmmu4K'),
        '-Wno-deprecated-declarations','-Werror=uninitialized','-Werror=return-type',
        '-c',str(source/'PongAdrenoPlatform.cpp'),'-o',str(obj)]
    subprocess.run(cmd,env=env,check=True);commands.append(cmd);objects.append(obj)
    cpp_template=cmd.copy()
    names=['PongAdrenoCp','PongAdrenoNativeGlue','PongAdrenoScanout','PongAdrenoAccelerator']+['submit/'+n for n in [
        'NativeAdrenoBoard','NativeAdrenoClient','NativeAdrenoPublish','NativeAdrenoRing','NativeAdrenoCpInit','NativeAdrenoTimer','NativeAdrenoIrq','NativeAdrenoPwrup',
        'NativeAdrenoGpuContext','NativeAdrenoCpu','NativeAdrenoMemory','NativeAdrenoSmmuMemory',
        'NativeAdrenoSmmuContext','NativeAdrenoVm','NativeAdrenoSubmit','NativeAdrenoUserClient']]
    for name in names:
        obj=out/(Path(name).name+'.o');cmd=cpp_template.copy()
        cmd[cmd.index('-c')+1]=str(source/(name+'.cpp'));cmd[-1]=str(obj)
        cmd+=['-I'+str(source/'submit')]
        subprocess.run(cmd,env=env,check=True);commands.append(cmd);objects.append(obj)
    # Sheng's late accelerator class: bind the selected guest's IOAcceleratorES
    # ancestry, and defer its constructor until IOGPUFamily is loaded.
    if a.guest_build=='22G100':
        if not all((a.parent_abi,a.native_kernel,a.unixnu)):
            raise RuntimeError('22G100 needs fresh parent ABI, original kernel and fileset implementation')
        from pong_fileset_parent_bindings import build as bind_parent,validate_owned
        abi=json.loads(a.parent_abi.read_text())
        if 'metaclass_constructor' not in abi:
            raise RuntimeError('Native IOAcceleratorES metaclass constructor not derived')
        extra={'_PongIOAcceleratorMetaConstruct':int(abi['metaclass_constructor'],16)}
        # The late object's imports are inspected after compilation below.
        bindings={};slide=0
    else:
        abi=json.loads((ROOT/('configs/pong-iogpu-'+a.guest_build+'.json')).read_text())
        fixed=json.loads((ROOT/'mac-build/native-ufs/bindings.json').read_text())
        if fixed.get('build', '20G81') != a.guest_build:raise RuntimeError('GPU and storage prelink guests differ')
        slide=int(fixed['fixed_prelink_base'],16)-int(abi['original_prelink_base'],16)
        bindings={'__ZN15IOAcceleratorESC2EPK11OSMetaClass':'constructor',
                  '__ZN15IOAcceleratorESD2Ev':'destructor',
                  '__ZN15IOAcceleratorES10gMetaClassE':'metaclass',
                  '_PongIOAcceleratorMetaConstruct':'metaclass_constructor'}
        assembly=out/'PongIOAcceleratorBindings.S'
        assembly.write_text(''.join('.globl '+symbol+'\n.set '+symbol+', '+hex(int(abi[key],16)+slide)+'\n'
            for symbol,key in bindings.items()))
        binding_object=out/'PongIOAcceleratorBindings.o'
        cmd=['xcrun','clang','-target',target,'-isysroot',sdk,'-c',str(assembly),'-o',str(binding_object)]
        subprocess.run(cmd,env=env,check=True);commands.append(cmd);objects.append(binding_object)
    accelerator=out/'NativeAdrenoAccelerator.o';cmd=cpp_template.copy()
    cmd[cmd.index('-c')+1]=str(source/'submit/NativeAdrenoAccelerator.cpp');cmd[-1]=str(accelerator)
    cmd+=['-I'+str(source/'submit')]
    subprocess.run(cmd,env=env,check=True);commands.append(cmd)
    symbols=subprocess.check_output(['xcrun','nm','-j',str(accelerator)],env=env,text=True).splitlines()
    initializer=next(s for s in symbols if s.startswith('__GLOBAL__sub_I_'))
    # LLVM18 cannot globalize Mach-O symbols. Change only this owned object's
    # initializer registration and symbol linkage; keep all code/relocations.
    raw=bytearray(accelerator.read_bytes());offset=32;symbol_command=None
    for _ in range(struct.unpack_from('<I',raw,16)[0]):
        command,length=struct.unpack_from('<II',raw,offset)
        if command==0x19:
            sections=struct.unpack_from('<I',raw,offset+64)[0]
            for index in range(sections):
                section=offset+72+80*index
                if raw[section:section+16].rstrip(b'\0')==b'__mod_init_func':
                    raw[section:section+16]=b'__pong_init'.ljust(16,b'\0')
                    flags=struct.unpack_from('<I',raw,section+64)[0]
                    struct.pack_into('<I',raw,section+64,flags&~255)
        elif command==2:symbol_command=offset
        offset+=length
    if symbol_command is None:raise RuntimeError('Owned accelerator has no symbol table')
    symoff,count,stroff,strsize=struct.unpack_from('<4I',raw,symbol_command+8)
    if stroff+strsize!=len(raw):raise RuntimeError('Unexpected owned-object string table layout')
    for index in range(count):
        at=symoff+16*index;name_at=stroff+struct.unpack_from('<I',raw,at)[0]
        end=raw.index(0,name_at)
        if raw[name_at:end].decode()==initializer:
            struct.pack_into('<I',raw,at,strsize);raw[at+4]|=1
            new_name=b'_PongAdrenoAcceleratorStaticInit\0';raw.extend(new_name)
            struct.pack_into('<I',raw,symbol_command+20,strsize+len(new_name));break
    else:raise RuntimeError('Owned accelerator initializer not found')
    late=out/'NativeAdrenoAccelerator.late.o';late.write_bytes(raw);objects.append(late)
    if a.guest_build=='22G100':
        validate_owned(a.parent_abi,late,'AGXAccelerator')
        objects.extend(bind_parent(a.parent_abi,a.native_kernel,a.unixnu/'kits/XnuPrelink',objects,out,env,extra))
    archive=out/'libPongAdrenoPlatform.a'
    # ar rcs otherwise retains stale members from the replaced client wrapper.
    archive.unlink(missing_ok=True)
    subprocess.run(['xcrun','ar','rcs',str(archive),*[str(x) for x in objects]],env=env,check=True)
    report=dict(archive=str(archive),guest_build=a.guest_build,target=target,commands=commands,
        link_dependencies=['build/pong-smmu4k/libPongSmmu4K.a'] if a.guest_build in ('22H374','22G100') else [],
        chip_id='0x07030002',gmem_bytes=0x200000,gmu_firmware='gmu_gen70000.bin',
        sqe_firmware='a730_sqe.fw',zap='a730_zap',
        hfi_table_words=210,hfi_queue_offset_bytes=848,active_queues=3,
        cpu_page_bytes=4096,registers=values,automatic_boot_entry=False,
        startup_boot_argument='pong_adreno_start=1',accelerator_published=False,
        cp_ring_compiled=True,cp_board_connected=True,cp_init='SM8475 bootstrap drain, PAS13/ZAP, nonsecure timestamp fence',
        native_user_client='NativeAdrenoGpuPublished',metal_publication='NativeAdrenoPublish on matching '+a.guest_build+' IOAcceleratorES',
        metal_parent_abi=abi,metal_parent_bindings={s:hex(int(abi[k],16)+slide) for s,k in bindings.items()},
        timestamp_gmu_offsets=[0x16220,0x16224],
        gpu_streams=[0,0x400,1,0x401],gmu_streams=[5,0x405],
        smmu_physical='0x03da0000',smmu_context_limits=[21,24],
        boot_link_status='controlled by CONFIG_XNU_PONG_ADRENO_PLATFORM',
        hardware_qualified=False,image_verification='skipped by request')
    (out/'build-report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(archive)

if __name__=='__main__':main()
