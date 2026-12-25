#!/usr/bin/env python3
"""Read-only compatibility API backed by the native macOS APFS driver.

No disk format parser, image writer or filesystem bypass is included.
"""
# SPDX-License-Identifier: BSD-2-Clause-Patent
import argparse
from pathlib import Path
import uuid
from native import MountedImage

class ApfsError(RuntimeError):
    pass

# REC tools may replace this with a bounded, read-only range provider.
def open_image(path):
    return Path(path)

class Container:
    def __init__(self, path):
        self.image = MountedImage(open_image(path))
    def volumes(self):
        return self.image.volumes
    def close(self):
        self.image.close()

def pick_volume(container, want):
    volumes = container.volumes()
    if want is None:
        if len(volumes) != 1:
            raise ApfsError('Select a volume explicitly when several exist')
        return volumes[0]
    found = [v for v in volumes if v.volname == want or _uuid(v.vol_uuid).lower() == str(want).lower()]
    if len(found) != 1:
        raise ApfsError('No unique matching APFS volume')
    return found[0]

def _uuid(value):
    return str(uuid.UUID(bytes=value))

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('operation', choices=['info', 'ls', 'cat', 'stat'])
    p.add_argument('image')
    p.add_argument('path', nargs='?', default='/')
    p.add_argument('-v', '--volume')
    a = p.parse_args()
    c = Container(a.image)
    try:
        if a.operation == 'info':
            for v in c.volumes():
                print(v.volname, _uuid(v.vol_uuid), 'role', hex(v.role))
            return
        v = pick_volume(c, a.volume)
        hit = v.lookup(a.path)
        if not hit:
            raise ApfsError('Path does not exist')
        if a.operation == 'ls':
            for name, identifier, mode in v.dir_entries(hit[0]):
                print(oct(mode), identifier)
        elif a.operation == 'cat':
            import sys
            sys.stdout.buffer.write(v.inode(hit[0]).contents())
        else:
            i = v.inode(hit[0])
            print(oct(i.mode), i.owner, i.group, i.size)
    finally:
        c.close()

if __name__ == '__main__':
    main()
