#!/usr/bin/env python3
"""Build native Pong USB behind the selected22G100 Apple USB device stack."""
import argparse
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
from pong_native_inputs import build_env,input_path
from pong_fileset_parent_bindings import build as bind_parent,validate_owned

ROOT=Path(__file__).resolve().parents[1]


def build(tree,abi_root,kernel,unixnu,out):
    out.mkdir(parents=True,exist_ok=True);env=build_env()
    command_path=tree/'build/pong-kernel-hid/NativeHidInput.command.json'
    hid_parent=tree/'build/pong-kernel-hid/IOHIDDevice.json'
    model=input_path('sheng_source')/'scripts/usb-xdci-24A446.json'
    derived=out/'native-interface'
    with (out/'derive.log').open('w') as log:
        subprocess.run([sys.executable,str(ROOT/'scripts/derive-pong-usb18e.py'),
            '--unixnu',str(unixnu),'--kernel',str(kernel),'--interface-model',str(model),
            '--reference-command',str(command_path),'--hid-parent',str(hid_parent),
            '--out',str(derived)],env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
    sys.path.insert(0,str(unixnu/'kits/XnuPrelink'));from kc_image import Image
    from fileset_emit import prelink_info
    cache=Image(kernel.read_bytes());parent=json.loads((derived/'native-parent.json').read_text())
    _, metadata = prelink_info(cache)
    family_id = 'com.apple.iokit.IOUSBDeviceFamily'
    family_info = next(entry for entry in metadata['_PrelinkInfoDictionary']
                       if entry['CFBundleIdentifier'] == family_id)
    configurator = family_info['IOKitPersonalities'].get('Configuration-standardBringup')
    if configurator != {
        'CFBundleIdentifier': family_id,
        'IOClass': 'IOUSBDeviceConfigurator',
        'IOPersonalityPublisher': family_id,
        'IOProviderClass': 'IOUSBDeviceController',
        'IOPropertyMatch': {'ConfigurationType': 'standardBringup'},
        'DeviceDescription': {'ConfigurationDescriptors': [{'Interfaces': ['AppleUSBMux']}]},
    }:
        raise RuntimeError('Review changed native 22G100 USB configurator')
    (out/'configuration-contract.json').write_text(json.dumps(dict(build='22G100',
        configuration_string='standardBringup',description_owner='original IOUSBDeviceConfigurator',
        personality='Configuration-standardBringup',generated_descriptors=False,
        runtime_qualified=False),indent=2)+'\n')
    rows=parent['methods'];source_class=Image(cache.data,cache.entries[parent['entry']][1])
    def body(slot):
        address=int(rows[slot]['address'],16);end=next(x for x in source_class.function_starts() if x>address)
        return cache.read(address,end-address)
    read=struct.unpack('<4I',body(247));write=struct.unpack('<4I',body(248))
    if read[0]!=0xd503245f or read[1]&0xffc003ff!=0xf9400008 or read[2:]!=(0xb8614900,0xd65f03c0):
        raise RuntimeError('Native controller register read contract changed')
    if write!=(read[0],read[1],0xb8214902,read[3]):raise RuntimeError('Native register write contract differs')
    pointer=((read[1]>>10)&4095)*8;mapping=pointer-8
    free=body(14)
    expected=[0xf9400000|(mapping//8)<<10|(19<<5),
              0xf9000000|(mapping//8)<<10|(19<<5)|31,
              0xf9000000|(pointer//8)<<10|(19<<5)|31]
    free_words=struct.unpack('<'+'I'*(len(free)//4),free)
    if any(word not in free_words for word in expected):raise RuntimeError('Native register map ownership/release changed')
    arm=Image(cache.data,cache.entries['com.apple.driver.AppleUSBXDCIARM'][1]);parameters=[]
    for begin,end in zip(arm.function_starts(),arm.function_starts()[1:]):
        if end-begin!=24:continue
        words=struct.unpack('<6I',cache.read(begin,24))
        if (words[0]!=0xd503245f or words[1]&0x9f00001f!=0x90000008 or
            words[2]&0xffc003ff!=0x3dc00100 or words[3]&0xffe0001f!=0x52800008 or
            words[4:]!=(0x3ca86800,0xd65f03c0)):continue
        pages=((words[1]>>5)&0x7ffff)<<2|((words[1]>>29)&3)
        if pages&(1<<20):pages-=1<<21
        literal=((begin+4)&~4095)+pages*4096+((words[2]>>10)&4095)*16
        defaults=struct.unpack('<4I',cache.read(literal,16));offset=(words[3]>>5)&65535
        parameters.append((begin,offset,defaults))
    offsets={offset for _,offset,_ in parameters}
    if len(offsets)!=1:raise RuntimeError('Native XDCI parameter field is ambiguous')
    parameter=offsets.pop()
    if any(values[2:]!=(4,4) for _,_,values in parameters) or not parameter+16<=int(json.loads((derived/'interface-report.json').read_text())['native_instance_bytes']):
        raise RuntimeError('Review native controller parameter capacity')
    # Apple's SoC variants use four interrupt buffers and their own clock
    # scale. Pong follows Sheng's one-real-IRQ policy, retaining hardware
    # GCTL scale until reset reads it, and derives NUMP from actual RAM width.
    defaults=(1,0,4,4)
    # The native start immediately reads the first parameter after its
    # virtual initializer; the subclass field must be the same one.
    expected_load=0xb9400008|((parameter//4)<<10)|(19<<5)
    if expected_load not in struct.unpack('<'+'I'*(len(body(86))//4),body(86)):
        raise RuntimeError('Native start does not consume the derived parameter block')
    # Native family callers pass the actual bus boolean in w1 and call
    # slot177 with its signed discriminator, on their command gate. The
    # implementation owns initDeviceController/stopDeviceController and
    # invokes this subclass's real POWER_ON/OFF callbacks. It returns the
    # native status via x20 -> x0 (low32 IOReturn). Both POWER_ON and
    # initDeviceController errors are retained there; success clears w20.
    # Classic IOService PM is not registered here.
    bus=body(177);bus_target=int(rows[177]['address'],16)
    bus_words=struct.unpack('<'+'I'*(len(bus)//4),bus)
    required=(0xaa0103f4,0x34000194,0x39474268)
    if any(word not in bus_words for word in required):
        raise RuntimeError('Review changed native goOnBus boolean/state contract')
    on_bus_offset=(required[2]>>10)&4095
    if not all(word in bus_words for word in (0xaa0003f4,0x52800014,0xaa1403e0)):
        raise RuntimeError('Native bus entry must retain and return its real status')
    family=Image(cache.data,cache.entries['com.apple.iokit.IOUSBDeviceFamily'][1])
    signed_call=0xf2e00011|(rows[177]['diversity']<<5);callers=[]
    for begin,end in zip(family.function_starts(),family.function_starts()[1:]):
        raw=cache.read(begin,end-begin);words=struct.unpack('<'+'I'*(len(raw)//4),raw)
        for index,word in enumerate(words):
            if word!=signed_call or index+1>=len(words) or words[index+1]!=0xd73f0911:continue
            before=words[max(0,index-8):index]
            if 0x52800001 in before or 0x52800021 in before:
                callers.append(dict(function=hex(begin),call=hex(begin+index*4),
                    boolean=1 if 0x52800021 in before else 0))
    if {item['boolean'] for item in callers}!={0,1}:
        raise RuntimeError('Native gated USB bus callers did not confirm both boolean inputs')
    (out/'bus-contract.json').write_text(json.dumps(dict(build='22G100',slot=177,
        target=hex(bus_target),signature='IOReturn(AppleUSBXDCI*,bool)',
        native_callers=callers,classic_IOService_PM=False,runtime_qualified=False),indent=2)+'\n')
    header=(derived/'OriginalUsbXdciABI.h').read_text()
    model_data=json.loads(model.read_text())
    for old,name in ((179,'XDCI_KEEP_CONFIGURATIONS'),(267,'XDCI_TRANSPORT_ACTIVE'),(268,'XDCI_POWER_ON'),
                     (269,'XDCI_POWER_OFF'),(270,'XDCI_PARAMETERS'),(275,'XDCI_CONTROLLER_RESET'),
                     (276,'XDCI_PERIODIC_COUNT'),(277,'XDCI_PERIODIC_USAGE'),(278,'XDCI_PERIODIC_SET')):
        header+='\n#define '+name+' '+model_data['methods'][str(old)]['name']+'\n'
    (derived/'OriginalUsbXdciABI.h').write_text(header)
    (out/'PongUsbNativeLayout.h').write_text('''/* Generated from the actual selected native controller accesses. */
#pragma once
namespace PongUsbLayout {
'''+f'constexpr unsigned RegisterMap={mapping},RegisterPointer={pointer},Parameters={parameter},OnBusState={on_bus_offset};\n'+
        'constexpr unsigned InitialParameters[4]={'+','.join(str(x) for x in defaults)+'};\n}\n')
    (out/'layout.json').write_text(json.dumps(dict(build='22G100',register_map=mapping,register_pointer=pointer,
        parameter_block=parameter,parameter_initializers=[hex(item[0]) for item in parameters],defaults=defaults,
        native_initializer_values=[item[2] for item in parameters],
        parent_free_releases_map=True,runtime_qualified=False),indent=2)+'\n')
    command=json.loads(command_path.read_text());source=ROOT/'drivers/PongUsb/PongUsbNative.cpp';obj=out/'PongUsbNative.o'
    command[command.index('-xc++')+1]=str(source);command[command.index('-o')+1]=str(obj)
    command[1:1]=['-mgeneral-regs-only','-I'+str(derived),'-I'+str(out),'-I'+str(ROOT/'drivers/PongPower'),
        '-I'+str(tree/'.cache/xnu-work/osfmk'),'-I'+str(input_path('sheng_source')/'package')]
    (out/'compile-command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'compile.log').open('w') as log:result=subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT)
    if result.returncode:raise RuntimeError('Native USB compile failed: '+str(out/'compile.log'))
    owned=validate_owned(derived/'native-parent.json',obj,'PongUsbXdci')
    spec=importlib.util.spec_from_file_location('power_native',ROOT/'scripts/build-pong-power-native.py')
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    objects=[module.late_init(obj,'PongUsbNative.cpp','PongUsbNativeStaticInit')]
    objects+=bind_parent(derived/'native-parent.json',kernel,unixnu/'kits/XnuPrelink',objects,out,env,extra_functions={'_pong_xdci_go_on_bus':bus_target})
    archive=out/'libPongUsbNative.a';archive.unlink(missing_ok=True)
    subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
    (out/'build-report.json').write_text(json.dumps(dict(build='22G100',arch='arm64e',archive=str(archive),parent=owned,
        transport='native AppleUSBXDCI/IOUSBDeviceFamily/AppleUSBDeviceMux',board='Pong SM8475 NXP/eUSB2/SID0',
        reference='UniXNU/QcomDwc3 native USB controller structure',device_qualified=False),indent=2)+'\n')
    return objects


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('tree','abi-root','kernel','unixnu','out'):p.add_argument('--'+key,type=Path,required=True)
    a=p.parse_args();build(a.tree,a.abi_root,a.kernel,a.unixnu,a.out)
