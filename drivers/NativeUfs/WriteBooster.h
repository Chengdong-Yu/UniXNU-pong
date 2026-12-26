// SPDX-License-Identifier: BSD-2-Clause-Patent
// Standard UFS WriteBooster runtime-only flag enablement (JEDEC JESD220E/F).
// Never mutates configuration descriptors, allocation units, capacity preservation,
// write protection, or purge state. Only runtime flags 0x0e, 0x0f, 0x10 may be set
// after validating shared preserve-user-space descriptor geometry and device health.
#ifndef SHENG_UFS_WRITE_BOOSTER_H
#define SHENG_UFS_WRITE_BOOSTER_H

#include <stdint.h>

static constexpr uint8_t kUfsWbFlagEnable = 0x0eU;
static constexpr uint8_t kUfsWbFlagFlush = 0x0fU;
static constexpr uint8_t kUfsWbFlagFlushHibernate = 0x10U;

static constexpr uint8_t kUfsWbAttrAvailableSize = 0x1dU;
static constexpr uint8_t kUfsWbAttrLifeTimeEst = 0x1eU;
static constexpr uint8_t kUfsWbAttrCurrentSize = 0x1fU;

static constexpr uint32_t kUfsWbFeatureBit = 0x100U;      // dExtendedUFSFeaturesSupport bit 8
static constexpr uint32_t kUfsWbMinDeviceDescLen = 0x59U; // 89 bytes through dNumSharedWriteBoosterBufferAllocUnits

// Status values stored in report[0]:
//   0 = not run
//   1 = skipped (unsupported / non-shared / non-preserve / unhealthy)
//   2 = enabled and verified
//   3 = transport or verification error (report[9] holds status)
//   4 = disabled by boot-arg kill-switch
enum : uint64_t {
  kUfsWbStateNotRun = 0,
  kUfsWbStateSkipped = 1,
  kUfsWbStateEnabled = 2,
  kUfsWbStateError = 3,
  kUfsWbStateDisabled = 4,
};

struct UfsWbDescriptorInfo {
  uint16_t specVersion = 0;
  uint32_t features = 0;
  uint8_t preserveUserSpace = 0;
  uint8_t bufferType = 0;
  uint32_t sharedAllocUnits = 0;
};

static inline bool ufsWbFlagAllowed (uint8_t idn)
{
  return idn == kUfsWbFlagEnable || idn == kUfsWbFlagFlush || idn == kUfsWbFlagFlushHibernate;
}

static inline uint32_t ufsWbBe32 (const uint8_t *p)
{
  return (uint32_t (p[0]) << 24) | (uint32_t (p[1]) << 16) | (uint32_t (p[2]) << 8) | p[3];
}

// Parse and validate a UFS Device Descriptor (IDN 0x00) for WriteBooster capability.
// Returns true if the descriptor is structurally valid (length >= 0x59, IDN == 0, UFS >= 3.1 or 2.2).
static inline bool ufsWbParseDeviceDesc (const uint8_t *desc, uint32_t length, UfsWbDescriptorInfo *out)
{
  if (!desc || !out || length < kUfsWbMinDeviceDescLen || length > 255U) return false;
  if (desc[0] < kUfsWbMinDeviceDescLen || desc[0] > length || desc[1] != 0x00U) return false;
  const uint16_t version = static_cast<uint16_t> ((uint32_t (desc[0x10]) << 8) | desc[0x11]);
  if (version < 0x0310U && version != 0x0220U) return false;
  out->specVersion = version;
  out->features = ufsWbBe32 (desc + 0x4f);
  out->preserveUserSpace = desc[0x53];
  out->bufferType = desc[0x54];
  out->sharedAllocUnits = ufsWbBe32 (desc + 0x55);
  return true;
}

// Require shared buffer (type == 1), preserve-user-space enabled (preserve == 1), feature bit set, non-zero units.
static inline bool ufsWbDescriptorEligible (const UfsWbDescriptorInfo &info)
{
  return (info.features & kUfsWbFeatureBit) != 0U &&
         info.bufferType == 1U &&
         info.preserveUserSpace == 1U &&
         info.sharedAllocUnits != 0U;
}

// Health guard: lifetime estimate 1..10 (0x0b = end-of-life, 0 = unknown), available 0..10 (10% units),
// current allocation <= configured shared allocation units.
static inline bool ufsWbHealthValid (uint32_t life, uint32_t available, uint32_t current, uint32_t allocUnits)
{
  return life >= 1U && life < 0x0bU && available <= 10U && current <= allocUnits;
}

