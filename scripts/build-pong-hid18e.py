#!/usr/bin/env python3
"""Build Pong's kernel HID path against the actual22G100 IOHIDFamily ABI.

Reuse the public IOHIDDevice interface and Sheng's native report path. No
cross-release addresses, runtime signature removal or device interaction.
"""
import argparse
import importlib.util
import json
import struct
from pathlib import Path
import shutil
import subprocess
import sys
from pong_native_inputs import build_env,input_path
from pong_fileset_parent_bindings import build as bind_parent,validate_owned

ROOT=Path(__file__).resolve().parents[1]

def build(tree,abi_root,kernel,unixnu,out):
    out.mkdir(parents=True,exist_ok=True)
    interface=input_path('hid_source')
    for name in ('IOHIDFamily/IOHIDDevice.h','IOHIDSystem/IOKit/hidsystem/IOHIDDescriptorParser.h'):
        if not (interface/name).is_file():raise RuntimeError('Missing pinned HID source: '+str(interface/name))
    include=out/'include'
    for source,relative in ((interface/'IOHIDFamily','IOKit/hid'),(interface/'IOHIDSystem/IOKit/hidsystem','IOKit/hidsystem')):
        destination=include/relative;destination.mkdir(parents=True,exist_ok=True)
        for header in source.glob('*.h'):shutil.copyfile(header,destination/header.name)
    env=build_env()
    sdk=Path(subprocess.check_output(['xcrun','--sdk','macosx','--show-sdk-path'],env=env,text=True).strip())
    (include/'IOKit/hidevent').mkdir(parents=True,exist_ok=True)
    shutil.copyfile(include/'IOKit/hid/IOHIDEventService.h',include/'IOKit/hidevent/IOHIDEventService.h')
    base=json.loads((abi_root/'storage-arm64e/compile-command.json').read_text())
    base[1:1]=['-mgeneral-regs-only','-I'+str(tree/'.cache/xnu-work/bsd'),'-I'+str(include),'-I'+str(ROOT/'kits/PongPlatform24/input'),'-I'+str(out),'-I'+str(include/'IOKit/hid'),
        '-I'+str(tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_PONG/iokit/DEVELOPMENT'),
        '-idirafter',str(sdk/'System/Library/Frameworks/Kernel.framework/Versions/A/Headers')]
    def compile(source,obj,c=False):
        command=base.copy();command[command.index('-xc++')+1]=str(source);command[command.index('-o')+1]=str(obj)
        if c:
            command=[x for x in command if x not in ('-fapple-kext','-fsized-deallocation') and not x.startswith('-std=')]
            command[command.index('-xc++')]='-xc';command[command.index('--driver-mode=g++')]='--driver-mode=gcc'
        (out/(source.stem+'.command.json')).write_text(json.dumps(command,indent=2)+'\n')
        with (out/(source.stem+'.log')).open('w') as log:
            result=subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT)
        if result.returncode:raise RuntimeError('Kernel HID compile failed: '+str(out/(source.stem+'.log')))
    reference=out/'IOHIDDevice-reference.cpp'
    reference.write_text('#include <IOKit/hid/IOHIDDevice.h>\nOSDefineMetaClassAndAbstractStructors(IOHIDDevice,IOService)\n')
    compile(reference,out/'reference.o')
    parent=out/'IOHIDDevice.json'
    with (out/'parent-derive.log').open('w') as log:
        subprocess.run([sys.executable,str(ROOT/'scripts/derive-pong-fileset-parent.py'),
            '--unixnu',str(unixnu),'--kernel',str(kernel),'--object',str(out/'reference.o'),
            '--out',str(parent),'--classname','IOHIDDevice','--entry','com.apple.iokit.IOHIDFamily'],
            env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    if not json.loads(parent.read_text())['abi_compatible']:raise RuntimeError('HID parent PAC signature mismatch')
    family_parents={}
    for classname,superclass in (('IOHIDEventDriver','IOHIDEventService'),('IOHIDEventService','IOService')):
        source=out/(classname+'-reference.cpp')
        source.write_text('#include <IOKit/IOService.h>\n#undef KERNEL_PRIVATE\n#define KERNEL_PRIVATE 0\n#include <IOKit/hid/'+classname+'.h>\nOSDefineMetaClassAndStructors('+classname+','+superclass+')\n')
        obj=out/(classname+'-reference.o');compile(source,obj)
        target=out/(classname+'.json')
        with (out/(classname+'-derive.log')).open('w') as log:
            subprocess.run([sys.executable,str(ROOT/'scripts/derive-pong-fileset-parent.py'),
                '--unixnu',str(unixnu),'--kernel',str(kernel),'--object',str(obj),
                '--out',str(target),'--classname',classname,'--entry','com.apple.iokit.IOHIDFamily'],
                env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
        if not json.loads(target.read_text())['abi_compatible']:raise RuntimeError('Native event parent ABI differs: '+classname)
        family_parents[classname]=target
    # Apple's public event class omits the private event-types header from
    # this source distribution. Project only its field/virtual declarations,
    # preserving source order. Every37 method signatures is checked against
    # the actual selected image before any caller uses this interface.
    source=(interface/'IOHIDFamily/IOHIDEvent.h').read_text()
    fields=source[source.index('    IOHIDEventData *    _data;'):source.index('    bool initWithCapacity')]
    methods=source[source.index('    virtual void            appendChild'):source.index('    inline  IOOptionBits    getOptions')]
    methods=methods.replace('    OSArray*                getChildren();','')
    event_header=source[:source.index('#ifndef')]+\
        '#pragma once\n#include <libkern/c++/OSObject.h>\n#include <libkern/c++/OSArray.h>\n#include <IOKit/IOTypes.h>\nstruct IOHIDEventData;\n'+\
        'typedef uint32_t IOHIDEventType;\ntypedef uint32_t IOHIDEventField;\ntypedef uint16_t IOHIDEventPhaseBits;\nenum IOHIDEventTimestampType : uint32_t;\ntypedef double IOHIDDouble;\n'+\
        'class IOHIDEvent : public OSObject {\n OSDeclareAbstractStructors(IOHIDEvent)\n'+fields+'public:\n'+methods+\
        ' OSArray *pongChildren() const {return _children;}\n};\n'
    (out/'PongHidEventABI.h').write_text(event_header)
    event_source=out/'IOHIDEvent-reference.cpp'
    event_source.write_text('#include "PongHidEventABI.h"\nOSDefineMetaClassAndStructors(IOHIDEvent,OSObject)\n')
    compile(event_source,out/'IOHIDEvent-reference.o')
    event_parent=out/'IOHIDEvent.json'
    with (out/'IOHIDEvent-derive.log').open('w') as log:
        subprocess.run([sys.executable,str(ROOT/'scripts/derive-pong-fileset-parent.py'),
            '--unixnu',str(unixnu),'--kernel',str(kernel),'--object',str(out/'IOHIDEvent-reference.o'),
            '--out',str(event_parent),'--classname','IOHIDEvent','--minimum-slots','16',
            '--entry','com.apple.iokit.IOHIDFamily'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    event=json.loads(event_parent.read_text())
    if not event['abi_compatible']:raise RuntimeError('Native event caller ABI differs')
    sys.path.insert(0,str(unixnu/'kits/XnuPrelink'))
    from kc_image import Image
    cache=Image(kernel.read_bytes())
    append=next(int(row['address'],16) for row in event['methods'] if '11appendChild' in row['name'])
    prefix=struct.unpack('<16I',cache.read(append,64))
    # Before any call/native mutation of x0, appendChild loads its existing
    # child array through [x0,#24]. This independently checks the public
    # field layout used by the inline read; no private offset is guessed.
    if 0xaa0003f3 not in prefix or 0xf9400c00 not in prefix:
        raise RuntimeError('Native IOHIDEvent child-array access changed')

    objects=[]
    for name in ('NativeHidInput.cpp','PongHidStart.cpp','PongInputTransport.c','PongHidEventDriver.cpp'):
        obj=out/(Path(name).stem+'.o');compile(ROOT/'kits/PongPlatform24/input'/name,obj,name.endswith('.c'));objects.append(obj)
    owned=validate_owned(parent,objects[0],'NativeHidInput')
    spec=importlib.util.spec_from_file_location('pong_power_build',ROOT/'scripts/build-pong-power-native.py')
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    validate_owned(family_parents['IOHIDEventDriver'],objects[3],'PongHidEventDriver')
    objects[3]=module.late_init(objects[3],'PongHidEventDriver.cpp','PongHidEventDriverStaticInit')
    objects[0]=module.late_init(objects[0],'NativeHidInput.cpp','NativeHidInputStaticInit')
    objects+=bind_parent(parent,kernel,unixnu/'kits/XnuPrelink',objects,out,env)
    for target in family_parents.values():objects+=bind_parent(target,kernel,unixnu/'kits/XnuPrelink',objects,out,env)
    archive=out/'libPongKernelHid.a';archive.unlink(missing_ok=True)
    subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
    (out/'build-report.json').write_text(json.dumps(dict(build='22G100',arch='arm64e',archive=str(archive),
        parent=owned,hardware='Pong Goodix Berlin-D/PMIC',upstream='ShengHidInput native IOHIDDevice reports',
        edge_gestures_qualified=False,device_qualified=False),indent=2)+'\n')
    return objects

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('tree','abi-root','kernel','unixnu','out'):p.add_argument('--'+key,type=Path,required=True)
    a=p.parse_args();build(a.tree,a.abi_root,a.kernel,a.unixnu,a.out)
