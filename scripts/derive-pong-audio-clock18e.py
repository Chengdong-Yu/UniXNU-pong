#!/usr/bin/env python3
"""Derive the selected native CoreAudio clock handoff input, without execution.

Only22G100's qualified image UUID/getter/literal are accepted. Original
restore/cache bytes and generated addresses remain local build inputs.
"""
import argparse
import json
import mmap
from pathlib import Path
import struct

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--cache-directory',type=Path,required=True)
p.add_argument('--output-directory',type=Path,required=True)
a=p.parse_args();maps=[];files=[];main=None
for path in sorted(a.cache_directory.glob('dyld_shared_cache_arm64e*')):
    if path.suffix in ('.symbols','.atlas'):continue
    f=path.open('rb');data=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ);files.append((f,data))
    if path.name=='dyld_shared_cache_arm64e':main=data
    offset,count=struct.unpack_from('<II',data,16)
    if count>256:raise RuntimeError('Unbounded native cache mapping table')
    for i in range(count):
        start,size,fo,_,_=struct.unpack_from('<QQQII',data,offset+i*32)
        maps.append((start,start+size,fo,data))
def read(address,size):
    for start,end,fo,data in maps:
        if start<=address and address+size<=end:return data[fo+address-start:fo+address-start+size]
    raise RuntimeError('Unbacked CoreAudio clock input')
if main is None:raise RuntimeError('Require selected native arm64e cache')
offset,count=struct.unpack_from('<II',main,448);headers=[]
if count>65536:raise RuntimeError('Unbounded native cache image table')
for i in range(count):
    address,_,_,name,_=struct.unpack_from('<QQQII',main,offset+i*32)
    end=main.find(b'\0',name,name+4096)
    if main[name:end]==b'/System/Library/Frameworks/CoreAudio.framework/CoreAudio':headers.append(address)
if len(headers)!=1:raise RuntimeError('Require one original CoreAudio image')
header=headers[0];raw=read(header,32);magic,_,_,_,commands,bytes_=struct.unpack_from('<6I',raw)
if magic!=0xfeedfacf or commands>256 or bytes_>16384:raise RuntimeError('Invalid CoreAudio image')
at=32;uuid_offset=None
for _ in range(commands):
    cmd,size=struct.unpack('<II',read(header+at,8))
    if size<8 or at+size>32+bytes_:raise RuntimeError('Invalid native command extent')
    if cmd==0x1b:
        if uuid_offset is not None or size!=24:raise RuntimeError('Ambiguous CoreAudio identity')
        uuid_offset=at+8
    at+=size
uuid=read(header+uuid_offset,16) if uuid_offset is not None else b''
if uuid.hex()!='59906fbd92ab3793b148576cd8aea4c2':raise RuntimeError('Review selected CoreAudio version')
getter=header+0x2ecf40;words=struct.unpack('<3I',read(getter,12));adrp,load,ret=words
if (adrp&0x9f000000)!=0x90000000 or (load&0xffc00000)!=0xfd400000 or (load>>5)&31!=adrp&31 or ret!=0xd65f03c0:
    raise RuntimeError('Review actual host clock getter ABI')
pages=((adrp>>5)&0x7ffff)<<2|((adrp>>29)&3)
if pages&(1<<20):pages-=1<<21
constant=(getter&~4095)+pages*4096+((load>>10)&4095)*8
if struct.unpack('<Q',read(constant,8))[0]!=0x4176e36000000000:raise RuntimeError('Require original24MHz clock literal')
out=a.output_directory;out.mkdir(parents=True,exist_ok=True)
(out/'PongNativeAudioClock.h').write_text('''/* Generated from selected original22G100 CoreAudio, no image execution. */
#pragma once
namespace PongNativeAudioClock {
'''+f'constexpr uint64_t Header={header:#x}ull,Getter={getter:#x}ull,Constant={constant:#x}ull;\n'+
f'constexpr unsigned UuidOffset={uuid_offset};\n'+
'constexpr uint8_t Uuid[16]={'+','.join(hex(v) for v in uuid)+'};\n'+
'constexpr uint32_t GetterWords[3]={'+','.join(hex(v) for v in words)+'};\n}\n')
(out/'native-audio-clock.json').write_text(json.dumps(dict(build='22G100',image_uuid=uuid.hex(),
    header=hex(header),getter=hex(getter),constant=hex(constant),uuid_offset=uuid_offset,
    getter_words=[hex(v) for v in words],physical_timer_source='native mach timebase',device_qualified=False),indent=2)+'\n')
for f,data in files:data.close();f.close()
print('Derived selected22G100 CoreAudio clock contract')
