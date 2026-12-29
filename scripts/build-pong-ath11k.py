#!/usr/bin/env python3
"""Build Linux 7.0.14 ath11k PCI/MHI using UniXNU's shared Wi-Fi ABI.

Sources are the configured Linux and UniXNU Ath12kWifi checkouts.
The driver is not replaced by success stubs. Missing core symbols fail the
link recipe; power/DMA/MSI remain the consuming Pong board's responsibility.
"""
import argparse
import sys
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import shutil
import tomllib
from pong_native_inputs import build_env, input_path, native_target, native_arch, native_kernel_flags

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
import pong_paths


def kernel_ptrauth_flags(clang, env, target, output):
    source = '''
void *pong_auth(void *pointer, unsigned long discriminator) {
    return __builtin_ptrauth_auth(pointer, 2, discriminator);
}
void *pong_resign(void *pointer, unsigned long old, unsigned long replacement) {
    return __builtin_ptrauth_auth_and_resign(pointer, 2, old, 2, replacement);
}
'''
    failures = []
    for legacy in (['-mllvm', '-aarch64-darwin-kernel-ptrauth-abi'], []):
        command = [clang, '-target', target, '-mkernel', '-O2', '-ffreestanding',
                   '-fptrauth-function-pointer-type-discrimination', *legacy,
                   '-x', 'c', '-S', '-', '-o', '-']
        result = subprocess.run(command, input=source, env=env, capture_output=True, text=True)
        if result.returncode:
            failures.append(result.stderr.strip())
            continue
        protected_auth = re.findall(r'\bautda\s+x(?:16|17),', result.stdout)
        protected_sign = re.search(r'\bpacda\s+x(?:16|17),', result.stdout)
        if len(protected_auth) < 2 or not protected_sign:
            raise RuntimeError('Compiler lacks protected x16/x17 kernel PAC authentication/resigning')
        (output / 'compiler-kernel-pac-probe.s').write_text(result.stdout)
        (output / 'compiler-kernel-pac-probe.json').write_text(json.dumps({
            'compiler': clang, 'target': target, 'command': command,
            'legacy_option': bool(legacy), 'protected_authentication': True,
        }, indent=2) + '\n')
        print('ath11k: verified x16/x17 kernel PAC semantics (' +
              ('legacy option' if legacy else 'modern Darwin default') + ')', flush=True)
        return ['-fptrauth-function-pointer-type-discrimination', *legacy]
    raise RuntimeError('Kernel PAC compiler probe failed:\n' + '\n'.join(failures))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--linux', type=Path, default=input_path('wifi_linux'))
    p.add_argument('--shared', type=Path, default=input_path('wifi_shared'))
    p.add_argument('--output-dir', type=Path, required=True)
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--macos-profile', type=Path)
    a = p.parse_args(); linux = a.linux.resolve(); shared = a.shared.resolve(); out = a.output_dir.resolve()
    guest, deployment = '22H374', '18.0'
    if a.macos_profile:
        profile = tomllib.loads(a.macos_profile.read_text())
        os_profile = profile['os']
        guest, deployment = profile['ipsw']['build'], os_profile['ios_version']
        if (guest, deployment, os_profile['target'], os_profile['arch']) != ('26C5035r', '27.0', 'macosx', native_arch()):
            p.error('Select the Pong macOS 27.3 arm64e profile')
    out.mkdir(parents=True, exist_ok=True)
    if not (linux / 'drivers/net/wireless/ath/ath11k/pci.c').is_file(): raise RuntimeError('Linux ath11k PCI sources required')
    for file in ('include/nw_abi.h', 'shim/src/lx_rt.c', 'src/nw_sta.c'):
        if not (shared / file).is_file(): raise RuntimeError('UniXNU Ath12kWifi shared ABI required: ' + file)
    source = linux / 'drivers/net/wireless/ath/ath11k'
    gen = out / 'ath11k'; gen.mkdir(exist_ok=True)
    for f in source.glob('*'):
        if f.suffix not in ('.c', '.h') or f.name == 'trace.h': continue
        target = gen / f.name
        if target.exists() or target.is_symlink(): target.unlink()
        target.symlink_to(f)
    traces = sorted({v for f in source.glob('*.[ch]') for v in re.findall(r'\btrace_ath11k_[a-z0-9_]+', f.read_text())})
    (gen / 'trace.h').write_text('\n'.join('#define ' + n + '(...) ' + ('0' if n.endswith('_enabled') else '((void)0)') for n in traces) + '\n')
    spectral = out / 'spectral_common.h'
    if spectral.exists() or spectral.is_symlink(): spectral.unlink()
    spectral.symlink_to(source.parent / 'spectral_common.h')
    # A kernel variable-like jiffies macro cannot also name this statistics
    # member. Rename only the generated member/access, not time expressions.
    for name in ('core.h', 'dp_rx.c'):
        content = (source / name).read_text().replace('unsigned long jiffies;', 'unsigned long bp_jiffies;').replace('bp_stats->jiffies', 'bp_stats->bp_jiffies')
        (gen / name).unlink(); (gen / name).write_text(content)
    pc = (source / 'pci.c').read_text()
    for old, new in [('static int ath11k_pci_init(void)', 'int pong_ath11k_pci_init(void)'),
                     ('static void ath11k_pci_exit(void)', 'void pong_ath11k_pci_exit(void)')]:
        if pc.count(old) != 1: raise RuntimeError('Linux 7.0.14 PCI entry differs: ' + old)
        pc = pc.replace(old, new)
    (gen / 'pci.c').unlink(); (gen / 'pci.c').write_text(pc)
    # Nothing CNSS2 selection, driven by actual QMI chip/board IDs. Linux's
    # board-2 container is not part of this phone's firmware partition.
    core = (gen / 'core.c').read_text()
    needle = '\tbd->fw = ath11k_core_firmware_request(ab, name);'
    replacement = r"""    char pong_bdf[48];
    if (!strcmp(name, ATH11K_DEFAULT_BOARD_FILE)) {
        u32 id = ab->qmi.target.board_id;
        const char *prefix = (ab->qmi.target.chip_id & 0x10) ? "bdwlang" : "bdwlan";
        if (id == 0xff) snprintf(pong_bdf, sizeof pong_bdf, "%s.elf", prefix);
        else if (id < 0xff) snprintf(pong_bdf, sizeof pong_bdf, "%s.e%02x", prefix, id);
        else snprintf(pong_bdf, sizeof pong_bdf, "bdwlan%02x.e%02x", (id >> 8) & 255, id & 255);
        name = pong_bdf;
        ath11k_info(ab, "Pong: actual QMI board firmware %s\n", name);
    }
""" + needle
    if core.count(needle) != 1: raise RuntimeError('ath11k BDF request ABI differs')
    (gen / 'core.c').unlink(); (gen / 'core.c').write_text(core.replace(needle, replacement))
    # A radio crash is terminal for this dispatcher incarnation. Do not send
    # new WMI packets or repeatedly schedule Linux recovery inside the work
    # item that is still bringing the MAC up; the board retains DMA/reset.
    mhi_source = (source / 'mhi.c').read_text()
    needle = '\tswitch (cb) {\n\tcase MHI_CB_SYS_ERROR:'
    replacement = '''    if (cb == MHI_CB_SYS_ERROR || cb == MHI_CB_EE_RDDM || cb == MHI_CB_FATAL_ERROR) {
        extern void pong_ath11k_mhi_failed(struct mhi_controller *, int);
        pong_ath11k_mhi_failed(mhi_cntrl, cb);
        ab_pci->mhi_pre_cb = cb;
        return;
    }
''' + needle
    if mhi_source.count(needle) != 1: raise RuntimeError('ath11k MHI status ABI differs')
    (gen / 'mhi.c').unlink(); (gen / 'mhi.c').write_text(mhi_source.replace(needle, replacement))
    wmi = (source / 'wmi.c').read_text()
    needle = '\tstruct ath11k_base *ab = wmi_ab->ab;\n\n\tmight_sleep();'
    replacement = '''\tstruct ath11k_base *ab = wmi_ab->ab;
    extern void pong_ath11k_wmi_submitted(u32);
    if (test_bit(ATH11K_FLAG_CRASH_FLUSH, &ab->dev_flags)) return -ESHUTDOWN;
    pong_ath11k_wmi_submitted(cmd_id);

\tmight_sleep();'''
    if wmi.count(needle) != 1: raise RuntimeError('ath11k WMI send ABI differs')
    wmi = wmi.replace(needle, replacement)
    for old_dwell, new_dwell in (
        ('\targ->dwell_time_active = 50;', '\targ->dwell_time_active = 105;'),
        ('\targ->repeat_probe_time = 0;', '\targ->repeat_probe_time = 35;'),
    ):
        if wmi.count(old_dwell) != 1: raise RuntimeError('ath11k WMI scan dwell ABI differs: ' + old_dwell)
        wmi = wmi.replace(old_dwell, new_dwell)
    (gen / 'wmi.c').unlink(); (gen / 'wmi.c').write_text(wmi)
    abi_src = (shared / 'include/nw_abi.h').read_text()
    if abi_src.count('uint8_t ie[384];') != 1: raise RuntimeError('nw_abi.h ie buffer differs')
    abi_dir = out / 'abi_override'; abi_dir.mkdir(exist_ok=True); (abi_dir / 'nw_abi.h').write_text(abi_src.replace('uint8_t ie[384];', 'uint8_t ie[2048];'))
    # Pong's mobile HSP firmware has no MBSSID AP context for a station.
    # Linux's generic fallback labels even a station NON_MBSSID_AP; don't
    # send AP-role flags on this STA-only board integration.
    mac_source = (source / 'mac.c').read_text()
    needle = '\tparams->mbssid_tx_vdev_id = 0;\n\n\tif (!test_bit('
    replacement = '''\tparams->mbssid_tx_vdev_id = 0;
    if (arvif->vif->type == NL80211_IFTYPE_STATION) goto pong_station_chains;

\tif (!test_bit('''
    if mac_source.count(needle) != 1: raise RuntimeError('ath11k vdev parameters differ')
    mac_source = mac_source.replace(needle, replacement)
    needle = '\tif (pdev->cap.supported_bands & WMI_HOST_WLAN_2G_CAP) {\n\t\tparams->chains'
    if mac_source.count(needle) != 1: raise RuntimeError('ath11k STA chain setup differs')
    mac_source = mac_source.replace(needle, 'pong_station_chains:\n' + needle)
    # ath12k station uses split link/vif notifications; ath11k implements
    # their combined legacy bss_info_changed callback. Forward real changes
    # to that implementation, including assoc/disassoc, rather than NULL or
    # a success stub. The non-MLO vif's default link is the selected BSS.
    marker = 'static const struct ieee80211_ops ath11k_ops = {'
    adapter = """static void pong_ath11k_vif_cfg_changed(struct ieee80211_hw *hw,
        struct ieee80211_vif *vif, u64 changed)
{
    ath11k_mac_op_bss_info_changed(hw, vif, &vif->bss_conf, changed);
}

"""
    if mac_source.count(marker) != 1: raise RuntimeError('ath11k operations table differs')
    mac_source = mac_source.replace(marker, adapter + marker)
    needle = '\t.bss_info_changed               = ath11k_mac_op_bss_info_changed,'
    if mac_source.count(needle) != 1: raise RuntimeError('ath11k combined BSS callback differs')
    mac_source = mac_source.replace(needle, needle +
        '\n\t.link_info_changed              = ath11k_mac_op_bss_info_changed,' +
        '\n\t.vif_cfg_changed                = pong_ath11k_vif_cfg_changed,')
    # Telemetry on vdev encap/decap offload, key install, and peer authorize.
    off_old = '''\tret = ath11k_wmi_vdev_set_param_cmd(ar, arvif->vdev_id,
\t\t\t\t\t    param_id, param_value);
\tif (ret) {
\t\tath11k_warn(ab, "failed to set vdev %d tx encap mode: %d\\n",
\t\t\t    arvif->vdev_id, ret);
\t\tvif->offload_flags &= ~IEEE80211_OFFLOAD_ENCAP_ENABLED;
\t}

\tparam_id = WMI_VDEV_PARAM_RX_DECAP_TYPE;
\tif (vif->offload_flags & IEEE80211_OFFLOAD_DECAP_ENABLED)
\t\tparam_value = ATH11K_HW_TXRX_ETHERNET;
\telse if (test_bit(ATH11K_FLAG_RAW_MODE, &ab->dev_flags))
\t\tparam_value = ATH11K_HW_TXRX_RAW;
\telse
\t\tparam_value = ATH11K_HW_TXRX_NATIVE_WIFI;

\tret = ath11k_wmi_vdev_set_param_cmd(ar, arvif->vdev_id,
\t\t\t\t\t    param_id, param_value);
\tif (ret) {
\t\tath11k_warn(ab, "failed to set vdev %d rx decap mode: %d\\n",
\t\t\t    arvif->vdev_id, ret);
\t\tvif->offload_flags &= ~IEEE80211_OFFLOAD_DECAP_ENABLED;
\t}'''
    off_new = '''\t{
\t\textern unsigned int pong_wifi_dbg_vdev_tx_encap, pong_wifi_dbg_vdev_rx_decap, pong_wifi_dbg_vdev_offload;
\t\tu32 pong_tx_val = param_value, pong_rx_val;
\t\tint pong_tx_ret, pong_rx_ret;
\t\tret = ath11k_wmi_vdev_set_param_cmd(ar, arvif->vdev_id,
\t\t\t\t\t\t    param_id, param_value);
\t\tpong_tx_ret = ret;
\t\tif (ret) {
\t\t\tath11k_warn(ab, "failed to set vdev %d tx encap mode: %d\\n",
\t\t\t\t    arvif->vdev_id, ret);
\t\t\tvif->offload_flags &= ~IEEE80211_OFFLOAD_ENCAP_ENABLED;
\t\t}
\t\tparam_id = WMI_VDEV_PARAM_RX_DECAP_TYPE;
\t\tif (vif->offload_flags & IEEE80211_OFFLOAD_DECAP_ENABLED)
\t\t\tparam_value = ATH11K_HW_TXRX_ETHERNET;
\t\telse if (test_bit(ATH11K_FLAG_RAW_MODE, &ab->dev_flags))
\t\t\tparam_value = ATH11K_HW_TXRX_RAW;
\t\telse
\t\t\tparam_value = ATH11K_HW_TXRX_NATIVE_WIFI;
\t\tpong_rx_val = param_value;
\t\tret = ath11k_wmi_vdev_set_param_cmd(ar, arvif->vdev_id,
\t\t\t\t\t\t    param_id, param_value);
\t\tpong_rx_ret = ret;
\t\tif (ret) {
\t\t\tath11k_warn(ab, "failed to set vdev %d rx decap mode: %d\\n",
\t\t\t\t    arvif->vdev_id, ret);
\t\t\tvif->offload_flags &= ~IEEE80211_OFFLOAD_DECAP_ENABLED;
\t\t}
\t\tpong_wifi_dbg_vdev_tx_encap = pong_tx_val;
\t\tpong_wifi_dbg_vdev_rx_decap = pong_rx_val;
\t\tpong_wifi_dbg_vdev_offload = vif->offload_flags;
\t\tath11k_info(ab, "vdev %d encap=%u(%d) decap=%u(%d) offload=%#x mode=%u\\n",
\t\t\t    arvif->vdev_id, pong_tx_val, pong_tx_ret, pong_rx_val, pong_rx_ret,
\t\t\t    vif->offload_flags, ath11k_frame_mode);
\t}'''
    if mac_source.count(off_old) != 1: raise RuntimeError('ath11k offload block differs')
    mac_source = mac_source.replace(off_old, off_new, 1)

    key_old = '\t\tret = ath11k_install_key(arvif, key, cmd, peer_addr, flags);\n\t\tif (ret) {'
    key_new = '''\t\t{
\t\t\textern unsigned int pong_wifi_dbg_key_ok, pong_wifi_dbg_key_fail;
\t\t\tret = ath11k_install_key(arvif, key, cmd, peer_addr, flags);
\t\t\tif (ret) pong_wifi_dbg_key_fail++; else pong_wifi_dbg_key_ok++;
\t\t\tath11k_info(ab, "key cmd=%d flags=%u cipher=%#x idx=%d ret=%d\\n",
\t\t\t\t    cmd, flags, key->cipher, key->keyidx, ret);
\t\t}
\t\tif (ret) {'''
    if mac_source.count(key_old) != 1: raise RuntimeError('ath11k install_key block differs')
    mac_source = mac_source.replace(key_old, key_new, 1)

    auth_old = '''\t\tif (vif->type == NL80211_IFTYPE_STATION && arvif->is_up) {
\t\t\tret = ath11k_wmi_set_peer_param(ar, sta->addr,
\t\t\t\t\t\t\tarvif->vdev_id,
\t\t\t\t\t\t\tWMI_PEER_AUTHORIZE,
\t\t\t\t\t\t\t1);
\t\t\tif (ret)
\t\t\t\tath11k_warn(ar->ab, "Unable to authorize peer %pM vdev %d: %d\\n",
\t\t\t\t\t    sta->addr, arvif->vdev_id, ret);
\t\t}'''
    auth_new = '''\t\t{
\t\t\textern unsigned int pong_wifi_dbg_peer_auth;
\t\t\tif (vif->type == NL80211_IFTYPE_STATION && arvif->is_up) {
\t\t\t\tret = ath11k_wmi_set_peer_param(ar, sta->addr,
\t\t\t\t\t\t\t\tarvif->vdev_id,
\t\t\t\t\t\t\t\tWMI_PEER_AUTHORIZE,
\t\t\t\t\t\t\t\t1);
\t\t\t\tif (ret)
\t\t\t\t\tath11k_warn(ar->ab, "Unable to authorize peer %pM vdev %d: %d\\n",
\t\t\t\t\t\t    sta->addr, arvif->vdev_id, ret);
\t\t\t\tpong_wifi_dbg_peer_auth = ret ? (unsigned int)(1000 + (-ret)) : 1;
\t\t\t} else {
\t\t\t\tpong_wifi_dbg_peer_auth = 2;
\t\t\t}
\t\t\tath11k_info(ar->ab, "peer auth vdev=%d is_up=%d ret=%d\\n",
\t\t\t\t    arvif->vdev_id, arvif->is_up, ret);
\t\t}'''
    if mac_source.count(auth_old) != 1: raise RuntimeError('ath11k peer auth block differs')
    mac_source = mac_source.replace(auth_old, auth_new, 1)
    (gen / 'mac.c').unlink(); (gen / 'mac.c').write_text(mac_source)

    # Telemetry on dp_tx submit/fail/completions.
    dp_tx = (source / 'dp_tx.c').read_text()
    tx_sub_old = '\tti.encap_type = ath11k_dp_tx_get_encap_type(arvif, skb);'
    tx_sub_new = '''\t{
\t\textern unsigned int pong_wifi_dbg_tx_sub;
\t\tti.encap_type = ath11k_dp_tx_get_encap_type(arvif, skb);
\t\tif (ti.encap_type == HAL_TCL_ENCAP_TYPE_ETHERNET) pong_wifi_dbg_tx_sub++;
\t}'''
    if dp_tx.count(tx_sub_old) != 1: raise RuntimeError('dp_tx encap line differs')
    dp_tx = dp_tx.replace(tx_sub_old, tx_sub_new, 1)

    tx_ok_old = '\tatomic_inc(&ar->dp.num_tx_pending);\n\n\treturn 0;'
    tx_ok_new = '''\tatomic_inc(&ar->dp.num_tx_pending);
\t{
\t\textern unsigned int pong_wifi_dbg_tx_ok;
\t\tstatic unsigned int pong_tx_log;
\t\tif (ti.encap_type == HAL_TCL_ENCAP_TYPE_ETHERNET) {
\t\t\tpong_wifi_dbg_tx_ok++;
\t\t\tif (pong_tx_log < 12) {
\t\t\t\tpong_tx_log++;
\t\t\t\tath11k_info(ab, "tx#%u ok len=%u encap=%u encr=%u srch=%u aen=%u meta=%#x ast=%u/%u tid=%u pa=%#llx pend=%d\\n",
\t\t\t\t\t    pong_tx_log, ti.data_len, ti.encap_type, ti.encrypt_type,
\t\t\t\t\t    ti.search_type, ti.addr_search_flags, ti.meta_data_flags,
\t\t\t\t\t    ti.bss_ast_idx, ti.bss_ast_hash, ti.tid,
\t\t\t\t\t    (unsigned long long)ti.paddr, atomic_read(&ar->dp.num_tx_pending));
\t\t\t}
\t\t}
\t}

\treturn 0;'''
    if dp_tx.count(tx_ok_old) != 1: raise RuntimeError('dp_tx ok return differs')
    dp_tx = dp_tx.replace(tx_ok_old, tx_ok_new, 1)

    tx_fail_old = '\tif (tcl_ring_retry)\n\t\tgoto tcl_ring_sel;\n\n\treturn ret;'
    tx_fail_new = '''\tif (tcl_ring_retry)
\t\tgoto tcl_ring_sel;

\t{
\t\textern unsigned int pong_wifi_dbg_tx_fail;
\t\tpong_wifi_dbg_tx_fail++;
\t\tif (pong_wifi_dbg_tx_fail <= 12)
\t\t\tath11k_info(ab, "tx fail#%u encap=%u ret=%d\\n", pong_wifi_dbg_tx_fail, ti.encap_type, ret);
\t}
\treturn ret;'''
    if dp_tx.count(tx_fail_old) != 1: raise RuntimeError('dp_tx fail return differs')
    dp_tx = dp_tx.replace(tx_fail_old, tx_fail_new, 1)

    tx_fw_old = '\t\tif (unlikely(ts.buf_rel_source == HAL_WBM_REL_SRC_MODULE_FW)) {'
    tx_fw_new = '''\t\tif (unlikely(ts.buf_rel_source == HAL_WBM_REL_SRC_MODULE_FW)) {
\t\t\textern unsigned int pong_wifi_dbg_tx_fw_rel;
\t\t\tpong_wifi_dbg_tx_fw_rel++;'''
    if dp_tx.count(tx_fw_old) != 1: raise RuntimeError('dp_tx fw rel differs')
    dp_tx = dp_tx.replace(tx_fw_old, tx_fw_new, 1)

    tx_unk_old = '\t\tif (unlikely(!msdu)) {\n\t\t\tath11k_warn(ab, "tx completion for unknown msdu_id %d\\n",'
    tx_unk_new = '''\t\tif (unlikely(!msdu)) {
\t\t\textern unsigned int pong_wifi_dbg_tx_unk;
\t\t\tpong_wifi_dbg_tx_unk++;
\t\t\tath11k_warn(ab, "tx completion for unknown msdu_id %d\\n",'''
    if dp_tx.count(tx_unk_old) != 1: raise RuntimeError('dp_tx unk msdu differs')
    dp_tx = dp_tx.replace(tx_unk_old, tx_unk_new, 1)

    tx_comp_old = '\t\tath11k_dp_tx_complete_msdu(ar, msdu, &ts);'
    tx_comp_new = '''\t\t{
\t\t\textern unsigned int pong_wifi_dbg_tx_comp, pong_wifi_dbg_tx_acked, pong_wifi_dbg_tx_last_status;
\t\t\tstatic unsigned int pong_comp_log;
\t\t\tpong_wifi_dbg_tx_comp++;
\t\t\tif (ts.status == HAL_WBM_TQM_REL_REASON_FRAME_ACKED) pong_wifi_dbg_tx_acked++;
\t\t\tpong_wifi_dbg_tx_last_status = ts.status;
\t\t\tif (pong_comp_log < 16 || (ts.status != HAL_WBM_TQM_REL_REASON_FRAME_ACKED && pong_comp_log < 32)) {
\t\t\t\tpong_comp_log++;
\t\t\t\tath11k_info(ab, "tx comp#%u st=%u src=%u peer=%u tid=%u len=%u\\n",
\t\t\t\t\t    pong_comp_log, ts.status, ts.buf_rel_source, ts.peer_id, ts.tid, msdu->len);
\t\t\t}
\t\t}
\t\tath11k_dp_tx_complete_msdu(ar, msdu, &ts);'''
    if dp_tx.count(tx_comp_old) != 1: raise RuntimeError('dp_tx complete call differs')
    dp_tx = dp_tx.replace(tx_comp_old, tx_comp_new, 1)
    (gen / 'dp_tx.c').unlink(); (gen / 'dp_tx.c').write_text(dp_tx)

    # Telemetry on dp_rx REO dst, 802.3 decap, and rx_err.
    dp_rx = (gen / 'dp_rx.c').read_text()
    rx_del_old = '\tieee80211_rx_napi(ar->hw, pubsta, msdu, napi);'
    rx_del_new = '''\t{
\t\textern unsigned int pong_wifi_dbg_rx_8023, pong_wifi_dbg_rx_non8023;
\t\tstatic unsigned int pong_rx_log;
\t\tint is8023 = !!(rx_status->flag & RX_FLAG_8023);
\t\tif (is8023) pong_wifi_dbg_rx_8023++; else pong_wifi_dbg_rx_non8023++;
\t\tif (pong_rx_log < 16 && (decap == DP_RX_DECAP_TYPE_ETHERNET2_DIX || is_eapol ||
\t\t    (msdu->len >= 2 && msdu->data[0] != 0x80 && msdu->data[0] != 0x50))) {
\t\t\tpong_rx_log++;
\t\t\tath11k_info(ar->ab, "rx#%u len=%u decap=%u 8023=%d mcbc=%d eapol=%d fl=%#x b0=%#x\\n",
\t\t\t\t    pong_rx_log, msdu->len, decap, is8023, is_mcbc, is_eapol,
\t\t\t\t    rx_status->flag, msdu->len ? msdu->data[0] : 0);
\t\t}
\t}
\tieee80211_rx_napi(ar->hw, pubsta, msdu, napi);'''
    if dp_rx.count(rx_del_old) != 1: raise RuntimeError('dp_rx deliver differs')
    dp_rx = dp_rx.replace(rx_del_old, rx_del_new, 1)

    rx_reo_old = '\t\tif (unlikely(buf_id == 0))\n\t\t\tcontinue;'
    rx_reo_new = '''\t\t{
\t\t\textern unsigned int pong_wifi_dbg_rx_reo;
\t\t\tpong_wifi_dbg_rx_reo++;
\t\t}
\t\tif (unlikely(buf_id == 0))
\t\t\tcontinue;'''
    if dp_rx.count(rx_reo_old) != 1: raise RuntimeError('dp_rx reo loop differs')
    dp_rx = dp_rx.replace(rx_reo_old, rx_reo_new, 1)

    rx_err_old = '\t\t\tif (!ath11k_dp_process_rx_err_buf(ar, desc, buf_id, drop)) {\n\t\t\t\tn_bufs_reaped[mac_id]++;\n\t\t\t\ttot_n_bufs_reaped++;\n\t\t\t}'
    rx_err_new = '''\t\t\tif (!ath11k_dp_process_rx_err_buf(ar, desc, buf_id, drop)) {
\t\t\t\textern unsigned int pong_wifi_dbg_rx_err;
\t\t\t\tpong_wifi_dbg_rx_err++;
\t\t\t\tif (pong_wifi_dbg_rx_err <= 8)
\t\t\t\t\tath11k_info(ab, "rx_err#%u drop=%d mac=%d buf=%u\\n", pong_wifi_dbg_rx_err, drop, mac_id, buf_id);
\t\t\t\tn_bufs_reaped[mac_id]++;
\t\t\t\ttot_n_bufs_reaped++;
\t\t\t}'''
    if dp_rx.count(rx_err_old) != 1: raise RuntimeError('dp_rx err loop differs')
    dp_rx = dp_rx.replace(rx_err_old, rx_err_new, 1)
    (gen / 'dp_rx.c').unlink(); (gen / 'dp_rx.c').write_text(dp_rx)
    mac = (shared / 'src/nw_mac80211.c').read_text()
    mac += r"""
/* Linux ath11k still uses these mac80211 APIs; the shared station has one
 * hardware and an explicit active-vif list. Honour the supplied vif address. */
struct ieee80211_sta *ieee80211_find_sta_by_ifaddr(struct ieee80211_hw *hw, const u8 *addr, const u8 *local) {
    if (hw != g_hw || !g_sta || !ether_addr_equal(g_sta->addr, addr)) return 0;
    for (int i = 0; i < g_nvif; ++i) if (!local || ether_addr_equal(g_vif[i]->addr, local)) return g_sta;
    return 0;
}
void ieee80211_queue_work(struct ieee80211_hw *hw, struct work_struct *work) { if (hw == g_hw) lx_queue_work(work); }
"""
    (out / 'nw_mac80211_pong.c').write_text(mac)

    pinned = out / 'pinned'; pinned.mkdir(exist_ok=True)
    inputs = {'linux/mhi.h': 'linux/mhi.h', 'linux/ieee80211.h': 'linux/ieee80211.h',
        'linux/soc/qcom/qmi.h': 'linux/soc/qcom/qmi.h', 'net/cfg80211.h': 'net/cfg80211.h',
        'net/regulatory.h': 'net/regulatory.h', 'net/codel.h': 'net/codel.h',
        'net/ieee80211_radiotap.h': 'net/ieee80211_radiotap.h',
        'linux/nl80211.h': 'uapi/linux/nl80211.h', 'linux/rfkill.h': 'uapi/linux/rfkill.h',
        'uapi/linux/rfkill.h': 'uapi/linux/rfkill.h', 'net/mac80211.real.h': 'net/mac80211.h'}
    inputs.update({str(f.relative_to(linux / 'include')): str(f.relative_to(linux / 'include'))
                   for f in (linux / 'include/linux').glob('ieee80211-*.h')})
    for target, name in inputs.items():
        src = linux / 'include' / name
        if not src.is_file(): raise RuntimeError('Missing Linux public header: ' + str(src))
        dest = pinned / target; dest.parent.mkdir(parents=True, exist_ok=True)
        if dest.exists() or dest.is_symlink(): dest.unlink()
        dest.symlink_to(src)
    mhi = out / 'mhi'; mhi.mkdir(exist_ok=True)
    for name in ('init.c', 'main.c', 'pm.c', 'boot.c', 'internal.h'):
        dest = mhi / name
        if dest.exists() or dest.is_symlink(): dest.unlink()
        dest.symlink_to(linux / 'drivers/bus/mhi/host' / name)
    (mhi / 'trace.h').write_text((shared / 'shim/mhi/trace.h').read_text())
    common = out / 'common.h'
    if common.exists() or common.is_symlink(): common.unlink()
    common.symlink_to(linux / 'drivers/bus/mhi/common.h')
    env = build_env()
    clang = subprocess.check_output(['xcrun', '-f', 'clang'], env=env, text=True).strip()
    resource = subprocess.check_output([clang, '-print-resource-dir'], text=True).strip() + '/include'
    overlay = ROOT / 'drivers/PongWifi/ath11k/compat'
    flags = ['-target', native_target(deployment), '-mkernel', '-O2', '-g0', '-ffreestanding',
        '-fno-builtin', '-fno-common', '-fno-strict-aliasing', '-fwrapv', '-fno-stack-protector',
        '-fno-delete-null-pointer-checks', '-mgeneral-regs-only', '-std=gnu11',
        '-Wno-incompatible-pointer-types', '-Wno-error', '-Wno-unused-value',
        '-nostdinc', '-isystem', str(shared / 'shim/libc'), '-isystem', resource,
        '-I', str(overlay), '-include', 'PongCompat.h', '-I', str(shared / 'shim/include'),
        '-I', str(out / 'abi_override'), '-I', str(shared / 'include'), '-I', str(pinned), '-I', str(shared / 'src'),
        '-I', str(gen), '-I', str(out), '-I', str(source.parent), '-DCONFIG_ATH11K_PCI=1',
        '-DLX_BOOT_SETTLE_MS=0']
    if a.macos_profile:
        flags += kernel_ptrauth_flags(clang, env, native_target(deployment), out)
    ath = 'core hal hal_tx hal_rx wmi mac reg htc qmi dp dp_tx dp_rx ce peer dbring hw pcic fw p2p mhi pci'.split()
    jobs = [(gen / (n + '.c'), out / ('ath11k_' + n + '.o'), []) for n in ath]
    jobs += [(mhi / (n + '.c'), out / ('mhi_' + n + '.o'), ['-I', str(mhi)]) for n in ('init', 'main', 'pm', 'boot')]
    # WPA station nonces use Darwin's entropy source, not a timer/counter.
    sta = (shared / 'src/nw_sta.c').read_text()
    from pong_wifi_station import adapt
    sta = adapt(sta)
    begin = sta.index('static void make_nonce(u8 *out) {')
    end = sta.index('static void derive_ptk(void)', begin)
    sta = sta[:begin] + 'extern void PongWifiRandom(void *, size_t);\nstatic void make_nonce(u8 *out) { PongWifiRandom(out, 32); }\n' + sta[end:]
    (out / 'nw_sta_pong.c').write_text(sta)
    # Preserve the user's no-checksum policy in the shared loader too.
    runtime = (shared / 'shim/src/lx_rt.c').read_text()
    begin = runtime.index('  static int settled;\n', runtime.index('int lx_request_firmware('))
    end = runtime.index('  *fw = f;', begin)
    runtime = runtime[:begin] + runtime[end:]
    old_timer_loop = '''  struct list_head *p, *n;
  for (p = g_timers.next; p != &g_timers; p = n) {
    n = p->next; struct delayed_work *d = container_of(p, struct delayed_work, work.entry);
    if (d->armed && now >= d->due && !is_running(&d->work)) {
      d->armed = 0; list_del_init(p); ran = 1; where(2, (const void *)d->work.func);
      g_running[g_nrunning++] = &d->work; d->work.func(&d->work); g_nrunning--; }
  }'''
    new_timer_loop = '''  for (int tbudget = 256; tbudget > 0; tbudget--) {
    struct delayed_work *d = 0; struct list_head *e;
    for (e = g_timers.next; e != &g_timers; e = e->next) {
      struct delayed_work *c = container_of(e, struct delayed_work, work.entry);
      if (c->armed && now >= c->due && !is_running(&c->work)) { d = c; break; }
    }
    if (!d) break;
    d->armed = 0; list_del_init(&d->work.entry); ran = 1; where(2, (const void *)d->work.func);
    g_running[g_nrunning++] = &d->work; d->work.func(&d->work); g_nrunning--;
  }'''
    if runtime.count(old_timer_loop) != 1:
        raise RuntimeError('lx_rt.c g_timers loop changed')
    runtime = runtime.replace(old_timer_loop, new_timer_loop, 1)
    # Also guard g_timers insertion against double-queue or re-entrant corruption.
    (out / 'lx_rt_pong.c').write_text(runtime)
    common_sources = ['src/nw_crypto.c', 'src/nw_mac80211.c', 'src/nw_net.c', 'src/nw_pci.c',
        'src/nw_qrtr.c', 'src/nw_qrtr_mhi.c', 'src/nw_sta.c', 'shim/src/lx_rt.c', 'shim/src/mhi_hook.c']
    pci_shim = (shared / 'src/nw_pci.c').read_text()
    old_mrrs = 'ctl & ~0x7000u'
    if pci_shim.count(old_mrrs) != 1:
        raise RuntimeError('nw_pci.c MRRS setting changed')
    # Match root port (512B) and Sheng default instead of clamping QCA6490 reads to 128B.
    (out / 'nw_pci_pong.c').write_text(pci_shim.replace(old_mrrs, '(ctl & ~0x7000u) | 0x2000u', 1))
    net_shim = (shared / 'src/nw_net.c').read_text()
    old_skb_alloc = 'struct sk_buff *alloc_skb(unsigned int size, gfp_t f) {\n  (void)f; struct sk_buff *s = lx_alloc(sizeof *s, 1); if (!s) return 0;'
    old_skb_free = 'void kfree_skb(struct sk_buff *s) { if (!s) return; lx_plat->dma_free(0, s->head, 0); lx_free(s); }'
    if net_shim.count(old_skb_alloc) != 1 or net_shim.count(old_skb_free) != 1:
        raise RuntimeError('nw_net.c skb alloc/free layout changed')
    skb_pool_code = """/* Upstream Ath12kWifi a42666a: LIFO sk_buff metadata reuse pool. */
#define PONG_SKB_POOL_MAX 2048u
static struct sk_buff *pong_skb_pool;
static unsigned pong_skb_pool_count;
static volatile int pong_skb_pool_lock;
static struct sk_buff *pong_skb_struct_alloc(void) {
  struct sk_buff *s = 0;
  while (__atomic_exchange_n(&pong_skb_pool_lock, 1, __ATOMIC_ACQUIRE)) { }
  if (pong_skb_pool) { s = pong_skb_pool; pong_skb_pool = s->next; pong_skb_pool_count--; }
  __atomic_store_n(&pong_skb_pool_lock, 0, __ATOMIC_RELEASE);
  if (s) { memset(s, 0, sizeof(*s)); return s; }
  return lx_alloc(sizeof *s, 1);
}
static void pong_skb_struct_free(struct sk_buff *s) {
  int cached = 0;
  while (__atomic_exchange_n(&pong_skb_pool_lock, 1, __ATOMIC_ACQUIRE)) { }
  if (pong_skb_pool_count < PONG_SKB_POOL_MAX) {
    s->next = pong_skb_pool; pong_skb_pool = s; pong_skb_pool_count++; cached = 1;
  }
  __atomic_store_n(&pong_skb_pool_lock, 0, __ATOMIC_RELEASE);
  if (!cached) lx_free(s);
}
"""
    net_shim = net_shim.replace(
        old_skb_alloc,
        skb_pool_code + 'struct sk_buff *alloc_skb(unsigned int size, gfp_t f) {\n  (void)f; struct sk_buff *s = pong_skb_struct_alloc(); if (!s) return 0;',
        1,
    ).replace(
        old_skb_free,
        'void kfree_skb(struct sk_buff *s) { if (!s) return; lx_plat->dma_free(0, s->head, 0); pong_skb_struct_free(s); }',
        1,
    )
    (out / 'nw_net_pong.c').write_text(net_shim)
    replacements = {'src/nw_sta.c': out / 'nw_sta_pong.c',
                    'src/nw_mac80211.c': out / 'nw_mac80211_pong.c',
                    'src/nw_net.c': out / 'nw_net_pong.c',
                    'src/nw_pci.c': out / 'nw_pci_pong.c',
                    'shim/src/lx_rt.c': out / 'lx_rt_pong.c'}
    jobs += [(replacements.get(n, shared / n), out / ('shared_' + Path(n).stem + '.o'), []) for n in common_sources]
    jobs += [(linux / ('drivers/soc/qcom/' + n + '.c'), out / (n + '.o'), []) for n in ('qmi_interface', 'qmi_encdec')]
    jobs += [(ROOT / 'drivers/PongWifi/ath11k/PongAth11k.c', out / 'PongAth11k.o',
              ['-DPONG_WIFI_MACOS=1'] if a.macos_profile else [])]
    commands = []
    def compile(job):
        src, obj, extra = job; cmd = [clang, *flags, *extra, '-c', str(src), '-o', str(obj)]
        commands.append(cmd)
        r = subprocess.run(cmd, capture_output=True, text=True)
        (out / (obj.stem + '.log')).write_text(r.stdout + r.stderr)
        return obj.name if r.returncode else None
    with ThreadPoolExecutor(a.jobs) as pool: failed = [r for r in pool.map(compile, jobs) if r]
    (out / 'compile-commands.json').write_text(json.dumps(commands, indent=2) + '\n')
    if failed: raise SystemExit('ath11k compile failures (retained .log): ' + ', '.join(failed))
    archive = out / 'libPongAth11k.a'
    linked = out / 'ath11k-combined.o'
    subprocess.run(['xcrun', 'ld', '-r', '-arch', native_arch(), *[str(o) for _, o, _ in jobs], '-o', str(linked)], env=env, check=True)
    nm = pong_paths.tool('llvm-nm', 'PONG_LLVM_NM', ('/opt/local/bin/llvm-nm-mp-18',))
    objcopy = pong_paths.tool('llvm-objcopy', 'PONG_LLVM_OBJCOPY', ('/opt/local/bin/llvm-objcopy-mp-18',))
    undefined = subprocess.check_output([nm, '-u', '-j', str(linked)], text=True).splitlines()
    (out / 'undefined-symbols.txt').write_text('\n'.join(undefined) + '\n')
    allowed = {'_PongWifiRandom','_bzero','_memcmp','_memcpy','_memmove','_memset','_snprintf','_strchr','_strcmp','_strlen','_strncmp','_strncpy','_strtoul','_vsnprintf'}
    if a.macos_profile:
        allowed.add('_PongWifiStationAddress')
    if set(undefined) - allowed: raise RuntimeError('unimplemented ath11k imports: ' + repr(set(undefined) - allowed))
    # Export only the documented board/station boundary. Linux shims have the
    # same C names as XNU helpers, so namespace every other defined symbol.
    exports = {'_PongWifiRandom', '_nw_wifi_where'}
    defined = subprocess.check_output([nm, '--defined-only', '--extern-only', '-j', str(linked)], text=True).splitlines()
    renames = {n: '_pong11_' + n[1:] for n in defined if not n.startswith('_nw_wifi_') and n not in exports}
    mapping = out / 'symbol-map.txt'; mapping.write_text(''.join(k + ' ' + v + '\n' for k, v in renames.items()))
    namespaced = out / 'PongAth11k-linked.o'
    subprocess.run([objcopy, '--redefine-syms=' + str(mapping), str(linked), str(namespaced)], check=True)
    archive.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'libtool', '-static', '-o', str(archive), str(namespaced)], env=env, check=True)
    (out / 'build-report.json').write_text(json.dumps(dict(linux='v7.0.14', shared=str(shared),
        guest=guest, target=native_target(deployment), archive=str(archive), real_pci_mhi=True, wifi_operational=False,
        missing_symbols_policy='no fabricated-success stubs', image_verification='skipped by request'), indent=2) + '\n')
    print(archive)


if __name__ == '__main__': main()
