#!/usr/bin/env python3
"""Clean-install native OS/SystemOS and a new empty Data image in REC.

Explicit --erase-data is required. Every new Data byte, including zeroed holes,
is written; SHNGROOT is committed last. Validate actual target geometry and the
matching new-UUID build before writes. No filesystem image hash/readback, full
backup or automatic boot occurs; authorized startup is a separate final action.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib
import uuid

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from sparsebundle import LogicalImage,describe


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('prepared','before-layout','userland-plan','adb','output-dir'):
        p.add_argument('--'+name,type=Path,required=True)
    for name in ('data-image','data-record','boot-image'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--erase-data',action='store_true',help='Explicit authorized clean Data replacement')
    p.add_argument('--serial',required=True)
    p.add_argument('--port',type=int,default=5038)
    p.add_argument('--resume',action='store_true')
    a=p.parse_args()
    if not a.erase_data:raise RuntimeError('Clean installation requires explicit --erase-data')
    layout=json.loads((a.prepared/'volume-layout.json').read_text())
    plan=json.loads(a.userland_plan.read_text())
    donor=layout.get('restore_product',layout.get('product'))
    plan_donor=plan.get('restore_product',plan.get('product'))
    if (layout.get('build'),donor,plan.get('build'),plan.get('arch'),plan_donor)!=('22G100','iPhone17,2','22G100','arm64e','iPhone17,2'):
        raise RuntimeError('Matching native phone layout and staged runtime required')
    if Path(plan.get('os_staged','')).resolve()!=(a.prepared/'OS.sparsebundle').resolve():
        raise RuntimeError('The plan must name the selected unchanged OS copy')
    if Path(plan.get('systemos_staged','')).resolve()!=(a.prepared/'SystemOS.sparsebundle').resolve():
        raise RuntimeError('The selected SystemOS must contain the matching owned runtime')
    before=json.loads(a.before_layout.read_text());prior={w['name']:w for w in before['windows']}
    if plan.get('runtime_volume')!='SystemOS':raise RuntimeError('Owned runtime must use the native SystemOS upper volume')
    if plan.get('system_policy')!='stock-native-plus-owned-additions-v530' or plan.get('stock_files_modified') is not False:
        raise RuntimeError('Require a fresh owned-only staging plan')
    for key,newkey in (('offset','offset'),('size','bytes')):
        if prior['Data'][key]!=layout['data'][newkey]:raise RuntimeError('Retain actual Data window geometry')
    new_uuid=str(uuid.UUID(layout['data']['uuid'])).upper()
    if new_uuid==str(uuid.UUID(prior['Data']['volume_uuid'])).upper():
        raise RuntimeError('Clean Data requires a new actual UUID before kernel compilation')
    data_record=json.loads(a.data_record.read_text())
    if (data_record.get('fresh_empty'),data_record.get('uuid'),data_record.get('bytes'))!=(True,new_uuid,layout['data']['bytes']) or Path(data_record.get('image','')).resolve()!=a.data_image.resolve():
        raise RuntimeError('Fresh actual Data creation record differs from selected inputs')
    if data_record.get('previous_uuid')!=str(uuid.UUID(prior['Data']['volume_uuid'])).upper():
        raise RuntimeError('Fresh Data creation record names another prior deployment')
    if not a.boot_image.is_file():raise RuntimeError('Matching completed boot image required')
    boot=json.loads((a.boot_image.parent/'PONG_BUILD_RESULT.json').read_text())
    uuids={key:layout[key]['uuid'] for key in ('os','systemos','data')}
    if boot.get('profile')!='Pong-iOS18.6.2-22G100-Darwin24-arm64e' or boot.get('build_complete') is not True or boot.get('volume_uuids')!=uuids or boot.get('system_namespace')!='native-readonly-union':
        raise RuntimeError('Build the matching unmodified-system/new-Data boot candidate first')
    windows=[]
    for name,filename in (('OS','OS.sparsebundle'),('SystemOS','SystemOS.sparsebundle'),('Data',None)):
        value=layout[{'OS':'os','SystemOS':'systemos','Data':'data'}[name]]
        image=a.data_image if name=='Data' else a.prepared/filename
        if image.is_symlink():raise RuntimeError('Explicit independent filesystem inputs required')
        windows.append(dict(name=name,image=str(image.resolve()),offset=value['offset'],
            size=value['bytes'],volume_uuid=value['uuid'],block_bytes=512))
        length=describe(image)[1] if image.is_dir() else image.stat().st_size
        if length!=value['bytes']:raise RuntimeError('Filesystem length differs from actual window geometry')
    for i,w in enumerate(windows):
        if w['offset']%(1<<20) or w['size']%4096:raise RuntimeError('Unaligned native window')
        for other in windows[:i]:
            if w['offset']<other['offset']+other['size'] and other['offset']<w['offset']+w['size']:
                raise RuntimeError('Overlapping native windows')
    cmd=[str(a.adb),'-P',str(a.port),'-s',a.serial]
    def shell(s):return subprocess.check_output(cmd+['shell',s],text=True).strip()
    if subprocess.check_output(cmd+['get-state'],text=True).strip()!='recovery':raise RuntimeError('REC required')
    target='/dev/block/by-name/userdata';real=shell('readlink -f '+target)
    geometry=dict(device=real,bytes=int(shell('blockdev --getsize64 '+target)),
        first_512=int(shell('cat /sys/class/block/sda13/start')),
        logical_block_bytes=int(shell('cat /sys/class/block/sda/queue/logical_block_size')))
    if real!='/dev/block/sda13' or geometry['logical_block_bytes']!=4096 or \
       geometry['first_512']!=before['partition_first_4k']*8 or \
       geometry['bytes']!=(before['partition_last_4k']-before['partition_first_4k']+1)*4096:
        raise RuntimeError('Pong userdata geometry changed')
    if any(w['offset']+w['size']>geometry['bytes'] for w in windows):raise RuntimeError('Window beyond userdata')
    if shell('ls /sys/class/block/sda13/holders') or \
       any(line.split()[0] in (target,real) for line in shell('cat /proc/mounts').splitlines()):
        raise RuntimeError('userdata has active mounts or holders')
    shell('command -v gzip >/dev/null && set -o pipefail')
    a.output_dir.mkdir(parents=True,exist_ok=True);receipt=a.output_dir/'installation.json'
    if a.resume:
        state=json.loads(receipt.read_text())
        if state['serial']!=a.serial or state['geometry']!=geometry or state['layout']['windows']!=windows or state.get('Data_erase_requested',state.get('Data_erased')) is not True or state.get('new_Data_uuid')!=new_uuid or state.get('system_policy')!=plan['system_policy']:
            raise RuntimeError('Resume installation inputs changed')
    else:
        if receipt.exists():raise RuntimeError('Use --resume for the existing installation')
        directory=subprocess.check_output(cmd+['exec-out','dd','if='+target,'bs=4096','count=1','status=none'])
        if len(directory)!=4096 or directory[:8]!=b'SHNGROOT' or struct.unpack_from('<II',directory,8)!=(1,3):raise RuntimeError('Installed three-window directory missing or changed')
        entries={}
        for i in range(struct.unpack_from('<I',directory,12)[0]):
            name,off,size=struct.unpack_from('<32sQQ',directory,24+i*128)
            entries[name.split(b'\0')[0].decode()]=(off,size)
        if entries!={w['name']:(w['offset'],w['size']) for w in before['windows']}:
            raise RuntimeError('Installed windows differ from the prior deployment')
        (a.output_dir/'shngroot-before.bin').write_bytes(directory)
        newlayout=dict(before,build='22G100',product=plan['product'],restore_product=plan_donor,windows=windows,
            image_bytes=max(w['offset']+w['size'] for w in windows),image_verification='skipped by request')
        state=dict(build='22G100',serial=a.serial,geometry=geometry,layout=newlayout,
            selected_windows=['OS','SystemOS','Data'],completed={},state='writing_windows',
            Data_preserved=False,Data_erase_requested=True,Data_erased=False,new_Data_uuid=new_uuid,
            system_policy=plan['system_policy'],boot_performed=False,readback_performed=False,
            image_verification='skipped by request')
    def save():receipt.write_text(json.dumps(state,indent=2)+'\n')
    save()
    for w in windows:
        with (LogicalImage(w['image']) if Path(w['image']).is_dir() else Path(w['image']).open('rb',buffering=0)) as source:
            done=state['completed'].get(w['name'],0);source.seek(done)
            while done<w['size']:
                amount=min(256<<20,w['size']-done);offset=w['offset']+done
                marker=f'PONG_NATIVE_WRITE_{offset}_{amount}'
                command=f'set -o pipefail; gzip -dc | dd of={target} bs=1048576 seek={offset//(1<<20)} conv=notrunc,fsync status=none && printf "%s\\n" {marker}'
                writer=subprocess.Popen(cmd+['shell','-T',command],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
                try:
                    codec=zlib.compressobj(level=1,wbits=31);left=amount
                    while left:
                        block=source.read(min(8<<20,left))
                        if not block:raise RuntimeError('Short source filesystem')
                        encoded=codec.compress(block)
                        if encoded:writer.stdin.write(encoded)
                        left-=len(block)
                    writer.stdin.write(codec.flush());writer.stdin.close();writer.stdin=None
                    out,err=writer.communicate()
                    if writer.returncode or out.strip()!=marker.encode():raise RuntimeError('Write failed: '+err.decode(errors='replace'))
                except BaseException:
                    if writer.poll() is None:writer.kill()
                    writer.wait();raise
                done+=amount;state['completed'][w['name']]=done;save()
                print(f'{w["name"]}: {done}/{w["size"]} bytes committed',flush=True)
    directory=bytearray((a.output_dir/'shngroot-before.bin').read_bytes())
    struct.pack_into('<Q',directory,16,state['layout']['image_bytes'])
    byname={w['name']:w for w in windows}
    for i in range(struct.unpack_from('<I',directory,12)[0]):
        at=24+i*128;name=directory[at:at+32].split(b'\0')[0].decode();w=byname[name]
        struct.pack_into('<QQ',directory,at+32,w['offset'],w['size'])
        directory[at+56:at+88]=bytes(32)
    # Required SHNGROOT directory checksum; never a filesystem image hash.
    directory[4064:]=hashlib.sha256(directory[:4064]).digest()
    header=a.output_dir/'shngroot-ios18e.bin';header.write_bytes(directory)
    subprocess.run(cmd+['push',str(header),'/tmp/pong-native-directory.bin'],check=True)
    shell(f'dd if=/tmp/pong-native-directory.bin of={target} bs=4096 count=1 conv=notrunc,fsync status=none && sync')
    state.update(state='complete',os_generation_complete=True,Data_erased=True);save()
    (a.output_dir/'ufs-layout.json').write_text(json.dumps(state['layout'],indent=2)+'\n')
    storage=dict(format='pong-os-sparsebundle-v1',ready=True,image=windows[0]['image'],
        logical_bytes=windows[0]['size'],band_bytes=describe(windows[0]['image'])[0],
        last_install=str(receipt.resolve()),pending=None,revision=a.output_dir.name)
    (a.prepared/'os-storage.json').write_text(json.dumps(storage,indent=2)+'\n')
    plan.update(phone_written=True,installation=str(receipt.resolve()),
        installed_windows=['OS','SystemOS','Data'],Data_erased=True,new_Data_uuid=new_uuid,device_booted=False)
    a.userland_plan.write_text(json.dumps(plan,indent=2)+'\n')
    print('Clean native22G100 OS/SystemOS/new Data installed; no reboot performed',flush=True)


if __name__=='__main__':main()
