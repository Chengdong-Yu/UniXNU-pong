#!/usr/bin/env python3
"""Build cumulative Pong UFS with freshly-derived22G100 arm64e ancestry."""
import argparse
import json
from pathlib import Path
import subprocess
from pong_native_inputs import build_env
from pong_fileset_parent_bindings import build as bind_parent,validate_owned

ROOT=Path(__file__).resolve().parents[1]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('tree','reference-command','parent','kernel','unixnu','out'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--volume-layout',type=Path,required=True)
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    command=json.loads(a.reference_command.read_text())
    env=build_env();objects=[]
    layout=json.loads(a.volume_layout.read_text())
    import uuid
    if layout.get('build')!='22G100':raise RuntimeError('Require matching native volume layout')
    system_uuid=str(uuid.UUID(layout['systemos']['uuid'])).upper()
    os_uuid=str(uuid.UUID(layout['os']['uuid'])).upper()
    data_uuid=str(uuid.UUID(layout['data']['uuid'])).upper()
    for name in ('NativeUfs','PongUfsTransport'):
        cmd=command.copy();cmd[cmd.index('-xc++')+1]=str(ROOT/'drivers/NativeUfs'/(name+'.cpp'))
        obj=a.out/(name+'.o');cmd[cmd.index('-o')+1]=str(obj)
        cmd+=['-I'+str(a.tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_PONG/iokit/DEVELOPMENT'),
              '-DXNU_PONG_UFS_DATA=1','-DXNU_PONG_EARLY_TRACE=0',
              '-DPONG_UFS_SYSTEMOS_UUID="'+system_uuid+'"',
              '-DPONG_UFS_OS_UUID="'+os_uuid+'"',
              '-DPONG_UFS_DATA_UUID="'+data_uuid+'"']
        with (a.out/(name+'.log')).open('w') as f:
            result=subprocess.run(cmd,env=env,stdout=f,stderr=subprocess.STDOUT)
        if result.returncode:raise RuntimeError('UFS compile failed; see '+str(a.out/(name+'.log')))
        objects.append(obj)
    owned=validate_owned(a.parent,a.out/'PongUfsTransport.o','PongUfsBlock')
    objects+=bind_parent(a.parent,a.kernel,a.unixnu/'kits/XnuPrelink',objects,a.out,env)
    archive=a.out/'libNativeUfs.a';archive.unlink(missing_ok=True)
    subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
    (a.out/'build-report.json').write_text(json.dumps(dict(build='22G100',arch='arm64e',archive=str(archive),
        board='Pong SM8475',native_parent=str(a.parent),read_write_capable=True,
        owned_subclass=owned,hardware_qualified=False,legacy_addresses_reused=False),indent=2)+'\n')
    print(archive)


if __name__=='__main__':main()
