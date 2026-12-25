#!/usr/bin/env python3
"""Create a new empty native APFS Data image; never touch the device or old Data.

Run after source audit/upstream integration, before compiling the matching kernel.
Record the actual new UUID rather than choosing a synthetic/reused UUID in JSON.
"""
import argparse,json,os,plistlib,struct,subprocess,sys,uuid
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from sparsebundle import describe,LogicalImage


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image',type=Path,required=True)
    p.add_argument('--bytes',type=int,required=True)
    p.add_argument('--previous-uuid',required=True)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    prior=str(uuid.UUID(a.previous_uuid)).upper()
    if os.geteuid():raise RuntimeError('Native APFS creation requires system ownership')
    if a.image.suffix!='.sparsebundle' or os.path.lexists(a.image) or a.out.exists():
        raise RuntimeError('Use new unused Data image and record paths')
    if a.bytes<1<<30 or a.bytes%4096:raise RuntimeError('Use actual whole-4KiB Data window geometry')
    a.image.parent.mkdir(parents=True,exist_ok=True);a.out.parent.mkdir(parents=True,exist_ok=True)
    # hdiutil's b suffix denotes 512-byte blocks, not bytes.
    subprocess.run(['hdiutil','create','-size',str(a.bytes//512)+'b','-type','SPARSEBUNDLE',
                    '-fs','APFSX','-volname','Data','-layout','NONE',str(a.image)],check=True)
    attached=plistlib.loads(subprocess.check_output(['hdiutil','attach','-noverify','-nobrowse',
                    '-nomount','-plist',str(a.image)]))
    # Keep fresh Data unmounted: no host indexing or desktop runtime state.
    volumes=[e for e in attached['system-entities'] if e.get('volume-kind')=='apfs']
    device=None
    try:
        if len(volumes)!=1:raise RuntimeError('Expected one actual fresh Data volume')
        device=volumes[0]['dev-entry']
        subprocess.run(['diskutil','apfs','changeVolumeRole',device,'D'],check=True)
        info=plistlib.loads(subprocess.check_output(['diskutil','info','-plist',device]))
        actual=str(uuid.UUID(info['VolumeUUID'])).upper()
        if actual==prior:raise RuntimeError('Fresh Data must have a new actual UUID')
    finally:
        if device:subprocess.run(['hdiutil','detach',device],check=True)
        else:
            for entity in attached['system-entities']:
                if entity.get('dev-entry'):
                    subprocess.run(['hdiutil','detach',entity['dev-entry']],check=False);break
    if describe(a.image)[1]!=a.bytes:raise RuntimeError('Fresh image length differs from the selected Data window')
    with LogicalImage(a.image) as image:header=image.read(4096)
    if header[32:36]!=b'NXSB' or struct.unpack_from('<I',header,36)[0]!=4096:
        raise RuntimeError('Fresh Data must have a native4KiB APFS container')
    record=dict(build='22G100',image=str(a.image.resolve()),bytes=a.bytes,uuid=actual,
                previous_uuid=prior,fresh_empty=True,role_request='Data',
                uuid_source='actual native APFS VolumeUUID after creation',device_written=False,
                image_hash_performed=False,image_readback_performed=False)
    a.out.write_text(json.dumps(record,indent=2)+'\n');print(json.dumps(record,indent=2))

if __name__=='__main__':main()
