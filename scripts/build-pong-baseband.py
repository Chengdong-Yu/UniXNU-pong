#!/usr/bin/env python3
"""Build the public QMUX/IOKit bridge using the selected Darwin24 compile record.

This does not link or publish a baseband. The SC7180 IPA/board implementation
is deliberately excluded; SM8475 uses different IPA and DMA hardware.
"""
import argparse
import json
from pathlib import Path
import subprocess
from pong_native_inputs import input_path, build_env, native_release


def build(tree, source, out):
    build=native_release()[1]
    object_root='ios-size-obj' if build=='22G100' else 'ios-obj'
    record_paths = list((tree / 'build/xnu'/object_root).glob('**/IOPlatformExpert.cpo.json'))
    record_paths = [p for p in record_paths if '/DEVELOPMENT_ARM64_PONG/' in str(p)]
    if len(record_paths) != 1:
        raise RuntimeError('Select one configured XNU target with C++ compile records')
    record = json.loads(record_paths[0].read_text().strip().rstrip(','))
    file = source / 'baseband/coachz_baseband.cpp'
    if not file.is_file():
        raise RuntimeError('Fetch the pinned QcomBaseband source first')
    out.mkdir(parents=True, exist_ok=True)
    original=file
    if build=='22G100':
        # Keep the fetched public repository pristine. This target owns a
        # generated overlay and its exact native ABI adaptation only.
        native=file.read_text()
        marker='// Selectors and shapes: coachz_bb_channels.h (libIOABP\'s IOConnectCall* sites).'
        entry='''  if (!args) return kIOReturnBadArgument;
  switch (selector) {'''
        if native.count(marker)!=1 or native.count(entry)!=1:
            raise RuntimeError('Review changed public IOABP dispatch before applying native bounds')
        native=native.replace(marker,'#include "PongBaseband22G100.h"\n'+marker)
        native=native.replace(entry,'''  IOReturn shape = pong_baseband22_validate(selector, args);
  if (shape != kIOReturnSuccess) return shape;
  switch (selector) {''')
        file=out/'coachz_baseband22g100.cpp';file.write_text(native)
    obj = out / 'QcomBaseband.o'
    raw, command, i = record['arguments'], [], 0
    while i < len(raw):
        value = raw[i]
        if value in ('-o', '-MF', '-MT', '-MJ'):
            i += 2
            continue
        if value == '-Xclang' and i + 1 < len(raw) and raw[i + 1].startswith('-W'):
            i += 2
            continue
        if value == record['file']:
            value = str(file)
        if value not in ('-MD', '-MP') and not value.startswith('-W'):
            command.append(value)
        i += 1
    if str(file) not in command:
        raise RuntimeError('Unrecognized selected XNU compiler record')
    command += ['-o', str(obj), '-I', str(source / 'baseband'),
                '-I', str(Path(__file__).resolve().parents[1]/'drivers/PongBaseband'),
                '-mgeneral-regs-only', '-Wall', '-Wextra']
    result = subprocess.run(command, cwd=record['directory'], env=build_env(),
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    (out / 'compile.log').write_text(result.stdout)
    (out / 'compile-command.json').write_text(json.dumps(command, indent=2) + '\n')
    if result.returncode:
        raise RuntimeError(result.stdout[-6000:])
    # The Pong transport is a protocol implementation only. It has no
    # hardware init, and is not linked/published until real MPSS and GLINK
    # provide packet ownership and reset callbacks.
    qrtr_source=Path(__file__).resolve().parents[1]/'drivers/PongBaseband/PongModemQrtr.cpp'
    qrtr_object=out/'PongModemQrtr.o'
    qrtr_command=[str(qrtr_source) if x==str(file) else str(qrtr_object) if x==str(obj) else x for x in command]
    result=subprocess.run(qrtr_command,cwd=record['directory'],env=build_env(),
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    (out/'qrtr-compile.log').write_text(result.stdout)
    (out/'qrtr-compile-command.json').write_text(json.dumps(qrtr_command,indent=2)+'\n')
    if result.returncode:raise RuntimeError(result.stdout[-6000:])
    control_source=Path(__file__).resolve().parents[1]/'drivers/PongBaseband/PongModemControl.cpp'
    control_object=out/'PongModemControl.o'
    control_command=[str(control_source) if x==str(file) else str(control_object) if x==str(obj) else x for x in command]
    control_command+=['-I',str(Path(__file__).resolve().parents[1]/'drivers/PongPower')]
    result=subprocess.run(control_command,cwd=record['directory'],env=build_env(),
                          stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    (out/'control-compile.log').write_text(result.stdout)
    (out/'control-compile-command.json').write_text(json.dumps(control_command,indent=2)+'\n')
    if result.returncode:raise RuntimeError(result.stdout[-6000:])
    archive = out / 'libQcomBaseband.a'
    subprocess.run(['xcrun', 'libtool', '-static', '-o', str(archive), str(obj),str(qrtr_object),str(control_object)],
                   env=build_env(), check=True)
    revision = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
    report = dict(source_revision=revision, compile_record=str(record_paths[0]),
                  archive=str(archive), board='pong', soc='SM8475', os=build,
                  sources=['baseband/coachz_baseband.cpp','PongBaseband/PongModemQrtr.cpp','PongBaseband/PongModemControl.cpp'], coachz_ipa_included=False,
                  source_overlay=str(file) if file!=original else None,
                  native_ioabp_contract='22G100 selectors0..12, bounded64KiB transfers; no fake map/time completion' if build=='22G100' else None,
                  runtime_linked=False, runtime_qualified=False,
                  qrtr='64KiB bounded workspace; actual service changes, replies, confirm_rx and reset removal',
                  control='real GLINK IPCRTR lifecycle and modem PID1 SMP2P; board supplies prepared FIFO/items/doorbells',
                  pending=['Pong PAS/GLINK/QRTR/rmtfs', build+' ABM startup',
                           'SM8475 IPA/GSI data path', 'real SIM and registration'])
    (out / 'build-report.json').write_text(json.dumps(report, indent=2) + '\n')
    print('Compiled selected-ABI QMUX/IOKit bridge:', archive)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tree', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    p.add_argument('--source', type=Path)
    a = p.parse_args()
    build(a.tree.resolve(), (a.source or input_path('baseband_source')).resolve(), a.out.resolve())
