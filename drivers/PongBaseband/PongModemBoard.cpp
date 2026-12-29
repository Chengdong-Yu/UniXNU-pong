/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * Nothing Phone (2) (pong / SM8475 / X65) board-specific modem configuration
 * and macOS adapter binding the existing PongBaseband transport to the
 * generic CellularEthernet + CellularModemUserClient layer.
 *
 * All SM8475 MMIO/SMEM/endpoint/firmware constants live here — zero
 * CommCenter/iOS dependencies.
 */
#include "PongModemBoard.h"
#include "PongModemRuntime.h"
#include <IOKit/IOLib.h>
#include <sys/errno.h>
#include <sys/vnode.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/mount.h>
#include <sys/uio.h>
#include <sys/vnode_if.h>
#include <pexpert/pexpert.h>

extern "C" {
bool cellular_macos_start(const CellularBoardConfig *board, const CellularModemOps *ops);

/* Owner-thread hooks exposed by PongModemRuntime.cpp. */
void pong_modem_get_snapshot(CellularStatusSnapshot *out);
int pong_modem_user_qrtr_register(uint32_t local_port, uint32_t service, uint32_t instance);
int pong_modem_user_qrtr_send(uint32_t local_port, uint32_t dst_node, uint32_t dst_port,
                              const uint8_t *data, uint32_t bytes);
uint32_t pong_modem_user_qrtr_list_services(CellularQrtrService *out, uint32_t cap);
bool pong_modem_wan_is_ready(void);
int pong_modem_wan_send_raw(uint32_t mux_id, const uint8_t *ip_data, uint32_t ip_bytes);
void pong_modem_set_qrtr_tap(CellularQrtrServerCallback server_cb,
                             CellularQrtrPacketCallback packet_cb,
                             CellularQrtrLinkCallback link_cb,
                             void *ctx);
void pong_modem_set_wan_rx_hook(CellularWanRxCallback rx_cb, void *ctx);

/* Native Darwin VFS RFS storage on persistent macOS Data (/private/var/ngpu/PongRFS).
 * Firmware stays read-only; readwrite names are hex-encoded flat so callers cannot
 * create arbitrary parent directories. Never writes factory modem NV partitions. */
static bool rfs_owned(vnode_t node, enum vtype type, uint64_t maximum, vfs_context_t ctx)
{
    struct vnode_attr va;
    VATTR_INIT(&va);
    VATTR_WANTED(&va, va_type);
    VATTR_WANTED(&va, va_uid);
    VATTR_WANTED(&va, va_mode);
    VATTR_WANTED(&va, va_data_size);
    if (vnode_getattr(node, &va, ctx) ||
        !VATTR_IS_SUPPORTED(&va, va_type) ||
        !VATTR_IS_SUPPORTED(&va, va_uid) ||
        !VATTR_IS_SUPPORTED(&va, va_mode) ||
        va.va_type != type || va.va_uid != 0 || (va.va_mode & 022)) {
        return false;
    }
    return type == VDIR || (VATTR_IS_SUPPORTED(&va, va_data_size) && va.va_data_size <= maximum);
}

bool pong_rfs_ready(void)
{
    vfs_context_t ctx = vfs_context_kernel();
    vnode_t root = NULLVP, data = NULLVP, dirs[3] = {NULLVP, NULLVP, NULLVP};
    vnode_t leaves[3] = {NULLVP, NULLVP, NULLVP};
    bool ready = false;
    static const char *const dir_paths[3] = {
        "/private/var/ngpu/PongRFS",
        "/private/var/ngpu/PongRFS/readwrite",
        "/private/var/ngpu/PongRFS/firmware",
    };
    static const char *const file_paths[3] = {
        "/private/var/ngpu/PongRFS/readwrite/7365727665725f636865636b2e747874",
        "/private/var/ngpu/PongRFS/readwrite/7365727665725f696e666f2e747874",
        "/private/var/ngpu/PongRFS/firmware/modemr.jsn",
    };
    if (vnode_lookup("/", VNODE_LOOKUP_NOFOLLOW_ANY, &root, ctx) ||
        vnode_lookup("/private/var", VNODE_LOOKUP_NOFOLLOW_ANY, &data, ctx) ||
        !vnode_mount(root) || !vnode_mount(data) || vnode_vtype(data) != VDIR ||
        vnode_mount(root) == vnode_mount(data)) {
        goto done;
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (vnode_lookup(dir_paths[i], VNODE_LOOKUP_NOFOLLOW_ANY, &dirs[i], ctx) ||
            vnode_mount(dirs[i]) != vnode_mount(data) || !rfs_owned(dirs[i], VDIR, 0, ctx)) {
            goto done;
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (vnode_lookup(file_paths[i], VNODE_LOOKUP_NOFOLLOW_ANY, &leaves[i], ctx) ||
            vnode_mount(leaves[i]) != vnode_mount(data) || !rfs_owned(leaves[i], VREG, 65536, ctx)) {
            goto done;
        }
    }
    ready = true;
done:
    for (unsigned i = 0; i < 3; ++i) if (leaves[i]) vnode_put(leaves[i]);
    for (unsigned i = 0; i < 3; ++i) if (dirs[i]) vnode_put(dirs[i]);
    if (data) vnode_put(data);
    if (root) vnode_put(root);
    return ready;
}

int pong_rfs_open(const char *relative, bool writable, void **handle, uint64_t *size)
{
    if (!relative || !handle || !size) return EINVAL;
    *handle = nullptr;
    *size = 0;
    const char *name = relative;
    size_t length = strnlen(name, 160);
    if (!length || length >= 160 || name[0] == '/') return EINVAL;
    for (size_t at = 0; at < length;) {
        size_t end = at;
        while (end < length && name[end] != '/') {
            unsigned char c = static_cast<unsigned char>(name[end]);
            if (c < 33 || c > 126 || c == '\\') return EINVAL;
            ++end;
        }
        if (end == at || (end - at == 1 && name[at] == '.') ||
            (end - at == 2 && name[at] == '.' && name[at + 1] == '.')) {
            return EINVAL;
        }
        at = end + 1;
    }
    char path[256];
    const bool is_rw = !strncmp(name, "readwrite/", 10);
    if (is_rw) {
        name += 10;
        length -= 10;
        if (!length || length > 96) return EINVAL;
        static const char base[] = "/private/var/ngpu/PongRFS/readwrite/";
        static const char hex[] = "0123456789abcdef";
        if (sizeof(base) - 1 + 2 * length + 1 > sizeof(path)) return ENAMETOOLONG;
        memcpy(path, base, sizeof(base) - 1);
        for (size_t i = 0; i < length; ++i) {
            path[sizeof(base) - 1 + 2 * i] = hex[static_cast<unsigned char>(name[i]) >> 4];
            path[sizeof(base) + 2 * i] = hex[static_cast<unsigned char>(name[i]) & 15];
        }
        path[sizeof(base) - 1 + 2 * length] = 0;
    } else {
        if (writable || strncmp(name, "firmware/", 9)) return EACCES;
        name += 9;
        if (!*name) return EINVAL;
        if (snprintf(path, sizeof(path), "/private/var/ngpu/PongRFS/firmware/%s", name) >= static_cast<int>(sizeof(path))) {
            return ENAMETOOLONG;
        }
    }
    const int flags = writable ? (FREAD | FWRITE | O_CREAT) : FREAD;
    vnode_t vnode = NULLVP;
    vfs_context_t ctx = vfs_context_kernel();
    /* vnode_open translates VNODE_LOOKUP_NOFOLLOW_ANY into O_NOFOLLOW_ANY;
     * Darwin vn_open_auth rejects combining it with O_NOFOLLOW. */
    int rc = vnode_open(path, flags, 0600, VNODE_LOOKUP_NOFOLLOW_ANY, &vnode, ctx);
    if (rc) return rc;
    struct vnode_attr va;
    VATTR_INIT(&va);
    VATTR_WANTED(&va, va_data_size);
    VATTR_WANTED(&va, va_type);
    rc = vnode_getattr(vnode, &va, ctx);
    if (rc || !VATTR_IS_SUPPORTED(&va, va_data_size) || !VATTR_IS_SUPPORTED(&va, va_type) ||
        va.va_type != VREG || va.va_data_size > (is_rw ? 8ULL * 1024 * 1024 : 128ULL * 1024 * 1024)) {
        vnode_close(vnode, flags & (FREAD | FWRITE), ctx);
        return rc ? rc : EFTYPE;
    }
    *handle = vnode;
    *size = va.va_data_size;
    return 0;
}

int pong_rfs_read(void *handle, uint64_t offset, void *to, uint32_t length, uint32_t *got)
{
    if (!handle || !to || !got || length > 8192 || offset > 128ULL * 1024 * 1024 ||
        length > 128ULL * 1024 * 1024 - offset) {
        return EINVAL;
    }
    vfs_context_t ctx = vfs_context_kernel();
    int resid = static_cast<int>(length);
    int rc = vn_rdwr(UIO_READ, static_cast<vnode_t>(handle), static_cast<caddr_t>(to),
                     static_cast<int>(length), static_cast<off_t>(offset), UIO_SYSSPACE,
                     IO_NOAUTH, vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
    if (resid < 0 || resid > static_cast<int>(length)) return EIO;
    *got = length - static_cast<uint32_t>(resid);
    return rc;
}

int pong_rfs_write(void *handle, uint64_t offset, const void *from, uint32_t length, bool sync)
{
    if (!handle || !from || length > 8192 || offset > 8ULL * 1024 * 1024 ||
        length > 8ULL * 1024 * 1024 - offset) {
        return EINVAL;
    }
    vfs_context_t ctx = vfs_context_kernel();
    int resid = static_cast<int>(length);
    int rc = vn_rdwr(UIO_WRITE, static_cast<vnode_t>(handle),
                     const_cast<caddr_t>(static_cast<const char *>(from)),
                     static_cast<int>(length), static_cast<off_t>(offset), UIO_SYSSPACE,
                     IO_NOAUTH, vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
    if (!rc && resid) rc = EIO;
    if (!rc && sync) rc = VNOP_FSYNC(static_cast<vnode_t>(handle), MNT_WAIT, ctx);
    return rc;
}

void pong_rfs_close(void *handle, bool writable)
{
    if (handle) vnode_close(static_cast<vnode_t>(handle), writable ? (FREAD | FWRITE) : FREAD, vfs_context_kernel());
}
} /* extern "C" */

static const CellularBoardConfig kPongModemBoard = {
    .board_name          = "pong-sm8475-x65",
    .modem_firmware_path = "/private/var/ngpu/PongRFS/firmware/modem.mbn",
    .ipa_firmware_path   = "/private/var/ngpu/PongRFS/firmware/ipa_fws.mbn",
    .smem_base           = 0x80900000ULL,
    .smem_bytes          = 0x00200000u,
    .mutex_base          = 0x01f43000ULL,
    .modem_base          = 0x8bc00000ULL,
    .modem_bytes         = 0x13200000u,
    .ipa_regs_base       = 0x03f40000ULL,
    .ipa_regs_bytes      = 0x00020000u,
    .gsi_regs_base       = 0x03e04000ULL,
    .gsi_regs_bytes      = 0x000fc000u,
    .smmu_base           = 0x15000000ULL,
    .smmu_bytes          = 0x00100000u,
    .ipa_smmu_sid        = 0x000005c0u,
    .ep_type             = 4u,   /* CBD_EP_EMBEDDED (QMI WDS endpoint type) */
    .wan_tx_ep           = 1u,   /* CBD_EP_INTERFACE (QMI WDS Bind Mux iface_id) */
    .wan_rx_ep           = 23u,  /* Cape IPA 5.1 MPSS->AP consumer */
    .default_mux_id      = 1u,
    .max_mtu             = CELLULAR_MAX_MTU,
    .mac_role_tag        = 0x43454c4cu, /* "CELL" - distinct from Wi-Fi en0 */
    .prefer_wifi_primary = true,
};

static const CellularModemOps kPongModemOps = {
    .get_status         = pong_modem_get_snapshot,
    .qrtr_register      = pong_modem_user_qrtr_register,
    .qrtr_send          = pong_modem_user_qrtr_send,
    .qrtr_list_services = pong_modem_user_qrtr_list_services,
    .request_data_port  = pong_modem_request_data_port,
    .data_port_status   = pong_modem_data_port_status,
    .wan_ready          = pong_modem_wan_is_ready,
    .wan_send           = pong_modem_wan_send_raw,
    .set_qrtr_tap       = pong_modem_set_qrtr_tap,
    .set_wan_rx         = pong_modem_set_wan_rx_hook,
    .start_optional     = pong_modem_start_optional,
};

extern "C" const CellularBoardConfig *pong_modem_board_config(void) { return &kPongModemBoard; }
extern "C" const CellularModemOps *pong_modem_board_ops(void) { return &kPongModemOps; }
extern "C" const CellularBoardConfig *cellular_board_config(void) { return &kPongModemBoard; }
extern "C" const CellularModemOps *cellular_board_modem_ops(void) { return &kPongModemOps; }

extern "C" bool pong_cellular_macos_start(void)
{
    unsigned enabled = 1u;
    PE_parse_boot_argn("pong_modem", &enabled, sizeof(enabled));
    if (enabled == 0u) {
        return false;
    }
    return cellular_macos_start(&kPongModemBoard, &kPongModemOps);
}
