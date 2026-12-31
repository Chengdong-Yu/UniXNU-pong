// SPDX-License-Identifier: BSD-2-Clause-Patent
// Read-only LUN 4 (sde) GPT partition reader for Pong firmware & DSP runtime.
// Strictly whitelisted to modem_a, modem_b, dsp_a, dsp_b; zero write paths.
// Shares gHost.lock and gSlotFreeMask with FactoryNv.h and block I/O.
struct Lun4DspPartition { const char *name; uint64_t first; uint64_t blocks; };
static const char *const kLun4DspNames[] = { "modem_a", "modem_b", "dsp_a", "dsp_b" };
static constexpr unsigned kLun4DspCount = 4u;
static Lun4DspPartition gLun4Dsp[kLun4DspCount];
static bool gLun4DspReady;
static uint8_t gLun4DspScratch[16384];

static bool lun4DspNameMatch(const uint8_t *entry, const char *name) {
  unsigned n = 0;
  for (; name[n]; ++n) {
    if (n >= 36 || entry[56 + 2 * n] != uint8_t(name[n]) || entry[57 + 2 * n]) return false;
  }
  for (; n < 36; ++n) {
    if (entry[56 + 2 * n] || entry[57 + 2 * n]) return false;
  }
  return true;
}

static int lun4DspDiscoverLocked() {
  if (gLun4DspReady) return 0;
  if (!gHost.ready || gHost.poisoned) return EAGAIN;
  uint32_t scsi = 0;
  bool ready = false;
  const uint8_t tur[6] = {};
  for (unsigned attempt = 0; attempt < 3 && !gHost.poisoned; ++attempt) {
    if (hostScsi(kPongLun4, tur, sizeof tur, false, 0, 200000, &scsi) == kIOReturnSuccess) {
      ready = true;
      break;
    }
    IOSleep(10);
  }
  if (!ready) { IOLog("PONG_UFS: LUN4 TUR not ready scsi=%#x\n", scsi); return EIO; }
  const uint8_t capacity[10] = {0x25};
  if (hostScsi(kPongLun4, capacity, sizeof capacity, true, 8, 200000, &scsi) != kIOReturnSuccess) return EIO;
  const uint64_t blocks = uint64_t(loadBe32(gHost.virt + kDataOffset)) + 1;
  const uint32_t sectorBytes = loadBe32(gHost.virt + kDataOffset + 4);
  if (!blocks || sectorBytes != 4096) return ENODEV;
  gHost.lun4Blocks = blocks;
  if (hostRead4kLocked(kPongLun4, 1, 1) != kIOReturnSuccess) { IOLog("PONG_UFS: LUN4 GPT header read failed\n"); return EIO; }
  memcpy(gLun4DspScratch, gHost.virt + kDataOffset, 4096);
  const auto *hdr = gLun4DspScratch;
  const uint32_t hdrLen = le32(hdr + 12), count = le32(hdr + 80), entrySize = le32(hdr + 84);
  if (memcmp(hdr, "EFI PART", 8) || le32(hdr + 8) != 0x10000 || hdrLen < 92 || hdrLen > 4096 ||
      le32(hdr + 20) || le64(hdr + 24) != 1 || le64(hdr + 32) != blocks - 1 ||
      rootCrc32(hdr, hdrLen, true) != le32(hdr + 16) || !count || count > 128 || entrySize != 128) return EINVAL;
  const uint64_t entries = le64(hdr + 72), first = le64(hdr + 40), last = le64(hdr + 48);
  const uint32_t arrayCrc = le32(hdr + 88), arrayBlocks = (count * 128 + 4095) / 4096;
  if (entries < 2 || entries > 64 || arrayBlocks > 4 || entries + arrayBlocks > first ||
      first > last || last >= blocks - 1 - arrayBlocks) return EINVAL;
  if (hostRead4kLocked(kPongLun4, entries, arrayBlocks) != kIOReturnSuccess) return EIO;
  memcpy(gLun4DspScratch, gHost.virt + kDataOffset, arrayBlocks * 4096);
  if (rootCrc32(gLun4DspScratch, count * 128) != arrayCrc) return EINVAL;
  Lun4DspPartition found[kLun4DspCount]{};
  unsigned nfound = 0;
  for (unsigned i = 0; i < count; ++i) {
    const auto *entry = gLun4DspScratch + i * 128;
    if (!rootEntryUsed(entry)) continue;
    for (unsigned p = 0; p < kLun4DspCount; ++p) {
      if (lun4DspNameMatch(entry, kLun4DspNames[p])) {
        const uint64_t lo = le64(entry + 32), hi = le64(entry + 40);
        if (found[p].blocks || lo < first || hi < lo || hi > last) return EINVAL;
        found[p] = { kLun4DspNames[p], lo, hi - lo + 1 };
        ++nfound;
      }
    }
  }
  if (!nfound) return ENOENT;
  for (unsigned p = 0; p < kLun4DspCount; ++p) gLun4Dsp[p] = found[p];
  gLun4DspReady = true;
  IOLog("PONG_UFS: LUN4 read-only DSP/modem GPT ready (found=%u: modem_a=%llu modem_b=%llu dsp_a=%llu dsp_b=%llu 4K blocks)\n",
        nfound,
        (unsigned long long)gLun4Dsp[0].blocks, (unsigned long long)gLun4Dsp[1].blocks,
        (unsigned long long)gLun4Dsp[2].blocks, (unsigned long long)gLun4Dsp[3].blocks);
  return 0;
}

