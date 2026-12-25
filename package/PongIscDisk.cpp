#include <IOKit/IOLib.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include "SparseDisk.h"

extern "C" {
extern const uint8_t pong_isc_seed[];
extern const uint32_t pong_isc_seed_size;
}

namespace {
constexpr uint64_t DiskBytes = (2ULL << 30) + (2ULL << 20);
constexpr uint64_t ResidentLimit = 64ULL << 20;

struct DiskOperations {
	RamSparseDisk &disk;
	IOMemoryDescriptor *buffer;

	uint8_t *allocate() {
		if (disk.resident >= ResidentLimit) {
			return nullptr;
		}
		return static_cast<uint8_t *>(IOMallocZero(4096));
	}

	uint64_t read(uint64_t offset, void *data, uint64_t length) {
		return buffer->readBytes(offset, data, length);
	}

	uint64_t copy(uint64_t offset, const void *data, uint64_t length) {
		return buffer->writeBytes(offset, data, length);
	}
};
}

class PongIscDisk final : public IOBlockStorageDevice {
	OSDeclareDefaultStructors(PongIscDisk);
	RamSparseDisk disk = {};
	IOLock *lock = nullptr;
	bool online = false;

public:
	bool start(IOService *provider) override;
	void stop(IOService *provider) override;
	void free() override;
	char *getVendorString() override { return const_cast<char *>("Pong"); }
	char *getProductString() override { return const_cast<char *>("Volatile iSC disk"); }
	char *getRevisionString() override { return const_cast<char *>("1"); }
	char *getAdditionalDeviceInfoString() override { return const_cast<char *>("APFS auxiliary boot volumes"); }
	IOReturn doEjectMedia() override { return kIOReturnUnsupported; }
	IOReturn doFormatMedia(UInt64) override { return kIOReturnUnsupported; }
	UInt32 doGetFormatCapacities(UInt64 *, UInt32) const override { return 0; }
	IOReturn reportBlockSize(UInt64 *value) override { *value = 512; return kIOReturnSuccess; }
	IOReturn reportMaxValidBlock(UInt64 *value) override { *value = DiskBytes / 512 - 1; return kIOReturnSuccess; }
	IOReturn reportWriteProtection(bool *value) override { *value = false; return kIOReturnSuccess; }
	IOReturn reportEjectability(bool *value) override { *value = false; return kIOReturnSuccess; }
	IOReturn reportRemovability(bool *value) override { *value = false; return kIOReturnSuccess; }
	IOReturn reportMediaState(bool *present, bool *changed) override;
	IOReturn doSynchronizeCache() override { return kIOReturnSuccess; }
	IOReturn doSynchronize(UInt64, UInt64, IOOptionBits) override { return doSynchronizeCache(); }
	IOReturn getWriteCacheState(bool *value) override { *value = false; return kIOReturnSuccess; }
	IOReturn setWriteCacheState(bool) override { return kIOReturnUnsupported; }
	IOReturn doAsyncReadWrite(IOMemoryDescriptor *, UInt64, UInt64, IOStorageAttributes *, IOStorageCompletion *) override;
};

OSDefineMetaClassAndStructors(PongIscDisk, IOBlockStorageDevice)

bool
PongIscDisk::start(IOService *provider)
{
	uint64_t bytes = 0;
	if (!ramPackedLayout(pong_isc_seed, pong_isc_seed_size, &bytes) || bytes != DiskBytes) {
		return false;
	}
	lock = IOLockAlloc();
	disk.bytes = bytes;
	disk.pages = static_cast<uint8_t **>(IOMallocZero((bytes / 4096) * sizeof(*disk.pages)));
	DiskOperations operations{disk, nullptr};
	if (!lock || !disk.pages || !ramSparseImport(disk, pong_isc_seed, pong_isc_seed_size, operations) ||
	    !IOBlockStorageDevice::start(provider)) {
		return false;
	}
	__atomic_store_n(&online, true, __ATOMIC_RELEASE);
	registerService();
	IOLog("Pong iSC: published volatile GPT/APFS disk (%llu bytes)\n", bytes);
	return true;
}

void
PongIscDisk::stop(IOService *provider)
{
	IOLockLock(lock);
	__atomic_store_n(&online, false, __ATOMIC_RELEASE);
	IOLockUnlock(lock);
	IOBlockStorageDevice::stop(provider);
}

void
PongIscDisk::free()
{
	if (disk.pages) {
		for (uint64_t index = 0; index < disk.bytes / 4096; ++index) {
			if (disk.pages[index]) {
				IOFree(disk.pages[index], 4096);
			}
		}
		IOFree(disk.pages, (disk.bytes / 4096) * sizeof(*disk.pages));
	}
	if (lock) {
		IOLockFree(lock);
	}
	IOBlockStorageDevice::free();
}

IOReturn
PongIscDisk::reportMediaState(bool *present, bool *changed)
{
	*present = __atomic_load_n(&online, __ATOMIC_ACQUIRE);
	if (changed) {
		*changed = false;
	}
	return kIOReturnSuccess;
}

IOReturn
PongIscDisk::doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block, UInt64 count,
    IOStorageAttributes *, IOStorageCompletion *completion)
{
	if (!buffer || !completion || !completion->action || !count ||
	    block >= DiskBytes / 512 || count > DiskBytes / 512 - block ||
	    buffer->getLength() < count * 512 ||
	    (buffer->getDirection() != kIODirectionIn && buffer->getDirection() != kIODirectionOut)) {
		return kIOReturnBadArgument;
	}
	IOLockLock(lock);
	if (!__atomic_load_n(&online, __ATOMIC_ACQUIRE)) {
		IOLockUnlock(lock);
		return kIOReturnNotReady;
	}
	DiskOperations operations{disk, buffer};
	bool noMemory = false;
	const uint64_t bytes = count * 512;
	const uint64_t transferred = ramSparseIO(disk, buffer->getDirection() == kIODirectionOut,
	    block * 512, bytes, operations, noMemory);
	IOLockUnlock(lock);
	IOReturn status = kIOReturnSuccess;
	if (transferred != bytes) {
		status = noMemory ? kIOReturnNoMemory : kIOReturnIOError;
	}
	completion->action(completion->target, completion->parameter, status, transferred);
	return kIOReturnSuccess;
}
