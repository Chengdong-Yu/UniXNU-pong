#!/usr/bin/env python3
"""Resolve the selected22G100 native dependency closure against a source kernel.

Migration planning only. Missing imports produce a report, never an incomplete
boot image or a universal fallback stub. No image hashes or device reads.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import sys

DEFAULT_ROOTS = ['com.apple.kec.corecrypto','com.apple.kec.pthread',
    'com.apple.filesystems.apfs','com.apple.kec.Compression',
    'com.apple.AppleFSCompression.AppleFSCompressionTypeZlib',
    'com.apple.iokit.IOGPUFamily','com.apple.iokit.IOHIDFamily',
    'com.apple.iokit.IOStorageFamily',
    'com.apple.driver.AppleUSBXDCI','com.apple.driver.AppleUSBDeviceMux',
    'com.apple.iokit.IOUSBDeviceFamily']
# Storage's personalities are generic block/partition/BSD adapters used by
# PongUfsBlock, not Apple controller drivers. Keep them as a root as well as
# retaining the family code; dependency-only retention strips personalities.
# PongPower owns the IOAudio2Device metaclass, its user client, and the
# actual ADSP output. Do not register those names a second time by retaining
# Apple's hardware family merely as a root. A real dependency, if added by
# another retained component, must be adapted before changing this choice.


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('unixnu','original','native','map','out'):
        p.add_argument('--'+name, type=Path, required=True)
    p.add_argument('--root', action='append')
    p.add_argument('--imports-only',action='store_true',
                   help='Report dependency references before attempting placement')
    a = p.parse_args()
    sys.path.insert(0, str(a.unixnu/'kits/XnuPrelink'))
    from kc_image import Image,scan
    from fileset_emit import dependency_closure, rebase_collection, MASK64
    from fileset_segmented import SegmentedEmit
    from pong_fileset_layout18e import install
    install(a.unixnu/'kits/XnuPrelink')
    cache, native = Image(a.original.read_bytes()), Image(a.native.read_bytes())
    payload = json.loads(a.map.read_text())
    if (payload['build'],payload['arch']) != ('22G100','arm64e'):
        raise RuntimeError('Selected native ABI pairing required')
    from pong_fileset_page_globals18e import require as require_page_globals
    page_globals = require_page_globals(cache,native,payload)
    roots = a.root or DEFAULT_ROOTS
    closure = dependency_closure(cache, roots)
    if a.imports_only:
        kernel=Image(cache.data,cache.entries['com.apple.kernel'][1])
        inside=lambda address:any(lo<=address<hi for lo,hi in kernel.mapped())
        pairs={int(key,16) for kind in ('functions','data') for key in payload[kind]}
        ranges=[]
        missing=defaultdict(Counter)
        for owner in closure:
            if owner not in cache.entries:continue
            image=Image(cache.data,cache.entries[owner][1])
            ranges.extend((lo,hi,owner) for lo,hi in image.mapped())
            for segment in image.segments:
                if segment['name']!='__TEXT_EXEC' or not segment['filesize']:continue
                calls,_,_=scan(image.read(segment['va'],segment['filesize']),segment['va'])
                for _,target,_ in calls:
                    if inside(target) and target not in pairs:missing[owner][target]+=1
        for site,pointer in cache.fixups().items():
            target=pointer[0]
            if inside(target) and target not in pairs:
                for lo,hi,owner in ranges:
                    if lo<=site<hi:
                        missing[owner][target]+=1
                        break
        result=dict(build='22G100',arch='arm64e',roots=roots,closure=sorted(closure),
            missing={owner:{hex(k):v for k,v in sorted(rows.items())} for owner,rows in missing.items()},
            missing_unique=len({key for rows in missing.values() for key in rows}),
            mapping_complete=not bool(missing),layout_checked=False,boot_image_written=False)
        a.out.parent.mkdir(parents=True,exist_ok=True)
        a.out.write_text(json.dumps(result,indent=2)+'\n')
        print('Unresolved kernel imports before layout:',result['missing_unique'])
        return
    cache, slide, dropped = rebase_collection(cache, native.base, closure, None, set(roots))
    pairs = {int(k,16):int(v['native'],16) for kind in ('functions','data') for k,v in payload[kind].items()}
    pairs = {(k+slide)&MASK64:v for k,v in pairs.items()}
    emitter = SegmentedEmit(cache,native,pairs,closure)
    emitter.stub, emitter.stubbed = None, defaultdict(Counter)
    emitter.site_pairs = {}
    emitter.old_starts = set(emitter.old.function_starts())
    emitter.place_kernel()
    emitter.rewrite_native_chains()
    emitter.rebuild_linkedit()
    emitter.rewrite_branches()
    missing = {owner:{hex(target):count for target,count in sorted(targets.items())}
               for owner,targets in sorted(emitter.missing.items())}
    result = dict(build='22G100',arch='arm64e',roots=roots,closure=sorted(closure),
        original=str(a.original),native=str(a.native),statistics=dict(emitter.report),
        missing=missing,missing_unique=len({x for rows in missing.values() for x in rows}),
        mapping_complete=not bool(missing),native_page_globals=page_globals,
        boot_image_written=False,runtime_qualified=False)
    a.out.parent.mkdir(parents=True,exist_ok=True)
    a.out.write_text(json.dumps(result,indent=2)+'\n')
    print('Native components:',len(closure),'unresolved unique targets:',result['missing_unique'])
    for owner,rows in missing.items():
        print(owner,len(rows),'targets',sum(rows.values()),'references')


if __name__ == '__main__':
    main()
