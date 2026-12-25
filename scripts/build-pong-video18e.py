#!/usr/bin/env python3
"""Compile Pong's kernel video protocol over the pinned Sheng QcomIris API.

This stage builds actual HFI queue/packet code and the verified Iris2 board
packet/profile. It does not publish a decoder, touch MMIO, authenticate
firmware or claim decoded frames before the hardware owner is integrated.
"""
import argparse,json,subprocess,shutil
from pathlib import Path
from pong_native_inputs import build_env,input_path
ROOT=Path(__file__).resolve().parents[1]
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tree',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--hfi-defines',type=Path,required=True,
                   help='iris_hfi_gen2_defines.h from the QcomIris source-lock Linux revision')
    a=p.parse_args();a.out.mkdir(parents=True,exist_ok=True)
    sheng=input_path('sheng_source');iris=sheng/'drivers/QcomIris'
    include=a.out/'include';include.mkdir(exist_ok=True)
    if not a.hfi_defines.is_file() or a.hfi_defines.stat().st_size>100000:
        raise RuntimeError('Pinned public HFI definition header required')
    shutil.copyfile(a.hfi_defines,include/'iris_hfi_gen2_defines.h')
    recipe=a.tree/'build/xnu/ios-size-obj/DEVELOPMENT_ARM64_PONG/osfmk/DEVELOPMENT/startup.o.json'
    entry=json.loads(recipe.read_text().strip().rstrip(','))
    env=build_env();objects=[]
    sources=[iris/'src/IrisHfi.c',ROOT/'kits/PongPlatform24/video/PongIrisPlatform.c']
    for source in sources:
        obj=a.out/(source.stem+'.o');args=entry['arguments'];cmd=[];i=0
        while i<len(args):
            word=args[i]
            if word==entry['file']:cmd.append(str(source))
            elif word in ('-o','-MF','-MT','-MJ'):
                if word=='-o':cmd+=['-o',str(obj)]
                i+=1
            elif word=='-Xclang' and i+1<len(args) and args[i+1].startswith('-W'):i+=1
            elif not word.startswith('-W'):cmd.append(word)
            i+=1
        cmd+=['-Os','-Wall','-Wextra','-Werror','-mgeneral-regs-only',
              '-I'+str(include),'-I'+str(iris/'include'),'-I'+str(iris/'shim'),
              '-I'+str(ROOT/'kits/PongPlatform24/video')]
        (a.out/(source.stem+'.command.json')).write_text(json.dumps(cmd,indent=2)+'\n')
        with (a.out/(source.stem+'.log')).open('w') as out:
            result=subprocess.run(cmd,cwd=entry['directory'],env=env,stdout=out,stderr=subprocess.STDOUT)
        if result.returncode:raise RuntimeError('Video protocol compile failed: '+str(source))
        objects.append(obj)
    archive=a.out/'libPongVideoProtocol.a'
    subprocess.run(['xcrun','libtool','-static','-o',str(archive),*map(str,objects)],env=env,check=True)
    (a.out/'build-report.json').write_text(json.dumps(dict(arch='arm64e',build='22G100',
        board='Pong SM8475 Iris2',stage='kernel HFI protocol',upstream=str(iris),
        runtime_enabled=False,decoder_published=False,firmware_authenticated=False,
        hardware_qualified=False,archive=str(archive)),indent=2)+'\n')
    print(archive)
if __name__=='__main__':main()
