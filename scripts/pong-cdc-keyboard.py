#!/usr/bin/env python3
"""Send keystrokes to an enabled Pong macOS CDC keyboard from Linux."""

import argparse
import fcntl
import getpass
import os
from pathlib import Path
import re
import select
import stat
import struct
import termios
import time
import tty
import warnings


DESKTOP_EXEC = re.compile(rb'^exec: pid [0-9]+ (Dock|Finder)\r?$', re.M)
LOGIN_MINIMUM_DELAY = 22
LOGIN_PRESENT_DELAY = 8


def console_node(usb_port):
    identity = tuple((usb_port / name).read_text().strip() for name in
                     ('idVendor', 'idProduct', 'serial', 'product'))
    if identity != ('ffff', '0128', 'PONG-SM8475', 'Pong macOS Kernel Console'):
        raise ValueError('USB port is not the Pong macOS CDC console')
    nodes = [Path('/dev') / path.name
             for path in usb_port.parent.glob(f'{usb_port.name}:*/tty/ttyACM*')
             if (Path('/dev') / path.name).is_char_device()]
    if len(nodes) != 1:
        raise ValueError('Expected one Pong CDC terminal at the selected USB port')
    return nodes[0]


def keyboard_codes(text):
    unshifted = 'abcdefghijklmnopqrstuvwxyz1234567890'
    shifted = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()'
    punctuation = ' -=[]\\;\'`,./'
    shifted_punctuation = ' _+{}|:"~<>?'
    usages = (0x2c, 0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38)
    keys = {char: (0, usage) for char, usage in zip(unshifted, range(4, 0x28))}
    keys.update({char: (2, usage) for char, usage in zip(shifted, range(4, 0x28))})
    keys.update({char: (0, usage) for char, usage in zip(punctuation, usages)})
    keys.update({char: (2, usage) for char, usage in zip(shifted_punctuation, usages) if char != ' '})
    if any(char not in keys for char in text):
        raise ValueError('Keyboard text must use printable US ASCII')
    return [f'key {keys[char][0]:02x}{keys[char][1]:02x}' for char in text]


def exchange(fd, command, expected, log=None, prefix=b'Pong CDC: keyboard '):
    deadline = time.monotonic() + 5
    output = memoryview((command + '\n').encode('ascii'))
    while output and select.select([], [fd], [], max(0, deadline - time.monotonic()))[1]:
        try:
            output = output[os.write(fd, output):]
        except BlockingIOError:
            continue
    if output:
        raise TimeoutError('CDC command write timed out')

    pending = b''
    while time.monotonic() < deadline:
        if not select.select([fd], [], [], max(0, deadline - time.monotonic()))[0]:
            break
        try:
            data = os.read(fd, 16384)
        except BlockingIOError:
            continue
        if not data:
            raise OSError('CDC console disconnected')
        if log:
            log.write(data)
        pending += data
        lines = pending.split(b'\n')
        pending = lines.pop()[-256:]
        for line in lines:
            if prefix not in line:
                continue
            receipt = line.rsplit(prefix, 1)[1].strip()
            if receipt not in expected:
                raise ValueError('Pong CDC rejected the keyboard command')
            return receipt
    raise TimeoutError('No Pong CDC command receipt')


def read_test_password(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW)
    with os.fdopen(fd, 'r', encoding='ascii') as source:
        metadata = os.fstat(source.fileno())
        if (metadata.st_uid != os.getuid() or not stat.S_ISREG(metadata.st_mode) or
                metadata.st_mode & 0o077 or not 1 <= metadata.st_size <= 128):
            raise ValueError('Expected a private local Pong test credential file')
        return source.read(128).rstrip('\n')


