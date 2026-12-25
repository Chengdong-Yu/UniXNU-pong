#!/usr/bin/env python3
"""Compatibility entry for the native22G100 source builder."""
from pathlib import Path
import subprocess
import sys
if __name__ == '__main__':
    subprocess.run([sys.executable, str(Path(__file__).with_name('build-kernel.py')),
                    *sys.argv[1:]], check=True)
