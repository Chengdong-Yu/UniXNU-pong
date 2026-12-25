#!/usr/bin/env python3
"""Inspect or build the native source directly from this device checkout."""
import argparse
from pathlib import Path
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[2]

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--check', action='store_true')
    p.add_argument('--build-kernel', action='store_true')
    p.add_argument('--local-config', type=Path)
    a, forwarded = p.parse_known_args()
    if a.check or not a.build_kernel:
        if forwarded:
            p.error('Build arguments require --build-kernel')
        subprocess.run([sys.executable, str(ROOT / 'scripts/check-native-source.py')], cwd=ROOT, check=True)
    if a.build_kernel:
        command = [sys.executable, str(ROOT / 'kits/PongPlatform24/build-kernel.py')]
        if a.local_config:
            command += ['--local-config', str(a.local_config.resolve())]
        subprocess.run(command + forwarded, cwd=ROOT, check=True)

if __name__ == '__main__':
    main()
