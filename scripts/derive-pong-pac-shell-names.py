#!/usr/bin/env python3
"""Identify native KPI names using a symbol-bearing same-Darwin reference.

Only analysis removes the compiler's function-entry/return PAC shell. All
other instructions, internal control-flow and available string references must
agree uniquely in both images. Reference addresses never enter the result.
This does not strip or change authentication in the emitted kernel.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import struct
import sys
import types


def shell(image, start, end):
    from fileset_shape import checked_shape
    from kc_image import signed
    raw = image.read(start, end-start)
    words = struct.unpack('<'+'I'*(len(raw)//4), raw)
    shape, positions, _, refs = checked_shape(raw, start)
    reverse = {value//4:key//4 for key,value in positions.items()}
    removed = set()
    # BTI and PACIBSP/PACIASP at entry are compiler control-flow framing.
    for i in range(min(2,len(shape))):
        if shape[i] in (0xd503245f,0xd503241f,0xd503249f,0xd50324df,
                        0xd503237f,0xd503233f):
            removed.add(i)
        else:
            break
    signed_entry = any(word in (0xd503237f,0xd503233f) for word in words[:2])
    for i,value in enumerate(shape):
        # Only remove authentication of LR paired with an entry signer and a
        # terminal transfer. AUTI of a general register is never normalized.
        if signed_entry and value in (0xd50323ff,0xd50323bf):
            if i+1<len(shape) and (shape[i+1]&0xfc000000==0x14000000 or shape[i+1]==0xd65f03c0):
                removed.add(i)
    while shape and len(shape)-1 in removed:
        return None
    keep = [i for i in range(len(shape)) if i not in removed]
    remap = {i:j for j,i in enumerate(keep)}
    result=[]
    for i in keep:
        word=shape[i]
        if word in (0xd65f0fff,0xd65f0bff):
            word=0xd65f03c0
        # Recalculate internal branches after removing framing/checks.
        original_index=reverse[i]
        original=words[original_index]
        bits,shift=(26,0) if original&0x7c000000==0x14000000 else \
            (19,5) if original&0xff000010==0x54000000 or original&0x7e000000==0x34000000 else \
            (14,5) if original&0x7e000000==0x36000000 else (0,0)
        if bits:
            mask=(1<<bits)-1
            target=original_index*4+signed((original>>shift)&mask,bits)*4
            if 0<=target<len(raw):
                target_checked=positions.get(target)
                if target_checked is None or target_checked//4 not in remap:
                    return None
                delta=remap[target_checked//4]-remap[i]
                word=(original&~(mask<<shift))|((delta&mask)<<shift)
        result.append(word)
    # Padding is not executable function semantics, but a branch into it is
    # left above and would not match a function of a different length.
    while result and result[-1]==0xd503201f:
        result.pop()
    if len(result)<4:
        return None
    strings=set()
    for _,address,_ in refs:
        value=image.cstring(address)
        if value is not None and len(value)>=4:
            strings.add(value)
    original_positions={offset:remap[checked//4]*4 for offset,checked in positions.items()
                        if checked//4 in remap and remap[checked//4]<len(result)}
    return tuple(result),strings,original_positions


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('unixnu','original','reference','out'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--propagate',action='store_true',
                        help='Also use upstream bidirectional graph/string checks for naming')
    a=parser.parse_args()
    sys.path.insert(0,str(a.unixnu/'kits/XnuPrelink'))
    from kc_image import Image
    container=Image(a.original.read_bytes())
    original=Image(container.data,container.entries['com.apple.kernel'][1])
    reference=Image(a.reference.read_bytes())
    def functions(image):
        ranges=[(s['va'],s['va']+s['filesize']) for s in image.segments
                if s['name'] in ('__TEXT_EXEC','__TEXT_BOOT_EXEC','__KLD','__LAST') and s['filesize']]
        starts=sorted(x for x in image.function_starts() if any(lo<=x<hi for lo,hi in ranges))
        values=defaultdict(list)
        for i,start in enumerate(starts):
            end=min([hi for lo,hi in ranges if lo<=start<hi]+([starts[i+1]] if i+1<len(starts) else []))
            value=shell(image,start,end)
            if value is not None:
                shape,strings,_=value
                values[shape].append((start,strings))
        return values
    left,right=functions(original),functions(reference)
    names=reference.symbols()
    rows=[]
    for shape,items in left.items():
        targets=right.get(shape,[])
        if len(items)!=1 or len(targets)!=1:
            continue
        source,strings=items[0];target,other=targets[0]
        if strings and other and strings!=other:
            continue
        candidates=[x for x in names.get(target,()) if not any(y in x for y in ('.cold.','.llvm.','OUTLINED_FUNCTION'))]
        if not candidates:
            continue
        rows.append(dict(original=hex(source),names=sorted(candidates),instructions=len(shape),
            evidence='Unique bidirectional exact relocated-instruction body after entry/return PAC framing only; internal branches and available strings agree'))
    if a.propagate:
        source=(a.unixnu/'kits/XnuPrelink/fileset_match.py').read_text()
        source=source.replace("hashlib.md5(array('I', shape)).hexdigest()",'tuple(shape)')
        source=source.replace("hashlib.md5(array('I', checked)).hexdigest()",'tuple(checked)')
        module=types.ModuleType('pong_pac_shell_graph');exec(compile(source,'<native-name-graph>','exec'),module.__dict__)
        sides=[module.Side(original,container.fixups(),original.mapped()),
               module.Side(reference,reference.fixups(),reference.mapped())]
        for side in sides:
            for address,fn in side.functions.items():
                value=shell(side.image,address,fn['end'])
                if value is None:continue
                shape,_,positions=value
                side.checked_functions[address]=dict(digest=shape,length=len(shape),
                    refs=[(positions[offset],target) for offset,target in fn['refs'] if offset in positions],
                    calls=[(positions[offset],target) for offset,target in fn['calls'] if offset in positions])
        matcher=module.Matcher(*sides)
        print('PAC-shell exact identities',matcher.anchor_checked_shapes(),flush=True)
        print('String identities',matcher.anchor_strings(),flush=True)
        data={}
        for index in range(30):
            count=matcher.anchor_shapes()+matcher.propagate()
            matcher.pair_data(data)
            count+=matcher.pair_metaclass_getters(data)+matcher.pair_metaclass_vtables(data)+matcher.pair_vtable_users(data)
            count+=matcher.pair_vtables(data)+matcher.anchor_vtables(data)
            count+=matcher.pair_calls()+matcher.pair_data_users(data)+matcher.pair_reference_shapes(data)
            print('Name graph round',index,'additional',count,'total',len(matcher.pairs),flush=True)
            if not count:break
        existing={int(row['original'],16) for row in rows}
        for address,target in matcher.pairs.items():
            if address in existing:continue
            candidates=[x for x in names.get(target,()) if sides[1].named_functions.get(x)==target
                        and not any(y in x for y in ('.cold.','.llvm.','OUTLINED_FUNCTION'))]
            if not candidates:continue
            rows.append(dict(original=hex(address),names=sorted(candidates),
                instructions=sides[0].checked_functions[address]['length'],
                evidence='Same-Darwin native naming reference through upstream '+matcher.how[address]+' checks; reference addresses are not emitted'))
    result=dict(build='22G100',reference_role='names-only',analysis_only=True,
                reference=str(a.reference),functions=rows)
    a.out.parent.mkdir(parents=True,exist_ok=True)
    a.out.write_text(json.dumps(result,indent=2)+'\n')
    print('Unique PAC-shell name identities:',len(rows))


if __name__=='__main__':
    main()
