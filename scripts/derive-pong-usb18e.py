#!/usr/bin/env python3
"""Derive22G100 USB controller declarations from native signed slot order.

The upstream interface model supplies type declarations only. Its addresses,
private storage offsets and object size never become native bindings. Every
native slot must align with one unambiguous declaration before compiling.
"""
import argparse
import difflib
import json
from pathlib import Path
import struct
import subprocess
import sys
from pong_native_inputs import build_env

ROOT=Path(__file__).resolve().parents[1]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('unixnu','kernel','interface-model','reference-command','hid-parent','out'):
        p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    sys.path.insert(0,str(a.unixnu/'kits/XnuPrelink'))
    from kc_image import Image,scan
    cache=Image(a.kernel.read_bytes())
    entry=Image(cache.data,cache.entries['com.apple.driver.AppleUSBXDCI'][1])
    model=json.loads(a.interface_model.read_text())
    command=json.loads(a.reference_command.read_text());env=build_env()
    # First locate this named native class using only IOService inheritance
    # and its exact name/metaobject registration. The reference is not a bind.
    methods={int(k):v for k,v in model['methods'].items()}
    overrides='''
 void free() override;
 bool init(OSDictionary *properties=nullptr) override;
 IOReturn setProperties(OSObject *) override;
 bool start(IOService *) override;
 void stop(IOService *) override;
 bool terminate(IOOptionBits options=0) override;
 IOWorkLoop *getWorkLoop() const override;
 IOReturn callPlatformFunction(const OSSymbol *,bool,void *,void *,void *,void *) override;
 IOReturn setPowerState(unsigned long,IOService *) override;
 unsigned long maxCapabilityForDomainState(IOPMPowerFlags) override;
 unsigned long initialPowerStateForDomainState(IOPMPowerFlags) override;
 IOReturn powerStateWillChangeTo(IOPMPowerFlags,unsigned long,IOService *) override;
 IOReturn powerStateDidChangeTo(IOPMPowerFlags,unsigned long,IOService *) override;
'''
    inherited_kernel_methods=set()
    def header(size,indices,pure=()):
        text='#pragma once\n#include <IOKit/IOService.h>\nclass AppleUSBXDCI : public IOService {\n OSDeclareAbstractStructors(AppleUSBXDCI)\n'
        selected=[]
        for line in overrides.splitlines(True):
            if any(' '+name+'(' in line for name in inherited_kernel_methods):continue
            selected.append(line)
        text+=f' unsigned char nativePrivate[{size}-sizeof(IOService)];\npublic:\n'+''.join(selected)
        for index in indices:
            row=methods[index]
            text+=f' virtual {row["returns"]} {row["name"]}({row["parameters"]})'+('=0' if index in pure else '')+';\n'
        return text+'};\n'
    def compile(source,obj):
        cmd=command.copy();cmd[cmd.index('-xc++')+1]=str(source);cmd[cmd.index('-o')+1]=str(obj)
        # The selected kernel compilation record has relative generated
        # includes. Keep its original working directory explicit at use.
        with (a.out/(source.stem+'.log')).open('w') as log:
            result=subprocess.run(cmd,env=env,stdout=log,stderr=subprocess.STDOUT)
        if result.returncode:raise RuntimeError('USB reference compile failed: '+str(source))
    source=a.out/'AppleUSBXDCI-reference.cpp'
    source.write_text(header(0x100,list(range(168,len(model['slots']))))+
        'OSDefineMetaClassAndAbstractStructors(AppleUSBXDCI,IOService)\n')
    compile(source,a.out/'reference.o')
    difference=a.out/'native-reference-difference.json'
    def derive(obj,out):
        with (out.with_suffix('.log')).open('w') as log:
            subprocess.run([sys.executable,str(ROOT/'scripts/derive-pong-fileset-parent.py'),
                '--unixnu',str(a.unixnu),'--kernel',str(a.kernel),'--object',str(obj),
                '--out',str(out),'--classname','AppleUSBXDCI','--entry','com.apple.driver.AppleUSBXDCI'],
                env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    derive(a.out/'reference.o',difference)
    located=json.loads(difference.read_text());fixups=cache.fixups();table=int(located['vtable'],16)
    native=[fixups[table+16+i*8] for i in range(located['native_method_slots'])]
    # Some declarations in the newer reference are not overridden by this
    # selected controller: their real entries point into the kernel's own
    # IOService implementation. Inherit those source methods directly.
    # A fabricated parent-name thunk to the discarded original kernel is
    # not an ABI binding, even if its virtual signing discriminator matches.
    import re
    kernel_entry=Image(cache.data,cache.entries['com.apple.kernel'][1])
    for row in located['methods'][:168]:
        if not row['address'] or not any(lo<=int(row['address'],16)<hi for lo,hi in kernel_entry.mapped()):continue
        match=re.search(r'12AppleUSBXDCI(\d+)(.*)',row['name'])
        if match:inherited_kernel_methods.add(match[2][:int(match[1])])

    reference=[int(row[1],16) for row in model['slots']]
    counts=[0]*(len(native)+1);counts[0]=1
    for signature in reference:
        for i in range(len(native),0,-1):
            if native[i-1][3]==signature:counts[i]=min(2,counts[i]+counts[i-1])
    if counts[-1]!=1:raise RuntimeError('Native USB declaration alignment is ambiguous')
    mapping={}
    for tag,i,j,x,y in difflib.SequenceMatcher(a=reference,b=[row[3] for row in native],autojunk=False).get_opcodes():
        if tag=='equal':
            for k in range(j-i):mapping[x+k]=i+k
        elif tag!='delete':raise RuntimeError('Native USB methods need new reviewed declarations')
    if set(mapping)!=set(range(len(native))):raise RuntimeError('Incomplete native USB declaration alignment')
    # Every method selected from the model still has to match the native
    # pointer's signing key and address diversity, not only its16-bit tag.
    if any(row[1]!=1 or row[2]!=0 or row[4]!=1 for row in native):
        raise RuntimeError('USB vtable pointer contract changed')
    meta=int(located['metaclass'],16);begin=int(located['registration'],16)
    starts=entry.function_starts();end=next(x for x in starts if x>begin)
    _,refs,_=scan(cache.read(begin,end-begin),begin);sizes=set()
    for pc,address,kind in refs:
        if kind!='add' or address!=meta:continue
        for word in struct.unpack('<20I',cache.read(pc,80)):
            if word&0xffe0001f==0x52800003:sizes.add((word>>5)&65535)
            if word&0xfc000000==0x94000000:break
    if len(sizes)!=1:raise RuntimeError('Native USB object size registration is ambiguous')
    size=sizes.pop()
    if not 0x100<=size<=0x10000:raise RuntimeError('Unexpected native USB object size')
    # The qualified public IOHIDDevice abstract report-descriptor method
    # identifies this selected kernel's actual pure-virtual failure target.
    # Read the original table again; no foreign address or frequency-based
    # guess may decide which controller methods are abstract.
    hid=json.loads(a.hid_parent.read_text())
    if (hid.get('build'),hid.get('arch'),hid.get('abi_compatible'))!=('22G100','arm64e',True):
        raise RuntimeError('Require a qualified native IOHIDDevice parent')
    abstract=[row for row in hid['methods'] if row['name']=='___cxa_pure_virtual']
    if len(abstract)!=1:raise RuntimeError('Ambiguous abstract HID descriptor method')
    row=abstract[0];pointer=fixups.get(int(hid['vtable'],16)+16+row['slot']*8)
    if not pointer or pointer[0]!=int(row['address'],16) or pointer[2:5]!=(row['key'],row['diversity'],row['address_diversity']):
        raise RuntimeError('Native abstract method does not match current selected image')
    pure_target=pointer[0]
    pure={mapping[i] for i,item in enumerate(native) if item[0]==pure_target}
    if not pure:raise RuntimeError('No native abstract controller methods observed')
    interface=a.out/'OriginalUsbXdciABI.h'
    interface.write_text(header(size,[mapping[i] for i in range(168,len(native))],pure))
    source=a.out/'AppleUSBXDCI-native.cpp'
    source.write_text('#include "OriginalUsbXdciABI.h"\nOSDefineMetaClassAndAbstractStructors(AppleUSBXDCI,IOService)\n')
    compile(source,a.out/'native-reference.o')
    parent=a.out/'native-parent.json';derive(a.out/'native-reference.o',parent)
    result=json.loads(parent.read_text())
    if not result['abi_compatible']:raise RuntimeError('Native USB declaration/PAC check failed')
    (a.out/'interface-report.json').write_text(json.dumps(dict(build='22G100',arch='arm64e',
        native_slots=len(native),native_instance_bytes=size,declaration_alignment=mapping,
        all_native_slot_signing_contracts_match=True,parent=str(parent),
        inherited_source_methods=sorted(inherited_kernel_methods),
        copied_foreign_addresses=False,driver_linked=False,device_qualified=False),indent=2)+'\n')
    print('Native22G100 AppleUSBXDCI interface',len(native),'slots',hex(size),'bytes; runtime driver pending')

if __name__=='__main__':main()
