#!/usr/bin/env python3
"""Join Pong's original signed IPA5.1 MDT pieces; no device I/O or hashes."""
import argparse
import json
from pathlib import Path
import struct


def prepare(source, out):
    metadata=(source/'ipa_fws.mdt').read_bytes()
    if metadata[:6]!=b'\x7fELF\x01\x01':
        raise ValueError('Pong IPA firmware requires actual little-endian ELF32 input')
    offset=struct.unpack_from('<I',metadata,28)[0]
    stride,count=struct.unpack_from('<HH',metadata,42)
    if stride!=32 or not 0<count<=16 or offset+count*stride>len(metadata):
        raise ValueError('Incomplete actual IPA firmware headers')
    pieces=[];segments=[];end=0
    for i in range(count):
        kind,position,va,pa,size,memory,flags,align=struct.unpack_from('<8I',metadata,offset+i*stride)
        if kind==1 and memory and ((flags>>24)&7)!=2:
            if not flags&(1<<27) or pa+memory>0x10000 or size>memory:
                raise ValueError('IPA firmware exceeds Pong reserved64KiB or is not relocatable')
            segments.append(dict(index=i,physical_offset=pa,bytes=memory,virtual=va))
        if size:
            part=source/f'ipa_fws.b{i:02d}'
            if not part.is_file() or part.stat().st_size!=size or position+size>0x80000:
                raise ValueError('Missing/incomplete actual IPA firmware piece: '+part.name)
            pieces.append((position,part));end=max(end,position+size)
    if not segments:raise ValueError('No actual IPA loadable segments')
    out.mkdir(parents=True,exist_ok=True);target=out/'ipa_fws.mbn'
    with target.open('wb') as f:
        f.truncate(end)
        for position,part in pieces:f.seek(position);f.write(part.read_bytes())
    target.chmod(0o600)
    (out/'ipa-inputs.json').write_text(json.dumps(dict(board='pong',soc='SM8475',
        source=str(source),output=str(target),bytes=end,segments=segments,
        reserved_base='0x8b900000',reserved_bytes=0x10000,pas_id=15,
        source_private=True,device_written=False,hashes_computed=False),indent=2)+'\n')
    print('Joined original Pong IPA5.1 firmware:',target,'bytes',end)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--firmware',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
    a=p.parse_args();prepare(a.firmware.resolve(),a.out.resolve())
