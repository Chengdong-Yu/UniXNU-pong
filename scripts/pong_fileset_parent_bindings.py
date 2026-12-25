"""Create real PAC-safe branch adapters for an ABI-derived native parent.

Functions use owned BTI/B stubs, keeping authenticated vtable relocations in
the source image. Native data remains absolute through GOT references. The
upstream segmented emitter relocates each .original branch after placement.
"""
import json
from pathlib import Path
import struct
import subprocess
import sys


def object_undefined(path):
    data=path.read_bytes()
    at=32
    for _ in range(struct.unpack_from('<I',data,16)[0]):
        kind,size=struct.unpack_from('<II',data,at)
        if kind==2:
            so,count,st,_=struct.unpack_from('<4I',data,at+8)
            break
        at+=size
    else:
        raise RuntimeError('Owned object has no symbol table')
    found=set()
    for i in range(count):
        ix,kind,_,_,_=struct.unpack_from('<IBBHQ',data,so+i*16)
        if kind==1:
            found.add(data[st+ix:data.index(0,st+ix)].decode())
    return found


def derive_forms(parent,kernel,kit):
    sys.path.insert(0,str(kit))
    from kc_image import Image,scan
    cache=Image(kernel.read_bytes())
    entry=Image(cache.data,cache.entries[parent['entry']][1])
    starts=entry.function_starts()
    table=int(parent['vtable'],16)
    forms=[]
    for begin,end in zip(starts,starts[1:]):
        if end-begin!=52:
            continue
        calls,refs,shape=scan(cache.read(begin,end-begin),begin)
        if (any(value==table for _,value,_ in refs) and len(calls)==1
                and any(word&0xfffffc00==0xdac10800 for word in shape)):
            forms.append((begin,end,tuple(shape)))
    if not forms or len({shape for _,_,shape in forms})!=1:
        raise RuntimeError('Native protected constructor bodies are not unambiguous')
    end=max(end for _,end,_ in forms)
    bti,word=struct.unpack('<II',cache.read(end,8))
    if bti!=0xd503245f or word&0xfc000000!=0x14000000:
        raise RuntimeError('Native protected destructor is not the qualified BTI/tail call')
    return forms[0][0],end


def build(parent_path,kernel,kit,objects,out,env,extra_functions=None):
    parent=json.loads(parent_path.read_text())
    if (parent['build'],parent['arch'])!=('22G100','arm64e') or not parent.get('abi_compatible'):
        raise RuntimeError('All native parent PAC signatures must match before binding')
    classname=parent['classname']
    token=str(len(classname))+classname
    required={name for obj in objects for name in object_undefined(obj) if token in name}
    ctor,dtor=derive_forms(parent,kernel,kit)
    functions={row['name']:int(row['address'],16) for row in parent['methods'] if token in row['name']}
    functions.update({'__ZN'+token+'C2EPK11OSMetaClass':ctor,'__ZN'+token+'D2Ev':dtor})
    functions.update(extra_functions or {})
    data={'__ZN'+token+'10gMetaClassE':int(parent['metaclass'],16),'__ZTV'+token:int(parent['vtable'],16)}
    missing=required-functions.keys()-data.keys()
    if missing:
        raise RuntimeError('Unbound native parent imports: '+repr(sorted(missing)))
    selected={key:functions[key] for key in required&functions.keys()}
    selected.update(extra_functions or {})
    text='.text\n.p2align 2\n'
    addresses=''
    for name,address in sorted(selected.items()):
        text+=f'.globl {name}\n{name}:\n bti c\n b {name}.original\n'
        addresses+=f'.globl {name}.original\n.set {name}.original, {address:#x}\n'
    for name in sorted(required&data.keys()):
        addresses+=f'.globl {name}\n.set {name}, {data[name]:#x}\n'
    results=[]
    out.mkdir(parents=True,exist_ok=True)
    for suffix,content in [('bindings',text),('addresses',addresses)]:
        source=out/(classname+'-'+suffix+'.S');obj=source.with_suffix('.o')
        source.write_text(content)
        subprocess.run(['xcrun','clang','-target','arm64e-apple-ios18.0','-mkernel','-c',str(source),'-o',str(obj)],env=env,check=True)
        results.append(obj)
    report=dict(build='22G100',arch='arm64e',parent=classname,abi=parent,
        function_bindings={key:hex(value) for key,value in selected.items()},
        data_bindings={key:hex(data[key]) for key in required&data.keys()},
        constructor=hex(ctor),destructor=hex(dtor),objects=list(map(str,results)),runtime_qualified=False)
    (out/(classname+'-bindings.json')).write_text(json.dumps(report,indent=2)+'\n')
    return results


def validate_owned(parent_path,object_path,classname):
    """Check the real compiled subclass's inherited PAC signature prefix."""
    from importlib.util import module_from_spec,spec_from_file_location
    spec=spec_from_file_location('pong_parent_derive',Path(__file__).with_name('derive-pong-fileset-parent.py'))
    module=module_from_spec(spec);spec.loader.exec_module(module)
    parent=json.loads(parent_path.read_text())
    rows=module.reference_slots(object_path,classname)
    if len(rows)<len(parent['methods']):
        raise RuntimeError('Owned subclass has fewer slots than its native parent')
    wrong=[i for i,(owned,original) in enumerate(zip(rows,parent['methods']))
           if any(owned[key]!=original[key] for key in ('diversity','key','address_diversity'))]
    if wrong:
        raise RuntimeError('Owned subclass PAC signatures differ from22G100 parent: '+repr(wrong))
    return dict(classname=classname,inherited_slots=len(parent['methods']),pac_signatures_match=True)