def wait_for_login(fd, log, timeout=90):
    deadline = time.monotonic() + timeout if timeout is not None else float('inf')
    held = b''
    loginwindow = False
    agent = None
    agent_started_at = 0
    agent_rendering = None
    panel_presenting = False
    ready_at = deadline
    while time.monotonic() < deadline:
        if agent and time.monotonic() >= ready_at:
            return True
        timeout = min(deadline, ready_at) - time.monotonic()
        if not select.select([fd], [], [], min(2, max(0, timeout)))[0]:
            continue
        try:
            data = os.read(fd, 16384)
        except BlockingIOError:
            continue
        if not data:
            raise OSError('CDC disconnected before login')
        log.write(data)
        lines = (held + data).split(b'\n')
        held = lines.pop()[-1024:]
        for line in lines:
            if re.search(rb'^exec: pid [0-9]+ loginwindow\r?$', line):
                loginwindow = True
            if DESKTOP_EXEC.search(line):
                return False
            if b'Pong DPU PASS: first real panel transfer completed' in line:
                panel_presenting = True
            started = re.search(rb'^exec: pid ([0-9]+) SecurityAgent\r?$', line)
            if loginwindow and started and agent is None:
                agent = started[1]
                agent_started_at = time.monotonic()
            if agent and agent_rendering is None and b'NativeAdreno: SecurityAgent independent VA=' in line:
                agent_rendering = time.monotonic()
            if agent_rendering is not None and panel_presenting and ready_at == deadline:
                ready_at = min(deadline, max(agent_started_at + LOGIN_MINIMUM_DELAY,
                                             time.monotonic() + LOGIN_PRESENT_DELAY))
            if agent and line.startswith(b'exit: pid ' + agent + b' SecurityAgent '):
                agent = None
                agent_rendering = None
                ready_at = deadline
    return False


def configure_console(fd):
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    tty.setraw(fd)
    settings = termios.tcgetattr(fd)
    settings[4] = settings[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, settings)
    fcntl.ioctl(fd, termios.TIOCMBIS, struct.pack('i', termios.TIOCM_DTR))


def restart_console_input(fd):
    fcntl.ioctl(fd, termios.TIOCMBIC, struct.pack('i', termios.TIOCM_DTR))
    time.sleep(0.1)
    fcntl.ioctl(fd, termios.TIOCMBIS, struct.pack('i', termios.TIOCM_DTR))


def send_keys(fd, keys, log=None, delay=0):
    for key in keys:
        exchange(fd, key, (b'accepted',), log)
        if delay:
            time.sleep(delay)


def submit_login(fd, keys, log, claim=True):
    try:
        exchange(fd, 'keyboard', (b'ready',), log)
    except TimeoutError:
        restart_console_input(fd)
        time.sleep(0.25)
        exchange(fd, 'keyboard', (b'ready',), log)
    if claim:
        receipt = exchange(fd, 'login claim', (b'claimed', b'already claimed'), log,
                           prefix=b'Pong CDC: login ')
        if receipt == b'already claimed':
            return False
    send_keys(fd, keys, log, delay=0.15)
    return True


def capture_session(fd, log, submitted):
    held = b''
    while True:
        if not select.select([fd], [], [], 2)[0]:
            continue
        try:
            data = os.read(fd, 16384)
        except BlockingIOError:
            continue
        if not data:
            return
        log.write(data)
        if submitted:
            lines = (held + data).split(b'\n')
            held = lines.pop()[-256:]
            if any(DESKTOP_EXEC.search(line) for line in lines):
                print('Pong login confirmed by desktop launch', flush=True)
                submitted = False


