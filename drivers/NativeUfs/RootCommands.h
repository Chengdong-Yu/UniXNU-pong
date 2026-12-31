// SPDX-License-Identifier: BSD-2-Clause-Patent
// Shared multi-slot production command path for Pong SM8475 UFS.
// Included inside the anonymous namespace of PongUfsTransport.cpp.
struct UfsSlot {
  unsigned index;
  uint32_t entry, bit;
  uint8_t *utrd, *ucd, *data;
  uint64_t ucdPhys, dataPhys;
};

static UfsSlot gSlotGeom[kSlots];
static unsigned gSlotCount = 1;
static uint32_t gSlotFreeMask = 1;
static volatile uint32_t gSlotsBusy = 0;
static volatile uint32_t gOutstanding = 0;
static volatile uint32_t gSlotGen[kSlots] = {};
static int8_t gEntrySlot[32] = {
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};
static bool gUfsCoherent = false;
static bool gUfsProbing = false;
static uint32_t gPongUfsFua = 0;

static void hostSlotGeometryRegionA (unsigned count)
{
  if (count < 1) count = 1;
  if (count > kSlots) count = kSlots;
  for (unsigned e = 0; e < 32; ++e) gEntrySlot[e] = -1;
  gSlotCount = count;
  gSlotFreeMask = (count == 32) ? ~0U : ((1U << count) - 1U);
  for (unsigned s = 0; s < count; ++s) {
    UfsSlot &slot = gSlotGeom[s];
    slot.index = s;
    slot.entry = ufsSlotEntry (s);
    slot.bit = 1U << slot.entry;
    slot.utrd = gHost.virt + ufsSlotUtrdOffset (s);
    slot.ucd = gHost.virt + ufsSlotUcdOffset (s);
    slot.data = gHost.virt + ufsSlotDataOffset (s);
    slot.ucdPhys = gHost.phys + ufsSlotUcdOffset (s);
    slot.dataPhys = gHost.phys + ufsSlotDataOffset (s);
    gEntrySlot[slot.entry] = static_cast<int8_t> (s);
  }
}

static unsigned acquireSlot (void)
{
  IOLockLock (gHost.lock);
  while (!gSlotFreeMask && gHost.ready && !gHost.poisoned) {
    IOLockSleep (gHost.lock, &gSlotFreeMask, THREAD_UNINT);
  }
  unsigned slot = 0;
  if (gSlotFreeMask) {
    slot = static_cast<unsigned> (__builtin_ctz (gSlotFreeMask));
    gSlotFreeMask &= ~(1U << slot);
    __atomic_fetch_add (&gSlotsBusy, 1, __ATOMIC_RELAXED);
  } else {
    slot = gSlotCount; // sentinel indicating unavailable
  }
  IOLockUnlock (gHost.lock);
  return slot;
}

static void releaseSlot (unsigned slot)
{
  if (slot >= gSlotCount) return;
  IOLockLock (gHost.lock);
  __atomic_fetch_sub (&gSlotsBusy, 1, __ATOMIC_RELAXED);
  gSlotFreeMask |= (1U << slot);
  IOLockWakeup (gHost.lock, &gSlotFreeMask, true);
  IOLockUnlock (gHost.lock);
}

struct HardwareTransferPort {
  const UfsSlot &slot;
  uint64_t deadline;
  uint32_t seen;
  uint64_t started;
  uint32_t doorbell () {
    seen = hostCompletionCount (slot.index);
    return (read32 (gHost.hc, 0x58) & slot.bit) ? 1U : 0U;
  }
  uint32_t interrupt () { return read32 (gHost.hc, 0x20); }
  uint32_t completedOcs () {
    if (gUfsCoherent) ufsCoherentAcquire ();
    else cacheInvalidate (reinterpret_cast<const uint8_t *> (reinterpret_cast<uintptr_t> (slot.utrd) & ~uintptr_t (63)), 64);
    return *reinterpret_cast<volatile uint32_t *> (slot.utrd + 8) & 0xff;
  }
  bool expired () { return mach_absolute_time () >= deadline; }
  void delay () { hostWaitCompletion (slot.index, seen, started); }
};

