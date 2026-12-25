#!/usr/bin/env python3
"""Identify a native arm64e parent by every PAC method discriminator and class registration.

Reference object is compiled from the selected interface source against this
kernel SDK. Class-name and metaobject references disambiguate derived tables.
No kernel image hash, runtime signature removal or cross-release address reuse.
"""
import argparse
import bisect
import json
from pathlib import Path
import struct
import sys


def reference_slots(path, classname, minimum=150):
    b = path.read_bytes()
    if struct.unpack_from('<II', b) != (0xfeedfacf, 0x100000c) or struct.unpack_from('<I',b,8)[0]&0xffffff != 2:
        raise RuntimeError('Compile a real arm64e reference object')
    commands, at = [], 32
    for _ in range(struct.unpack_from('<I',b,16)[0]):
        kind, size = struct.unpack_from('<II',b,at)
        commands.append((kind,at,size))
        at += size
    sc = next(at for kind,at,size in commands if kind==2)
    so,count,st,_ = struct.unpack_from('<4I',b,sc+8)
    symbols = []
    for i in range(count):
        ix,kind,_,_,value = struct.unpack_from('<IBBHQ',b,so+i*16)
        symbols.append((b[st+ix:b.index(0,st+ix)].decode(),value,kind))
    table = next(value for name,value,kind in symbols if name=='__ZTV'+str(len(classname))+classname)
    entries = {}
    for kind,at,size in commands:
        if kind != 0x19:
            continue
        for i in range(struct.unpack_from('<I',b,at+64)[0]):
            s = at+72+i*80
            va,sz,off = struct.unpack_from('<QQI',b,s+32)
            if not va <= table < va+sz:
                continue
            ro,rc = struct.unpack_from('<II',b,s+56)
            for j in range(rc):
                address,word = struct.unpack_from('<II',b,ro+j*8)
                if word>>27&1 and word>>25&3==3 and word>>28==11:
                    raw = struct.unpack_from('<Q',b,off+address)[0]
                    entries[va+address] = dict(name=symbols[word&0xffffff][0],
                        diversity=raw>>32&65535, key=raw>>49&3, address_diversity=raw>>48&1)
    result = []
    while table+16+len(result)*8 in entries:
        result.append(entries[table+16+len(result)*8])
    if len(result)<minimum or len(result)>512:
        raise RuntimeError('Unexpected source parent vtable extent')
    return result


