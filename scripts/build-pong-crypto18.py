#!/usr/bin/env python3
"""Build upstream SoftwareAES against the actual22H374 crypto parent ABI.

Only parse class method metadata needed for linkage. No image hashes, device
readback, private-key substitution or reuse of another OS's absolute addresses.
"""
import argparse,json,os,struct,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'kits/NativePrelink'))
import native_prelink as np

def symbols(blob):
    image=np.macho(blob);sc=next(o for c,o,l in image['commands'] if c==2)
    so,count,st,_=struct.unpack_from('<4I',blob,sc+8);rows=[]
    for i in range(count):
        ix,kind,_,_,value=struct.unpack_from('<IBBHQ',blob,so+i*16)
        rows.append((blob[st+ix:blob.index(b'\0',st+ix)].decode(),value,kind))
    return image,rows

def derive(reference,kernel,fixed):
    b=reference.read_bytes();m,ss=symbols(b);vt=next(v for n,v,k in ss if n=='__ZTV16PongAESReference');rel={}
    for g in m['segments']:
        for s in g['sections']:
            if s['va']<=vt<s['va']+s['size']:
                ro,rc=struct.unpack_from('<II',b,s['command_offset']+56)
                for i in range(rc):
                    a,w=struct.unpack_from('<II',b,ro+i*8)
                    if w>>27&1 and w>>28==0 and w>>25&3==3:rel[s['va']+a]=ss[w&0xffffff][0]
    methods=[]
    while vt+16+len(methods)*8 in rel:methods.append(rel[vt+16+len(methods)*8])
    if len(methods)!=181:raise RuntimeError('unexpected compiled IOAES interface')
    b=np.arm64_image(kernel.read_bytes());m=np.macho(b);known={n:v for v,ns in np.exports(b,m).items() for n in ns}
    s=next(s for g in m['segments'] for s in g['sections'] if s['name']=='__info')
    info=np.unserialize_xml(b[s['fileoff']:s['fileoff']+s['size']].rstrip(b'\0'))
    e=next(e for e in info['_PrelinkInfoDictionary'] if e.get('CFBundleIdentifier')=='com.apple.iokit.IOCryptoAcceleratorFamily')
    km=np.macho(b,np.backed_offset(m['segments'],e['_PrelinkExecutableLoadAddr'],32,len(b)))
    const=next(s for s in km['segments'] if s['name']=='__DATA_CONST');text=next(s for s in km['segments'] if s['name']=='__TEXT_EXEC')
    def read(va,size):
        at=np.backed_offset(m['segments'],va,size,len(b));return b[at:at+size]
    def adrp(pc,w):
        v=((w>>5&0x7ffff)<<2)|(w>>29&3);return(pc&~4095)+(v-(1<<21) if v&(1<<20) else v)*4096
    def branch(pc,w):
        v=w&0x3ffffff;return pc+(v-(1<<26) if v&(1<<25) else v)*4
    blob=read(const['va'],const['size']);count=len(methods)
    checks=[(i,known[n]) for i,n in enumerate(methods) if n in known and 'PongAESReference' not in n]
    if len(checks)<150:raise RuntimeError('insufficient exported parent interface')
    candidates=[]
    for at in range(0,len(blob)-(count+2)*8+1,8):
        if blob[at:at+16]!=bytes(16):continue
        ptrs=struct.unpack_from('<'+'Q'*count,blob,at+16)
        if not all(ptrs[i]==v for i,v in checks):continue
        a=struct.unpack('<3I',read(ptrs[168],12))
        if a[0]&0x9f00001f==0x90000000 and a[1]&0xffc003ff==0x91000000 and a[2]==0xd65f03c0:
            literal=read(adrp(ptrs[168],a[0])+(a[1]>>10&4095),32).split(b'\0')[0]
            if literal==b'AES-CBC':candidates.append((const['va']+at,ptrs))
    if len(candidates)!=1:raise RuntimeError('native AES parent is ambiguous')
    table,ptrs=candidates[0];x,add,ret=struct.unpack('<3I',read(ptrs[7],12))
    if x&0x9f00001f!=0x90000000 or add&0xffc003ff!=0x91000000 or ret!=0xd65f03c0:raise RuntimeError('native AES metaclass getter changed')
    meta=adrp(ptrs[7],x)+(add>>10&4095);constructors=[]
    for va in range(text['va'],text['va']+text['size']-36,4):
        a=struct.unpack('<9I',read(va,36))
        if (a[:2]!=(0xa9bf7bfd,0x910003fd) or a[2]&0xfc000000!=0x94000000 or
            a[3]&0x9f00001f!=0x90000008 or a[4]&0xffc003ff!=0x91000108 or
            a[5:]!=(0x91004108,0xf9000008,0xa8c17bfd,0xd65f03c0)):continue
        if adrp(va+12,a[3])+(a[4]>>10&4095)==table:constructors.append((va,branch(va+8,a[2])))
    if len(constructors)!=2 or constructors[0][1]!=constructors[1][1]:raise RuntimeError('unqualified original AES constructor forms')
    destructor=ptrs[0];word=struct.unpack('<I',read(destructor,4))[0]
    if word&0xfc000000!=0x14000000:raise RuntimeError('original AES destructor is not a parent tail call')
    # Both protected and complete forms tail-call the same actual crypto parent.
    forms=[a for a in (destructor-4,destructor+4) if struct.unpack('<I',read(a,4))[0]&0xfc000000==0x14000000 and branch(a,struct.unpack('<I',read(a,4))[0])==branch(destructor,word)]
    if len(forms)!=1:raise RuntimeError('unqualified original AES destructor forms')
    base=min(s['va'] for s in m['segments'] if s['name'] in ('__PRELINK_TEXT','__PLK_TEXT_EXEC','__PLK_DATA_CONST','__PRELINK_DATA') and s['size']);slide=fixed-base
    bindings={n:ptrs[i]+slide for i,n in enumerate(methods) if '16IOAESAccelerator' in n}
    bindings.update({'__ZN16IOAESAcceleratorC2EPK11OSMetaClass':constructors[0][0]+slide,'__ZN16IOAESAcceleratorD2Ev':forms[0]+slide,'__ZN16IOAESAccelerator10gMetaClassE':meta+slide})
    return dict(guest='22H374',method_slots=count,shared_slots=len(checks),bindings={k:hex(v) for k,v in bindings.items()},original_instructions_modified=False,image_verification='skipped by request')