static void putBe32 (uint8_t *at, uint32_t value)
{
  at[0] = static_cast<uint8_t> (value >> 24);
  at[1] = static_cast<uint8_t> (value >> 16);
  at[2] = static_cast<uint8_t> (value >> 8);
  at[3] = static_cast<uint8_t> (value);
}

static uint32_t loadBe32 (const uint8_t *at)
{
  return (uint32_t (at[0]) << 24) | (uint32_t (at[1]) << 16) | (uint32_t (at[2]) << 8) | at[3];
}

static bool hostSlotIdle (const UfsSlot &slot, bool quarantine = true)
{
  if (gHost.poisoned) return false;
  if (read32 (gHost.hc, 0x58) & slot.bit) {
    if (quarantine) { gHost.poisoned = true; gHost.ready = false; }
    recordTransport (kIOReturnBusy, 15);
    return false;
  }
  if (read32 (gHost.hc, 0x20) & kUfsFatalStatus) {
    if (quarantine) { gHost.poisoned = true; gHost.ready = false; }
    recordTransport (kIOReturnIOError, 15);
    return false;
  }
  return true;
}

static bool hostClearUcd (const UfsSlot &slot, bool quarantine = true)
{
  if (!hostSlotIdle (slot, quarantine)) return false;
  uint32_t *words = reinterpret_cast<uint32_t *> (slot.ucd);
  for (unsigned index = 0; index < (kPrdtOffset + 16) / 4; index++) words[index] = 0;
  return true;
}

static IOReturn hostSubmitSlot (const UfsSlot &slot, uint32_t direction, uint32_t dataBytes,
                                uint32_t timeoutUs, uint32_t *ocs, bool quarantine = true)
{
  *ocs = 15;
  if (!timeoutUs || dataBytes > kDataMax || (dataBytes & 3) ||
      (dataBytes ? (direction != 1 && direction != 2) : direction != 0)) return kIOReturnBadArgument;
  if (!hostSlotIdle (slot, quarantine)) return kIOReturnNotReady;
  if (slot.index == 0) {
    gRootDiagnostic.command++;
    gRootDiagnostic.type = slot.ucd[0];
    gRootDiagnostic.lun = slot.ucd[2];
    gRootDiagnostic.opcode = slot.ucd[slot.ucd[0] == 1 ? 16 : 12];
    gRootDiagnostic.scsi = 0xffff;
    gRootDiagnostic.response = 0;
    gRootDiagnostic.protocol = 0;
    gRootDiagnostic.residual = 0;
    gRootDiagnostic.sense = 0;
  }
  uint32_t *words = reinterpret_cast<uint32_t *> (slot.utrd);
  for (unsigned index = 0; index < 8; index++) words[index] = 0;
  words[0] = 0x10000000U | (direction << 25);
  words[2] = 0x0fU;
  words[4] = static_cast<uint32_t> (slot.ucdPhys);
  words[5] = static_cast<uint32_t> (slot.ucdPhys >> 32);
  words[6] = (512U >> 2) | ((kRspOffset >> 2) << 16);
  words[7] = (dataBytes ? 1U : 0U) | ((kPrdtOffset >> 2) << 16);
  if (dataBytes) {
    uint32_t *prd = reinterpret_cast<uint32_t *> (slot.ucd + kPrdtOffset);
    prd[0] = static_cast<uint32_t> (slot.dataPhys);
    prd[1] = static_cast<uint32_t> (slot.dataPhys >> 32);
    prd[2] = 0;
    prd[3] = dataBytes - 1;
  }
  if (!gUfsCoherent) cacheCivac (slot.utrd, 32);
  cacheCivac (slot.ucd, kPrdtOffset + 16);
  if (gUfsCoherent || gUfsProbing) {
    ufsCoherentRelease ();
  } else if (dataBytes) {
    if (direction == 1) cacheClean (slot.data, dataBytes);
    else cacheCivac (slot.data, dataBytes);
  }
  if (!hostInterruptMode ()) hostWrite (0x20, 1);
  uint64_t deadline = 0;
  clock_interval_to_deadline (timeoutUs, kMicrosecondScale, &deadline);
  const uint64_t started = mach_absolute_time ();
  __atomic_or_fetch (&gOutstanding, slot.bit, __ATOMIC_RELEASE);
  hostWrite (0x58, slot.bit);

  HardwareTransferPort port = { slot, deadline, 0, started };
  UfsTransferPoll state;
  UfsTransferEnd end = pollUfsTransfer (port, state);
  if (end == UfsTransferEnd::Completed) {
    __atomic_and_fetch (&gOutstanding, ~slot.bit, __ATOMIC_RELEASE);
    hostWaitDone (started);
  }
  *ocs = state.ocs;
  if (end != UfsTransferEnd::Completed) {
    if (quarantine) { gHost.poisoned = true; gHost.ready = false; }
    gRootDiagnostic.polls = state.polls;
    gRootDiagnostic.dbSeen = state.doorbellSeen;
    gRootDiagnostic.isSeen = state.interruptSeen;
    return recordTransport (end == UfsTransferEnd::Timeout ? kIOReturnTimeout : kIOReturnIOError, *ocs);
  }
  if (gUfsCoherent) {
    ufsCoherentAcquire ();
  } else {
    cacheInvalidate (slot.ucd + kRspOffset, 512);
    if (gUfsProbing) {
      ufsCoherentAcquire ();
    } else if (direction == 2 && dataBytes) {
      cacheInvalidate (slot.data, dataBytes);
    }
  }
  if (*ocs != 0) {
    gRootDiagnostic.response = loadBe32 (slot.ucd + kRspOffset);
    const uint32_t *uw = reinterpret_cast<const uint32_t *> (slot.utrd);
    IOLog ("PONG_UFS SLOT_ERR: slot=%u entry=%u ocs=%#x bytes=%u dir=%u out=%#x db=%#x utrd=[%#x %#x %#x %#x] ucd=%#llx data=%#llx\n",
           slot.index, slot.entry, *ocs, dataBytes, direction,
           __atomic_load_n (&gOutstanding, __ATOMIC_RELAXED), read32 (gHost.hc, 0x58),
           uw[0], uw[2], uw[4], uw[6],
           static_cast<unsigned long long> (slot.ucdPhys),
           static_cast<unsigned long long> (slot.dataPhys));
    return recordTransport (kIOReturnIOError, *ocs);
  }
  return kIOReturnSuccess;
}