def derive(a):
    sys.path.insert(0,str(a.unixnu/'kits/XnuPrelink'))
    from kc_image import Image, scan
    rows = reference_slots(a.object,a.classname,a.minimum_slots)
    cache = Image(a.kernel.read_bytes())
    entry = Image(cache.data,cache.entries[a.entry][1])
    fixups = cache.fixups()
    ranges = [(s['va'],s['va']+s['size']) for s in entry.segments if s['name'] in ('__DATA_CONST','__AUTH_CONST')]
    candidates = []
    # Derived classes can share an entire inherited prefix. A parent table
    # ends here; an otherwise identical prefix with extra virtuals is not it.
    def extent(site):
        count = 0
        while (pointer:=fixups.get(site+count*8)) and pointer[1] == 1:
            count += 1
        return count
    for site,first in fixups.items():
        if not any(lo<=site<hi for lo,hi in ranges) or first[1]!=1 or first[2:4]!=(rows[0]['key'],rows[0]['diversity']):
            continue
        if all((ptr:=fixups.get(site+i*8)) and ptr[1]==1 and ptr[2]==r['key']
               and ptr[3]==r['diversity'] and ptr[4]==r['address_diversity'] for i,r in enumerate(rows)):
            if extent(site) == len(rows):
                candidates.append(site-16)
    exact_abi = bool(candidates)
    if not candidates:
        # Find the native class for an ABI-difference report, using only
        # inherited slots. Do not turn mismatched signatures into bindings.
        inherited = [(i,row) for i,row in enumerate(rows[:168])
                     if a.classname not in row['name'] and i not in (0,1,7)]
        for site,first in fixups.items():
            if not any(lo<=site<hi for lo,hi in ranges) or first[1]!=1 or first[2:4]!=(rows[0]['key'],rows[0]['diversity']):
                continue
            if all((ptr:=fixups.get(site+i*8)) and ptr[1]==1 and ptr[2:5]==(
                    row['key'],row['diversity'],row['address_diversity']) for i,row in inherited):
                candidates.append(site-16)
    meta_slot = next(i for i,row in enumerate(rows) if '12getMetaClassEv' in row['name'])
    metas = {}
    for table in candidates:
        getter = fixups[table+16+meta_slot*8][0]
        _, refs, _ = scan(cache.read(getter,16),getter)
        values = {value for _,value,kind in refs if kind=='add'}
        if len(values)==1:
            metas[table] = next(iter(values))
    names, offset = [], 0
    needle = a.classname.encode()+b'\0'
    while (offset:=cache.data.find(needle,offset))>=0:
        for section in entry.sections:
            if section['name']!='__cstring':
                continue
            segment = next(s for s in entry.segments if s['va']<=section['va']<s['va']+s['size'])
            lo = segment['fileoff']+section['va']-segment['va']
            if lo<=offset<lo+section['size']:
                names.append(section['va']+offset-lo)
        offset += len(needle)
    evidence = {}
    starts = entry.function_starts()
    for i,begin in enumerate(starts[:-1]):
        end = starts[i+1]
        if end-begin>65536:
            continue
        _, refs, _ = scan(cache.read(begin,end-begin),begin)
        # One initializer can register several classes. Require the actual
        # adjacent x0=meta / x1=class-name arguments, not merely two addresses
        # somewhere inside that initializer.
        for name_pc,address,kind in refs:
            if address not in names or kind != 'add':
                continue
            if struct.unpack('<I',cache.read(name_pc,4))[0]&31 != 1:
                continue
            for meta_pc,meta_address,meta_kind in refs:
                if not 0 < name_pc-meta_pc <= 24 or meta_kind != 'add':
                    continue
                register=struct.unpack('<I',cache.read(meta_pc,4))[0]&31
                if register:
                    # LTO can keep the metaobject in a callee-saved register
                    # before setting x0 immediately before OSMetaClass's ctor.
                    tail=cache.read(name_pc+4,min(32,end-name_pc-4))
                    words=struct.unpack('<'+'I'*(len(tail)//4),tail)
                    before_call=[]
                    for word in words:
                        if word&0xfc000000==0x94000000:break
                        before_call.append(word)
                    if 0xaa0003e0|(register<<16) not in before_call:
                        continue
                for table,meta in metas.items():
                    if meta == meta_address:
                        evidence[table] = begin
    if len(evidence)!=1:
        raise RuntimeError('Native class registration is ambiguous: '+repr({hex(k):hex(v) for k,v in evidence.items()}))
    table = next(iter(evidence))
    mismatches = [dict(slot=i,name=row['name'],expected=row,actual=fixups.get(table+16+i*8))
                  for i,row in enumerate(rows) if not (ptr:=fixups.get(table+16+i*8))
                  or ptr[1:5]!=(1,row['key'],row['diversity'],row['address_diversity'])]
    result = dict(build='22G100',arch='arm64e',entry=a.entry,classname=a.classname,
        method_slots=len(rows),vtable=hex(table),metaclass=hex(metas[table]),
        registration=hex(evidence[table]),discriminator_candidates=len(candidates),
        evidence='all method PAC discriminators/address diversity plus exact class-name/metaobject registration',
        image_verification='skipped by request',runtime_qualified=False,
        abi_compatible=not bool(mismatches),abi_mismatches=mismatches)
    result['reference_method_slots']=len(rows)
    result['native_method_slots']=extent(table+16)
    # A different native table length is an ABI difference report, never
    # a usable binding. Keep absent slots explicit instead of failing while
    # trying to dereference a slot from the newer reference interface.
    result['abi_compatible'] &= result['native_method_slots']==len(rows)
    result['methods'] = [dict(slot=i,**row,
        address=hex(pointer[0]) if (pointer:=fixups.get(table+16+i*8)) else None)
        for i,row in enumerate(rows)]
    constructors=[]
    for begin,end in zip(starts,starts[1:]):
        if not 32 <= end-begin <= 128:
            continue
        calls,refs,shape=scan(cache.read(begin,end-begin),begin)
        if (any(address in names for _,address,_ in refs) and len(calls)==1
                and any(word&0xfffffc00==0xdac10800 for word in shape)):
            constructors.append((begin,tuple(shape)))
    if constructors and len({shape for _,shape in constructors})==1:
        result['metaclass_constructor']=hex(constructors[0][0])
    a.out.parent.mkdir(parents=True,exist_ok=True)
    a.out.write_text(json.dumps(result,indent=2)+'\n')
    print(a.classname,len(rows),'slots',hex(table),'meta',hex(metas[table]))


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('unixnu','kernel','object','out'):
        p.add_argument('--'+name,required=True,type=Path)
    p.add_argument('--classname',required=True)
    p.add_argument('--minimum-slots',type=int,default=150,choices=range(16,513))
    p.add_argument('--entry',required=True)
    derive(p.parse_args())
