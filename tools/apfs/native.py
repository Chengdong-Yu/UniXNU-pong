#!/usr/bin/env python3
"""Read-only APFS access through Apple's selected filesystem implementation.

Images stay immutable. A caller may supply a bounded range reader (for REC)
instead of a local image; HTTP ranges are served directly, without caching or
copying a complete image. Ownership and read-only mounts are mandatory.
"""
# SPDX-License-Identifier: BSD-2-Clause-Patent
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path, PurePosixPath
import plistlib
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
import uuid


def plist(command):
    return plistlib.loads(subprocess.check_output(command))


class RangeSource:
    def __init__(self, reader):
        self.reader = reader
        self.lock = threading.Lock()
        source = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *_):
                pass

            def do_HEAD(self):
                self.send_response(200)
                self.send_header('Content-Length', str(reader.size))
                self.send_header('Accept-Ranges', 'bytes')
                self.end_headers()

            def do_GET(self):
                match = re.fullmatch(r'bytes=(\d+)-(\d*)', self.headers.get('Range', ''))
                if not match:
                    self.send_error(416)
                    return
                start = int(match[1])
                end = int(match[2]) if match[2] else reader.size - 1
                if not 0 <= start <= end < reader.size:
                    self.send_error(416)
                    return
                self.send_response(206)
                self.send_header('Content-Length', str(end - start + 1))
                self.send_header('Content-Range', f'bytes {start}-{end}/{reader.size}')
                self.end_headers()
                try:
                    while start <= end:
                        n = min(end - start + 1, 1048576)
                        with source.lock:
                            data = reader.read(start, n)
                        if len(data) != n:
                            self.close_connection = True
                            return
                        self.wfile.write(data)
                        start += n
                except (BrokenPipeError, ConnectionResetError):
                    pass

        self.server = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.url = f'http://127.0.0.1:{self.server.server_port}/read-only.img'

    def close(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()
        self.reader.close()


class MountedImage:
    def __init__(self, source):
        if sys.platform != 'darwin':
            raise RuntimeError('Native APFS reads require macOS; no alternate parser is bundled')
        self.device = None
        self.remote = None
        self.directory = None
        self.mounts = []
        root = Path(os.environ.get('PONG_APFS_WORKSPACE', Path(__file__).resolve().parents[2] / 'out/native-apfs-read'))
        root.mkdir(parents=True, exist_ok=True)
        self.directory = Path(tempfile.mkdtemp(prefix='read-', dir=root))
        try:
            command = ['hdiutil', 'attach', '-readonly', '-noverify', '-noautofsck', '-nobrowse', '-nomount', '-plist']
            if isinstance(source, (str, os.PathLike)):
                location = str(Path(source).expanduser().resolve())
            else:
                if not isinstance(source.size, int) or source.size <= 0:
                    raise ValueError('A bounded range source is required')
                self.remote = RangeSource(source)
                location = self.remote.url
                command += ['-insecurehttp', '-imagekey', 'diskimage-class=CRawDiskImage']
            attached = plist(command + [location])
            entities = attached['system-entities']
            self.device = next(e['dev-entry'] for e in entities if e.get('dev-entry', '').startswith('/dev/disk'))
            devices = [e['dev-entry'] for e in entities if e.get('volume-kind') == 'apfs']
            if not devices:
                raise RuntimeError('No mountable native APFS volume')
            self.volumes = []
            for index, device in enumerate(devices):
                point = self.directory / str(index)
                point.mkdir()
                subprocess.run(['diskutil', 'mount', 'readOnly', '-mountOptions', 'owners,nobrowse', '-mountPoint', str(point), device], check=True, stdout=subprocess.DEVNULL)
                self.mounts.append(device)
                info = plist(['diskutil', 'info', '-plist', device])
                if not info.get('GlobalPermissionsEnabled'):
                    raise RuntimeError('APFS mount ignores ownership; refusing synthesized UID/GID')
                if info.get('WritableVolume') is not False or info.get('WritableMedia') is not False:
                    raise RuntimeError('Native APFS reader requires a read-only volume')
                self.volumes.append(Volume(point, device, info))
        except BaseException:
            self.close()
            raise

    def close(self):
        if self.device:
            subprocess.run(['hdiutil', 'detach', self.device], check=True, stdout=subprocess.DEVNULL)
            self.device = None
        if self.remote:
            self.remote.close()
            self.remote = None
        if self.directory:
            shutil.rmtree(self.directory)
            self.directory = None


class Volume:
    def __init__(self, mount, device, info):
        self.mount = mount
        self.device = device
        self.volname = info['VolumeName']
        self.vol_uuid = uuid.UUID(info['VolumeUUID']).bytes
        containers = plist(['diskutil', 'apfs', 'list', '-plist'])['Containers']
        entry = next(v for c in containers for v in c.get('Volumes', []) if v.get('DeviceIdentifier') == device.removeprefix('/dev/'))
        roles = {'System': 1, 'User': 2, 'Recovery': 4, 'VM': 8, 'Preboot': 16,
                 'Installer': 32, 'Data': 64, 'Baseband': 128, 'Update': 192,
                 'XART': 256, 'Hardware': 512, 'Backup': 1024}
        self.role = 0
        for name in entry.get('Roles', []):
            if name not in roles:
                raise RuntimeError('Unknown native APFS role: ' + name)
            self.role |= roles[name]
        self.root_oid = '/'

    def path(self, identifier):
        relative = PurePosixPath(identifier)
        if '..' in relative.parts:
            raise ValueError('Parent traversal is not allowed')
        path = self.mount.joinpath(*relative.parts[1:] if relative.is_absolute() else relative.parts)
        # A path's final component may be a symlink (lstat/readlink). Its
        # parents must stay in this mounted volume, never in the host root.
        if not path.parent.resolve().is_relative_to(self.mount.resolve()) and path != self.mount:
            raise ValueError('Path leaves the APFS volume')
        return path

    def lookup(self, path):
        resolved = self.path(path)
        return (str(PurePosixPath('/') / path), 0) if os.path.lexists(resolved) else None

    def inode(self, identifier):
        return Inode(self.path(identifier))

    def dir_entries(self, identifier):
        with os.scandir(self.path(identifier)) as entries:
            for entry in sorted(entries, key=lambda e: os.fsencode(e.name)):
                child = str(PurePosixPath(identifier) / entry.name)
                yield entry.name, child, entry.stat(follow_symlinks=False).st_mode


class Inode:
    def __init__(self, path):
        self.path = path
        metadata = path.lstat()
        self.mode = metadata.st_mode
        self.owner, self.group = metadata.st_uid, metadata.st_gid
        self.size = metadata.st_size
        self.is_dir = stat.S_ISDIR(self.mode)
        self.is_reg = stat.S_ISREG(self.mode)
        self.is_link = stat.S_ISLNK(self.mode)

    def contents(self):
        if not self.is_reg:
            raise ValueError('Only regular file contents can be read')
        return self.path.read_bytes()

    def symlink_target_bytes(self):
        if not self.is_link:
            raise ValueError('Not a symbolic link')
        return os.fsencode(os.readlink(self.path))