static IOReturn hostProtocolError (uint32_t reason)
{
  gRootDiagnostic.protocol = reason;
  gHost.ready = false;
  gHost.poisoned = true;
  return recordTransport (kIOReturnIOError, gRootDiagnostic.ocs);
}

static IOReturn hostResponseHeader (const UfsSlot &slot, uint8_t type, uint8_t lun, uint8_t tag)
{
  const uint8_t *rsp = slot.ucd + kRspOffset;
  if (rsp[0] != type) return hostProtocolError (1);
  if (rsp[3] != tag) return hostProtocolError (2);
  if (rsp[2] != lun) return hostProtocolError (3);
  unsigned length = (unsigned (rsp[10]) << 8) | rsp[11];
  if (rsp[8] || length > 512 - 32) return hostProtocolError (4);
  return kIOReturnSuccess;
}

static IOReturn hostNop (void)
{
  const UfsSlot &slot = gSlotGeom[0];
  if (!hostClearUcd (slot)) return kIOReturnNotReady;
  slot.ucd[3] = 1;
  uint32_t ocs = 15;
  IOReturn result = hostSubmitSlot (slot, 0, 0, 200000, &ocs);
  if (result != kIOReturnSuccess) return result;
  result = hostResponseHeader (slot, 0x20, 0, 1);
  if (result != kIOReturnSuccess) return result;
  const uint8_t *rsp = slot.ucd + kRspOffset;
  if (rsp[10] || rsp[11]) return hostProtocolError (4);
  if (rsp[6] || rsp[7]) return hostProtocolError (7);
  return kIOReturnSuccess;
}

