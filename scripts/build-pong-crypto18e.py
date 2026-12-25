"""Build the actual software-key AES provider against22G100's PAC parent."""
import json
from pathlib import Path
import subprocess
from pong_native_inputs import build_env
from pong_fileset_parent_bindings import build as bind_parent,validate_owned

ROOT=Path(__file__).resolve().parents[1]


def build(tree,reference_command,parent,kernel,unixnu,out):
    out.mkdir(parents=True,exist_ok=True)
    command=json.loads(reference_command.read_text())
    obj=out/'PongSoftwareAES18.o';command[command.index('-xc++')+1]=str(ROOT/'drivers/SoftwareAES/PongSoftwareAES18.cpp')
    command[command.index('-o')+1]=str(obj)
    command+=['-I'+str(tree/'build/xnu/ios-obj/DEVELOPMENT_ARM64_PONG/iokit/DEVELOPMENT'),
              '-I'+str(ROOT/'drivers/SoftwareAES')]
    env=build_env()
    with (out/'compile.log').open('w') as f:
        result=subprocess.run(command,env=env,stdout=f,stderr=subprocess.STDOUT)
    if result.returncode:raise RuntimeError('Native AES compile failed: '+str(out/'compile.log'))
    from importlib.util import spec_from_file_location,module_from_spec
    spec=spec_from_file_location('pong_power_build',ROOT/'scripts/build-pong-power-native.py')
    module=module_from_spec(spec);spec.loader.exec_module(module)
    late=module.late_init(obj,'PongSoftwareAES18.cpp','PongSoftwareAESStaticInit')
    owned=validate_owned(parent,late,'NativeAES')
    objects=[late,*bind_parent(parent,kernel,unixnu/'kits/XnuPrelink',[late],out,env)]
    archive=out/'libPongCrypto18e.a';archive.unlink(missing_ok=True)
    subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
    (out/'build-report.json').write_text(json.dumps(dict(build='22G100',arch='arm64e',archive=str(archive),
        hardware_keys=False,native_parent=str(parent),owned_subclass=owned,runtime_qualified=False),indent=2)+'\n')
    print(archive)
    return objects


if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('tree','reference-command','parent','kernel','unixnu','out'):
        p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    build(a.tree,a.reference_command,a.parent,a.kernel,a.unixnu,a.out)
