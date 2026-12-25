#!/usr/bin/env python3
"""Assemble a complete22G100 arm64e fileset and the matching Pong boot container.

Rebuild all selected branch/fixup references from the supplied source kernel.
Unresolved imports stop output. No old arm64 prelinker, universal stubs or
image hashes/readback verification are used. FIPS fields required by native
corecrypto are populated by the upstream emitter during assembly.
"""
import argparse
from collections import defaultdict
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('unixnu','original','artifact-dir','map','volume-layout','output-dir'):
        p.add_argument('--'+name, type=Path, required=True)
    p.add_argument('--loader', type=Path, default=ROOT/'mac-build/darwinboot24/DarwinBoot24.efi')
    p.add_argument('--cpus', type=int, choices=range(1,9), default=8)
    p.add_argument('--kernel-arg', action='append', default=[])
    p.add_argument('--native-board-identity',type=Path,
                   help='Local actual Pong SoC/USB serial metadata; never a donor identity')
    p.add_argument('--development-activation', action='store_true',
                   help='Select the UniXNU development activation profile for this local boot')
    a = p.parse_args()
    from pong_native_inputs import native_identity, native_render_workspace
    profile = native_identity()
    workspace = native_render_workspace()
    identity_args=[]
    if a.native_board_identity:
        identity=json.loads(a.native_board_identity.read_text())
        serial=identity.get('actual_soc_serial');usb=identity.get('actual_usb_serial')
        if ((identity.get('board'),identity.get('soc'))!=('Pong','SM8475') or
                not isinstance(serial,int) or isinstance(serial,bool) or not 0<serial<1<<32 or
                not isinstance(usb,str) or not 1<=len(usb)<=32 or
                not usb.isascii() or not usb.isalnum() or not identity.get('origin')):
            raise RuntimeError('Require actual qualified Pong identity metadata')
        identity_args=['--unique-chip-id',format(serial,'x'),'--chip-id',format(profile['native_usb_chip_id'],'x'),'--board-serial',usb]
    if not a.loader.is_file():
        raise RuntimeError('Build DarwinBoot24 from this checkout or pass --loader with the matching local UEFI loader')
    if (a.output_dir/'pong-xnu-initial.img').exists():
        raise RuntimeError('Existing candidate retained; choose a new output directory')
    built = json.loads((a.artifact_dir/'build-result.json').read_text())
    if (built.get('returncode'),built.get('phase'),built.get('build'),built.get('arch')) != (0,'full','22G100','arm64e'):
        raise RuntimeError('A completed full22G100 arm64e source build is required')
    if built.get('system_namespace')!='native-readonly-union':
        raise RuntimeError('Rebuild with the native namespace; legacy modified-userland kernels are retired')
    selected_layout = json.loads(a.volume_layout.read_text())
    selected_uuids = {name:selected_layout[name]['uuid'] for name in ('os','systemos','data')}
    if built.get('volume_uuids') != selected_uuids:
        raise RuntimeError('Source kernel volume UUIDs differ from the selected filesystems; rebuild before packaging')
    kernel = a.artifact_dir/'mach.development.pong.unstripped.noctf'
    payload = json.loads(a.map.read_text())
    if (payload.get('build'),payload.get('arch')) != ('22G100','arm64e') or \
            Path(payload['native']).resolve()!=kernel.resolve() or \
            Path(payload['original']).resolve()!=a.original.resolve():
        raise RuntimeError('Use the fresh pairing for these exact native inputs')
    sys.path[:0] = [str(a.unixnu/'kits/XnuPrelink'), str(ROOT/'scripts')]
    from kc_image import Image
    from fileset_emit import dependency_closure,rebase_collection,prelink_info,MASK64
    from fileset_segmented import SegmentedEmit
    from pong_fileset_layout18e import install
    spec = importlib.util.spec_from_file_location('pong_plan',ROOT/'scripts/plan-pong-fileset18e.py')
    plan = importlib.util.module_from_spec(spec);spec.loader.exec_module(plan)
    install(a.unixnu/'kits/XnuPrelink')
    # This source kernel links the selected original corecrypto component,
    # rather than embedding another FIPS POST implementation in XNU itself.
    # Keep upstream header relocation and component seals unchanged; only
    # the absent source-kernel seal is optional for this exact arrangement.
    import inspect,textwrap,fileset_segmented
    entry_source=textwrap.dedent(inspect.getsource(SegmentedEmit.patch_entry_header))
    check="        if len(seals) != 1 or seals[0]['size'] != 32:"
    # inspect dedents the class method by four spaces.
    check=check[4:]
    if entry_source.count(check)!=1:
        raise RuntimeError('Review changed upstream source-kernel FIPS field handling')
    entry_source=entry_source.replace(check,
        "    if not seals:\n"
        "        names={name for items in self.native.symbols().values() for name in items}\n"
        "        if names & {'_fipspost_post','_fipspost_get_hmac'} or 'com.apple.kec.corecrypto' not in self.closure:\n"
        "            raise ValueError('Embedded FIPS implementation requires its real seal')\n"
        "        self.report['source_corecrypto']='not embedded; retained component sealed separately'\n"
        "        return\n"+check)
    scope=dict(fileset_segmented.__dict__)
    exec(compile(entry_source,'<pong-native-header>','exec'),scope)
    SegmentedEmit.patch_entry_header=scope['patch_entry_header']
    cache,native = Image(a.original.read_bytes()),Image(kernel.read_bytes())
    if cache.kind!=12 or native.kind!=2:
        raise RuntimeError('Native fileset and source executable required')
    from pong_fileset_page_globals18e import require as require_page_globals
    page_globals = require_page_globals(cache,native,payload)
    closure = dependency_closure(cache,plan.DEFAULT_ROOTS)
    if 'com.apple.iokit.IOAudio2Family' in closure:
        raise RuntimeError('Native IOAudio2Family conflicts with PongPower-owned IOAudio2 metaclasses; adapt the new dependency first')
    cache,slide,dropped = rebase_collection(cache,native.base,closure,None,set(plan.DEFAULT_ROOTS))
    # A code-complete family with its matching dictionaries stripped cannot
    # create media, partitions or BSD root devices. Require the real generic
    # storage adapters; never restore Apple controller personalities wholesale.
    _,metadata = prelink_info(cache)
    storage = next((item for item in metadata['_PrelinkInfoDictionary']
                    if item['CFBundleIdentifier']=='com.apple.iokit.IOStorageFamily'),None)
    personalities = storage.get('IOKitPersonalities',{}) if storage else {}
    required_storage = {'IOBlockStorageDriver':'IOBlockStorageDevice',
                        'IOGUIDPartitionScheme':'IOMedia',
                        'IOMediaBSDClient':'IOMedia'}
    for name,provider in required_storage.items():
        value=personalities.get(name,{})
        if value.get('IOClass')!=name or value.get('IOProviderClass')!=provider:
            raise RuntimeError('Native root storage adapter missing: '+name)
    pairs = {(int(k,16)+slide)&MASK64:int(v['native'],16)
             for kind in ('functions','data') for k,v in payload[kind].items()}
    emitter = SegmentedEmit(cache,native,pairs,closure)
    emitter.stub,emitter.stubbed = None,defaultdict(dict)
    emitter.site_pairs = {}
    emitter.old_starts = set(emitter.old.function_starts())
    emitter.place_kernel();emitter.rewrite_native_chains()
    emitter.rebuild_linkedit();emitter.rewrite_branches()
    a.output_dir.mkdir(parents=True,exist_ok=True)
    missing = {owner:{hex(target):count for target,count in sorted(rows.items())}
               for owner,rows in sorted(emitter.missing.items())}
    report = dict(build='22G100',arch='arm64e',mapping_complete=not bool(missing),
        missing=missing,statistics=dict(emitter.report),components=sorted(closure),
        personalities_dropped=dropped,required_storage_personalities=sorted(required_storage),
        native_page_globals=page_globals,
        candidate_written=False,runtime_qualified=False,
        source_kernel=str(kernel),input_images_hashed=False)
    record = a.output_dir/'prelink.json'
    record.write_text(json.dumps(report,indent=2)+'\n')
    if missing:
        raise RuntimeError('Native import closure incomplete; candidate not written: '+str(record))
    emitter.seal_components();emitter.patch_entry_header();emitter.patch_headers()
    candidate = a.output_dir/'kernel-ios18e.macho'
    candidate.write_bytes(emitter.data)
    report.update(candidate_written=True,statistics=dict(emitter.report))
    record.write_text(json.dumps(report,indent=2)+'\n')
    result = dict(build_complete=True,profile='Pong-iOS18.6.2-22G100-Darwin24-arm64e',
        kernel=dict(path=str(candidate),bytes=len(emitter.data)),prelink=report,
        volume_uuids=selected_uuids,system_namespace=built['system_namespace'],
        development_activation=a.development_activation)
    result_path = a.output_dir/'PONG_BUILD_RESULT.json'
    result_path.write_text(json.dumps(result,indent=2)+'\n')
    layout = json.loads(a.volume_layout.read_text())
    opts = ['pong_allow_unauthenticated_root=1','cs_enforcement_disable=1','cs_library_val_enable=0',
        'amfi_get_out_of_my_way=1','-apfs_shared_datavolume','debug=0x14e','serial=0',
        'pong_disable_swap=1','pong_ufs_readwrite=1','owner-dataprotect=1','ignition_level=1',
        'pong_init_path=/pong/init','pong_build=ios18-22G100',
        'pong_software_keybag=1','pong_display=1','pong_touch=1','pong_buttons=1',
        'fbwidth='+str(workspace['width']),'fbheight='+str(workspace['height']),
        'pong_cpu_policy=1','pong_adreno_start=1','pong_metal=1','pong_gpu_scanout=1',
        'pong_ui_software=0','pong_software_ui=0',
        'pong_gpu_pool_mib=0','pong_metal_global=1','pong_gpu_lock_max=0',
        'pong_adsp=2','pong_audio=2','pong_wifi=1','pong_backlight=1','pong_ram_banks=1',
        'launchd_unsecure_cache=1','pong_usb=1','pong_restart_rec=1',
        'sched_preemption_disable_debug_mode=0','interrupt-masked-debug-mode=0','validation_disables=0x11040',
        'wdt=-1',
        'pong_panic_rec=1','pong_platform_uuid=2bf9ea2f-69b2-5512-badb-3ea423ac7271',
        'epoch='+str(int(time.time()))]
    for value in a.kernel_arg:
        for item in value.split():
            key = item.split('=',1)[0]
            opts = [old for old in opts if old.split('=',1)[0]!=key]+[item]
    from pong_boot_command_line import require_fits
    if any('rd=md0' in item for item in opts):
        raise RuntimeError('Ramdisk/Restore boot arguments skip original native initialization tasks')
    require_fits(['-v','keepsyms=1','cpus='+str(a.cpus),*opts])
    env = dict(os.environ,PONG_VOLUME_LAYOUT=str(a.volume_layout.resolve()))
    subprocess.run([sys.executable,str(ROOT/'scripts/build-ipados18-bootimg-local.py'),
        '--kernel',str(candidate),'--result',str(result_path),'--loader',str(a.loader),
        '--output-dir',str(a.output_dir),'--cpus',str(a.cpus),'--fat-mib','112',
        '--window-size','0x100000000','--ufs','--root-match-volume-uuid',layout['os']['uuid'],
        '--development-debug','--verbose-console','--skip-image-verification',
        *(['--development-activation'] if a.development_activation else []),
        *identity_args,
        *['--kernel-arg='+x for x in opts]],env=env,check=True)


if __name__=='__main__':main()