static IOReturn hostScsiDirSlot (const UfsSlot &slot, uint8_t lun, const uint8_t *cdb, unsigned cdbLength,
                                 unsigned direction, uint32_t dataBytes, uint32_t timeoutUs, uint32_t *scsiStatus)
{
  *scsiStatus = 0xffff;
  if (!cdb || !cdbLength || cdbLength > 16 || dataBytes > kDataMax ||
      (direction != 0 && direction != 1 && direction != 2) ||
      (dataBytes & 3) || (dataBytes ? !direction : direction)) return kIOReturnBadArgument;
  const bool readableLun = lun == 0 || lun == kPongFactoryNvLun || lun == kPongLun4;
  bool allowed = (cdb[0] == 0x00 && !direction && cdbLength == 6 && readableLun) ||
                 (cdb[0] == 0x1b && !direction && cdbLength == 6 && lun == 0xd0 && cdb[4] == 0x10) ||
                 (cdb[0] == 0x25 && direction == 2 && cdbLength == 10 && dataBytes == 8 && readableLun) ||
                 (cdb[0] == 0x28 && direction == 2 && cdbLength == 10 && readableLun) ||
                 (cdb[0] == 0x35 && !direction && cdbLength == 10 && lun == 0 &&
                  !cdb[1] && !cdb[2] && !cdb[3] && !cdb[4] && !cdb[5] &&
                  !cdb[6] && !cdb[7] && !cdb[8] && !cdb[9]) ||
                 (cdb[0] == 0x2a && direction == 1 && cdbLength == 10 &&
                  (cdb[1] == 0 || cdb[1] == 0x08) && cdb[6] == 0 && cdb[9] == 0 && lun == 0 &&
                  ((unsigned (cdb[7]) << 8) | cdb[8]) != 0 &&
                  dataBytes == (((unsigned (cdb[7]) << 8) | cdb[8]) * 4096U));
  if (!allowed) return kIOReturnUnsupported;
  if (!hostClearUcd (slot)) return kIOReturnNotReady;
  uint8_t *ucd = slot.ucd;
  const uint8_t tag = static_cast<uint8_t> (slot.index + 1U);
  ucd[0] = 0x01;
  ucd[1] = direction == 2 ? 0x40 : direction == 1 ? 0x20 : 0x00;
  ucd[2] = lun;
  ucd[3] = tag;
  putBe32 (ucd + 12, dataBytes);
  for (unsigned index = 0; index < cdbLength; index++) ucd[16 + index] = cdb[index];
  uint32_t ocs = 0xf;
  IOReturn status = hostSubmitSlot (slot, direction ? direction : 0U, dataBytes, timeoutUs, &ocs);
  if (status != kIOReturnSuccess) return status;
  status = hostResponseHeader (slot, 0x21, lun, tag);
  if (status != kIOReturnSuccess) return status;
  const uint8_t *rsp = ucd + kRspOffset;
  *scsiStatus = (uint32_t (rsp[6]) << 8) | rsp[7];
  const uint32_t residual = loadBe32 (rsp + 12);
  unsigned length = (unsigned (rsp[10]) << 8) | rsp[11];
  if (length) {
    unsigned senseLength = (unsigned (rsp[32]) << 8) | rsp[33];
    if (length < 2 || senseLength > length - 2) return hostProtocolError (4);
    const uint8_t *sense = rsp + 34;
    if (senseLength >= 14 && ((sense[0] & 0x7f) == 0x70 || (sense[0] & 0x7f) == 0x71))
      gRootDiagnostic.sense = (uint32_t (sense[2] & 15) << 16) | (uint32_t (sense[12]) << 8) | sense[13];
    else if (senseLength >= 4 && ((sense[0] & 0x7f) == 0x72 || (sense[0] & 0x7f) == 0x73))
      gRootDiagnostic.sense = (uint32_t (sense[1] & 15) << 16) | (uint32_t (sense[2]) << 8) | sense[3];
  }
  if (!*scsiStatus && ((rsp[1] & 0x60) || residual)) return hostProtocolError (6);
  if (*scsiStatus != 0) {
    gRootDiagnostic.scsi = *scsiStatus;
    gRootDiagnostic.residual = residual;
    gRootDiagnostic.result = static_cast<uint32_t> (kIOReturnNotReady);
    return kIOReturnNotReady;
  }
  return kIOReturnSuccess;
}

