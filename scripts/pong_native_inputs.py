"""Host inputs for Pong builders; local paths never belong in public recipes."""
import os
import json
from pathlib import Path
import tomllib
import pong_paths

ROOT = Path(__file__).resolve().parents[1]


def native_identity():
    """Selected software presentation, independent of restore/ABI provenance."""
    return json.loads((ROOT / 'configs/pong-phone-identity.json').read_text())


def native_render_workspace():
    """Qualified software layout; physical dimensions still come from PE video."""
    profile = native_identity()
    workspace = profile.get('render_workspace', {})
    values = tuple(workspace.get(key) for key in ('width', 'height', 'scale'))
    if (profile.get('product') != 'iPhone16,2' or
            any(type(value) is not int for value in values) or
            values != (1290, 2796, 3) or profile.get('artwork_subtype') != values[1] or
            profile.get('artwork_scale') != values[2]):
        raise RuntimeError('Review native screen-specification support before changing the D84 workspace')
    return workspace


def native_identity_flags():
    identity = native_identity()
    keys = {'PONG_PRODUCT_TYPE': 'product', 'PONG_PRODUCT_NAME': 'name',
            'PONG_HARDWARE_MODEL': 'board', 'PONG_DEVICE_CLASS': 'device_class',
            'PONG_REGULATORY_MODEL': 'regulatory_model',
            'PONG_MODEL_NUMBER': 'model_number', 'PONG_REGION': 'region',
            'PONG_BASEBAND_FAMILY': 'baseband_family', 'PONG_BASEBAND_CHIPSET': 'baseband_chipset'}
    return ['-D' + name + '=' + json.dumps(identity[key], ensure_ascii=True)
            for name, key in keys.items()]


def native_arch():
    arch = os.environ.get('UNIXNU_BUILD_ARCH') or options().get('arch', 'arm64e')
    if arch != 'arm64e':
        raise RuntimeError('Unsupported native architecture: ' + str(arch))
    return arch


def native_target(minimum='18.0'):
    return native_arch() + '-apple-ios' + minimum


def native_kernel_flags():
    return ['-DXNU_PONG_NATIVE_PAC=' + str(int(native_arch() == 'arm64e'))]


def native_release():
    build = options().get('guest_build', '22G100')
    versions = {'22G100': '18.6.2'}
    if build not in versions:
        raise RuntimeError('No selected native OS release for ' + str(build))
    return versions[build], build


def options():
    local = ROOT / 'local.toml'
    return tomllib.loads(local.read_text()).get('pong_build', {}) if local.exists() else {}


def input_path(name):
    variables = {
        'baseband_source': ('PONG_BASEBAND_SOURCE',),
        'sheng_source': ('PONG_SHENG_ROOT', 'UNIXNU_SHENG_ROOT'),
        'wifi_shared': ('PONG_WIFI_SHARED',),
        'wifi_linux': ('PONG_WIFI_SOURCE',),
        'wifi_firmware': ('PONG_WIFI_FIRMWARE',),
        'networking_source': ('PONG_NETWORKING_SOURCE',),
        'audio_container': ('PONG_AUDIO_CONTAINER',),
        'audio_clock_source': ('PONG_AUDIO_CLOCK_CACHE',),
        'storage_source': ('PONG_STORAGE_HEADERS',),
        'hid_source': ('PONG_HID_SOURCE',),
    }
    defaults = {
        'baseband_source': ROOT / 'refer/ipados18/QcomBaseband',
        'sheng_source': ROOT / 'refer/ipados18/UniXNU-sheng',
        'wifi_shared': ROOT / 'refer/ipados18/Ath12kWifi',
        'wifi_linux': ROOT / 'refer/ipados18/linux-7.0.14',
        'wifi_firmware': ROOT / 'out/ipados18/firmware/qca6490',
        'networking_source': ROOT / 'refer/IONetworkingFamily-188',
        'audio_container': ROOT / 'out/ipados18/firmware/audio/tfa98xx.cnt',
        'audio_clock_source': ROOT / 'out/ios18e/systemos/System/Library/Caches/com.apple.dyld',
        'storage_source': ROOT / 'refer/ipados18/IOStorageFamily-323',
        'hid_source': ROOT / 'refer/IOHIDFamily-2115.140.4',
    }
    selected = next((os.environ[k] for k in variables[name] if os.environ.get(k)), None)
    path = Path(selected or options().get(name, defaults[name])).expanduser()
    return (path if path.is_absolute() else ROOT / path).resolve()


def build_env():
    env = dict(os.environ)
    env.setdefault('UNIXNU_BUILD_ARCH', native_arch())
    if env.get('PONG_DEVELOPER_DIR'):
        env['DEVELOPER_DIR'] = str(Path(env['PONG_DEVELOPER_DIR']).expanduser())
    elif not env.get('DEVELOPER_DIR') and options().get('developer_dir'):
        path = Path(options()['developer_dir']).expanduser()
        env['DEVELOPER_DIR'] = str((path if path.is_absolute() else ROOT / path).resolve())
    elif not env.get('DEVELOPER_DIR'):
        env['DEVELOPER_DIR'] = str(pong_paths.developer_dir())
    return env