// Runtime-only WriteBooster configuration state machine.
// Callbacks return 0 on success or a non-zero IOReturn/error code:
//   readDeviceDesc(uint8_t *buf, uint32_t cap, uint32_t *outLen)
//   readAttr(uint8_t idn, uint32_t *val)
//   readFlag(uint8_t idn, uint32_t *val)
//   setFlag(uint8_t idn)
// Report layout (12 x uint64_t):
//   [0] state (kUfsWbState*), [1] features, [2] bufferType, [3] sharedAllocUnits,
//   [4] life, [5] available, [6] flagsBeforeMask, [7] flagsAfterMask,
//   [8] flagsSetCount, [9] lastError, [10] currentAllocUnits, [11] preserveUserSpace.
template <class ReadDesc, class ReadAttr, class ReadFlag, class SetFlag>
static void ufsWbConfigure (uint64_t report[12], bool enabledByConfig,
                            ReadDesc readDeviceDesc, ReadAttr readAttr, ReadFlag readFlag, SetFlag setFlag)
{
  if (!report || report[0] != kUfsWbStateNotRun) return;
  if (!enabledByConfig) {
    report[0] = kUfsWbStateDisabled;
    return;
  }
  report[0] = kUfsWbStateSkipped;
  uint8_t desc[255] = {};
  uint32_t descLen = 0;
  int status = readDeviceDesc (desc, sizeof (desc), &descLen);
  if (status != 0) {
    report[0] = kUfsWbStateError;
    report[9] = static_cast<uint32_t> (status);
    return;
  }
  UfsWbDescriptorInfo info;
  if (!ufsWbParseDeviceDesc (desc, descLen, &info)) {
    report[0] = kUfsWbStateSkipped;
    return;
  }
  report[1] = info.features;
  report[2] = info.bufferType;
  report[3] = info.sharedAllocUnits;
  report[11] = info.preserveUserSpace;
  if (!ufsWbDescriptorEligible (info)) {
    report[0] = kUfsWbStateSkipped;
    return;
  }
  uint32_t life = 0, available = 0, current = 0;
  status = readAttr (kUfsWbAttrLifeTimeEst, &life);
  if (status == 0) status = readAttr (kUfsWbAttrAvailableSize, &available);
  if (status == 0) status = readAttr (kUfsWbAttrCurrentSize, &current);
  report[4] = life;
  report[5] = available;
  report[10] = current;
  if (status != 0) {
    report[0] = kUfsWbStateError;
    report[9] = static_cast<uint32_t> (status);
    return;
  }
  if (!ufsWbHealthValid (life, available, current, info.sharedAllocUnits)) {
    report[0] = kUfsWbStateSkipped;
    return;
  }
  uint32_t flags[3] = { 0, 0, 0 };
  report[6] = 0;
  for (unsigned i = 0; i < 3; ++i) {
    status = readFlag (static_cast<uint8_t> (kUfsWbFlagEnable + i), &flags[i]);
    if (status != 0 || flags[i] > 1U) {
      report[0] = kUfsWbStateError;
      report[9] = status != 0 ? static_cast<uint32_t> (status) : 0xe00002bcU;
      return;
    }
    if (flags[i]) report[6] |= (1ULL << i);
  }
  report[7] = report[6];
  // Follow Linux enable -> flush-during-hibernate -> explicit-flush ordering.
  // Existing true flags are preserved; no CLEAR_FLAG or WRITE_DESCRIPTOR is ever emitted.
  static constexpr unsigned kOrder[3] = { 0, 2, 1 };
  for (unsigned n = 0; n < 3; ++n) {
    const unsigned i = kOrder[n];
    if (flags[i]) continue;
    const uint8_t idn = static_cast<uint8_t> (kUfsWbFlagEnable + i);
    if (!ufsWbFlagAllowed (idn)) {
      report[0] = kUfsWbStateError;
      report[9] = 0xe00002c2U;
      return;
    }
    status = setFlag (idn);
    if (status == 0) {
      report[8]++;
      status = readFlag (idn, &flags[i]);
    }
    if (status != 0 || flags[i] != 1U) {
      report[0] = kUfsWbStateError;
      report[9] = status != 0 ? static_cast<uint32_t> (status) : 0xe00002bcU;
      return;
    }
    report[7] |= (1ULL << i);
  }
  // A disabled buffer may report 0 before enable; re-read current allocation size after enable.
  status = readAttr (kUfsWbAttrCurrentSize, &current);
  report[10] = current;
  if (status != 0 || current == 0U || current > info.sharedAllocUnits) {
    report[0] = kUfsWbStateError;
    report[9] = status != 0 ? static_cast<uint32_t> (status) : 0xe00002bcU;
    return;
  }
  report[0] = kUfsWbStateEnabled;
}

#endif
