#include <IOKit/IOLib.h>
#include <libkern/zlib.h>
#include <pexpert/device_tree.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/vnode.h>

extern "C" vnode_t rootvnode;
extern "C" int sheng_fw_open(const char *, void **, uint64_t *);
extern "C" int sheng_fw_read(void *, uint64_t, void *, size_t);
extern "C" void sheng_fw_close(void *);

namespace {
struct Firmware {
    uint32_t length;
    uint32_t is_vnode;
    vnode_t vnode;
    uint64_t file_size;
    alignas(16) uint8_t data[];
};

voidpf allocate(voidpf, uInt count, uInt size)
{
    size_t length;
    if (__builtin_mul_overflow(size_t(count), size_t(size), &length) ||
        __builtin_add_overflow(length, sizeof(Firmware), &length) || length > UINT32_MAX)
        return Z_NULL;
    auto *memory = static_cast<Firmware *>(IOMallocZeroData(length));
    if (!memory) return Z_NULL;
    memory->length = uint32_t(length - sizeof(Firmware));
    memory->is_vnode = 0;
    return memory->data;
}

uint64_t modem_fw_limit(const char *path)
{
    if (!strcmp(path, "/pong/firmware/modem.mbn") ||
        !strcmp(path, "/private/var/ngpu/PongRFS/firmware/modem.mbn")) return 128ULL * 1024 * 1024;
    if (!strcmp(path, "/pong/firmware/ipa_fws.mbn") ||
        !strcmp(path, "/private/var/ngpu/PongRFS/firmware/ipa_fws.mbn")) return 512ULL * 1024;
    if (!strcmp(path, "/pong/firmware/efs/modemst1.bin") ||
        !strcmp(path, "/pong/firmware/efs/modemst2.bin") ||
        !strcmp(path, "/pong/firmware/efs/fsg.bin") ||
        !strcmp(path, "/pong/firmware/efs/fsc.bin")) return 4ULL * 1024 * 1024;
    return 0;
}
}

void sheng_fw_close(void *handle)
{
    auto *firmware = static_cast<Firmware *>(handle);
    if (!firmware) return;
    if (firmware->is_vnode) {
        if (firmware->vnode) vnode_close(firmware->vnode, FREAD, vfs_context_kernel());
        IOFreeData(firmware, sizeof(Firmware));
        return;
    }
    IOFreeData(firmware, sizeof(Firmware) + firmware->length);
}

namespace {
void release(voidpf, voidpf address)
{
    if (address) sheng_fw_close(static_cast<uint8_t *>(address) - offsetof(Firmware, data));
}
}

int sheng_fw_open(const char *path, void **handle, uint64_t *size)
{
    if (!path || !handle || !size) return EINVAL;
    *handle = nullptr;
    *size = 0;

    if (strcmp(path, "/pong/firmware/adsp.mbn")) {
        const uint64_t limit = modem_fw_limit(path);
        if (!limit) return EINVAL;
        if (!__atomic_load_n(&rootvnode, __ATOMIC_ACQUIRE)) return ENXIO;
        vnode_t vnode = NULLVP;
        vfs_context_t ctx = vfs_context_kernel();
        int rc = vnode_open(path, FREAD, 0, 0, &vnode, ctx);
        if (rc) return rc;
        struct vnode_attr va;
        VATTR_INIT(&va);
        VATTR_WANTED(&va, va_data_size);
        VATTR_WANTED(&va, va_type);
        rc = vnode_getattr(vnode, &va, ctx);
        if (rc || !VATTR_IS_SUPPORTED(&va, va_data_size) || !VATTR_IS_SUPPORTED(&va, va_type) ||
            va.va_type != VREG || !va.va_data_size || va.va_data_size > limit) {
            vnode_close(vnode, FREAD, ctx);
            return rc ? rc : EFTYPE;
        }
        auto *firmware = static_cast<Firmware *>(IOMallocZeroData(sizeof(Firmware)));
        if (!firmware) {
            vnode_close(vnode, FREAD, ctx);
            return ENOMEM;
        }
        firmware->is_vnode = 1;
        firmware->vnode = vnode;
        firmware->file_size = va.va_data_size;
        *handle = firmware;
        *size = va.va_data_size;
        return 0;
    }

    DTEntry entry;
    const void *property;
    unsigned packed;
    if (SecureDTLookupEntry(nullptr, "/chosen/boot-payload", &entry) != kSuccess ||
        SecureDTGetProperty(entry, "pong-adsp", &property, &packed) != kSuccess ||
        packed < 9 || packed > 16 * 1024 * 1024 || memcmp(property, "PADZ", 4)) return EFTYPE;
    const auto *input = static_cast<const uint8_t *>(property);
    uint32_t length;
    memcpy(&length, input + 4, sizeof(length));
    if (length < 52 || length > 40 * 1024 * 1024) return EFTYPE;
    auto *firmware = static_cast<Firmware *>(IOMallocData(sizeof(Firmware) + length));
    if (!firmware) return ENOMEM;
    firmware->length = length;
    firmware->is_vnode = 0;
    firmware->vnode = NULLVP;
    firmware->file_size = length;
    z_stream stream = {
        .next_in = const_cast<Bytef *>(input + 8),
        .avail_in = packed - 8,
        .next_out = firmware->data,
        .avail_out = length,
        .zalloc = allocate,
        .zfree = release,
    };
    bool valid = false;
    if (inflateInit(&stream) == Z_OK) {
        valid = inflate(&stream, Z_FINISH) == Z_STREAM_END && stream.total_out == length && !stream.avail_in;
        inflateEnd(&stream);
    }
    if (!valid) {
        sheng_fw_close(firmware);
        return EFTYPE;
    }
    *handle = firmware;
    *size = length;
    return 0;
}

int sheng_fw_read(void *handle, uint64_t offset, void *data, size_t length)
{
    const auto *firmware = static_cast<const Firmware *>(handle);
    if (!firmware || !data) return EINVAL;
    if (firmware->is_vnode) {
        if (!firmware->vnode || length > 1024 * 1024 ||
            offset > firmware->file_size || length > firmware->file_size - offset) return EINVAL;
        vfs_context_t ctx = vfs_context_kernel();
        int resid = static_cast<int>(length);
        int rc = vn_rdwr(UIO_READ, firmware->vnode, static_cast<caddr_t>(data),
                         static_cast<int>(length), static_cast<off_t>(offset),
                         UIO_SYSSPACE, IO_NOAUTH, vfs_context_ucred(ctx), &resid,
                         vfs_context_proc(ctx));
        return rc ? rc : (resid ? EIO : 0);
    }
    if (offset > firmware->length || length > firmware->length - offset) return EINVAL;
    memcpy(data, firmware->data + offset, length);
    return 0;
}
