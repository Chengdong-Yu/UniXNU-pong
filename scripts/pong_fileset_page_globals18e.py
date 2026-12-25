"""Identify Darwin24 page geometry by its actual native bootstrap stores.

Zero-initialized constants do not carry identity, and object-order offsets
across RELEASE/DEVELOPMENT layouts cannot name a page-shift variable. Follow
arm_init's paired stores of the native page shift instead. No image hashes or
cached addresses are used; a changed sequence requires renewed source review.
"""
import struct


def derive(cache, native, functions):
    from kc_image import Image, signed
    entry=Image(cache.data,cache.entries['com.apple.kernel'][1])
    candidates=[int(address,16) for address,value in functions.items()
                if value.get('name')=='_arm_init' and not value.get('addend',0)]
    if len(candidates)!=1:
        raise RuntimeError('A unique source-identified native arm_init is required')
    begin=candidates[0]
    starts=entry.function_starts()
    if begin not in starts:raise RuntimeError('Native arm_init is not a function entry')
    end=next(address for address in starts if address>begin)
    code=entry.read(begin,end-begin)
    words=struct.unpack('<'+'I'*(len(code)//4),code)
    found=[]
    for index,word in enumerate(words[:-4]):
        # mov wN,#14; adrp xB; str wN,[xB,#...]; adrp xB; str wN,[xB,#...]
        # Public arm_init sets PAGE_SHIFT_CONST then page_shift_user32 here.
        if word&0xffffffe0!=0x528001c0:continue
        value_register=word&31;targets=[]
        for distance in (1,3):
            adrp,store=words[index+distance:index+distance+2]
            if adrp&0x9f000000!=0x90000000 or store&0xffc00000!=0xb9000000 or \
                    store&31!=value_register or (store>>5)&31!=adrp&31:
                break
            pc=begin+(index+distance)*4
            page=(pc&~4095)+(signed(((adrp>>5)&0x7ffff)<<2|((adrp>>29)&3),21)<<12)
            targets.append(page+((store>>10)&4095)*4)
        if len(targets)!=2:continue
        sections=[entry.section(target) for target in targets]
        if not sections[0] or not sections[1] or \
                sections[0]['segment']!='__DATA_CONST' or sections[1]['segment']!='__DATA':
            continue
        found.append((begin+index*4,targets))
    if len(found)!=1:raise RuntimeError('Review changed native page-shift bootstrap sequence')
    site,targets=found[0]
    names={name:address for address,items in native.symbols().items() for name in items}
    # Independently require APFS to consume the first variable through its GOT.
    # That load drives UPL page counts/shifts in the actual retained filesystem.
    apfs=Image(cache.data,cache.entries['com.apple.filesystems.apfs'][1])
    apfs_ranges=apfs.mapped();fixups=cache.fixups()
    consumers=[address for address,pointer in fixups.items() if pointer[0]==targets[0] and
               any(lo<=address<hi for lo,hi in apfs_ranges)]
    if not consumers:raise RuntimeError('Native APFS no longer consumes the bootstrap page shift')
    result=[]
    for original,name in zip(targets,('_PAGE_SHIFT_CONST','_page_shift_user32')):
        if name not in names:raise RuntimeError('Source page global missing: '+name)
        result.append(dict(original=hex(original),native=hex(names[name]),name=name,
            evidence='Native arm_init paired MOV14/ADRP/STR32 stores; public arm_init PAGE_SHIFT_CONST/page_shift_user32 order',
            bootstrap_site=hex(site),apfs_shift_slots=[hex(value) for value in consumers]))
    return result


def require(cache,native,payload):
    result=derive(cache,native,payload['functions'])
    for row in result:
        bound=payload['data'].get(row['original'],{})
        if bound.get('native')!=row['native'] or bound.get('name')!=row['name']:
            raise RuntimeError('Native page geometry binding mismatch: '+row['name'])
    return result
