#!/usr/bin/env python3
"""Write tracked native22G100 OS bands in REC; preserve SystemOS and Data.

The base must have been captured from the quiescent guest before staging.
This uses metadata tracking and write acknowledgements, no image hashes or
device filesystem readback. It never rewrites the window directory or boot.
"""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sparsebundle import LogicalImage, snapshot, storage_for


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('prepared','os-delta','adb','output-dir'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--serial',required=True)
    p.add_argument('--port',type=int,default=5038)
    p.add_argument('--resume',action='store_true')
    p.add_argument('--grow-os',action='store_true',
        help='Commit a same-offset OS expansion into previously unallocated window space after changed bands')
    a=p.parse_args();delta=json.loads(a.os_delta.read_text())
    storage=storage_for(a.prepared/'pong-ipados18-system.cdr')
    if (delta.get('format'),delta.get('build'))!=('pong-os-delta-v1','22G100'):
        raise RuntimeError('Native22G100 delta required')
    if not storage or storage.get('pending')!=str(a.os_delta.resolve().parent) or \
       storage['image']!=delta['image'] or storage['last_install']!=delta['base_install']:
        raise RuntimeError('Pending OS generation differs')
    baseline=json.loads(Path(delta['base_install']).read_text())
    if (baseline['build'],baseline['state'],baseline['serial'])!=('22G100','complete',a.serial):
        raise RuntimeError('Completed native installation for this phone required')
    old_layout=baseline['layout'];layout=copy.deepcopy(old_layout)
    window=next(w for w in layout['windows'] if w['name']=='OS');old_window=copy.deepcopy(window)
    if a.grow_os:
        wanted=delta['window']
        if {k:v for k,v in wanted.items() if k!='size'}!={k:v for k,v in window.items() if k!='size'} or \
           not window['size']<wanted['size']<=window['size']+(2<<30) or wanted['size']%(1<<20):
            raise RuntimeError('OS growth must retain offset,UUID and identity, and add at most2GiB')
        for other in layout['windows']:
            if other['name']!='OS' and wanted['offset']<other['offset']+other['size'] and other['offset']<wanted['offset']+wanted['size']:
                raise RuntimeError('Expanded OS overlaps an installed window')
        window['size']=wanted['size']
    if window!=delta['window'] or snapshot(storage['image'])!=delta['bands']:
        raise RuntimeError('OS layout or local write generation changed after finish')
    previous_end=0
    for off,size in delta['ranges']:
        if off<previous_end or off%(1<<20) or size<=0 or size%4096 or off+size>window['size']:
            raise RuntimeError('Invalid OS delta range')
        previous_end=off+size
    cmd=[str(a.adb),'-P',str(a.port),'-s',a.serial]
    def shell(s):return subprocess.check_output(cmd+['shell',s],text=True).strip()
    if subprocess.check_output(cmd+['get-state'],text=True).strip()!='recovery':raise RuntimeError('REC required')
    target='/dev/block/by-name/userdata';real=shell('readlink -f '+target)
    geometry=dict(device=real,bytes=int(shell('blockdev --getsize64 '+target)),
        first_512=int(shell('cat /sys/class/block/sda13/start')),
        logical_block_bytes=int(shell('cat /sys/class/block/sda/queue/logical_block_size')))
    if real!='/dev/block/sda13' or geometry!=baseline['geometry'] or geometry!=delta['geometry']:
        raise RuntimeError('Pong userdata geometry changed')
    if shell('ls /sys/class/block/sda13/holders') or any(
            line.split()[0] in (target,real) for line in shell('cat /proc/mounts').splitlines()):
        raise RuntimeError('userdata has active mounts or holders')
    shell('command -v gzip >/dev/null && set -o pipefail')
    directory=subprocess.check_output(cmd+['exec-out','dd','if='+target,'bs=4096','count=1','status=none'])
    if len(directory)!=4096 or directory[:8]!=b'SHNGROOT':raise RuntimeError('Missing installed window directory')
    count=struct.unpack_from('<I',directory,12)[0]
    if count>20:raise RuntimeError('Invalid window count')
    entries={}
    for i in range(count):
        name,off,size=struct.unpack_from('<32sQQ',directory,24+i*128)
        entries[name.split(b'\0')[0].decode()]=(off,size)
    previous_entries={w['name']:(w['offset'],w['size']) for w in old_layout['windows']}
    expanded_entries={w['name']:(w['offset'],w['size']) for w in layout['windows']}
    if entries!=previous_entries and not(a.grow_os and a.resume and entries==expanded_entries):
        raise RuntimeError('Installed storage layout differs')
    if window['offset']+window['size']>geometry['bytes']:
        raise RuntimeError('Expanded OS outside actual userdata')
    a.output_dir.mkdir(parents=True,exist_ok=True);receipt=a.output_dir/'installation.json'
    if a.resume:
        state=json.loads(receipt.read_text())
        if state['os_delta']!=str(a.os_delta.resolve()) or state['layout']!=layout or state['geometry']!=geometry:
            raise RuntimeError('Resume inputs differ')
    else:
        if receipt.exists():raise RuntimeError('Use --resume for existing installation')
        state=dict(build='22G100',serial=a.serial,geometry=geometry,layout=layout,
            selected_windows=['OS'],completed={},completed_ranges={},state='writing_windows',
            os_delta=str(a.os_delta.resolve()),base_install=delta['base_install'],
            revision=delta['revision'],planned_transfer_bytes=delta['transfer_bytes'],
            Data_preserved=True,SystemOS_preserved=True,boot_performed=False,
            readback_performed=False,image_verification='skipped by request')
    def save():receipt.write_text(json.dumps(state,indent=2)+'\n')
    save()
    if a.grow_os and not(a.output_dir/'shngroot-before.bin').exists():
        (a.output_dir/'shngroot-before.bin').write_bytes(directory)
    with LogicalImage(storage['image']) as source:
        for start,size in delta['ranges']:
            done=state['completed_ranges'].get(str(start),0);source.seek(start+done)
            while done<size:
                amount=min(256<<20,size-done);offset=window['offset']+start+done
                marker=f'PONG_NATIVE_DELTA_{offset}_{amount}'
                command=f'set -o pipefail; gzip -dc | dd of={target} bs=1048576 seek={offset//(1<<20)} conv=notrunc,fsync status=none && printf "%s\\n" {marker}'
                writer=subprocess.Popen(cmd+['shell','-T',command],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
                try:
                    codec=zlib.compressobj(level=1,wbits=31);left=amount
                    while left:
                        data=source.read(min(8<<20,left))
                        if not data:raise RuntimeError('Short local source')
                        encoded=codec.compress(data)
                        if encoded:writer.stdin.write(encoded)
                        left-=len(data)
                    writer.stdin.write(codec.flush());writer.stdin.close();writer.stdin=None
                    out,err=writer.communicate()
                    if writer.returncode or out.strip()!=marker.encode():raise RuntimeError('Write failed: '+err.decode(errors='replace'))
                except BaseException:
                    if writer.poll() is None:writer.kill()
                    writer.wait();raise
                done+=amount;state['completed_ranges'][str(start)]=done;save()
                print(f'OS changed range {start}: {done}/{size} bytes committed',flush=True)
    shell('sync')
    if a.grow_os:
        header=bytearray(directory)
        for i in range(count):
            at=24+i*128
            if header[at:at+32].split(b'\0')[0]==b'OS':
                struct.pack_into('<Q',header,at+40,window['size']);header[at+56:at+88]=bytes(32)
        # Mandatory4KiB window-directory checksum, not a filesystem/image
        # hash or readback comparison. All other window entries stay intact.
        header[4064:]=hashlib.sha256(header[:4064]).digest()
        local=a.output_dir/'shngroot-expanded-os.bin';local.write_bytes(header)
        subprocess.run(cmd+['push',str(local),'/tmp/pong-expanded-os-directory.bin'],check=True)
        shell('dd if=/tmp/pong-expanded-os-directory.bin of='+target+' bs=4096 count=1 conv=notrunc,fsync status=none && sync')
        state.update(os_expanded_from=old_window['size'],os_expanded_to=window['size'],window_directory_committed=True)
    state.update(state='complete',os_generation_complete=True);save()
    record=Path(storage.pop('record'));storage.update(last_install=str(receipt.resolve()),pending=None,revision=delta['revision'])
    record.write_text(json.dumps(storage,indent=2)+'\n')
    print('Native OS changed bands committed; SystemOS/Data and boot preserved',flush=True)


if __name__=='__main__':main()
