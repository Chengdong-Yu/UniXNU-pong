#!/usr/bin/env python3
"""Join actual Pong modem MDT pieces without loading a radio or modifying NV.

Firmware stays local. ELF class follows the file, not the Linux driver's
uses_elf64 capability flag. No image hash, verification or device readback.
"""
import argparse
import json
from pathlib import Path
import struct


def prepare(source,out):
    metadata=(source/'modem.mdt').read_bytes()
    if len(metadata)<64 or metadata[:4]!=b'\x7fELF' or metadata[5]!=1:
        raise ValueError('Little-endian Qualcomm ELF metadata required')
    kind=metadata[4]
    if kind==1:
        phoff=struct.unpack_from('<I',metadata,28)[0]
        stride,count=struct.unpack_from('<HH',metadata,42)
        if stride!=32:raise ValueError('Unexpected ELF32 program header')
    elif kind==2:
        phoff=struct.unpack_from('<Q',metadata,32)[0]
        stride,count=struct.unpack_from('<HH',metadata,54)
        if stride!=56:raise ValueError('Unexpected ELF64 program header')
    else:raise ValueError('Unsupported firmware ELF class')
    if not 0<count<=64 or phoff+stride*count>len(metadata):
        raise ValueError('Truncated firmware program headers')
    pieces=[];segments=[];end=0;hashes=0
    for index in range(count):
        if kind==1:typ,offset,va,physical,size,memory,flags,align=struct.unpack_from('<8I',metadata,phoff+stride*index)
        else:typ,flags,offset,va,physical,size,memory,align=struct.unpack_from('<II6Q',metadata,phoff+stride*index)
        if size>memory and typ==1:raise ValueError('Firmware file segment exceeds memory extent')
        if (flags>>24)&7==2:hashes+=1
        if typ==1 and memory and ((flags>>24)&7)!=2:
            segments.append(dict(index=index,physical=physical,memory=memory,relocatable=bool(flags&(1<<27))))
        if not size:continue
        if offset+size>512*1024*1024:raise ValueError('Unbounded modem file extent')
        file=source/f'modem.b{index:02d}'
        if not file.is_file() or file.stat().st_size!=size:raise ValueError('Missing or incomplete actual firmware piece: '+file.name)
        pieces.append((offset,size,file));end=max(end,offset+size)
    if not segments or hashes!=1:raise ValueError('Actual loadable firmware and one authentication segment required')
    low=min(x['physical'] for x in segments)
    high=max((x['physical']+x['memory']+4095)&~4095 for x in segments)
    if low!=0x8bc00000 or high-low>0x13200000:raise ValueError('Firmware does not fit Pong MPSS carveout')
    previous=0
    for offset,size,file in sorted(pieces):
        if offset<previous:raise ValueError('Overlapping firmware file pieces')
        previous=offset+size
    out.mkdir(parents=True,exist_ok=True);destination=out/'modem.mbn'
    with destination.open('wb') as f:
        f.truncate(end)
        for offset,size,file in pieces:
            f.seek(offset)
            with file.open('rb') as source_file:
                while data:=source_file.read(1024*1024):f.write(data)
    destination.chmod(0o600)
    report=dict(board='pong',soc='SM8475',source=str(source),output=str(destination),
        elf_bits=kind*32,program_headers=count,segments=segments,bytes=end,
        firmware_carveout=dict(base=low,bytes=0x13200000),
        private_firmware=True,radio_started=False,EFS_modified=False,images_hashed=False)
    (out/'modem-inputs.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Joined actual Pong modem input:',destination,'ELF',kind*32,'bytes',end)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--firmware',type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args();prepare(a.firmware.resolve(),a.out.resolve())