static IOReturn hostScsi (uint8_t lun, const uint8_t *cdb, unsigned cdbLength, bool toHost, uint32_t dataBytes,
                          uint32_t timeoutUs, uint32_t *scsiStatus)
{
  if (dataBytes && !toHost) { *scsiStatus = 0xffff; return kIOReturnBadArgument; }
  return hostScsiDirSlot (gSlotGeom[0], lun, cdb, cdbLength, dataBytes ? 2U : 0U, dataBytes, timeoutUs, scsiStatus);
}

static IOReturn hostQueryRead (uint8_t opcode, uint8_t idn, uint32_t *value)
{
  if (!value || (opcode != 3 && opcode != 5)) return kIOReturnBadArgument;
  const UfsSlot &slot = gSlotGeom[0];
  if (!hostClearUcd (slot)) return kIOReturnNotReady;
  uint8_t *ucd = slot.ucd;
  ucd[0] = 0x16; ucd[3] = 1; ucd[5] = 0x01; ucd[12] = opcode; ucd[13] = idn;
  uint32_t ocs = 0xf;
  IOReturn status = hostSubmitSlot (slot, 0, 0, 200000, &ocs);
  if (status != kIOReturnSuccess) return status;
  status = hostResponseHeader (slot, 0x36, 0, 1);
  if (status != kIOReturnSuccess) return status;
  const uint8_t *rsp = ucd + kRspOffset;
  if (rsp[10] || rsp[11]) return hostProtocolError (4);
  if (rsp[12] != opcode || rsp[13] != idn || rsp[14] || rsp[15]) return hostProtocolError (5);
  if (rsp[6] != 0) { gRootDiagnostic.result = static_cast<uint32_t> (kIOReturnError); return kIOReturnError; }
  *value = loadBe32 (rsp + 20);
  return kIOReturnSuccess;
}

static IOReturn hostQueryReadDesc (uint8_t idn, uint8_t index, uint8_t *dst, uint32_t cap, uint32_t *outLen)
{
  if (!dst || !outLen || cap == 0 || cap > 256) return kIOReturnBadArgument;
  *outLen = 0;
  const UfsSlot &slot = gSlotGeom[0];
  if (!hostClearUcd (slot)) return kIOReturnNotReady;
  uint8_t *ucd = slot.ucd;
  ucd[0] = 0x16; ucd[3] = 1; ucd[5] = 0x01; ucd[12] = 0x01; ucd[13] = idn; ucd[14] = index;
  const uint32_t reqLen = cap < 255 ? cap : 255;
  ucd[18] = static_cast<uint8_t> (reqLen >> 8);
  ucd[19] = static_cast<uint8_t> (reqLen & 0xff);
  uint32_t ocs = 0xf;
  IOReturn status = hostSubmitSlot (slot, 0, 0, 200000, &ocs);
  if (status != kIOReturnSuccess) return status;
  status = hostResponseHeader (slot, 0x36, 0, 1);
  if (status != kIOReturnSuccess) return status;
  const uint8_t *rsp = ucd + kRspOffset;
  if (rsp[12] != 0x01 || rsp[13] != idn || rsp[14] != index || rsp[15]) return hostProtocolError (5);
  if (rsp[6] != 0) return kIOReturnError;
  const uint32_t len = (uint32_t (rsp[10]) << 8) | rsp[11];
  if (!len || len > cap || len > 512 - 32) return hostProtocolError (4);
  memcpy (dst, rsp + 32, len);
  *outLen = len;
  return kIOReturnSuccess;
}

static IOReturn hostQuerySetWbFlagSafe (uint8_t idn)
{
  if (idn != 0x0eU && idn != 0x0fU && idn != 0x10U) return kIOReturnBadArgument;
  const UfsSlot &slot = gSlotGeom[0];
  if (!hostClearUcd (slot)) return kIOReturnNotReady;
  uint8_t *ucd = slot.ucd;
  ucd[0] = 0x16; ucd[3] = 1; ucd[5] = 0x81; ucd[12] = 0x06; ucd[13] = idn;
  uint32_t ocs = 0xf;
  IOReturn status = hostSubmitSlot (slot, 0, 0, 200000, &ocs);
  if (status != kIOReturnSuccess) return status;
  status = hostResponseHeader (slot, 0x36, 0, 1);
  if (status != kIOReturnSuccess) return status;
  const uint8_t *rsp = ucd + kRspOffset;
  if (rsp[10] || rsp[11]) return hostProtocolError (4);
  if (rsp[12] != 0x06 || rsp[13] != idn || rsp[14] || rsp[15]) return hostProtocolError (5);
  return rsp[6] ? kIOReturnError : kIOReturnSuccess;
}