static bool lun4DspRangeAllowed(uint64_t lba, uint32_t blocks) {
  if (!blocks || lba > UINT64_MAX - blocks) return false;
  const uint64_t end = lba + blocks;
  for (unsigned p = 0; p < kLun4DspCount; ++p) {
    const auto &part = gLun4Dsp[p];
    if (part.blocks && lba >= part.first && end <= part.first + part.blocks) return true;
  }
  return false;
}

extern "C" int native_ufs_part_find(const char *name, uint32_t *lun, uint64_t *first, uint64_t *blocks) {
  if (!name || !lun || !first || !blocks || !gHost.lock) return 0;
  int slot = -1;
  for (unsigned p = 0; p < kLun4DspCount; ++p) {
    if (!strcmp(name, kLun4DspNames[p])) { slot = int(p); break; }
  }
  if (slot < 0) return 0;
  IOLockLock(gHost.lock);
  while (!(gSlotFreeMask & 1U) && gHost.ready && !gHost.poisoned) IOLockSleep(gHost.lock, &gSlotFreeMask, THREAD_UNINT);
  const bool took0 = (gSlotFreeMask & 1U) != 0;
  if (took0) { gSlotFreeMask &= ~1U; __atomic_fetch_add(&gSlotsBusy, 1, __ATOMIC_RELAXED); }
  const int rc = took0 ? lun4DspDiscoverLocked() : EIO;
  int ok = 0;
  if (!rc && gLun4Dsp[slot].blocks) {
    *lun = kPongLun4;
    *first = gLun4Dsp[slot].first;
    *blocks = gLun4Dsp[slot].blocks;
    ok = 1;
  }
  if (took0) {
    __atomic_fetch_sub(&gSlotsBusy, 1, __ATOMIC_RELAXED);
    gSlotFreeMask |= 1U;
    IOLockWakeup(gHost.lock, &gSlotFreeMask, true);
  }
  IOLockUnlock(gHost.lock);
  return ok;
}

extern "C" int native_ufs_part_read(uint32_t lun, uint64_t lba, uint32_t blocks, void *dst) {
  if (lun != kPongLun4 || !blocks || !dst || !gHost.lock) return 0;
  IOLockLock(gHost.lock);
  while (!(gSlotFreeMask & 1U) && gHost.ready && !gHost.poisoned) IOLockSleep(gHost.lock, &gSlotFreeMask, THREAD_UNINT);
  const bool took0 = (gSlotFreeMask & 1U) != 0;
  if (took0) { gSlotFreeMask &= ~1U; __atomic_fetch_add(&gSlotsBusy, 1, __ATOMIC_RELAXED); }
  int ok = 0;
  if (took0 && gHost.ready && !gHost.poisoned && lun4DspDiscoverLocked() == 0 && lun4DspRangeAllowed(lba, blocks)) {
    auto *out = static_cast<uint8_t *>(dst);
    uint64_t cur = lba;
    uint32_t left = blocks;
    const uint32_t maxBlocks = uint32_t(kDataMax / 4096);
    ok = 1;
    while (left) {
      const uint32_t chunk = left < maxBlocks ? left : maxBlocks;
      if (hostRead4kLocked(kPongLun4, cur, chunk) != kIOReturnSuccess) { ok = 0; break; }
      memcpy(out, gHost.virt + kDataOffset, size_t(chunk) * 4096);
      out += size_t(chunk) * 4096;
      cur += chunk;
      left -= chunk;
      if (left) {
        __atomic_fetch_sub(&gSlotsBusy, 1, __ATOMIC_RELAXED);
        gSlotFreeMask |= 1U;
        IOLockWakeup(gHost.lock, &gSlotFreeMask, true);
        IOLockUnlock(gHost.lock);
        IOLockLock(gHost.lock);
        while (!(gSlotFreeMask & 1U) && gHost.ready && !gHost.poisoned) IOLockSleep(gHost.lock, &gSlotFreeMask, THREAD_UNINT);
        if (!(gSlotFreeMask & 1U)) { ok = 0; IOLockUnlock(gHost.lock); return 0; }
        gSlotFreeMask &= ~1U;
        __atomic_fetch_add(&gSlotsBusy, 1, __ATOMIC_RELAXED);
      }
    }
  }
  if (took0) {
    __atomic_fetch_sub(&gSlotsBusy, 1, __ATOMIC_RELAXED);
    gSlotFreeMask |= 1U;
    IOLockWakeup(gHost.lock, &gSlotFreeMask, true);
  }
  IOLockUnlock(gHost.lock);
  return ok;
}
