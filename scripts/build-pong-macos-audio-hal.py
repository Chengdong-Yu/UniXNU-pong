#!/usr/bin/env python3
"""Build PongAudio.driver (macOS 27.3 arm64e HAL plug-in for speaker + optional mic)."""
import argparse
import json
import plistlib
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HAL = ROOT / 'drivers/PongPower/hal'
POWER = ROOT / 'drivers/PongPower'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--target', default='arm64e-apple-macos27.0')
    args = parser.parse_args()
    out = args.out.resolve()
    bundle = out / 'PongAudio.driver'
    shutil.rmtree(bundle, ignore_errors=True)
    contents = bundle / 'Contents'
    macos_dir = contents / 'MacOS'
    macos_dir.mkdir(parents=True)
    sdk = subprocess.check_output(['xcrun', '--sdk', 'macosx', '--show-sdk-path'], text=True).strip()
    executable = macos_dir / 'PongAudio'
    subprocess.run([
        'clang', '-target', args.target, '-isysroot', sdk,
        '-I', str(POWER), '-I', str(HAL), '-O2', '-g0',
        '-Wall', '-Wextra', '-Wno-unused-function', '-Wno-deprecated-declarations',
        '-bundle', '-fvisibility=hidden',
        '-framework', 'CoreFoundation', '-framework', 'IOKit',
        str(HAL / 'PongMacAudioPlugIn.c'), '-o', str(executable),
    ], check=True)
    factory = '9F3B2E1A-6C4D-4B8E-A123-7D8E9F0A1B2C'
    info = {
        'CFBundleDevelopmentRegion': 'en',
        'CFBundleExecutable': 'PongAudio',
        'CFBundleIdentifier': 'org.unixnu.pong.audio',
        'CFBundleInfoDictionaryVersion': '6.0',
        'CFBundleName': 'PongAudio',
        'CFBundlePackageType': 'BNDL',
        'CFBundleShortVersionString': '1.0',
        'CFBundleSupportedPlatforms': ['MacOSX'],
        'CFBundleVersion': '1',
        'LSMinimumSystemVersion': re.search(r'macos([0-9.]+)', args.target).group(1),
        'CFPlugInFactories': {factory: 'PongAudio_Create'},
        'CFPlugInTypes': {'443ABAB8-E7B3-491A-B985-BEB9187030DB': [factory]},
    }
    (contents / 'Info.plist').write_bytes(plistlib.dumps(info))
    subprocess.run([
        'codesign', '--force', '--sign', '-', '--pagesize', '4096',
        '--identifier', 'org.unixnu.pong.audio', str(bundle),
    ], check=True)
    print(f'Built {bundle}')


if __name__ == '__main__':
    main()
