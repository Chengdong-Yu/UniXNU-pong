#!/usr/bin/env python3
"""Derive fresh22G100 kernel imports with upstream's instruction/ABI matcher.

No image hashes, cached input qualification or reviewed maps from another OS.
Normalized instruction tuples are compared directly. Results are migration
analysis only; unresolved imports cannot be treated as a bootable collection.
"""
import argparse
import json
from pathlib import Path
import sys
import types


def bind_native_log_abi(cache, names, matcher):
    """Keep the selected22G100 variadic and va_list log imports distinct.

    The RELEASE kernel inlines the common formatter into both exports.
    Older reference maps named both IOLog; the source DEVELOPMENT kernel
    keeps two wrappers. USBDeviceMux passes its existing va_list in x1,
    whereas IOLog starts a new list at the caller's stack. Binding the
    former to the latter reads unrelated stack words as format arguments.
    Qualify the original argument setup and its actual native USB caller
    before superseding those historical naming inputs.
    """
    import struct
    from kc_image import Image, scan
    ordinary, listed = 0xfffffff0087c5134, 0xfffffff0087c524c
    kernel = Image(cache.data, cache.entries['com.apple.kernel'][1])
    if not {ordinary, listed}.issubset(kernel.function_starts()):
        raise RuntimeError('Review changed native22G100 logging exports')
    words = lambda address, count: struct.unpack('<'+'I'*count, cache.read(address, count*4))
    # Both functions preserve format in x19. One constructs a va_list
    # from the original caller frame; the other preserves incoming x1.
    if (words(ordinary, 7)[-1] != 0xaa0003f3 or
            words(ordinary+0x34, 3) != (0x910043a8, 0xa900ffe8, 0xf9000fe8) or
            words(listed, 7)[-1] != 0xaa0003f3 or
            words(listed+0x34, 1) != (0xa90007ff,)):
        raise RuntimeError('Review changed native IOLog/IOLogv argument ABI')
    label = 'com.apple.driver.AppleUSBDeviceMux'
    if label not in cache.entries:
        raise RuntimeError('Require selected native USB log consumer')
    usb = Image(cache.data, cache.entries[label][1])
    consumers = []
    starts = usb.function_starts()
    for begin, end in zip(starts, starts[1:]):
        if end-begin > 4096:
            continue
        calls, _, _ = scan(usb.read(begin, end-begin), begin)
        for pc, target, *_ in calls:
            if target == listed and pc >= begin+12 and words(pc-12, 3) == (0xf9400fe1, 0xf90007e1, 0xaa1403e0):
                consumers.append(hex(pc))
    if len(consumers) != 1 or any(name not in names for name in ('_IOLog', '_IOLogv')):
        raise RuntimeError('Native va_list log consumer is absent or ambiguous')
    for original, symbol in ((ordinary, '_IOLog'), (listed, '_IOLogv')):
        previous = matcher.pairs.pop(original, None)
        matcher.how.pop(original, None)
        if previous is not None and matcher.reverse.get(previous) == original:
            matcher.reverse.pop(previous)
        matcher.bind(original, names[symbol], 'reviewed')
    return dict(IOLog=hex(ordinary), IOLogv=hex(listed), va_list_consumers=consumers,
                argument_ABI='caller-stack variadic versus existing x1 va_list')


