#include <IOKit/IOLib.h>
#include <libkern/zlib.h>
#include <pexpert/device_tree.h>
#include <sys/errno.h>

extern "C" int sheng_fw_open(const char *, void **, uint64_t *);
extern "C" int sheng_fw_read(void *, uint64_t, void *, size_t);
extern "C" void sheng_fw_close(void *);

namespace {
struct Firmware {
    uint32_t length;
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
    return memory->data;
}
}

void sheng_fw_close(void *handle)
{
    auto *firmware = static_cast<Firmware *>(handle);
    if (firmware) IOFreeData(firmware, sizeof(Firmware) + firmware->length);
}

namespace {
void release(voidpf, voidpf address)
{
    if (address) sheng_fw_close(static_cast<uint8_t *>(address) - offsetof(Firmware, data));
}
}

int sheng_fw_open(const char *path, void **handle, uint64_t *size)
{
    if (strcmp(path, "/pong/firmware/adsp.mbn")) return EINVAL;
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
    if (!firmware || offset > firmware->length || length > firmware->length - offset) return EINVAL;
    memcpy(data, firmware->data + offset, length);
    return 0;
}
