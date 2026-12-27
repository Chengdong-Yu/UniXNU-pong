// SPDX-License-Identifier: BSD-2-Clause-Patent
// Multi-slot DMA layout for Pong SM8475 UFS.
// Slot 0 keeps the original single-slot offsets (UCD at 4096, data at 8192); slots 1..kSlots-1 follow.
// Because UTRDs are 32 B and CPU cache lines are 64 B, slot s uses UTRD entry 2*s so adjacent slots
// never share a cache line when running without hardware IO coherence.
#ifndef PONG_UFS_ROOT_TRANSPORT_LAYOUT_H
#define PONG_UFS_ROOT_TRANSPORT_LAYOUT_H

enum : uint32_t {
  kUcdOffset = 4096,
  kRspOffset = 512,
  kPrdtOffset = 1024,
  kDataOffset = 8192,
  kDataMax = 262144,
  kSlots = 16,
  kUcdStride = 2048,
  kExtraUcdOffset = kDataOffset + kDataMax,
  kExtraDataOffset = (kExtraUcdOffset + (kSlots - 1) * kUcdStride + 4095) & ~4095U,
  kDmaBytes = kExtraDataOffset + (kSlots - 1) * kDataMax,
  kDmaBytesOneSlot = kDataOffset + kDataMax,
};

static constexpr uint32_t ufsSlotUcdOffset (unsigned slot) {
  return slot ? kExtraUcdOffset + (slot - 1) * kUcdStride : kUcdOffset;
}
static constexpr uint32_t ufsSlotDataOffset (unsigned slot) {
  return slot ? kExtraDataOffset + (slot - 1) * kDataMax : kDataOffset;
}
static constexpr uint32_t ufsSlotEntry (unsigned slot) {
  return 2 * slot;
}
static constexpr uint32_t ufsSlotUtrdOffset (unsigned slot) {
  return 32 * ufsSlotEntry (slot);
}

static_assert (ufsSlotUcdOffset (kSlots - 1) + kPrdtOffset + 16 <= kExtraDataOffset,
               "slot descriptors overlap data");
static_assert (ufsSlotUtrdOffset (kSlots - 1) + 32 <= kUcdOffset,
               "request list overlaps slot 0 descriptor");

#endif
