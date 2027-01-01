#!/usr/bin/env python3
"""Build generic QcomIris (Iris 2/3) + Pong SM8475 board glue and stage PongIrisFirmware.z."""
import argparse
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import tomllib
import zlib
from pathlib import Path


def load(path):
    spec = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tree', type=Path, default=Path(__file__).absolute().parents[1])
    parser.add_argument('--out', type=Path)
    args = parser.parse_args()
    tree = args.tree.resolve()
    device = Path(os.environ['UNIXNU_DEVICE'])
    profile = tomllib.loads(Path(os.environ['UNIXNU_OS_PROFILE']).read_text())
    if (profile['ipsw']['build'], profile['os']['target'], profile['os']['arch']) != ('26C5035r', 'macosx', 'arm64e'):
        raise SystemExit('Select the Pong arm64e macOS 27.3 profile')
    os.environ.update(UNIXNU_XNU_ARCH='arm64e', UNIXNU_IOS_VERSION=profile['os']['ios_version'])
    target = load(tree / 'scripts/kernel_target.py')
    helper = load(tree / 'scripts/build-sheng-source-drivers.py')
    objects = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
    c_recipe = json.loads((objects / 'osfmk/DEVELOPMENT/startup.o.json').read_text().strip().rstrip(','))
    cpp_recipe = json.loads((objects / 'iokit/DEVELOPMENT/IOPlatformExpert.cpo.json').read_text().strip().rstrip(','))

    video = device / 'drivers/PongVideo'
    iris = tree / 'drivers/QcomIris' if (tree / 'drivers/QcomIris/include/QcomIrisCore.h').is_file() and 'qcom_iris_core_set_vpu_gen' in (tree / 'drivers/QcomIris/include/QcomIrisCore.h').read_text() else device / 'drivers/QcomIris'
    iris_deps_root = iris / 'deps/linux'
    iris_deps = iris_deps_root / 'drivers/media/platform/qcom/iris'
    iris_cache_env = os.environ.get('PONG_IRIS_DEPS', '').strip()
    if iris_cache_env:
        iris_cache = Path(iris_cache_env).expanduser()
        if (iris_cache / 'linux').is_dir() and not (iris_cache / 'drivers').is_dir():
            iris_cache = iris_cache / 'linux'
        if not iris_cache.is_dir():
            raise SystemExit(f'PONG_IRIS_DEPS not found: {iris_cache}')
        lock = json.loads((iris / 'tools/source-lock.json').read_text())['linux']
        for rel in lock['files']:
            src_file = iris_cache / rel
            dst_file = iris_deps_root / rel
            if src_file.is_file():
                dst_file.parent.mkdir(parents=True, exist_ok=True)
                if not dst_file.exists() or dst_file.read_bytes() != src_file.read_bytes():
                    shutil.copy2(src_file, dst_file)
        subprocess.run(['python3', str(iris / 'tools/fetch-sources.py'), '--offline'], check=True)
    elif not (iris_deps / 'iris_vpu_buffer.c').is_file():
        subprocess.run(['python3', str(iris / 'tools/fetch-sources.py')], check=True)
    power = device / 'drivers/PongPower'
    smmu = device / 'drivers/PongAdreno/ArmSmmu4K'
    shared = Path(os.environ.get('PONG_SHENG_ROOT', tree / 'refer/UniXNU-sheng')) / 'package'
    out = args.out.resolve() if args.out else tree / 'build/pong-macos-video'
    out.mkdir(parents=True, exist_ok=True)

    c_includes = [
        '-I', str(iris / 'include'), '-I', str(iris / 'src'),
        '-I', str(iris / 'shim'), '-I', str(iris_deps),
        '-I', str(smmu), '-I', str(tree / '.cache/xnu-work/osfmk'),
    ]
    cpp_includes = [
        '-I', str(video), '-I', str(iris / 'include'), '-I', str(iris / 'kernel'),
        '-I', str(iris / 'shim'), '-I', str(iris_deps),
        '-I', str(power), '-I', str(smmu), '-I', str(shared), '-I', str(out),
    ]

    built = []
    c_sources = sorted((iris / 'src').glob('*.c')) + [iris_deps / 'iris_vpu_buffer.c']
    for src in c_sources:
        obj = out / (src.stem + '.o')
        cmd = helper.compile_command(c_recipe, src, obj, c_includes, ['-Os', '-Wno-unused-parameter', '-mgeneral-regs-only'])
        subprocess.run(cmd, cwd=c_recipe['directory'], check=True)
        target.check_object(obj.read_bytes(), src.name)
        built.append(obj)

    for src in (iris / 'kernel/IrisMedia.cpp', iris / 'kernel/VtHost.cpp', iris / 'kernel/VtParavirt.cpp', video / 'PongIris2.cpp'):
        obj = out / (src.stem + '.o')
        cmd = helper.compile_command(cpp_recipe, src, obj, cpp_includes, ['-Os', '-Wno-unused-function', '-Wno-unused-parameter'])
        subprocess.run(cmd, cwd=cpp_recipe['directory'], check=True)
        target.check_object(obj.read_bytes(), src.name)
        if src.name == 'VtParavirt.cpp':
            late = out / 'VtParavirt.late.o'
            subprocess.run(['llvm-objcopy', '--remove-section=__DATA,__mod_init_func',
                            '--globalize-symbol=__GLOBAL__sub_I_VtParavirt.cpp',
                            str(obj), str(late)], check=True)
            built.append(late)
        else:
            built.append(obj)

    archive = out / 'libPongMacVideo.a'
    pending = archive.with_suffix('.next.a')
    pending.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', str(pending), *[str(o) for o in built]], check=True)
    pending.replace(archive)

    fw_env = os.environ.get('PONG_VIDEO_FIRMWARE', '')
    if fw_env:
        fw_path = Path(fw_env)
        if not fw_path.is_file():
            raise SystemExit(f'PONG_VIDEO_FIRMWARE not found: {fw_path}')
        raw = fw_path.read_bytes()
        packed = b'PVFZ' + struct.pack('<I', len(raw)) + zlib.compress(raw, 9)
        (out / 'PongIrisFirmware.z').write_bytes(packed)
        print(f'Staged PongIrisFirmware.z ({len(raw)} -> {len(packed)} bytes)')
    print(f'Built {archive} ({len(built)} objects)')


if __name__ == '__main__':
    main()
