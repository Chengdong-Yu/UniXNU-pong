#pragma once

#include "SeedDisk.h"

struct PongDataScratch {
	struct Page {
		uint64_t index;
		uint8_t *bytes;
	};

	static constexpr unsigned SlotBits = 16;
	static constexpr unsigned SlotCount = 1U << SlotBits;
	static constexpr unsigned PageLimit = SlotCount / 2;
	static constexpr size_t TableBytes = SlotCount * sizeof(Page);

	Page *pages = nullptr;
	unsigned count = 0;

	template <typename Operations>
	uint64_t transfer(const SeedDisk &seed, bool write, uint64_t offset, uint64_t length,
	    Operations &ops, bool &noMemory)
	{
		static const uint8_t zero[4096] = {};
		noMemory = false;
		if (!pages || offset > seed.bytes || length > seed.bytes - offset) {
			return 0;
		}

		uint64_t completed = 0;
		while (completed < length) {
			const uint64_t position = offset + completed;
			const uint64_t index = position / 4096;
			const uint64_t withinPage = position % 4096;
			const uint64_t available = 4096 - withinPage;
			const uint64_t remaining = length - completed;
			const uint64_t amount = available < remaining ? available : remaining;
			unsigned slot = static_cast<unsigned>((index * 11400714819323198485ULL) >> (64 - SlotBits));
			while (pages[slot].bytes && pages[slot].index != index) {
				slot = (slot + 1) & (SlotCount - 1);
			}

			Page &page = pages[slot];
			const uint8_t *original = page.bytes ? page.bytes : seed.find(index);
			if (!original) {
				original = zero;
			}
			if (write && !page.bytes) {
				uint8_t *copy = count < PageLimit ? ops.allocate() : nullptr;
				if (!copy) {
					noMemory = true;
					break;
				}
				memcpy(copy, original, 4096);
				page = {index, copy};
				++count;
			}

			const uint64_t transferred = write ? ops.read(completed, page.bytes + withinPage, amount)
			                                   : ops.copy(completed, original + withinPage, amount);
			if (transferred > amount) {
				break;
			}
			completed += transferred;
			if (transferred != amount) {
				break;
			}
		}
		return completed;
	}
};