def bind_usb_meta_getter(cache,native,names,matcher):
    """Bind the native class-parent getter used by Apple's USB log policy.

    A generic pointer-field leaf is not a naming anchor by shape alone.
    Require its actual USB consumer to call the already-named class-name
    getter on the same metaobject, then replace it with this parent pointer
    for the next loop iteration. Both images keep the public field contract.
    """
    import struct
    symbol='__ZNK11OSMetaClass13getSuperClassEv'
    classname='__ZNK11OSMetaClass12getClassNameEv'
    source=names.get(symbol)
    if not source or classname not in names or 'com.apple.driver.usb.AppleUSBCommon' not in cache.entries:
        return None
    leaf=struct.pack('<3I',0xd503245f,0xf9400800,0xd65f03c0)
    if native.read(source,12)!=leaf:
        raise RuntimeError('Review changed public OSMetaClass superclass getter')
    class_getters={original for original,target in matcher.pairs.items() if target==names[classname]}
    if not class_getters:return None
    from kc_image import Image,scan
    image=Image(cache.data,cache.entries['com.apple.driver.usb.AppleUSBCommon'][1])
    candidates={}
    for begin,end in zip(image.function_starts(),image.function_starts()[1:]):
        if end-begin>4096:continue
        calls,_,_=scan(cache.read(begin,end-begin),begin)
        for pc,target,_ in calls:
            if target in class_getters:continue
            try:
                if cache.read(target,12)!=leaf:continue
            except (ValueError,KeyError):continue
            argument=struct.unpack('<I',cache.read(pc-4,4))[0]
            # MOV x0,xN (callee-saved metaobject), then CBZ result,
            # MOV xN,x0 and a conditional backward branch into the loop.
            if argument&0xffe0ffff!=0xaa0003e0:continue
            reg=(argument>>16)&31
            if not 19<=reg<=28:continue
            tail=struct.unpack('<4I',cache.read(pc+4,16))
            if tail[0]&0xff00001f!=0xb4000000 or tail[1]!=(0xaa0003e0|reg):continue
            if tail[3]&0xff000010!=0x54000000:continue
            displacement=(tail[3]>>5)&0x7ffff
            if displacement&(1<<18):displacement-=1<<19
            loop=pc+16+displacement*4
            name_calls=[name_pc for name_pc,name_target,_ in calls
                if name_target in class_getters and loop<=name_pc<pc and
                   struct.unpack('<I',cache.read(name_pc-4,4))[0]==argument]
            if len(name_calls)==1:candidates[target]=dict(consumer=hex(begin),class_name_call=hex(name_calls[0]),parent_call=hex(pc))
    if len(candidates)!=1:
        raise RuntimeError('Native USB superclass getter is ambiguous: '+repr(candidates))
    original,evidence=next(iter(candidates.items()))
    matcher.bind(original,source,'reviewed')
    return dict(original=hex(original),native=hex(source),name=symbol,evidence=evidence)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--unixnu', required=True, type=Path)
    p.add_argument('--original', required=True, type=Path)
    p.add_argument('--native', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    p.add_argument('--reference-kernel',type=Path)
    p.add_argument('--reference-map',type=Path)
    p.add_argument('--extra-reference',nargs=2,type=Path,action='append',default=[],
                   metavar=('KERNEL','PAIRING'))
    p.add_argument('--parent',type=Path,action='append',default=[])
    p.add_argument('--anchor',type=Path,action='append',default=[])
    p.add_argument('--name-reference',type=Path,action='append',default=[],
                   help='Fresh unique same-Darwin PAC-shell identities, names only')
    p.add_argument('--pac-leaf-candidates',type=Path,
                   help='Write unbound typed-leaf ABI candidates for source review; never binds them')
    a = p.parse_args()
    kit = a.unixnu/'kits/XnuPrelink'
    sys.path.insert(0, str(kit))
    from kc_image import Image
    path = kit/'fileset_match.py'
    code = path.read_text()
    substitutions = {
        "hashlib.md5(array('I', shape)).hexdigest()": 'tuple(shape)',
        "hashlib.md5(array('I', checked)).hexdigest()": 'tuple(checked)',
    }
    for old, new in substitutions.items():
        if old not in code:
            raise RuntimeError('Review changed upstream instruction matching before migration')
        code = code.replace(old, new)
    module = types.ModuleType('pong_fresh_fileset_match')
    module.__file__ = str(path)
    exec(compile(code, str(path), 'exec'), module.__dict__)
    module.matcher_signature = lambda: 'fresh-upstream-direct-instruction-tuples-no-cache'
    raw, own = a.original.read_bytes(), a.native.read_bytes()
    cache, native = Image(raw), Image(own)
    if cache.kind != 12 or native.kind != 2:
        raise RuntimeError('Original fileset and actual source executable required')
    entry = Image(raw, cache.entries['com.apple.kernel'][1])
    fixups = cache.fixups()
    original_side = module.Side(entry, fixups, entry.mapped())
    native_side = module.Side(native, native.fixups(), native.mapped())
    matcher = module.Matcher(original_side, native_side)
    names = {name:va for va,items in native.symbols().items() for name in items}
    reviewed_vnop = {}
    def validate_pac():
        # A pure-virtual failure target is shared by unrelated method
        # signatures. Its absence from the source's abstract vtables does
        # not contradict the exact, independently derived parent-slot name.
        pure={key:value for key,value in matcher.pairs.items()
              if '___cxa_pure_virtual' in native_side.symbol_names.get(value,())}
        # The RELEASE vnodeop table can reference a default function that
        # this DEVELOPMENT source does not put in any static pointer table.
        # Generic int(void*) diversity12410 also occurs on unrelated APIs:
        # absence from that source set is not a contradictory typed slot.
        # Only explicit, operation-reviewed VOPFUNC anchors qualify here.
        vnodeop={key:value for key,value in matcher.pairs.items()
                 if key in reviewed_vnop and value==reviewed_vnop[key]}
        count=matcher.validate_diversity()
        for key,value in pure.items():
            if key not in matcher.pairs:matcher.bind(key,value,'reviewed')
        for key,value in vnodeop.items():
            if key not in matcher.pairs:matcher.bind(key,value,'reviewed')
        return count
    seeded=0
    for path in a.parent:
        parent=json.loads(path.read_text())
        if (parent['build'],parent['arch'])!=('22G100','arm64e') or not parent.get('abi_compatible'):
            raise RuntimeError('A parent seed requires complete native PAC signature agreement: '+str(path))
        for row in parent['methods']:
            # Parent tables also contain methods implemented by retained
            # kexts. Those stay at native kext addresses and are not kernel
            # naming anchors (nor functions of this kernel-only Side).
            if row['name'] in names and int(row['address'],16) in original_side.functions:
                seeded+=matcher.bind(int(row['address'],16),names[row['name']],'vtable')
    print('Native parent PAC/name anchors',seeded,flush=True)
    for path in a.name_reference:
        reference=json.loads(path.read_text())
        if reference.get('build')!='22G100' or reference.get('reference_role')!='names-only':
            raise RuntimeError('An independently derived22G100 name reference is required')
        count=0
        for row in reference['functions']:
            targets={names[name] for name in row['names'] if name in names}
            if len(targets)==1 and row.get('evidence') and row.get('instructions',0)>=4:
                count+=matcher.bind(int(row['original'],16),next(iter(targets)),'reviewed')
        print('Exact PAC-shell name anchors',count,flush=True)
    for path in a.anchor:
        anchor=json.loads(path.read_text())
        if anchor.get('build')!='22G100':raise RuntimeError('Wrong native anchor build')
        for row in anchor['functions']:
            if not row.get('evidence') or row['name'] not in names:
                raise RuntimeError('Native anchor needs source symbol and direct evidence')
            address,target=int(row['original'],16),names[row['name']]
            if row.get('pointer_contract')=='VOPFUNC:int(void*)':
                if row['name'] not in ('_err_readdirattr','_nop_allocate','_nop_pagein','_nop_pageout','_err_searchfs'):
                    raise RuntimeError('Unreviewed default vnode operation')
                original_types={f[1:] for f in fixups.values() if f[0]==address}
                if original_types!={(1,0,12410,0)} or any(f[0]==target for f in native_side.fixups.values()):
                    raise RuntimeError('Review changed vnode operation pointer tables')
                reviewed_vnop[address]=target
            if row.get('pointer_contract')=='C:void(timeval*)':
                original_types={f[1:] for f in fixups.values() if f[0]==address}
                if row['name']!='_microtime' or original_types!={(1,0,6160,0),(1,0,0,1)} or \
                        any(f[0]==target for f in native_side.fixups.values()):
                    raise RuntimeError('Review changed clock callback pointer tables')
                reviewed_vnop[address]=target
            matcher.bind(address,target,'reviewed')
    data = {}
    for path in a.anchor:
        anchor=json.loads(path.read_text())
        for row in anchor.get('data',[]):
            if not row.get('evidence') or row['name'] not in names:
                raise RuntimeError('Native data anchor needs source symbol and direct evidence')
            data[int(row['original'],16)]=(names[row['name']]+int(row.get('addend',0)),'reviewed')
    if bool(a.reference_kernel)!=bool(a.reference_map):
        raise RuntimeError('Both the actual reference kernel and its fresh pairing are required')
    references=([(a.reference_kernel,a.reference_map)] if a.reference_kernel else [])+a.extra_reference
    for reference_kernel,reference_map in references:
        reference_image=Image(reference_kernel.read_bytes())
        reference=module.Side(reference_image,reference_image.fixups(),reference_image.mapped())
        pairing=json.loads(reference_map.read_text())
        print('Release symbol anchors',matcher.anchor_reference(reference,pairing),flush=True)
        print('Release order anchors',matcher.anchor_reference_order(reference,pairing),flush=True)
        inside = lambda x:any(lo<=x<hi for lo,hi in entry.mapped())
        targets = {f[0] for site,f in fixups.items() if inside(f[0]) and not inside(site)}
        print('Release data anchors',matcher.reference_data(reference,pairing,targets,data),flush=True)
    native_log_abi=bind_native_log_abi(cache,names,matcher)
    print('Native logging argument ABI',native_log_abi,flush=True)
    usb_meta=bind_usb_meta_getter(cache,native,names,matcher)
    if usb_meta:print('Native USB superclass getter',usb_meta,flush=True)
    print('Original/source functions', len(original_side.functions), len(native_side.functions), flush=True)
    print('String anchors', matcher.anchor_strings(), flush=True)
    # Resolve semantic page globals before using data for graph propagation.
    # Reference-order offsets once confused PAGE_SHIFT_CONST with a zero-filled
    # Mach subsystem table and broke APFS UPL sizes on the first executable.
    from pong_fileset_page_globals18e import derive as derive_page_globals
    page_functions={hex(original):dict(name=native_side.name_at(target)[0],addend=0)
                    for original,target in matcher.pairs.items()}
    page_globals=derive_page_globals(cache,native,page_functions)
    for row in page_globals:
        data[int(row['original'],16)]=(int(row['native'],16),'reviewed-page-global')
    print('Native page geometry globals',len(page_globals),flush=True)
    print('PAC checked-shape anchors', matcher.anchor_checked_shapes(), flush=True)
    print('PAC diversity contradictions removed',validate_pac(),flush=True)
    for iteration in range(40):
        count = matcher.anchor_shapes()+matcher.propagate()
        matcher.pair_data(data)
        count += matcher.pair_metaclass_getters(data)+matcher.pair_metaclass_vtables(data)+matcher.pair_vtable_users(data)
        count += matcher.pair_vtables(data)+matcher.anchor_vtables(data)
        count += matcher.pair_calls()+matcher.pair_data_users(data)+matcher.pair_reference_shapes(data)
        print('Round', iteration, 'additional', count, 'functions', len(matcher.pairs), 'data', len(data), flush=True)
        if not count:
            break
    # An authenticated vtable is stronger evidence than reference order.
    print('Final PAC diversity contradictions removed',validate_pac(),flush=True)
    if a.pac_leaf_candidates:
        # Structure offsets legitimately differ between the Apple and Pong
        # kernels. For review only, find unique leaf getters with the same
        # authentication discriminator and operations, ignoring field offsets.
        # These candidates are not promoted to executable bindings.
        import collections
        groups=collections.defaultdict(lambda:[[],[]])
        for index,side in enumerate((original_side,native_side)):
            for address,fn in side.checked_functions.items():
                words=fn['digest']
                if not 4<=len(words)<=48 or fn['refs']:continue
                if any(target!=address and not address<=target<side.functions[address]['end'] for _,target in fn['calls']):continue
                if not any(word in (0xdac11a30,0xdac11230) for word in words):continue
                shape=[]
                for word in words:
                    if word&0x3b000000==0x39000000:word&=~(0xfff<<10)
                    elif word&0xff800000==0x91000000:word&=~(0xfff<<10)
                    shape.append(word)
                groups[tuple(shape)][index].append(address)
        candidates=[]
        for left,right in groups.values():
            if len(left)!=1 or len(right)!=1 or left[0] in matcher.pairs:continue
            name,addend=native_side.name_at(right[0])
            if name and not addend:candidates.append(dict(original=hex(left[0]),native=hex(right[0]),name=name))
        a.pac_leaf_candidates.parent.mkdir(parents=True,exist_ok=True)
        a.pac_leaf_candidates.write_text(json.dumps(candidates,indent=2)+'\n')
        print('Typed PAC leaf candidates for review only',len(candidates),flush=True)
    # A compiler-generated BTI/B tail adapter has exactly the callee's ABI
    # and behavior. Bind only an already resolved destination, with no
    # argument changes, memory accesses or authentication to normalize.
    import struct
    for _ in range(4):
        aliases=0
        for original,fn in original_side.functions.items():
            if original in matcher.pairs or fn['end']-original not in (4,8):continue
            words=struct.unpack('<'+'I'*((fn['end']-original)//4),entry.read(original,fn['end']-original))
            index=1 if words[0] in (0xd503245f,0xd503241f,0xd503249f,0xd50324df) else 0
            if len(words)!=index+1 or words[index]&0xfc000000!=0x14000000:continue
            from kc_image import signed
            target=original+index*4+signed(words[index]&0x3ffffff,26)*4
            if target in matcher.pairs:aliases+=matcher.bind(original,matcher.pairs[target],'reviewed')
        if not aliases:break
        print('Transparent native tail adapters',aliases,flush=True)
    inside = lambda x: any(lo <= x < hi for lo,hi in entry.mapped())
    targets = {f[0] for site,f in fixups.items() if inside(f[0]) and not inside(site)}
    matcher.pair_pure_leaves(targets)
    matcher.pair_data_slots(targets,data)
    matcher.pair_data_by_users(targets,data)
    matcher.pair_sysctl_variables(targets,data)
    matcher.pair_data_fields(targets,data)
    result = matcher.report(data)
    if matcher.pairs.get(0xfffffff0087c524c) != names['_IOLogv']:
        raise RuntimeError('Native va_list log binding was lost during propagation')
    result.update(build='22G100', arch='arm64e', native_page_globals=page_globals, native_log_abi=native_log_abi, input_images_hashed=False,
                  original=str(a.original), native=str(a.native), cached_map_reused=False,
                  original_mappings={hex(lo):hex(hi) for lo,hi in entry.mapped()},
                  analysis_only=True, bootable=False)
    named = {x for x in targets if x in matcher.pairs or x in data and native_side.name_at(data[x][0])[0]}
    result['stats'].update(kext_targets=len(targets), kext_targets_named=len(named))
    result['unresolved_targets'] = [hex(x) for x in sorted(targets-named)]
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(result,indent=2)+'\n')
    print(result['stats'], flush=True)


if __name__ == '__main__':
    main()
