#include <IOKit/IOLib.h>
#include <libkern/libkern.h>
#include <libkern/zlib.h>
#include <pexpert/device_tree.h>
#include <sys/errno.h>

struct firmware_entry {
	char name[32];
	uint32_t offset;
	uint32_t length;
};

static const uint8_t *firmware;
static const struct firmware_entry *entries;
static uint32_t entry_count;

extern "C" bool pong_wifi_firmware_ready(void);
extern "C" int pong_wifi_firmware_get(const char *, const uint8_t **, size_t *);

static voidpf
allocate(voidpf unused __unused, uInt items, uInt item_size)
{
	size_t bytes;
	if (__builtin_mul_overflow((size_t)items, (size_t)item_size, &bytes) ||
	    __builtin_add_overflow(bytes, 16, &bytes)) {
		return Z_NULL;
	}
	auto memory = static_cast<uint8_t *>(IOMallocZeroData(bytes));
	if (!memory) {
		return Z_NULL;
	}
	memcpy(memory, &bytes, sizeof(bytes));
	return memory + 16;
}

static void
release(voidpf unused __unused, voidpf address)
{
	auto memory = static_cast<uint8_t *>(address) - 16;
	size_t bytes;
	memcpy(&bytes, memory, sizeof(bytes));
	IOFreeData(memory, bytes);
}

bool
pong_macos_expand_boot_firmware(const uint8_t *source, unsigned int packed_bytes, uint8_t *target,
                               uint32_t bytes)
{
	z_stream stream = {
		.next_in = (Bytef *)(uintptr_t)source,
		.avail_in = packed_bytes,
		.next_out = target,
		.avail_out = bytes,
		.zalloc = allocate,
		.zfree = release,
	};
	if (inflateInit(&stream) != Z_OK) {
		return false;
	}
	int status = inflate(&stream, Z_FINISH);
	bool valid = status == Z_STREAM_END && stream.total_out == bytes && stream.avail_in == 0;
	inflateEnd(&stream);
	return valid;
}

static bool
valid_entries(const struct firmware_entry *directory, uint32_t count, uint32_t bytes)
{
	if (!count || count > 1024 || count > (bytes - 8) / sizeof(*directory)) {
		return false;
	}
	size_t end = 8 + count * sizeof(*directory);
	for (uint32_t index = 0; index < count; ++index) {
		const struct firmware_entry *entry = &directory[index];
		if (!entry->name[0] || !memchr(entry->name, 0, sizeof(entry->name)) ||
		    entry->offset < end || entry->offset % 4096 || entry->offset > bytes ||
		    !entry->length || entry->length > bytes - entry->offset) {
			return false;
		}
		end = entry->offset + entry->length;
	}
	return end == bytes;
}

bool
pong_wifi_firmware_ready(void)
{
	if (firmware) {
		return true;
	}
	DTEntry node;
	const void *property;
	unsigned int length;
	if (SecureDTLookupEntry(NULL, "/chosen/boot-payload", &node) != kSuccess ||
	    SecureDTGetProperty(node, "pong-wifi", &property, &length) != kSuccess ||
	    length < 9 || length > 16 * 1024 * 1024 || memcmp(property, "PWFZ", 4)) {
		return false;
	}
	auto packed = static_cast<const uint8_t *>(property);
	uint32_t bytes;
	memcpy(&bytes, packed + 4, sizeof(bytes));
	if (bytes < 8 || bytes > 64 * 1024 * 1024) {
		return false;
	}
	auto target = static_cast<uint8_t *>(IOMallocData(bytes));
	if (!target) {
		return false;
	}
	if (!pong_macos_expand_boot_firmware(packed + 8, length - 8, target, bytes) ||
	    memcmp(target, "PWF2", 4)) {
		IOFreeData(target, bytes);
		return false;
	}
	uint32_t count;
	memcpy(&count, target + 4, sizeof(count));
	auto directory = reinterpret_cast<const firmware_entry *>(target + 8);
	if (!valid_entries(directory, count, bytes)) {
		IOFreeData(target, bytes);
		return false;
	}
	entries = directory;
	entry_count = count;
	firmware = target;
	printf("PongWifi PASS: REC firmware loaded from the boot device tree (%u files)\n", count);
	return true;
}

int
pong_wifi_firmware_get(const char *name, const uint8_t **data, size_t *bytes)
{
	for (uint32_t index = 0; index < entry_count; ++index) {
		const struct firmware_entry *entry = &entries[index];
		if (!strcmp(entry->name, name)) {
			*data = firmware + entry->offset;
			*bytes = entry->length;
			printf("PongWifi: firmware %s bytes=%u\n", name, entry->length);
			return 0;
		}
	}
	printf("PongWifi: firmware %s missing from the boot payload\n", name);
	return ENOENT;
}