def build(tree):
    out=tree/'build/pong-crypto18';out.mkdir(parents=True,exist_ok=True)
    source=ROOT/'drivers/SoftwareAES';framework=tree/'.cache/fakeroot/System/Library/Frameworks/Kernel.framework/Versions/A'
    from pong_native_inputs import build_env, native_target, native_arch, native_kernel_flags
    env=build_env();sdk=subprocess.check_output(['xcrun','--sdk','iphoneos','--show-sdk-path'],env=env,text=True).strip()
    flags=['-target',native_target('18.0'),'-isysroot',sdk,'-mkernel','-ffreestanding','-fno-builtin','-fno-stack-protector','-mgeneral-regs-only','-fblocks','-O2',*native_kernel_flags(),'-DKERNEL=1','-DKERNEL_PRIVATE=1','-DXNU_KERNEL_PRIVATE=1','-DARM64_BOARD_CONFIG_PONG=1','-std=gnu++17','-fno-exceptions','-fno-rtti','-I'+str(framework/'PrivateHeaders'),'-I'+str(framework/'Headers'),'-I'+str(tree/'.cache/xnu-work/osfmk'),'-I'+str(tree/'.cache/xnu-work/libkern'),'-I'+str(tree/'.cache/xnu-work/EXTERNAL_HEADERS'),'-I'+str(source),'-Wno-deprecated-declarations']
    original=(source/'NativeAES.cpp').read_text();ref=original[original.index('class NativeAES :'):original.index('// No padding')].replace('NativeAES','PongAESReference')
    reference=out/'reference.cpp';reference.write_text('#include "OriginalAESABI.h"\n'+ref+'''bool PongAESReference::start(IOService *p){return IOService::start(p);}
IOReturn PongAESReference::performAES(void *,void *,task_t,unsigned long long,IOAESIV *,IOAESOperation,IOAESKeyData *,IOAESCompletion,void *){return kIOReturnUnsupported;}
IOReturn PongAESReference::performAES(IOMemoryDescriptor *,IOMemoryDescriptor *,unsigned long long,IOAESIV *,IOAESOperation,IOAESKeyData *,unsigned long long,unsigned long long,IOAESCompletion,void *){return kIOReturnUnsupported;}
''')
    subprocess.run(['xcrun','clang++',*flags,'-c',str(reference),'-o',str(out/'reference.o')],env=env,check=True)
    fixed=json.loads((ROOT/'mac-build/native-ufs/bindings.json').read_text())
    if fixed['build']!='22H374':raise RuntimeError('storage and AES restore mismatch')
    report=derive(out/'reference.o',ROOT/'apple/ipados18-22H374/components/kernelcache.release.ipad7c.decompressed/kernelcache.release.ipad7c.decompressed',int(fixed['fixed_prelink_base'],16))
    (out/'bindings.json').write_text(json.dumps(report,indent=2)+'\n');assembly=out/'bindings.S'
    assembly.write_text(''.join('.globl '+k+'\n.set '+k+', '+v+'\n' for k,v in report['bindings'].items()))
    subprocess.run(['xcrun','clang','-target',native_target('18.0'),'-isysroot',sdk,'-c',str(assembly),'-o',str(out/'bindings.o')],env=env,check=True)
    obj=out/'PongSoftwareAES18.o';subprocess.run(['xcrun','clang++',*flags,'-c',str(source/'PongSoftwareAES18.cpp'),'-o',str(obj)],env=env,check=True)
    from importlib.util import spec_from_file_location,module_from_spec
    spec=spec_from_file_location('pong_power_build',ROOT/'scripts/build-pong-power-native.py');module=module_from_spec(spec);spec.loader.exec_module(module)
    late=module.late_init(obj,'PongSoftwareAES18.cpp','PongSoftwareAESStaticInit')
    return [late,out/'bindings.o']
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--tree',required=True,type=Path);a=p.parse_args();print('\n'.join(map(str,build(a.tree.resolve()))))
