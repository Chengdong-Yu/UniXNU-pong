#!/usr/bin/env python3
"""Compile the native22G100 arm64e aggregate from explicit local ABI inputs.

Final fileset mapping/prelink and the device boot image use the dedicated
native tools; the retired22H374 packaging workflow is not a native builder.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tomllib

HERE = Path(__file__).resolve().parent


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--artifact-dir', required=True, type=Path)
    p.add_argument('--jobs', type=int, default=8)
    p.add_argument('--tree', type=Path, help='Shared caller tree; native objects use the configured independent tree')
    p.add_argument('--config-path', type=Path)
    p.add_argument('--hardware-dtb', type=Path)
    p.add_argument('--local-config', type=Path)
    a = p.parse_args()
    device = Path(os.environ.get('UNIXNU_DEVICE', HERE.parents[1])).resolve()
    config = (a.local_config or device / 'local.toml').resolve()
    if not config.is_file():
        raise SystemExit('Native22G100 build requires local.toml with [pong_native_ios18e] ABI/firmware inputs; see kits/PongPlatform24/NATIVE_IOS18E.md')
    tables = tomllib.loads(config.read_text())
    native = tables.get('pong_native_ios18e', {})
    shared = tables.get('pong_build', {})
    required = ('native_inputs', 'kernelcache', 'unixnu', 'adreno_firmware', 'volume_layout')
    missing = [k for k in required if not native.get(k)]
    if missing:
        raise SystemExit('Missing native22G100 input keys: ' + ', '.join(missing))
    def local(value):
        path = Path(value).expanduser()
        return path.resolve() if path.is_absolute() else (config.parent / path).resolve()
    out = a.artifact_dir.resolve()
    tree = local(native.get('tree') or shared.get('tree') or str(out.parent / 'native-build-tree'))
    source = device
    # The device checkout is the sole source tree. Driver revisions are
    # ordinary pinned git submodules, not another exported source overlay.
    required_source = source / 'scripts/build-pong-ios18e.py'
    if not required_source.is_file():
        raise SystemExit('Native source is missing from the device root')
    command = [sys.executable, str(source / 'scripts/build-pong-ios18e.py'),
               '--tree', str(tree), '--out', str(out), '--phase', 'full',
               '--configuration', 'DEVELOPMENT', '--chained', '--optimize-size',
               '--jobs', str(a.jobs)]
    for key in required:
        command += ['--' + key.replace('_', '-'), str(local(native[key]))]
    subprocess.run(command, cwd=source, check=True)
    result = json.loads((out / 'build-result.json').read_text())
    if result.get('returncode') or result.get('arch') != 'arm64e' or result.get('build') != '22G100':
        raise SystemExit('Native kernel did not complete')
    if a.tree:
        target = a.tree.resolve() / 'build/xnu/ios-size-obj/DEVELOPMENT_ARM64_PONG/mach.development.pong'
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(out / 'mach.development.pong', target)
    print('Native kernel compiled; generate fresh native bindings/closure and use build-pong-ios18e-boot.py before boot')


if __name__ == '__main__':
    main()
