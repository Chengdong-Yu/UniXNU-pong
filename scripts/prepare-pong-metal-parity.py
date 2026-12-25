#!/usr/bin/env python3
"""Prepare a separate pinned translator tree for Pong's native22G100 arm64e Metal bridge.

The input is the public steelbrain/metal2vulkan Git repository. Existing dirty
translator worktrees are never reset. Applies the feature branch's ordered
patches and the matching guest format ABI adapter; no firmware or images.
"""
import argparse,io,json,subprocess,tarfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
PIN='7ef17497d3980a846d71f314feeb976fa7e0d242'
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--repository',type=Path,required=True)
p.add_argument('--out',type=Path,required=True)
a=p.parse_args()
if a.out.exists():p.error('output already exists; preserve it or choose a new path')
# Export production sources and declared workspace roots, without fetching
# the private validation corpus or carrying generated artifacts.
paths=['Cargo.toml','AGENTS.md','LICENSE','LICENSE-GPL-2.0','LICENSE-GPL-3.0','LICENSE-LGPL-3.0','README.md','docs']
for name in ('metal2vulkan','metal2vulkan-runtime','metal2vulkan-air','metal2vulkan-validation','metal2vulkan-conformance','metal2vulkan-devtools'):
    paths.append('crates/'+name+'/Cargo.toml')
    if name in ('metal2vulkan','metal2vulkan-runtime','metal2vulkan-air'):
        paths.append('crates/'+name+'/src')
paths+=['crates/metal2vulkan/build.rs','crates/metal2vulkan/build_support.rs']
source=subprocess.check_output(['git','archive',PIN,*paths],cwd=a.repository)
a.out.mkdir(parents=True)
with tarfile.open(fileobj=io.BytesIO(source)) as archive:
    archive.extractall(a.out,filter='data')
patches=sorted((ROOT/'patches/metal2vulkan/parity361').glob('*.patch'))
for patch in patches:
    subprocess.run(['git','apply','--whitespace=nowarn',str(patch)],cwd=a.out,check=True)
(a.out/'.pong-parity.json').write_text(json.dumps(dict(translator=PIN,guest='22G100',
    metal='73d582fd4d5772b1f5fa83581a25077a16f2b6cd',patches=[p.name for p in patches]),indent=2)+'\n')
print(a.out)