def watch_console(password, default_log, trial_log):
    ports = Path('/sys/bus/usb/devices')
    while True:
        node = None
        for port in ports.iterdir():
            try:
                node = console_node(port)
            except (OSError, ValueError):
                continue
            break
        if node is None:
            time.sleep(1)
            continue
        try:
            fd = os.open(node, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            try:
                configure_console(fd)
                log_path = trial_log.resolve() if trial_log and trial_log.is_symlink() else default_log
                with log_path.open('ab', buffering=0) as log:
                    print(f'Capturing Pong CDC {node} to {log_path}', flush=True)
                    submitted = False
                    if wait_for_login(fd, log, timeout=None):
                        try:
                            keys = keyboard_codes(read_test_password(password)) + ['key 0028']
                            submitted = submit_login(fd, keys, log)
                            print('Pong accepted login HID reports; waiting for desktop launch' if submitted else
                                  'Automatic login already attempted in this boot', flush=True)
                        except (TimeoutError, ValueError) as error:
                            print(f'Pong automatic login: {error}', flush=True)
                    capture_session(fd, log, submitted)
            finally:
                os.close(fd)
        except OSError as error:
            print(f'Pong CDC: {error}', flush=True)
        time.sleep(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('usb_port', type=Path, nargs='?', help='Pong port under /sys/bus/usb/devices')
    parser.add_argument('--check', action='store_true', help='check readiness without pressing a key')
    parser.add_argument('--enter', action='store_true', help='press Return after entering text')
    parser.add_argument('--auto', type=Path, metavar='PRIVATE_PASSWORD_FILE',
                        help='wait for the boot login prompt and enter the local test password once')
    parser.add_argument('--resume', action='store_true',
                        help='check an already captured active boot login before sending the test password')
    parser.add_argument('--claim', action='store_true',
                        help='claim the current boot login before submitting automatic keystrokes')
    parser.add_argument('--log', type=Path, help='append console output during automatic login')
    parser.add_argument('--watch', action='store_true', help='listen for the Pong console across boots')
    parser.add_argument('--trial-log', type=Path, help='optional symlink to the active trial log')
    args = parser.parse_args()
    if (args.check and args.enter or args.auto and (args.check or args.enter or not args.log)
            or (args.log or args.resume or args.claim) and not args.auto):
        parser.error('Use --auto with --log, or use --check or --enter for manual operation')
    if args.watch:
        if not args.auto or args.usb_port or args.resume:
            parser.error('Use --watch with --auto and --log to listen across boots')
        watch_console(args.auto, args.log, args.trial_log)
        return
    if not args.usb_port or args.trial_log:
        parser.error('Select a Pong USB port, or use --watch')
    try:
        node = console_node(args.usb_port)
        keys = []
        if args.auto:
            keys = keyboard_codes(read_test_password(args.auto)) + ['key 0028']
        elif not args.check:
            with warnings.catch_warnings():
                warnings.simplefilter('error', getpass.GetPassWarning)
                keys = keyboard_codes(getpass.getpass('Pong keyboard text (US layout): '))
            if args.enter:
                keys.append('key 0028')

        fd = os.open(node, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            configure_console(fd)
            if not args.auto or args.resume:
                termios.tcflush(fd, termios.TCIFLUSH)
            if args.auto:
                if args.resume:
                    capture = args.log.read_bytes()
                    active = re.findall(rb'^exec: pid ([0-9]+) SecurityAgent\r?$', capture, re.M)
                    if (not active or b'exec: pid ' not in capture or b' loginwindow' not in capture
                            or b'exit: pid ' + active[-1] + b' SecurityAgent ' in capture
                            or re.search(rb'^exec: pid [0-9]+ (Dock|Finder|ControlCenter)\r?$', capture, re.M)):
                        raise ValueError('Captured boot has no active Pong login prompt')
                with args.log.open('ab', buffering=0) as log:
                    if not args.resume and not wait_for_login(fd, log):
                        raise ValueError('No active Pong boot login prompt was observed')
                    if not submit_login(fd, keys, log, claim=args.claim):
                        print('Automatic login already attempted in this boot')
                        return
            else:
                exchange(fd, 'keyboard', (b'ready',))
                send_keys(fd, keys)
        finally:
            os.close(fd)
        print('Pong CDC keyboard ready' if args.check else 'Pong accepted the HID reports')
    except (getpass.GetPassWarning, EOFError, OSError, ValueError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
