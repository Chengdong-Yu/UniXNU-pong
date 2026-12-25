"""Assemble the driver's GPU scaler without rebuilding the Rust runtime."""
from pathlib import Path
import json
import re
import subprocess


def protocol_version():
    wire = Path(__file__).resolve().parents[1]/'drivers/PongAdreno/PongScanoutWire.h'
    versions = re.findall(r'\bPongScanoutVersion\s*=\s*(\d+)', wire.read_text())
    if len(versions) != 1:
        raise RuntimeError('Missing unique owned scanout protocol version')
    return int(versions[0])


def require_bundle(bundle):
    """Reject an older presenter before opening any target filesystem."""
    bundle = Path(bundle)
    report_path = bundle.parent/'build-report.json'
    if bundle.is_symlink() or report_path.is_symlink() or not report_path.is_file():
        raise RuntimeError('Matching native Metal build receipt required')
    if report_path.stat().st_size > 1048576:
        raise RuntimeError('Unexpected native Metal build receipt size')
    report = json.loads(report_path.read_text())
    if ((report.get('guest'), report.get('arch'), report.get('scanout_protocol')) !=
            ('22G100', 'arm64e', protocol_version()) or report.get('bundle_assembled') is False):
        raise RuntimeError('Rebuild the complete native Metal bundle for the selected scanout protocol')
    required = {'Info.plist', 'PongAdrenoMetal', 'PongMetalBridge.dylib', 'libvulkan_freedreno.dylib'}
    entries = list(bundle.iterdir())
    if (bundle.name != 'PongAdrenoMetal.bundle' or not required <= {p.name for p in entries} or
            any(p.is_symlink() or not p.is_file() or p.name not in required | {'PongAdrenoMetal.primelist'}
                for p in entries)):
        raise RuntimeError('Incomplete matching native Metal bundle')
    return report


def prepare(directory):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    source = Path(__file__).resolve().parents[1]/'drivers/PongMetal/shaders/scanout_scale.ll'
    intermediate = directory/'scanout_scale.unoptimized.air'
    air = directory/'scanout_scale.air'
    subprocess.run(['/opt/local/bin/llvm-as-mp-18', str(source), '-o', str(intermediate)], check=True)
    optimized = directory/'scanout_scale.inlined.ll'
    # The generic LLVM inliner does not recognize Apple's AIR target name.
    # Only its target-independent inlining pass runs with an AArch64 spelling;
    # restore the exact AIR triple before assembling the delivered module.
    subprocess.run(['/opt/local/bin/opt-mp-18', '-mtriple=aarch64-unknown-unknown',
                    '-passes=always-inline', '-S', str(intermediate), '-o', str(optimized)], check=True)
    text = optimized.read_text()
    triple = next(line for line in source.read_text().splitlines() if line.startswith('target triple ='))
    text = '\n'.join(triple if line.startswith('target triple =') else line for line in text.splitlines())+'\n'
    optimized.write_text(text)
    subprocess.run(['/opt/local/bin/llvm-as-mp-18', str(optimized), '-o', str(air)], check=True)
    data = air.read_bytes()
    rows = [','.join('0x%02x' % value for value in data[i:i+16]) for i in range(0, len(data), 16)]
    header = directory/'PongScanoutScaleAir.h'
    header.write_text('/* Generated from the owned scanout_scale.ll shader. */\n'
                      'alignas(16) static const unsigned char kPongScanoutScaleAir[]={\n'+
                      ',\n'.join(rows)+'\n};\n')
    intermediate.unlink()
    optimized.unlink()
    return air
