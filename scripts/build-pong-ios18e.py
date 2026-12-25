#!/usr/bin/env python3
"""Build the iPhone17,2/22G100 arm64e source kernel in an independent tree.

Core is the first migration stage. Full builds require regenerated22G100
bindings; no archive or fixed address from the arm64 iPad restore is reused.
The original device build entry and CI workflows remain intact.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]


def prepare_patch_overlay(tree):
    """Materialize only the native target's explicit patch list.

    The shared recipe uses a glob. Never let extra legacy patch files enter
    this target merely because they exist beside a reviewed Darwin24 fix.
    """
    import shutil
    series=ROOT/'patches/xnu-ios18e/series'
    destination=tree/'.cache/pong-ios18e-patches'
    destination.mkdir(parents=True,exist_ok=True)
    selected={}
    for line in series.read_text().splitlines():
        name=line.split('#',1)[0].strip()
        if not name:continue
        path=(series.parent/name).resolve()
        if not path.is_file() or path.suffix!='.patch' or path.name in selected:
            raise RuntimeError('Invalid native target patch: '+name)
        selected[path.name]=path
    for old in destination.glob('*.patch'):
        if old.name not in selected:old.unlink()
    for name,source in selected.items():shutil.copyfile(source,destination/name)
    # Migrate only the old generated symlink. Never replace a source folder
    # or another target's link while selecting this independent build tree.
    link=tree/'patches/xnu'
    if link.is_symlink() and link.resolve()==ROOT/'patches/xnu-ipados18':link.unlink()
    return destination


def prepare_native_source_generation(tree,patch_dir):
    """Rebuild changed patch inputs only inside this generated XNU cache.

    An edited late patch cannot reverse its previous version. Leaving that
    version in place can make patch(1) auto-reverse the cumulative baseline.
    Re-materialize the declared patch targets from the pinned source in this
    build cache; never reset the device repository or any driver checkout.
    """
    state_path=tree/'.cache/pong-native-patch-generation.json'
    patches={p.name:p.read_text() for p in sorted(patch_dir.glob('*.patch'))}
    prior=json.loads(state_path.read_text()) if state_path.is_file() else {}
    if prior.get('ready') and prior.get('patches')==patches:return state_path
    work=tree/'.cache/xnu-work'
    if (work/'.git').exists():
        if work.is_symlink():raise RuntimeError('Generated native source cache must not be a symlink')
        commit=subprocess.check_output(['git','-C',str(work),'rev-parse','HEAD'],text=True).strip()
        if commit!='43a90889846e00bfb5cf1d255cdc0a701a1e05a4':
            raise RuntimeError('Generated source differs from selected11417.140.69')
        targets={}
        for text in [*prior.get('patches',{}).values(),*patches.values()]:
            old=None
            for line in text.splitlines():
                if line.startswith('--- '):old=line[4:].split('\t',1)[0]
                elif line.startswith('+++ b/'):
                    relative=line[6:].split('\t',1)[0]
                    if relative.startswith('/') or '..' in Path(relative).parts:
                        raise RuntimeError('Invalid generated patch target')
                    targets[relative]=targets.get(relative,False) or old=='/dev/null'
        for relative,created in targets.items():
            target=work/relative
            if target.is_symlink():raise RuntimeError('Unexpected generated source symlink: '+relative)
            original=subprocess.run(['git','-C',str(work),'show','HEAD:'+relative],capture_output=True)
            if original.returncode==0:
                target.parent.mkdir(parents=True,exist_ok=True)
                if not target.is_file() or target.read_bytes()!=original.stdout:target.write_bytes(original.stdout)
            elif created:
                if target.exists() and not target.is_file():raise RuntimeError('Unexpected generated patch target type')
                target.unlink(missing_ok=True)
            else:raise RuntimeError('Patch target absent from selected source: '+relative)
    state_path.parent.mkdir(parents=True,exist_ok=True)
    state_path.write_text(json.dumps(dict(ready=False,patches=patches),indent=2)+'\n')
    return state_path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tree', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--phase', choices=('core', 'full'), default='core')
    p.add_argument('--configuration', choices=('DEVELOPMENT','RELEASE'), default='DEVELOPMENT',
                   help='RELEASE is also useful as a symbol-bearing native-ABI reference')
    p.add_argument('--native-inputs',type=Path)
    p.add_argument('--kernelcache',type=Path)
    p.add_argument('--unixnu',type=Path)
    p.add_argument('--adreno-firmware',type=Path)
    p.add_argument('--volume-layout',type=Path)
    p.add_argument('--lto-reference',action='store_true',
                   help='Separate optimized release reference for native inline/import identification')
    p.add_argument('--reference-kernel',type=Path)
    p.add_argument('--export-defined-kpis',action='store_true',
                   help='Use the source KPI export policy while retaining DEVELOPMENT runtime checks')
    p.add_argument('--optimize-size',action='store_true',
                   help='Compile the complete DEVELOPMENT kernel with -Os, retaining assertions and all drivers')
    p.add_argument('--classic-linker',action='store_true')
    p.add_argument('--chained', action='store_true',
                   help='emit linker fixups/split-segment info for the final native fileset')
    a = p.parse_args()
    if a.phase=='full' and a.configuration!='DEVELOPMENT':
        raise RuntimeError('The retained SystemOS/Data port uses DEVELOPMENT; RELEASE is a naming reference only')
    if a.lto_reference and (a.configuration!='RELEASE' or a.phase!='core'):
        raise RuntimeError('LTO reference mode requires the separate RELEASE core configuration')
    if a.lto_reference and not a.reference_kernel:
        raise RuntimeError('An LTO naming reference needs the existing non-LTO symbol-bearing kernel')
    if a.export_defined_kpis and (not a.reference_kernel or a.phase!='full'):
        raise RuntimeError('KPI export selection requires the already-linked full source kernel')
    tree, out = a.tree.resolve(), a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    patch_dir=prepare_patch_overlay(tree)
    subprocess.run([sys.executable, str(ROOT/'scripts/build-ipados18-pong-macos.py'),
                    '--tree', str(tree), '--artifact-dir', str(out), '--prepare-only',
                    '--patch-dir', str(patch_dir),
                    '--config-path', str(ROOT/'configs/pong_ios18e_defconfig')], check=True)
    build = json.loads((tree.parent/'PONG_BUILD_RESULT.json').read_text())
    env = dict(os.environ)
    env.update(build['settings'])
    opts = tomllib.loads((ROOT/'local.toml').read_text())['pong_build']
    env.update(DEVELOPER_DIR=opts['developer_dir'], JOBS=str(a.jobs),
               PONG_NATIVE_DRIVER_SOURCE=str(ROOT), UNIXNU_BUILD_ARCH='arm64e',
               XNU_PONG_NATIVE_PAC='1', XNU_BUILD_DSYM='0',
               SCAN_BUILD='', DO_CTFMERGE='0', CTFINSERT='', CTFCONVERT='', CTFMERGE='', CTFDUMP='')
    env['PATH'] = str(tree/'.tools') + os.pathsep + '/opt/local/bin' + os.pathsep + env['PATH']
    env['XNU_KERNEL_CHAINED_FIXUPS'] = str(int(a.chained))
    object_root='ios-lto-obj' if a.lto_reference else 'ios-size-obj' if a.optimize_size else 'ios-obj'
    mode = tree/('build/xnu/'+object_root+'/'+a.configuration+'_ARM64_PONG/.pong-fileset-link-mode')
    selected_mode = 'chained' if a.chained else 'threaded-starts'
    if a.export_defined_kpis:selected_mode+='-defined-kpis'
    if not mode.exists() or mode.read_text() != selected_mode:
        # Objects remain unchanged. Make does not track link-mode variables.
        for image in mode.parent.glob('mach.development.pong*'):
            if image.is_file():
                image.unlink()
        mode.parent.mkdir(parents=True, exist_ok=True)
        mode.write_text(selected_mode)
    if a.phase == 'core':
        # Keep the complete patch set, but build hardware-dependent archives
        # only after deriving their actual arm64e native parent contracts.
        for key in ('NATIVE_UFS', 'PONG_POWER', 'PONG_WIFI', 'PONG_BACKLIGHT',
                    'PONG_ADRENO_PLATFORM', 'OWNER_DATA_UFS', 'OWNER_DATA_MOUNT', 'PONG_APFS_DEBUG', 'OWNER_CACHE_MOUNT',
                    'OWNER_CACHE_STARTUP', 'OWNER_CRYPTEX_FILES', 'OWNER_UNION_SYSTEMOS'):
            env['XNU_'+key] = '0'
    else:
        if (env.get('XNU_OWNER_UNION_SYSTEMOS'),env.get('XNU_OWNER_CRYPTEX_FILES'))!=('1','0'):
            raise RuntimeError('Unmodified native OS requires the kernel-owned read-only union namespace')
        if not all((a.native_inputs,a.kernelcache,a.unixnu,a.adreno_firmware,a.volume_layout)):
            raise RuntimeError('A full link needs freshly-derived22G100 ABI, firmware and actual volume layout')
        for relative in ('storage-arm64e/native-parent.json','parent-references/IOAESAccelerator.json',
                         'parent-references/IOAcceleratorES.json'):
            binding=json.loads((a.native_inputs/relative).read_text())
            if (binding.get('build'),binding.get('arch'),binding.get('abi_compatible'))!=('22G100','arm64e',True):
                raise RuntimeError('Native parent ABI is not ready: '+relative)
        layout=json.loads(a.volume_layout.read_text())
        for name,key in (('os','ROOT'),('systemos','CACHE'),('data','DATA')):
            env['XNU_OWNER_'+key+'_VOLUME_UUID']=layout[name]['uuid']
    # Generated recipe overlay: architecture changes never overwrite the
    # reviewed original script or workflows. All source patches remain used.
    recipe = (ROOT/'scripts/build-xnu-ipados18.sh').read_text()
    if a.configuration != 'DEVELOPMENT':
        recipe = recipe.replace('DEVELOPMENT',a.configuration).replace('mach.development.pong','mach.release.pong')
        if a.phase=='core':
            # Symbol-bearing reference only: the stock release export list
            # includes Apple PPL/Exclaves providers absent on this platform.
            # Keep all real definitions instead; unresolved code imports
            # remain ordinary link errors, with no substitute implementations.
            recipe = recipe.replace('MACHINE_CONFIGS=PONG KERNEL_CONFIGS=RELEASE',
                'MACHINE_CONFIGS=PONG KERNEL_CONFIGS=RELEASE LDFLAGS_KERNEL_ONLY_CONFIG_RELEASEARM64=')
    recipe = recipe.replace('ARCH_STRING_FOR_CURRENT_MACHINE_CONFIG=arm64 ',
                            'ARCH_STRING_FOR_CURRENT_MACHINE_CONFIG=arm64e ')
    recipe = recipe.replace('-march=armv8.1-a', '-march=armv8.3-a')
    if a.classic_linker:
        linker=subprocess.check_output(['xcrun','--sdk','iphoneos','--find','ld-classic'],env=env,text=True).strip()
        recipe=recipe.replace('DEPLOYMENT_LINKER_FLAGS="-Wl,',
            'DEPLOYMENT_LINKER_FLAGS="-fuse-ld='+linker+' -Wl,')
    if a.lto_reference or a.export_defined_kpis:
        # Keep the actual defined kernel APIs alive through LTO. Public XNU's
        # release KPI list also names unavailable Apple-private providers;
        # retain the intersection with real definitions in our release link.
        import struct
        reference=a.reference_kernel
        raw=reference.read_bytes();cursor=32;symbols=None
        for _ in range(struct.unpack_from('<I',raw,16)[0]):
            kind,length=struct.unpack_from('<II',raw,cursor)
            if kind==2:symbols=struct.unpack_from('<4I',raw,cursor+8)
            cursor+=length
        if symbols is None:raise RuntimeError('Build the real non-LTO release naming reference first')
        so,count,st,_=symbols;defined=set();external=set()
        for index in range(count):
            ix,kind,_,_,_=struct.unpack_from('<IBBHQ',raw,so+index*16)
            if kind&0x0e==0x0e and not kind&0xe0:
                name=raw[st+ix:raw.index(0,st+ix)].decode()
                defined.add(name)
                if kind&1:external.add(name)
        candidates=(tree/('build/xnu/ios-obj/'+a.configuration+'_ARM64_PONG/all-kpi.exp')).read_text().splitlines()
        if a.lto_reference:
            # Inline assembly refers to some non-KPI functions by name.
            # Retain all actual external definitions for this naming-only
            # build so LTO cannot internalize such assembly targets.
            candidates=sorted(external)
        exported=out/'source-kpi.exp';exported.write_text('\n'.join(x for x in candidates if x.strip() in defined)+'\n')
        import shlex
        option='LDFLAGS_KERNEL_ONLY_CONFIG_'+a.configuration+'ARM64='
        if option not in recipe:
            recipe=recipe.replace('MACHINE_CONFIGS=PONG KERNEL_CONFIGS='+a.configuration,
                'MACHINE_CONFIGS=PONG KERNEL_CONFIGS='+a.configuration+' '+option)
        recipe=recipe.replace(option,option+shlex.quote('-Wl,-exported_symbols_list,'+str(exported)))
    if a.lto_reference:
        recipe=recipe.replace('BUILD_LTO=0','BUILD_LTO=1')
        # A naming reference is never relocated or emitted. Apple's linker
        # crashes while writing split-segment metadata for this LTO input;
        # omit only that unnecessary output in this reference build.
        recipe=recipe.replace('BUILD_LTO=1',
            "LDFLAGS_KERNEL_ONLY_SUBARCH_arm64e='-Wl,-kernel' BUILD_LTO=1")
        recipe=recipe.replace('build/xnu/ios-obj','build/xnu/ios-lto-obj')
        recipe=recipe.replace('build/xnu/ios-sym','build/xnu/ios-lto-sym').replace('build/xnu/ios-dst','build/xnu/ios-lto-dst')
    if a.optimize_size:
        recipe=recipe.replace('BUILD_LTO=0','CFLAGS_DEVELOPMENTARM64=-Os BUILD_LTO=0')
        recipe=recipe.replace('build/xnu/ios-obj','build/xnu/ios-size-obj')
        recipe=recipe.replace('build/xnu/ios-sym','build/xnu/ios-size-sym').replace('build/xnu/ios-dst','build/xnu/ios-size-dst')
    if a.phase=='full':
        import shlex
        quote=lambda value:shlex.quote(str(value))
        ufs='python3 "$PONG_NATIVE_DRIVER_SOURCE/scripts/build-pong-ufs-ipados18-macos.py" \\\n    --tree "$ROOT" --skip-image-verification'
        native_ufs='python3 '+quote(ROOT/'scripts/build-pong-ufs18e.py')+' --tree "$ROOT" --out "$ROOT/build/native-ufs"'
        native_ufs+=' --reference-command '+quote(a.native_inputs/'storage-arm64e/compile-command.json')
        native_ufs+=' --parent '+quote(a.native_inputs/'storage-arm64e/native-parent.json')
        native_ufs+=' --kernel '+quote(a.kernelcache)+' --unixnu '+quote(a.unixnu)
        native_ufs+=' --volume-layout '+quote(a.volume_layout)
        if recipe.count(ufs)!=1:raise RuntimeError('Review changed UFS recipe before migrating')
        recipe=recipe.replace(ufs,native_ufs)
        power='python3 "$PONG_NATIVE_DRIVER_SOURCE/scripts/build-pong-power-native.py" --tree "$ROOT"'
        recipe=recipe.replace(power,power+' --abi-root '+quote(a.native_inputs)+' --native-kernel '+quote(a.kernelcache)+' --unixnu '+quote(a.unixnu))
        gpu='--guest-build 22H374 --tree "$ROOT" --output-dir "$ROOT/build/pong-adreno"'
        replacement=gpu.replace('22H374','22G100')+' --parent-abi '+quote(a.native_inputs/'parent-references/IOAcceleratorES.json')
        replacement+=' --native-kernel '+quote(a.kernelcache)+' --unixnu '+quote(a.unixnu)+' --firmware-dir '+quote(a.adreno_firmware)
        if recipe.count(gpu)!=1:raise RuntimeError('Review changed GPU recipe before migrating')
        recipe=recipe.replace(gpu,replacement)
    firehose = tree/'scripts/build-firehose.sh'
    firehose.write_text(firehose.read_text().replace('ARCHS=arm64 VALID_ARCHS=arm64', 'ARCHS=arm64e VALID_ARCHS=arm64e'))
    marker = 'BOOT_PROGRESS=${XNU_BOOT_PROGRESS:-0}'
    # Initial definition is before all kernel compile flags are assembled.
    marker2 = 'EXTRA_CFLAGS=${XNU_EXTRA_CFLAGS:'
    lines = recipe.splitlines()
    for index, line in enumerate(lines):
        if line.startswith(marker2):
            lines.insert(index+1, 'EXTRA_CFLAGS="$EXTRA_CFLAGS -DXNU_PONG_NATIVE_PAC=1 -DXNU_OWNER_CACHE_MOUNT=${XNU_OWNER_CACHE_MOUNT:-0}"')
            break
    else:
        raise RuntimeError('The selected kernel recipe changed its compiler flag boundary')
    generation=prepare_native_source_generation(tree,patch_dir)
    # Never let a mixed cache turn a failed forward apply into reversal.
    lines=[line.replace('patch --dry-run --batch','patch --forward --dry-run --batch').replace('patch --batch','patch --forward --batch') for line in lines]
    entry = tree/('scripts/build-pong-ios18e-'+a.configuration.lower()+('-lto' if a.lto_reference else '-size' if a.optimize_size else '')+'-generated.sh')
    entry.write_text('\n'.join(lines)+'\n')
    log = out/'core-build.log'
    print('Compiling real arm64e source kernel; log:', log, flush=True)
    with log.open('w') as f:
        r = subprocess.run(['bash', str(entry)], cwd=tree, env=env,
                           stdout=f, stderr=subprocess.STDOUT)
    generation_state=json.loads(generation.read_text())
    generation_state['ready']=r.returncode==0
    generation.write_text(json.dumps(generation_state,indent=2)+'\n')
    report = dict(phase=a.phase, build='22G100', arch='arm64e',
                  source_xnu='11417.140.69', returncode=r.returncode,
                  bootable=False, original_scripts_overwritten=False,
                  core_only=a.phase=='core', native_pac=True,
                  configuration=a.configuration,
                  lto_reference=a.lto_reference,
                  defined_kpi_exports=a.export_defined_kpis,
                  optimize_size=a.optimize_size,
                  link_mode=selected_mode, device_qualified=False)
    report['volume_layout']=str(a.volume_layout) if a.volume_layout else None
    report['system_namespace']=('native-readonly-union' if env.get('XNU_OWNER_UNION_SYSTEMOS')=='1'
                                and env.get('XNU_OWNER_CRYPTEX_FILES')=='0' else 'reference-only')
    if a.volume_layout:
        selected_layout=json.loads(a.volume_layout.read_text())
        report['volume_uuids']={name:selected_layout[name]['uuid']
                              for name in ('os','systemos','data')}
    (out/'build-result.json').write_text(json.dumps(report, indent=2)+'\n')
    if r.returncode:
        raise SystemExit('arm64e source build failed; see '+str(log))
    import shutil
    stem='mach.'+a.configuration.lower()+'.pong'
    for name in (stem, stem+'.unstripped.noctf'):
        artifact = mode.parent/name
        if artifact.is_file():
            shutil.copy2(artifact, out/name)
    print('Source kernel compiled; native parent bindings and matching userland remain separate stages')


if __name__ == '__main__':
    main()