static IOReturn hostRead4kSlot (const UfsSlot &slot, uint8_t lun, uint64_t lba, uint32_t blocks)
{
  if (!gHost.ready || gHost.poisoned) return kIOReturnNotReady;
  const uint64_t capacity = lun == 0 ? gHost.blocks : lun == kPongFactoryNvLun ? gHost.factoryBlocks : lun == kPongLun4 ? gHost.lun4Blocks : 0;
  if (!blocks || blocks > kDataMax / 4096 || lba > 0xffffffffULL - (blocks - 1) ||
      !capacity || lba + blocks > capacity) return kIOReturnBadArgument;
  uint8_t cdb[10] = { 0x28, 0, uint8_t (lba >> 24), uint8_t (lba >> 16), uint8_t (lba >> 8), uint8_t (lba),
                      0, uint8_t (blocks >> 8), uint8_t (blocks), 0 };
  uint32_t scsi = 0;
  return hostScsiDirSlot (slot, lun, cdb, 10, 2U, blocks * 4096U, 1000000, &scsi);
}

static IOReturn hostWrite4kSlot (const UfsSlot &slot, uint8_t lun, uint64_t lba, uint32_t blocks, bool fua)
{
  if (!gHost.ready || gHost.poisoned) return kIOReturnNotReady;
  if (!gHost.writable) return kIOReturnNotWritable;
  if (!blocks || blocks > kDataMax / 4096 ||
      lba > 0xffffffffULL - (blocks - 1) || lba + blocks > gHost.blocks) return kIOReturnBadArgument;
  uint8_t cdb[10] = { 0x2a, uint8_t (fua ? 0x08 : 0), uint8_t (lba >> 24), uint8_t (lba >> 16), uint8_t (lba >> 8), uint8_t (lba),
                      0, uint8_t (blocks >> 8), uint8_t (blocks), 0 };
  uint32_t scsi = 0;
  return hostScsiDirSlot (slot, lun, cdb, 10, 1U, blocks * 4096U, 1000000, &scsi);
}

static IOReturn hostRead4kLocked (uint8_t lun, uint64_t lba, uint32_t blocks)
{
  return hostRead4kSlot (gSlotGeom[0], lun, lba, blocks);
}

static IOReturn hostRead4k (uint8_t lun, uint64_t lba, uint32_t blocks, void *dst)
{
  if (!dst || !gHost.lock) return kIOReturnBadArgument;
  const unsigned s = acquireSlot ();
  if (s >= gSlotCount) return kIOReturnNotReady;
  const UfsSlot &slot = gSlotGeom[s];
  IOReturn status = hostRead4kSlot (slot, lun, lba, blocks);
  if (status == kIOReturnSuccess) memcpy (dst, slot.data, blocks * 4096U);
  releaseSlot (s);
  return status;
}

static IOReturn hostWrite4kBuffer (uint8_t lun, uint64_t lba, uint32_t blocks, const void *src, bool fua)
{
  if (!src || !gHost.lock) return kIOReturnBadArgument;
  const unsigned s = acquireSlot ();
  if (s >= gSlotCount) return kIOReturnNotReady;
  const UfsSlot &slot = gSlotGeom[s];
  memcpy (slot.data, src, blocks * 4096U);
  IOReturn status = hostWrite4kSlot (slot, lun, lba, blocks, fua);
  releaseSlot (s);
  return status;
}

static IOReturn hostSyncCache (void)
{
  if (!gHost.lock || !gHost.ready || gHost.poisoned) return kIOReturnNotReady;
  const unsigned s = acquireSlot ();
  if (s >= gSlotCount) return kIOReturnNotReady;
  uint8_t cdb[10] = { 0x35 };
  uint32_t scsi = 0;
  IOReturn status = hostScsiDirSlot (gSlotGeom[s], 0, cdb, 10, 0, 0, 10000000, &scsi);
  releaseSlot (s);
  return status;
}
