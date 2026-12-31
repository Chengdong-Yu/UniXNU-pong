// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong/SM8475 UFS transport. Writes are boot-arg gated and limited to the
// declared SHNGROOT windows, including the independent persistent APFS Data.
// Shared queue/protocol code derives
// from Sheng; board addresses and stream ID come from Pong's live DT.
#include <IOKit/IOService.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOBSD.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <IOKit/storage/IOMedia.h>
#include <IOKit/IOLib.h>
#include <vm/vm_kern.h>
#include <kern/clock.h>
#include <kern/thread_call.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
extern "C" {
#include <kern/ast.h>
}
#include <machine/machine_routines.h>
#include <mach/mach_time.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSIterator.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/c++/OSString.h>
#include <libkern/OSKextLib.h>
#include <libkern/crypto/sha2.h>
#include <pexpert/pexpert.h>
#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>
#include "../PongProbe.h"
#if PONG_MACOS_STORAGE
#include <IOKit/storage/IOStorageDeviceCharacteristics.h>
#include <mach/mach_vm.h>
#include <vm/vm_kern_xnu.h>
#include "VerifiedBlockPolicy.h"
#include "verified_root.h"
extern "C" const uint8_t verified_root_key[];
extern "C" const struct vr_crypto vr_xnu_crypto;
extern "C" const OSMetaClass *native_source_storage_parent(void);
#endif
// Power/USB/WLAN share the Apps SMMU. UFS also builds without that optional
// aggregate, so weak imports retain the single-owner storage-only profile.
extern "C" bool pong_smmu_lease_lock(void) __attribute__((weak_import));
extern "C" void pong_smmu_lease_unlock(void) __attribute__((weak_import));
extern "C" IOReturn armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *) __attribute__((weak_import));
extern "C" IOReturn armcpu_spi_mask(uint32_t, bool) __attribute__((weak_import));

namespace {
#include "RootTransportLayout.h"
#include "RootDiagnostics.h"
#include "TransferPoll.h"
#include "CompletionWait.h"
#include "SmmuTakeover.h"
#include "WriteBooster.h"
static UfsRootDiagnostics gRootDiagnostic;
struct UfsHost {
  OSSharedPtr<IOMemoryMap> hcMap, smmuMap;
  uintptr_t hc = 0, smmu = 0, cb = 0;
  IOBufferMemoryDescriptor *dma = nullptr;
  uint8_t *virt = nullptr;
  uint64_t phys = 0, blocks = 0, factoryBlocks = 0, lun4Blocks = 0;
  IOLock *lock = nullptr;
  bool ready = false, poisoned = false;
  bool writable = false;
};
static UfsHost gHost;
static uint32_t gWifiUfsReady;
static bool gTransportAttempted;
enum : uint64_t {
  // Pong LUN0 GPT entry "userdata", captured from this phone in recovery.
  kPongUserdataFirst4k = 0x413248ULL,
  kPongUserdataLast4k = 0x75a40eaULL,
  kRootLogicalBlock = 512,
  // This Pong's original NV partitions are on SCSI LUN5 (REC sdf).
  // They are read-only here; no NV WRITE CDB is permitted.
  kPongLun4 = 4,
  kPongFactoryNvLun = 5,
  kPongFactoryNvBlocks4k = 8192,
};
struct RootDiskWindow {
  const char *name;
  const char *product;
  const char *signature;
  unsigned signatureOffset;
  uint64_t baseByte;
  uint64_t size;
#if PONG_MACOS_STORAGE
  const struct vr_view *verified;
  const uint8_t *manifestDigest;
#endif
};
static RootDiskWindow gRootWindows[3];
static unsigned gRootWindowCount;

static bool rootWindowWritable(const RootDiskWindow &window) {
  // Restore inputs are permanent read-only windows on macOS.
#if PONG_MACOS_STORAGE
  if (strcmp(window.name, "Data") != 0) return false;
#endif
  return gHost.writable && !(window.baseByte & 4095) && !(window.size & 4095);
}
static uint32_t read32(uintptr_t base, unsigned offset) {
  return *reinterpret_cast<volatile uint32_t *>(base + offset);
}
static void write32(uintptr_t base, unsigned offset, uint32_t value) {
  __asm__ volatile("dsb sy" ::: "memory");
  // Qualcomm firmware can trap SMMU writes. Its register emulator does
  // not reliably decode a store sourced from WZR/XZR (Linux arm-smmu.c's
  // QCOM_DUMMY_VAL workaround documents this). SCTLR must really receive
  // zero, so move the value into a writable GPR before the actual store.
  // An early-clobber output cannot be allocated to the zero register;
  // retaining the explicit MOV also prevents constant folding to STR WZR.
  uint32_t registerValue;
  __asm__ volatile("mov %w0, %w1\n\tstr %w0, [%2]"
                   : "=&r"(registerValue)
                   : "r"(value), "r"(base + offset)
                   : "memory");
  __asm__ volatile("dsb sy" ::: "memory");
}
static uintptr_t mapPhys(uint64_t base, uint64_t size, OSSharedPtr<IOMemoryMap> &keep) {
  OSSharedPtr<IOMemoryDescriptor> memory(IOMemoryDescriptor::withPhysicalAddress(base, size, kIODirectionInOut), OSNoRetain);
  if (memory) keep = OSSharedPtr<IOMemoryMap>(memory->map(kIOMapAnywhere | kIOMapInhibitCache), OSNoRetain);
  return keep ? keep->getVirtualAddress() : 0;
}
static IOReturn recordTransport(IOReturn result, uint32_t ocs) {
  gRootDiagnostic.result = static_cast<uint32_t>(result); gRootDiagnostic.ocs = ocs;
  gRootDiagnostic.hcs = read32(gHost.hc, 0x30);
  gRootDiagnostic.hce = read32(gHost.hc, 0x34);
  gRootDiagnostic.doorbell = read32(gHost.hc, 0x58);
  gRootDiagnostic.interrupt = read32(gHost.hc, 0x20);
  gRootDiagnostic.list = uint64_t(read32(gHost.hc, 0x50)) | (uint64_t(read32(gHost.hc, 0x54)) << 32);
  gRootDiagnostic.runStop = read32(gHost.hc, 0x60);
  gRootDiagnostic.ahit = read32(gHost.hc, 0x18);
  for (unsigned i = 0; i < 5; ++i) gRootDiagnostic.uic[i] = read32(gHost.hc, 0x38 + i * 4);
  if (gHost.smmu && gHost.cb) {
    gRootDiagnostic.gfsr = read32(gHost.smmu, 0x48);
    gRootDiagnostic.gsyn = read32(gHost.smmu, 0x54);
    gRootDiagnostic.sctlr = read32(gHost.cb, 0x0);
    gRootDiagnostic.fsr = read32(gHost.cb, 0x58);
    gRootDiagnostic.fsyn = read32(gHost.cb, 0x68);
    gRootDiagnostic.far = uint64_t(read32(gHost.cb, 0x60)) | (uint64_t(read32(gHost.cb, 0x64)) << 32);
  }
  return result;
}
static void cacheCivac(const void *start, size_t size) {
  uintptr_t end = reinterpret_cast<uintptr_t>(start) + size;
  for (uintptr_t at = reinterpret_cast<uintptr_t>(start) & ~uintptr_t(63); at < end; at += 64)
    __asm__ volatile("dc civac, %0" :: "r"(at) : "memory");
  __asm__ volatile("dsb sy" ::: "memory");
}
static void cacheInvalidate(const void *start, size_t size) {
  __asm__ volatile("dsb sy" ::: "memory");
  uintptr_t end = reinterpret_cast<uintptr_t>(start) + size;
  for (uintptr_t at = reinterpret_cast<uintptr_t>(start); at < end; at += 64)
    __asm__ volatile("dc ivac, %0" :: "r"(at) : "memory");
  __asm__ volatile("dsb sy" ::: "memory");
}
static void cacheClean(const void *start, size_t size) {
  uintptr_t end = reinterpret_cast<uintptr_t>(start) + size;
  for (uintptr_t at = reinterpret_cast<uintptr_t>(start) & ~uintptr_t(63); at < end; at += 64)
    __asm__ volatile("dc cvac, %0" :: "r"(at) : "memory");
  __asm__ volatile("dsb sy" ::: "memory");
}
static inline void ufsCoherentRelease() { __asm__ volatile("dsb sy" ::: "memory"); }
static inline void ufsCoherentAcquire() { __asm__ volatile("dmb oshld" ::: "memory"); }
static void hostWrite(unsigned offset, uint32_t value) { write32(gHost.hc, offset, value); }

static uint32_t hostCompletionCount(unsigned slot);
static bool hostInterruptMode(void);
static void hostWaitCompletion(unsigned slot, uint32_t seen, uint64_t started);
static void hostWaitDone(uint64_t started);
#include "RootQueue.h"
#include "RootCommands.h"

constexpr uint32_t kUfsIrq = 265 + 32;
static bool gIrqMode = false;
static uint32_t gWaitMode = kUfsWaitSpin;
static uint32_t gSpinUs = 200;
static uint64_t gSpinTicks = 0;
static uint32_t gSpinTicksUs = ~0U;
static volatile uint32_t gIrqCount = 0;
static volatile uint64_t gIrqWakes = 0;
static int32_t gUfsCoherentProbed = 0;
static IOBufferMemoryDescriptor *gUfsSmmuTable = nullptr;

static uint32_t hostCompletionCount(unsigned slot) {
  return __atomic_load_n(&gSlotGen[slot], __ATOMIC_ACQUIRE);
}
static bool hostInterruptMode(void) { return gIrqMode; }
static void hostWaitDone(uint64_t) {}

static void hostWaitCompletion(unsigned slot, uint32_t seen, uint64_t started) {
  if (gSpinUs != gSpinTicksUs) {
    nanoseconds_to_absolutetime(uint64_t(gSpinUs) * 1000, &gSpinTicks);
    gSpinTicksUs = gSpinUs;
  }
  const uint64_t now = mach_absolute_time();
  const bool canBlock = preemption_enabled();
  const bool preemptPending = canBlock && (*ast_pending() & AST_PREEMPTION) != 0;
  const uint64_t effSpin = ufsAdaptiveSpinTicks(gSpinTicks, __atomic_load_n(&gSlotsBusy, __ATOMIC_RELAXED));
  const UfsWaitStep step = ufsWaitStep(gWaitMode, hostInterruptMode(), canBlock, preemptPending, now - started, effSpin);
  if (step == UfsWaitStep::Spin) {
    __builtin_arm_wfe();
    return;
  }
  if (step == UfsWaitStep::Pause) {
    IODelay(2);
    return;
  }
  assert_wait_timeout((event_t)(uintptr_t)&gSlotGen[slot], THREAD_UNINT, 1000, NSEC_PER_USEC);
  if (hostCompletionCount(slot) != seen) {
    clear_wait(current_thread(), THREAD_AWAKENED);
    return;
  }
  thread_block(THREAD_CONTINUE_NULL);
}

static void hostInterrupt(void *) {
  if (read32(gHost.hc, 0x20) & 1) {
    write32(gHost.hc, 0x20, 1);
    __asm__ volatile("dsb sy" ::: "memory");
  }
  __atomic_add_fetch(&gIrqCount, 1, __ATOMIC_RELAXED);
  uint32_t done = __atomic_load_n(&gOutstanding, __ATOMIC_ACQUIRE) & ~read32(gHost.hc, 0x58);
  while (done) {
    const unsigned entry = static_cast<unsigned>(__builtin_ctz(done));
    done &= done - 1;
    const int slot = gEntrySlot[entry];
    if (slot < 0) continue;
    __atomic_add_fetch(&gSlotGen[slot], 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&gIrqWakes, 1, __ATOMIC_RELAXED);
    thread_wakeup((event_t)(uintptr_t)&gSlotGen[slot]);
  }
}

static bool ufsAtosCheck(uintptr_t cb, uint64_t pa) {
  const uint64_t page = pa & ~0xfffULL;
  write32(cb, 0x800, static_cast<uint32_t>(page));
  write32(cb, 0x804, static_cast<uint32_t>(page >> 32));
  __asm__ volatile("dsb sy" ::: "memory");
  uint32_t spin = 0;
  while ((read32(cb, 0x8f0) & 1U) && ++spin < 100000U) {}
  if (spin >= 100000U) return false;
  const uint32_t parLo = read32(cb, 0x50), parHi = read32(cb, 0x54);
  if (parLo & 1U) return false;
  const uint64_t out = ((static_cast<uint64_t>(parHi) << 32) | parLo) & 0x0000fffffffff000ULL;
  return out == page;
}

static void ufsSmmuRollbackBypass(uintptr_t cb) {
  write32(cb, 0x0, 0);
  __asm__ volatile("dsb sy; isb" ::: "memory");
  const uint32_t fsr = read32(cb, 0x58);
  if (fsr & (1U << 30)) write32(cb, 0x8, 1U);
  if (fsr & kUfsSmmuFaults) write32(cb, 0x58, fsr);
  write32(cb, 0x618, 0);
  write32(cb, 0x7f0, 0);
  __asm__ volatile("dsb sy; isb" ::: "memory");
  for (unsigned spin = 0; spin < 100000U && (read32(cb, 0x7f4) & 1U); ++spin) {}
}

static bool enableUfsStage1Coherent() {
  if (!gHost.smmu || !gHost.cb) return false;
  const uint32_t idr0 = read32(gHost.smmu, 0x20), idr2 = read32(gHost.smmu, 0x28);
  uint32_t tcr2 = 0;
  if (!ufsSmmuSupports36BitStage1(idr0, idr2, &tcr2)) return false;
  IOBufferMemoryDescriptor *tbl = IOBufferMemoryDescriptor::inTaskWithOptions(
      kernel_task,
      IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPhysicallyContiguous) | IOOptionBits(kIOMemoryMapperNone),
      round_page(4096), PAGE_SIZE);
  if (!tbl) return false;
  uint64_t *l1 = static_cast<uint64_t *>(tbl->getBytesNoCopy());
  IOByteCount segLen = 0;
  const uint64_t tblPa = tbl->getPhysicalSegment(0, &segLen, kIOMemoryMapperNone);
  if (!l1 || !tblPa || (tblPa & 4095) || segLen < 4096 || tblPa >= (1ULL << 36)) {
    tbl->release();
    return false;
  }
  ufsSmmuFillIdentityL1(l1, tblPa);
  cacheCivac(l1, 4096);

  const uintptr_t cb = gHost.cb;
  write32(cb, 0x0, 0);
  __asm__ volatile("dsb sy; isb" ::: "memory");
  write32(cb, 0x20, static_cast<uint32_t>(tblPa));
  write32(cb, 0x24, static_cast<uint32_t>(tblPa >> 32));
  write32(cb, 0x10, tcr2);
  write32(cb, 0x30, kUfsSmmuTcr36);
  write32(cb, 0x38, kUfsSmmuMairWb);
  write32(cb, 0x618, 0);
  write32(cb, 0x7f0, 0);
  __asm__ volatile("dsb sy; isb" ::: "memory");
  bool tlbOk = false;
  for (unsigned spin = 0; spin < 100000U; ++spin) {
    if (!(read32(cb, 0x7f4) & 1U)) { tlbOk = true; break; }
  }
  const uint32_t fsrPre = read32(cb, 0x58);
  if (fsrPre & kUfsSmmuFaults) write32(cb, 0x58, fsrPre);
  if (!tlbOk || read32(cb, 0x20) != static_cast<uint32_t>(tblPa) || read32(cb, 0x30) != kUfsSmmuTcr36) {
    ufsSmmuRollbackBypass(cb);
    tbl->release();
    return false;
  }
  write32(cb, 0x0, kUfsSmmuSctlrOn);
  __asm__ volatile("dsb sy; isb" ::: "memory");
  bool ok = (read32(cb, 0x58) & kUfsSmmuFaults) == 0;
  if (ok && !(idr0 & (1U << 26))) {
    ok = ufsAtosCheck(cb, gHost.phys) && ((read32(cb, 0x58) & kUfsSmmuFaults) == 0);
  }
  if (!ok) {
    ufsSmmuRollbackBypass(cb);
    tbl->release();
    return false;
  }
  gUfsSmmuTable = tbl;
  return true;
}

static void probeUfsCoherence() {
  uint32_t wanted = 1;
  PE_parse_boot_argn("pong_ufs_coherent", &wanted, sizeof(wanted));
  if (!wanted) { gUfsCoherent = false; gUfsCoherentProbed = -2; return; }
  uint8_t *ref = static_cast<uint8_t *>(IOMallocData(4096));
  if (!ref || hostRead4k(0, 1, 1, ref) != kIOReturnSuccess) {
    if (ref) IOFreeData(ref, 4096);
    gUfsCoherentProbed = -1;
    return;
  }
  const char *why = nullptr;
  if (!hostStopQueue(&why)) { IOFreeData(ref, 4096); gUfsCoherentProbed = -3; return; }
  if (!enableUfsStage1Coherent()) {
    (void)hostStartQueue(&why);
    IOFreeData(ref, 4096);
    gUfsCoherentProbed = -3;
    return;
  }
  if (!hostStartQueue(&why)) {
    ufsSmmuRollbackBypass(gHost.cb);
    IOFreeData(ref, 4096);
    gUfsCoherentProbed = -3;
    return;
  }
  bool matched = true;
  uint8_t *data = gSlotGeom[0].data;
  for (unsigned round = 0; round < 3 && matched; ++round) {
    memset(data, 0xa5 ^ round, 4096);
    ufsCoherentRelease();
    gUfsProbing = true;
    const IOReturn st = hostRead4kSlot(gSlotGeom[0], 0, 1, 1);
    gUfsProbing = false;
    matched = (st == kIOReturnSuccess) && (memcmp(data, ref, 4096) == 0);
  }
  IOFreeData(ref, 4096);
  if (matched) {
    gUfsCoherent = true;
    gUfsCoherentProbed = 1;
  } else {
    gUfsCoherent = false;
    gUfsCoherentProbed = -4;
    if (hostStopQueue(&why)) {
      ufsSmmuRollbackBypass(gHost.cb);
      (void)hostStartQueue(&why);
    }
  }
}
#include "RootLayout.h"
#include "FactoryNv.h"
#include "Lun4Dsp.h"

#if PONG_MACOS_STORAGE
struct RootAuthentication {
  vm_offset_t allocation;
  vm_size_t allocationBytes;
  struct vr_view view;
  uint8_t manifestDigest[48];
};
static RootAuthentication gRootAuthentication[3];
static RootLayout gStoreLayout;
static uint64_t gStoreFirstBlock;
static uint64_t gStoreBlocks;
constexpr uint64_t kStoreLogReserveBlocks = 1024ULL * 1024 * 1024 / VR_BLOCK_BYTES;
constexpr uint64_t kStoreRootGuardBlocks = 4ULL * 1024 * 1024 / VR_BLOCK_BYTES;

static bool signedUuidMatches(const struct vr_view &view, const char *uuid) {
  static constexpr char hex[] = "0123456789ABCDEF";
  char value[37];
  unsigned offset = 0;
  for (unsigned i = 0; i < 16; ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10) value[offset++] = '-';
    value[offset++] = hex[view.volume_uuid[i] >> 4];
    value[offset++] = hex[view.volume_uuid[i] & 15];
  }
  value[offset] = 0;
  return uuid && !strcmp(value, uuid);
}

static bool authenticateRootWindow(const RootLayout &layout, const RootWindow &window,
                                   const char *uuid, RootAuthentication &result) {
  constexpr size_t headerBytes = VR_HEADER_BYTES + VR_SIGNATURE_BYTES;
  if ((window.size & (VR_BLOCK_BYTES - 1)) || !verified_root_policy_count ||
      verified_root_policy_count > 16) return false;
  const uint8_t *header = nullptr;
  for (uint64_t i = 0; i < verified_root_policy_count; ++i) {
    const NativeVerifiedBlockPolicy &policy = verified_root_policies[i];
    struct vr_view candidate = {};
    if (policy.manifestBytes != headerBytes ||
        vr_open_header(policy.manifest, headerBytes, verified_root_key, 1, &vr_xnu_crypto, &candidate) != VR_OK) {
      return false;
    }
    if (!signedUuidMatches(candidate, uuid)) continue;
    if (header || candidate.image_bytes != window.size ||
        bcmp(candidate.image_sha256, window.sha256, sizeof window.sha256)) return false;
    header = policy.manifest;
  }
  if (!header) return false;

  const uint64_t tableBytes = window.size / VR_BLOCK_BYTES * 32;
  char name[40];
  snprintf(name, sizeof name, "%s.vroot", window.name);
  const RootWindow *table = nullptr;
  for (uint32_t i = 0; i < layout.objects; ++i) {
    if (!strcmp(layout.object[i].name, name)) table = &layout.object[i];
  }
  if (!table || table->size != tableBytes || tableBytes > 128ULL * 1024 * 1024) return false;
  const size_t envelopeBytes = headerBytes + tableBytes;
  const vm_size_t allocationBytes = round_page(envelopeBytes);
  vm_offset_t allocation = 0;
  if (kmem_alloc(kernel_map, &allocation, allocationBytes,
      static_cast<kma_flags_t>(KMA_KOBJECT | KMA_DATA), VM_KERN_MEMORY_SECURITY) != KERN_SUCCESS) {
    return false;
  }
  auto *envelope = reinterpret_cast<uint8_t *>(allocation);
  memcpy(envelope, header, headerBytes);
  const uint64_t firstBlock = layout.userdataFirst + table->offset / VR_BLOCK_BYTES;
  bool complete = true;
  for (uint64_t done = 0; complete && done < tableBytes;) {
    const uint32_t bytes = static_cast<uint32_t>(MIN(uint64_t(kDataMax), tableBytes - done));
    const uint32_t blocks = (bytes + VR_BLOCK_BYTES - 1) / VR_BLOCK_BYTES;
    complete = hostRead4k(0, firstBlock + done / VR_BLOCK_BYTES, blocks, gScratch) == kIOReturnSuccess;
    if (complete) memcpy(envelope + headerBytes + done, gScratch, bytes);
    done += bytes;
  }
  struct vr_view view = {};
  if (!complete || mach_vm_protect(kernel_map, allocation, allocationBytes, TRUE, VM_PROT_READ) != KERN_SUCCESS ||
      vr_open(envelope, envelopeBytes, verified_root_key, 1, &vr_xnu_crypto, &view) != VR_OK) {
    kmem_free(kernel_map, allocation, allocationBytes);
    return false;
  }
  result.allocation = allocation;
  result.allocationBytes = allocationBytes;
  result.view = view;
  SHA384_CTX context;
  SHA384_Init(&context);
  SHA384_Update(&context, envelope, envelopeBytes);
  SHA384_Final(result.manifestDigest, &context);
  return true;
}

static void releaseUnpublishedRootPolicies() {
  for (auto &authentication : gRootAuthentication) {
    if (authentication.allocation)
      kmem_free(kernel_map, authentication.allocation, authentication.allocationBytes);
    authentication = {};
  }
}

static bool verifyRootRead(const RootDiskWindow &window, uint64_t physicalBlock,
                           uint32_t blocks, const uint8_t *data) {
  if (!window.verified || physicalBlock < window.baseByte / VR_BLOCK_BYTES) return false;
  const uint64_t first = physicalBlock - window.baseByte / VR_BLOCK_BYTES;
  for (uint32_t i = 0; i < blocks; ++i) {
    if (vr_verify_block(window.verified, first + i, data + i * VR_BLOCK_BYTES,
                        VR_BLOCK_BYTES, &vr_xnu_crypto) != VR_OK) return false;
  }
  return true;
}
#endif

static bool transportFailure(const char *why) {
  gHost.ready = false;
  // No panic, reset, retry or DMA release after a timeout. The controller
  // may still own the allocation. Preserve evidence and let BSD continue.
  char text[2400];
  formatUfsRootDiagnostics(text, sizeof(text), gRootDiagnostic, why, "PONG_UFS TRANSPORT");
  IOLog("%s\nPONG_UFS: no media published; continue boot\n", text);
  PongProbeRecord(4, "ufs-transport", PongProbeFail, why, gRootDiagnostic.result);
  snprintf(text, sizeof(text), "stage=%s op=%x ocs=%x scsi=%x protocol=%u", gRootDiagnostic.stage,
           gRootDiagnostic.opcode, gRootDiagnostic.ocs, gRootDiagnostic.scsi, gRootDiagnostic.protocol);
  PongProbeRecord(5, "ufs-command", PongProbeFail, text, gRootDiagnostic.dma);
  snprintf(text, sizeof(text), "hcs=%x db=%x is=%x fsr=%x syn=%x", gRootDiagnostic.hcs,
           gRootDiagnostic.doorbell, gRootDiagnostic.interrupt, gRootDiagnostic.fsr, gRootDiagnostic.fsyn);
  PongProbeRecord(6, "ufs-hardware", PongProbeFail, text, gRootDiagnostic.far);
  return false;
}

static void hostConfigureWriteBooster() {
  uint32_t wbWanted = 1;
  PE_parse_boot_argn("pong_ufs_wb", &wbWanted, sizeof(wbWanted));
  uint64_t report[12] = {};
  ufsWbConfigure(
    report,
    wbWanted != 0U,
    [](uint8_t *dst, uint32_t cap, uint32_t *outLen) -> int {
      return hostQueryReadDesc(0x00, 0, dst, cap, outLen);
    },
    [](uint8_t idn, uint32_t *val) -> int {
      return hostQueryRead(0x03, idn, val);
    },
    [](uint8_t idn, uint32_t *val) -> int {
      return hostQueryRead(0x05, idn, val);
    },
    [](uint8_t idn) -> int {
      return hostQuerySetWbFlagSafe(idn);
    });
  IOLog("PONG_UFS WB: state=%llu feat=%#llx type=%llu units=%llu life=%llu avail=%llu cur=%llu preserve=%llu flags=%#llx->%#llx set=%llu err=%#llx\n",
        report[0], report[1], report[2], report[3], report[4], report[5],
        report[10], report[11], report[6], report[7], report[8], report[9]);
}

static bool hostBringUp() {
  uint32_t requestWrites = 0;
  gHost.writable = PE_parse_boot_argn("pong_ufs_readwrite", &requestWrites, sizeof(requestWrites)) &&
      requestWrites == 1;
  IOLog("PONG_UFS: storage write path %s by pong_ufs_readwrite boot-arg\n",
        gHost.writable ? "enabled" : "disabled");
  gRootDiagnostic.stage = "controller map";
  gHost.hc = mapPhys(0x01d84000, 0x3000, gHost.hcMap);
  if (!gHost.hc) return transportFailure("controller map");
  gRootDiagnostic.cap = read32(gHost.hc, 0);
  gRootDiagnostic.version = read32(gHost.hc, 8);
  recordTransport(kIOReturnNotReady, 15);
  gRootDiagnostic.stage = "DMA allocation";
  unsigned allocSlots = kSlots;
  uint32_t allocBytes = kDmaBytes;
  gHost.dma = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
    IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPhysicallyContiguous) | IOOptionBits(kIOMemoryMapperNone), allocBytes, 4096);
  if (!gHost.dma) {
    allocSlots = 1;
    allocBytes = kDmaBytesOneSlot;
    gHost.dma = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
      IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPhysicallyContiguous) | IOOptionBits(kIOMemoryMapperNone), allocBytes, 4096);
  }
  gHost.lock = IOLockAlloc();
  if (!gHost.dma || !gHost.lock) return transportFailure("DMA allocation");
  gHost.virt = static_cast<uint8_t *>(gHost.dma->getBytesNoCopy());
  IOByteCount contiguous = 0;
  gHost.phys = gHost.dma->getPhysicalSegment(0, &contiguous, kIOMemoryMapperNone);
  gRootDiagnostic.dma = gHost.phys; gRootDiagnostic.contiguous = contiguous;
  if (!gHost.virt || !gHost.phys || (gHost.phys & 4095) || contiguous < allocBytes ||
      (!(gRootDiagnostic.cap & 0x01000000) && gHost.phys + allocBytes > 0x100000000ULL))
    return transportFailure("DMA address/contiguity");
  bzero(gHost.virt, allocBytes); cacheCivac(gHost.virt, allocBytes);
  hostSlotGeometryRegionA(allocSlots);
  gRootDiagnostic.stage = "quiesce firmware queue";
  const char *why = nullptr;
  if (!hostStopQueue(&why)) return transportFailure(why);
  {
  // Select and publish a bank atomically against every optional Apps-SMMU
  // consumer. A private UFS queue lock does not protect this global table.
  struct Lease {
    bool held = false;
    ~Lease() { if (held) pong_smmu_lease_unlock(); }
  } lease;
  if (pong_smmu_lease_lock && pong_smmu_lease_unlock) {
    lease.held = pong_smmu_lease_lock();
    if (!lease.held) return transportFailure("Apps SMMU lease unavailable");
  }
  gRootDiagnostic.stage = "SMMU plan";
  gHost.smmu = mapPhys(0x15000000, 0x100000, gHost.smmuMap);
  if (!gHost.smmu) return transportFailure("SMMU map");
  auto read = [](unsigned offset) { return read32(gHost.smmu, offset); };
  // Keep top bank (banks-1, bank 74) untouched as the shared SM8475 bypass bank for QUP2/Bluetooth/Audio/USB.
  // Pick a dedicated lower bank for UFS so Stage-1 WB-IS never breaks bypass consumers.
  UfsSmmuPlan plan = planUfsSmmuBank(0xe0, gHost.phys, allocBytes, read, 78, 120, 2);
  for (unsigned attempt = 3; plan.error && attempt < 12; ++attempt) {
    UfsSmmuPlan cand = planUfsSmmuBank(0xe0, gHost.phys, allocBytes, read, 78, 120, attempt);
    if (!cand.error) { plan = cand; break; }
  }
  gRootDiagnostic.smmuId1 = read(0x24); gRootDiagnostic.smmuId2 = read(0x28);
  gRootDiagnostic.smmuSlot = plan.slot; gRootDiagnostic.smr = plan.smr; gRootDiagnostic.s2cr = plan.s2cr;
  unsigned rawBanks = gRootDiagnostic.smmuId1 & 255, rawGroups = read(0x20) & 255;
  IOLog("PONG_UFS: SMMU id0=%08x id1=%08x id2=%08x HW banks=%u groups=%u effective banks=%u groups=%u\n",
        read(0x20), gRootDiagnostic.smmuId1, gRootDiagnostic.smmuId2, rawBanks, rawGroups,
        rawBanks < 78 ? rawBanks : 78, rawGroups < 120 ? rawGroups : 120);
  if (plan.error) return transportFailure(plan.error);
  IOLog("PONG_UFS: SID e0 slot=%u firmware-bank=%u target-bank=%u action=%s\n",
        plan.slot, plan.previousBank, plan.bank,
        plan.migrate ? "migrate exact firmware mapping" : plan.reuse ? "reuse bypass" : "install exact mapping");
  gHost.cb = gHost.smmu + (plan.pages + plan.bank) * 4096;
  gRootDiagnostic.stage = "SMMU stream configuration";
  why = configureUfsSmmu(plan, 0xe0, read, [](unsigned offset, uint32_t value) { write32(gHost.smmu, offset, value); });
  gRootDiagnostic.smr = read(0x800 + 4 * plan.slot); gRootDiagnostic.s2cr = read(0xc00 + 4 * plan.slot);
  gRootDiagnostic.cbar = read(0x1000 + 4 * plan.bank); gRootDiagnostic.cba2r = read(0x1800 + 4 * plan.bank);
  gRootDiagnostic.sctlr = read32(gHost.cb, 0);
  if (why) return transportFailure(why);
  IOLog("PONG_UFS: exact SID e0 context ready bank=%u VA64=1; real register readback complete\n", plan.bank);
  } // Release before queue commands or storage readiness notifications.
  gRootDiagnostic.stage = "request list start";
  if (!hostStartQueue(&why)) return transportFailure(why);
  gRootDiagnostic.stage = "NOP OUT";
  if (hostNop() != kIOReturnSuccess) return transportFailure("NOP OUT");
  uint32_t power = 0, scsi = 0;
  gRootDiagnostic.stage = "power mode query";
  if (hostQueryRead(3, 2, &power) != kIOReturnSuccess) return transportFailure("power mode query");
  gRootDiagnostic.power = power;
  if ((power & 0xff) != 0x11) {
    gRootDiagnostic.stage = "wake device";
    uint8_t ssu[6] = {0x1b, 0, 0, 0, 0x10, 0};
    if (hostScsi(0xd0, ssu, 6, false, 0, 500000, &scsi) != kIOReturnSuccess) return transportFailure("START STOP UNIT");
    IOSleep(50);
  }
  gRootDiagnostic.stage = "LUN 0 ready";
  for (unsigned attempt = 0; attempt < 20 && !gHost.poisoned; ++attempt) {
    uint8_t tur[6] = {};
    if (hostScsi(0, tur, 6, false, 0, 200000, &scsi) == kIOReturnSuccess) { gHost.ready = true; break; }
    IOSleep(10);
  }
  if (!gHost.ready) return transportFailure("LUN 0 not ready");
  gRootDiagnostic.stage = "READ CAPACITY";
  uint8_t capacity[10] = {0x25};
  if (hostScsi(0, capacity, 10, true, 8, 200000, &scsi) != kIOReturnSuccess) return transportFailure("READ CAPACITY");
  uint32_t last = loadBe32(gHost.virt + kDataOffset), blockSize = loadBe32(gHost.virt + kDataOffset + 4);
  if (!last || last == 0xffffffff || blockSize != 4096) return transportFailure("unsupported LUN geometry");
  gHost.blocks = uint64_t(last) + 1;
  IOLog("PONG_UFS: transport ready LUN=0 block=4096 blocks=%llu; WRITE(10) FUA=%s; writes stay inside declared SHNGROOT windows\n",
        gHost.blocks, gHost.writable ? "enabled" : "disabled");
  hostConfigureWriteBooster();
  PE_parse_boot_argn("pong_ufs_fua", &gPongUfsFua, sizeof(gPongUfsFua));
  PE_parse_boot_argn("pong_ufs_wait", &gWaitMode, sizeof(gWaitMode));
  PE_parse_boot_argn("pong_ufs_spin", &gSpinUs, sizeof(gSpinUs));
  probeUfsCoherence();
  uint32_t irqWanted = 1;
  PE_parse_boot_argn("pong_ufs_irq", &irqWanted, sizeof(irqWanted));
  if (irqWanted && armcpu_spi_attach && armcpu_spi_attach(kUfsIrq, false, hostInterrupt, nullptr, nullptr, nullptr) == kIOReturnSuccess) {
    hostWrite(0x20, 1);
    hostWrite(0x24, 1);
    gIrqMode = true;
  }
  IOLog("PONG_UFS OPT: bank=%u slots=%u dataMax=%u coherent=%d(probe=%d) irq=%u wait=%u spin=%uus fua=%u\n", gRootDiagnostic.s2cr & 255U,
        gSlotCount, kDataMax, gUfsCoherent ? 1 : 0, gUfsCoherentProbed,
        gIrqMode ? 1 : 0, gWaitMode, gSpinUs, gPongUfsFua);
  __atomic_store_n(&gWifiUfsReady,1,__ATOMIC_RELEASE);
  return true;
}
}

class PongUfsBlock : public IOBlockStorageDevice {
  OSDeclareDefaultStructors(PongUfsBlock)
  uint8_t *bounce = nullptr;
  IOLock *mutex = nullptr;
  bool online = false;
  RootDiskWindow window = {};
public:
  bool init(OSDictionary *properties, const RootDiskWindow &selected);
  bool start(IOService *provider) override;
  void free() override;
#if PONG_MACOS_STORAGE
  bool authenticatesVolume(const char *uuid, uint8_t *digest) const;
#endif
  IOReturn doEjectMedia() override { return kIOReturnUnsupported; }
  IOReturn doFormatMedia(UInt64) override { return kIOReturnNotWritable; }
  UInt32 doGetFormatCapacities(UInt64 *, UInt32) const override { return 0; }
  char *getVendorString() override { return const_cast<char *>("Pong"); }
  char *getProductString() override { return const_cast<char *>(window.product); }
  char *getRevisionString() override { return const_cast<char *>("1"); }
  char *getAdditionalDeviceInfoString() override { return const_cast<char *>(window.name); }
  IOReturn reportBlockSize(UInt64 *v) override { *v = kRootLogicalBlock; return kIOReturnSuccess; }
  IOReturn reportMaxValidBlock(UInt64 *v) override { *v = window.size / kRootLogicalBlock - 1; return kIOReturnSuccess; }
  IOReturn reportEjectability(bool *v) override { *v = false; return kIOReturnSuccess; }
  IOReturn reportRemovability(bool *v) override { *v = false; return kIOReturnSuccess; }
  IOReturn reportWriteProtection(bool *v) override {
    *v = !rootWindowWritable(window);
    return kIOReturnSuccess;
  }
  IOReturn reportMediaState(bool *v, bool *changed) override { *v = online && gHost.ready; if (changed) *changed = false; return kIOReturnSuccess; }
  IOReturn doSynchronizeCache() override { return hostSyncCache(); }
  IOReturn doSynchronize(UInt64, UInt64, IOOptionBits) override { return doSynchronizeCache(); }
  IOReturn getWriteCacheState(bool *v) override { *v = false; return kIOReturnSuccess; }
  IOReturn setWriteCacheState(bool) override { return kIOReturnNotWritable; }
  IOReturn doAsyncReadWrite(IOMemoryDescriptor *, UInt64, UInt64, IOStorageAttributes *, IOStorageCompletion *) override;
};
OSDefineMetaClassAndStructors(PongUfsBlock, IOBlockStorageDevice)

#if PONG_MACOS_STORAGE
bool PongUfsBlock::authenticatesVolume(const char *uuid, uint8_t *digest) const {
  if (!online || !window.verified || !window.manifestDigest || !signedUuidMatches(*window.verified, uuid))
    return false;
  if (digest) memcpy(digest, window.manifestDigest, 48);
  return true;
}

extern "C" int native_ufs_block_authenticates(IOService *provider, const char *uuid, uint8_t *digest) {
  auto *block = OSDynamicCast(PongUfsBlock, provider);
  return block ? block->authenticatesVolume(uuid, digest) : -1;
}
#endif

// If an expected APFS volume is absent, list only IOMedia objects beneath the
// selected UFS window. This keeps the failure report specific to the
// SystemOS image and reveals whether the UUID, the volume, or its ancestry is
// the mismatch.
static unsigned native_pong_log_ufs_window_media(const char *windowKey) {
  OSDictionary *matching = IOService::serviceMatching("IOMedia");
  OSIterator *iterator = matching ? IOService::getMatchingServices(matching) : nullptr;
  OSSafeReleaseNULL(matching);
  if (!iterator) {
    IOLog("PONG APFS: window media enumeration unavailable window=%s\n", windowKey);
    return 0;
  }

  unsigned candidates = 0;
  while (OSObject *object = iterator->getNextObject()) {
    IOService *media = OSDynamicCast(IOService, object);
    if (!media) continue;

    bool targetWindow = false;
    bool readOnlyWindow = false;
    bool writableWindow = false;
    unsigned depth = 0;
    for (IOService *provider = media; provider && depth < 64;
         provider = provider->getProvider(), ++depth) {
      PongUfsBlock *block = OSDynamicCast(PongUfsBlock, provider);
      if (!block) continue;
      targetWindow = block->getProperty(windowKey) == kOSBooleanTrue;
      readOnlyWindow = block->getProperty("PongReadOnly") == kOSBooleanTrue;
      writableWindow = block->getProperty("PongWritable") == kOSBooleanTrue;
      break;
    }
    if (!targetWindow) continue;

    ++candidates;
    OSString *uuid = OSDynamicCast(OSString, media->getProperty("UUID"));
    OSString *name = OSDynamicCast(OSString, media->getProperty(kIOBSDNameKey));
    IOLog("PONG APFS: window media uuid=%s bsd=%s readonly=%d writable=%d depth=%u\n",
          uuid ? uuid->getCStringNoCopy() : "?",
          name ? name->getCStringNoCopy() : "?", readOnlyWindow, writableWindow, depth);
  }
  iterator->release();
  IOLog("PONG APFS: window media count=%u window=%s\n", candidates, windowKey);
  return candidates;
}

// Development APFS handoff: resolve a unique APFS IOMedia by its observed
// volume UUID and prove that it descends from the matching SHNGROOT UFS window.
// This is device ancestry, not cryptographic image authentication.
extern "C" int native_pong_ufs_volume_device(const char *uuid, int kind,
                                               dev_t *device, char *path, size_t pathSize) {
  static constexpr const char *names[] = {"OS", "SystemOS", "Data", "App"};
  static constexpr const char *keys[] = {"PongRootWindow", "PongSystemOSWindow", "PongDataWindow", "PongAppWindow"};
  if (!uuid || strlen(uuid) != 36 || !device || !path || pathSize < 8 ||
      kind < 0 || static_cast<unsigned>(kind) >= sizeof(names) / sizeof(names[0])) return 0;
  const char *windowName = names[kind];
  const char *windowKey = keys[kind];
  *device = NODEV;
  path[0] = 0;

  OSDictionary *matching = IOService::serviceMatching("IOMedia");
  OSDictionary *properties = OSDictionary::withCapacity(1);
  OSString *wanted = OSString::withCString(uuid);
  if (!matching || !properties || !wanted) {
    OSSafeReleaseNULL(wanted);
    OSSafeReleaseNULL(properties);
    OSSafeReleaseNULL(matching);
    return 0;
  }
  bool ready = properties->setObject("UUID", wanted) &&
      matching->setObject("IOPropertyMatch", properties);
  wanted->release();
  properties->release();
  OSIterator *iterator = nullptr;
  if (ready && kind) {
    IOLog("PONG APFS: wait for %s UUID %.36s, timeout=5s\n", windowName,uuid);
    auto published = IOService::waitForMatchingService(matching, 5ULL * 1000000000ULL);
    if (published) {
      IOLog("PONG APFS: %s UUID appeared; rechecking IOMedia\n",windowName);
      iterator = IOService::getMatchingServices(matching);
    } else {
      IOLog("PONG APFS: %s UUID wait timed out\n",windowName);
    }
  } else if (ready) {
    iterator = IOService::getMatchingServices(matching);
  }
  matching->release();
  if (!iterator) {
    IOLog("PONG APFS: UUID lookup unavailable uuid=%.36s window=%s\n", uuid,
          windowName);
    if (kind) native_pong_log_ufs_window_media(windowKey);
    return 0;
  }

  unsigned matches = 0;
  bool accepted = false;
  dev_t selected = NODEV;
  IOService *rootIdentity = nullptr;
  char selectedPath[64] = {};
  while (OSObject *object = iterator->getNextObject()) {
    IOService *media = OSDynamicCast(IOService, object);
    if (!media) continue;
    ++matches;
    if (matches != 1) { accepted = false; break; }
    OSString *identity = OSDynamicCast(OSString, media->getProperty("UUID"));
    OSString *name = OSDynamicCast(OSString, media->getProperty(kIOBSDNameKey));
    OSNumber *major = OSDynamicCast(OSNumber, media->getProperty(kIOBSDMajorKey));
    OSNumber *minor = OSDynamicCast(OSNumber, media->getProperty(kIOBSDMinorKey));
    if (!identity || strcmp(identity->getCStringNoCopy(), uuid) || !name || !major || !minor ||
        !name->getLength() || name->getLength() >= sizeof(selectedPath) - 6 ||
        name->getLength() >= pathSize - 6 || major->unsigned64BitValue() > 255 ||
        minor->unsigned64BitValue() > 0xffffff) {
      IOLog("PONG APFS: UUID candidate malformed uuid=%.36s identity=%d bsd=%d major=%d minor=%d\n",
            uuid, identity != nullptr, name != nullptr, major != nullptr, minor != nullptr);
      continue;
    }

    bool validWindow = false;
    bool foundUfsWindow = false;
    unsigned depth = 0;
    for (IOService *provider = media; provider && depth < 64;
         provider = provider->getProvider(), ++depth) {
      PongUfsBlock *block = OSDynamicCast(PongUfsBlock, provider);
      if (!block) continue;
      foundUfsWindow = true;
      validWindow = block->getProperty(windowKey) == kOSBooleanTrue &&
          block->getProperty("PongUfsWindow") == kOSBooleanTrue;
      if(kind==2) {
        validWindow=validWindow && block->getProperty("PongWritable")==kOSBooleanTrue &&
            media->getProperty(kIOMediaWritableKey)==kOSBooleanTrue;
      }
      break;
    }
    if (!validWindow) {
      IOLog("PONG APFS: UUID candidate rejected uuid=%.36s bsd=%s ufs-window=%d depth=%u window=%s\n",
            uuid, name->getCStringNoCopy(), foundUfsWindow, depth,
            windowName);
      continue;
    }

    selected = static_cast<dev_t>(makedev(major->unsigned32BitValue(), minor->unsigned32BitValue()));
    snprintf(selectedPath, sizeof(selectedPath), "/dev/%s", name->getCStringNoCopy());
    accepted = true;
    if (!kind) {media->retain();rootIdentity=media;}
  }
  iterator->release();
  if (!accepted || matches != 1) {
    IOLog("PONG APFS: UUID lookup miss wanted=%.36s matches=%u accepted=%d window=%s\n",
          uuid, matches, accepted, windowName);
    if (kind) native_pong_log_ufs_window_media(windowKey);
    OSSafeReleaseNULL(rootIdentity);
    return 0;
  }
  if (rootIdentity) {
    // A partition client needs the actual root IOMedia, not a placeholder
    // platform service. UUID, BSD identity, unique match and UFS OS ancestry
    // have all been checked before publishing the standard root marker.
    rootIdentity->setProperty("EmbeddedDeviceTypeRoot", true);
    IOLog("PONG APFS: root media identity published on %s\n", selectedPath);
    rootIdentity->release();
  }
  *device = selected;
  strlcpy(path, selectedPath, pathSize);
  IOLog("PONG APFS: UUID %.36s bound to %s UFS window %s\n", uuid,
        windowName, selectedPath);
  return 1;
}

extern "C" int native_pong_ufs_data_volume_device(const char *uuid,dev_t *device,
    char *path,size_t pathSize,uint64_t *bytes) {
  if(!bytes)return 0;
  *bytes=0;
  if(!native_pong_ufs_volume_device(uuid,2,device,path,pathSize))return 0;
  for(unsigned i=0;i<gRootWindowCount;++i)if(!strcmp(gRootWindows[i].name,"Data")) {
    *bytes=gRootWindows[i].size;return 1;
  }
  return 0;
}

bool PongUfsBlock::init(OSDictionary *properties, const RootDiskWindow &selected) {
  if (!selected.name || !selected.product || !selected.signature || !selected.size ||
      (selected.baseByte & 4095) || (selected.size & 511) ||
      !IOBlockStorageDevice::init(properties)) return false;
  window = selected;
  return true;
}
bool PongUfsBlock::start(IOService *provider) {
  bounce = static_cast<uint8_t *>(IOMalloc(kDataMax)); mutex = IOLockAlloc();
  if (!bounce || !mutex || !gHost.ready || !window.size || !IOBlockStorageDevice::start(provider)) return false;
  gRootDiagnostic.stage = "first root read";
  if (hostRead4k(0, window.baseByte / 4096, 1, bounce) != kIOReturnSuccess)
    return transportFailure("first root read");
#if PONG_MACOS_STORAGE
  if (!verifyRootRead(window, window.baseByte / VR_BLOCK_BYTES, 1, bounce))
    return transportFailure("first root block authentication failed");
  OSSharedPtr<OSDictionary> protocol(OSDictionary::withCapacity(2), OSNoRetain);
  OSSharedPtr<OSString> location(OSString::withCString(kIOPropertyInternalKey), OSNoRetain);
  OSSharedPtr<OSString> interconnect(OSString::withCString(kIOPropertyPhysicalInterconnectTypeVirtual), OSNoRetain);
  if (!protocol || !location || !interconnect ||
      !protocol->setObject(kIOPropertyPhysicalInterconnectLocationKey, location.get()) ||
      !protocol->setObject(kIOPropertyPhysicalInterconnectTypeKey, interconnect.get()) ||
      !setProperty(kIOPropertyProtocolCharacteristicsKey, protocol.get())) return false;
#endif
  // The actual 22G100 OS is raw APFS, while its prepared SystemOS and the
  // persistent Data are GPT disks. Older SystemOS used raw APFS. Recognize
  // the real format independently for every declared window; the old
  // per-window signature default must not reject a valid new SystemOS.
  const bool gpt = !memcmp(bounce + 512, "EFI PART", 8);
  const uint64_t apfsBlocks = OSReadLittleInt64(bounce, 40);
  const bool rawApfs = !memcmp(bounce + 32, "NXSB", 4) &&
    OSReadLittleInt32(bounce, 36) == 4096 && apfsBlocks &&
    apfsBlocks <= window.size / 4096;
  if (!gpt && !rawApfs) {
    // Invalid filesystem contents belong to this window, not to the shared
    // UFS controller. Do not invalidate already published OS/SystemOS disks.
    IOLog("PONG_UFS: %s window has no supported filesystem header base=%llx bytes=%llx; media not published\n",
          window.name, window.baseByte, window.size);
    char detail[96];
    snprintf(detail, sizeof(detail), "%s filesystem header invalid", window.name);
    PongProbeRecord(4, "ufs-transport", PongProbeFail, detail, window.baseByte);
    return false;
  }
  gRootDiagnostic.first = kPongUserdataFirst4k;
  gRootDiagnostic.last = kPongUserdataLast4k;
  gRootDiagnostic.windowBytes = window.size;
  const bool writableWindow = rootWindowWritable(window);
  IOLog("PONG_UFS: SHNGROOT %s first read complete signature=1 base=%llx bytes=%llx; publish 512-byte %s disk\n",
        window.name, window.baseByte, window.size, writableWindow ? "read-write" : "read-only");
  setProperty("PongReadOnly", !writableWindow);
  setProperty("PongWritable", writableWindow);
  setProperty("PongUfsWindow", true);
  setProperty("PongRootWindow", !strcmp(window.name, "OS"));
  setProperty("PongSystemOSWindow", !strcmp(window.name, "SystemOS"));
  setProperty("PongAppWindow", !strcmp(window.name, "App"));
  setProperty("PongDataWindow", !strcmp(window.name, "Data"));
  setProperty("PongWindowBytes", window.size, 64);
  setProperty("Physical Interconnect", "UFS");
  online = true; registerService();
  char detail[96];
  snprintf(detail, sizeof(detail), "SHNGROOT %s disk published", window.name);
  PongProbeRecord(4, "ufs-transport", PongProbePass, detail, window.size);
  return true;
}
void PongUfsBlock::free() {
  if (bounce) IOFree(bounce, kDataMax);
  if (mutex) IOLockFree(mutex);
  IOBlockStorageDevice::free();
}
IOReturn PongUfsBlock::doAsyncReadWrite(IOMemoryDescriptor *buffer, UInt64 block, UInt64 count,
                                      IOStorageAttributes *, IOStorageCompletion *completion) {
  const uint64_t rootBlocks = window.size / kRootLogicalBlock;
  const bool write = buffer && buffer->getDirection() == kIODirectionOut;
  if (!buffer || !completion || !completion->action || !count || block >= rootBlocks ||
      count > rootBlocks - block || count > UINT64_MAX / kRootLogicalBlock ||
      buffer->getLength() < count * kRootLogicalBlock ||
      (buffer->getDirection() != kIODirectionIn && !write))
    return kIOReturnBadArgument;
  if (write && !rootWindowWritable(window))
    return kIOReturnNotWritable;
  if (!online || !gHost.ready) return kIOReturnNotReady;
  uint64_t done = 0, bytes = count * kRootLogicalBlock;
  IOReturn result = kIOReturnSuccess;
  const bool lockWindow = write || (((window.baseByte + block * kRootLogicalBlock) | bytes) & 4095);
  if (lockWindow) IOLockLock(mutex);
  while (done < bytes) {
    const uint64_t absolute = window.baseByte + block * kRootLogicalBlock + done;
    const uint32_t inside = static_cast<uint32_t>(absolute & 4095);
    uint64_t wanted = bytes - done;
    if (wanted > kDataMax - inside) wanted = kDataMax - inside;
    uint32_t physicalBlocks = static_cast<uint32_t>((inside + wanted + 4095) / 4096);
    uint64_t available = uint64_t(physicalBlocks) * 4096 - inside;
    uint64_t take = wanted < available ? wanted : available;
    const bool partial = inside != 0 || take != uint64_t(physicalBlocks) * 4096;
    if (write) {
      uint64_t writeStart = absolute & ~UINT64_C(4095);
      uint64_t writeEnd = writeStart + uint64_t(physicalBlocks) * 4096;
      uint64_t windowEnd = window.baseByte + window.size;
      if (writeStart < window.baseByte || writeEnd < writeStart || writeEnd > windowEnd) {
        result = kIOReturnNotWritable;
        break;
      }
    }
    const unsigned s = acquireSlot();
    if (s >= gSlotCount) { result = kIOReturnNotReady; break; }
    const UfsSlot &slot = gSlotGeom[s];
    if (!write || partial) {
      result = hostRead4kSlot(slot, 0, absolute / 4096, physicalBlocks);
    }
#if PONG_MACOS_STORAGE
    if (result == kIOReturnSuccess && !verifyRootRead(window, absolute / VR_BLOCK_BYTES, physicalBlocks, slot.data))
      result = kIOReturnIOError;
#endif
    if (result == kIOReturnSuccess) {
      const uint64_t copied = write ? buffer->readBytes(done, slot.data + inside, take) :
                                      buffer->writeBytes(done, slot.data + inside, take);
      if (copied != take) result = kIOReturnUnderrun;
      else if (write) {
        result = hostWrite4kSlot(slot, 0, absolute / 4096, physicalBlocks, gPongUfsFua != 0);
      }
    }
    releaseSlot(s);
    if (result != kIOReturnSuccess) break;
    done += take;
  }
  if (lockWindow) IOLockUnlock(mutex);
  if (result != kIOReturnSuccess && result != kIOReturnNotWritable)
    transportFailure(write ? "block write failed" : "block read failed");
  completion->action(completion->target, completion->parameter, result, done);
  return kIOReturnSuccess;
}
// Match Sheng's owner-retained, ordered native media publication. Cache
// and Data media must exist before the original root handoff consumes them.
// A started device remains owned even if later matching fails: its clients
// may already have I/O in flight. No root-bound callback publishes another
// container while native filesystem matching is still in progress.
static PongUfsBlock *gPublishedWindows[3];
static bool windowVolumeReady(const char *uuid,PongUfsBlock *window) {
  OSDictionary *match=IOService::serviceMatching("IOMedia");
  OSDictionary *properties=OSDictionary::withCapacity(1);
  OSString *identity=OSString::withCString(uuid);bool found=false;
  if(match&&properties&&identity&&properties->setObject("UUID",identity)&&
     match->setObject("IOPropertyMatch",properties)) {
    OSIterator *iterator=IOService::getMatchingServices(match);
    if(iterator) {
      for(unsigned count=0;count<64&&!found;count++) {
        auto *entry=OSDynamicCast(IORegistryEntry,iterator->getNextObject());
        if(!entry)break;
        auto *parents=IORegistryIterator::iterateOver(entry,gIOServicePlane,
            kIORegistryIterateRecursively|kIORegistryIterateParents);
        if(parents) {
          for(unsigned depth=0;depth<256&&parents->isValid();depth++) {
            auto *parent=parents->getNextObject();if(!parent)break;
            if(parent==window){found=parents->isValid();break;}
          }
          parents->release();
        }
      }
      iterator->release();
    }
  }
  OSSafeReleaseNULL(identity);OSSafeReleaseNULL(properties);OSSafeReleaseNULL(match);
  return found;
}
static void publishRootThread(void *context,wait_result_t) {
  auto *provider=static_cast<IOService *>(context);
  if(OSDictionary *bsdMatch=IOService::serviceMatching(gIOResourcesKey)) {
    bsdMatch->setObject(gIOResourceMatchedKey,gIOBSDKey);
    IOService *bsdReady=IOService::waitForMatchingService(bsdMatch,30ULL*kSecondScale);
    IOLog("PONG_UFS: IOBSD resource match %s\n",bsdReady?"ready":"timed out");
    OSSafeReleaseNULL(bsdReady);
    bsdMatch->release();
  }
  const struct {
    const char *name;
    const char *uuid;
    const char *registryKey;
  } publication[] = {
    {"SystemOS", PONG_UFS_SYSTEMOS_UUID, "PongSystemOSWindow"},
#if PONG_MACOS_STORAGE
    {"App", PONG_UFS_APP_UUID, "PongAppWindow"},
#elif XNU_PONG_UFS_DATA
    {"Data", PONG_UFS_DATA_UUID, "PongDataWindow"},
#endif
    {"OS", PONG_UFS_OS_UUID, "PongRootWindow"},
  };
  static_assert(sizeof(publication) / sizeof(publication[0]) <=
                sizeof(gPublishedWindows) / sizeof(gPublishedWindows[0]));
  bool complete=true;
  for(unsigned position=0;position<sizeof(publication)/sizeof(publication[0])&&complete;position++) {
    const auto &window = publication[position];
    bool selected=false;
    for(unsigned index=0;index<gRootWindowCount;index++) {
      if(strcmp(gRootWindows[index].name,window.name))continue;
      selected=true;
      auto *block=OSTypeAlloc(PongUfsBlock);
      if(!block||!block->init(nullptr,gRootWindows[index])||!block->attach(provider)) {
        OSSafeReleaseNULL(block);complete=false;break;
      }
      if(!block->start(provider)) {
        block->detach(provider);block->release();complete=false;break;
      }
      gPublishedWindows[position]=block; // boot-lifetime controller ownership
      gRootDiagnostic.published++;gRootDiagnostic.publicationWindow=index;
      IOLog("PONG_UFS: physical %s published; wait for its real volume\n",window.name);
      bool ready=false;
      for(unsigned tick=0;tick<=300;tick++) {
        ready=windowVolumeReady(window.uuid,block);
        if(ready||tick==300)break;
        IOSleep(100);
      }
      IOLog("PONG_UFS: %s native UUID/ancestry %s\n",window.name,ready?"ready":"unavailable");
      if(!ready) {
        native_pong_log_ufs_window_media(window.registryKey);
        complete=false;
      }
      break;
    }
    if(!selected)complete=false;
  }
  if(!complete)PongProbeRecord(4,"ufs-publication",PongProbeFail,"ordered native volume publication",gRootDiagnostic.publicationWindow);
  provider->release();thread_terminate(current_thread());
}

extern "C" bool pong_ufs_transport_start(IOService *provider) {
  if (gTransportAttempted) {
    IOLog("PONG_UFS: transport attempt already completed; skip duplicate match\n");
    return false;
  }
  gTransportAttempted = true;
  // A built-in transport has no separate kext dependency record. Explicitly
  // start the genuine family and its personalities before using its classes.
#if !PONG_MACOS_STORAGE
  OSReturn loaded = OSKextLoadKextWithIdentifier("com.apple.iokit.IOStorageFamily");
  if (loaded != kOSReturnSuccess) {
    gRootDiagnostic.result = static_cast<uint32_t>(loaded);
    return transportFailure("IOStorageFamily load/start failed");
  }
  loaded = OSKextLoadKextWithIdentifier("com.apple.filesystems.apfs");
  if (loaded != kOSReturnSuccess) {
    gRootDiagnostic.result = static_cast<uint32_t>(loaded);
    return transportFailure("APFS load/start failed");
  }
#endif
  // Original prelinked storage metadata must be initialized before allocation.
  OSSharedPtr<const OSSymbol> name(OSSymbol::withCStringNoCopy("IOBlockStorageDevice"), OSNoRetain);
  const OSMetaClass *meta = name ? OSMetaClass::getMetaClassWithName(name.get()) : nullptr;
#if PONG_MACOS_STORAGE
  if (meta != native_source_storage_parent())
#else
  if (meta != &IOBlockStorageDevice::gMetaClass)
#endif
    return transportFailure("original storage metaclass not registered");
  if (meta->getClassSize() != sizeof(IOBlockStorageDevice) || meta->getSuperClass() != &IOService::gMetaClass)
    return transportFailure("original storage class/parent ABI mismatch");
  if (!hostBringUp()) return false;
  RootLayout layout;
  const char *why = nullptr;
  if (!findRootLayout(&layout, &why)) return transportFailure(why);
  if (layout.userdataFirst != kPongUserdataFirst4k || layout.userdataLast != kPongUserdataLast4k ||
      layout.userdataLast >= gHost.blocks)
    return transportFailure("Pong userdata geometry changed");
  if (layout.manifestStatus) return transportFailure("invalid SHNGROOT manifest/hash/bounds");
  static const struct { const char *name, *product, *signature; unsigned offset; } wanted[] = {
    {"OS", "Pong OS root", "EFI PART", 512},
    {"SystemOS", "Pong SystemOS", "NXSB", 32},
#if PONG_MACOS_STORAGE
    {"App", "Pong macOS App cryptex", "NXSB", 32},
#elif XNU_PONG_UFS_DATA
    {"Data", "Pong persistent Data", "EFI PART", 512},
#endif
  };
  gRootWindowCount = 0;
  for (const auto &item : wanted) {
    bool found = false;
    for (uint32_t index = 0; index < layout.windows; ++index) {
      if (strcmp(layout.window[index].name, item.name)) continue;
      if (gRootWindowCount >= 3) return transportFailure("too many SHNGROOT disks");
      auto &window = gRootWindows[gRootWindowCount];
      window = {item.name, item.product, item.signature, item.offset,
        layout.userdataFirst * 4096ULL + layout.window[index].offset, layout.window[index].size
#if PONG_MACOS_STORAGE
        , nullptr, nullptr
#endif
      };
#if PONG_MACOS_STORAGE
      const char *uuid = !strcmp(item.name, "OS") ? PONG_UFS_OS_UUID :
                         !strcmp(item.name, "SystemOS") ? PONG_UFS_SYSTEMOS_UUID : PONG_UFS_APP_UUID;
      auto &authentication = gRootAuthentication[gRootWindowCount];
      if (!authenticateRootWindow(layout, layout.window[index], uuid, authentication)) {
        releaseUnpublishedRootPolicies();
        return transportFailure("root policy or block table authentication failed");
      }
      window.verified = &authentication.view;
      window.manifestDigest = authentication.manifestDigest;
#endif
      ++gRootWindowCount;
      found = true;
      break;
    }
    if (!found) {
#if PONG_MACOS_STORAGE
      releaseUnpublishedRootPolicies();
#endif
      return transportFailure("required SHNGROOT window missing");
    }
  }
  thread_t thread=nullptr;provider->retain();
  if(kernel_thread_start(publishRootThread,provider,&thread)!=KERN_SUCCESS) {
    provider->release();
#if PONG_MACOS_STORAGE
    releaseUnpublishedRootPolicies();
#endif
    return transportFailure("root publisher thread allocation");
  }
  thread_deallocate(thread);
#if PONG_MACOS_STORAGE
  gStoreLayout = layout;
#endif
  return true; // worker scheduled; this is not a claim that a volume exists
}

#if PONG_MACOS_STORAGE
extern "C" unsigned native_ufs_store_mode(void) {
  uint32_t mode = 0;
  if (!PE_parse_boot_argn("data-persist", &mode, sizeof mode) || mode > 2 ||
      (mode == 2 && !gHost.writable)) return 0;
  return mode;
}

extern "C" unsigned native_ufs_store_gpt_check(void) {
  if (!gStoreLayout.imageBytes || !gHost.ready) return 1;
  uint8_t block[VR_BLOCK_BYTES];
  if (hostRead4k(0, 1, 1, block) != kIOReturnSuccess) return 2;
  const uint32_t headerBytes = le32(block + 12);
  if (headerBytes < 92 || headerBytes > sizeof block ||
      rootCrc32(block, headerBytes, true) != gStoreLayout.gptHeaderCrc ||
      le32(block + 16) != gStoreLayout.gptHeaderCrc) return 3;
  // The GPT CRC covers only the declared entries, not the last block's padding.
  const uint32_t entryBytes = gStoreLayout.gptEntryCount * 128;
  const uint32_t entryBlocks = (entryBytes + VR_BLOCK_BYTES - 1) / VR_BLOCK_BYTES;
  auto *entries = static_cast<uint8_t *>(IOMallocData(entryBlocks * VR_BLOCK_BYTES));
  if (!entries) return 4;
  const bool ok = hostRead4k(0, gStoreLayout.gptEntriesLba, entryBlocks, entries) == kIOReturnSuccess &&
                 rootCrc32(entries, entryBytes) == gStoreLayout.gptEntriesCrc;
  IOFreeData(entries, entryBlocks * VR_BLOCK_BYTES);
  return ok ? 0 : 5;
}

extern "C" int native_ufs_store_open(uint64_t blocks, uint64_t *firstLba, const char **why) {
  const char *failure = nullptr;
  if (!native_ufs_store_mode()) failure = "persistent Data disabled";
  else if (gStoreBlocks || !gStoreLayout.imageBytes || !gHost.ready) failure = "no available authenticated root layout";
  else if (native_ufs_store_gpt_check()) failure = "userdata GPT changed";
  else {
    const uint64_t partitionBlocks = gStoreLayout.userdataLast - gStoreLayout.userdataFirst + 1;
    const uint64_t imageBlocks = gStoreLayout.imageBytes / VR_BLOCK_BYTES;
    if (!blocks || kStoreLogReserveBlocks >= partitionBlocks || blocks > partitionBlocks - kStoreLogReserveBlocks ||
        partitionBlocks - kStoreLogReserveBlocks - blocks < imageBlocks + kStoreRootGuardBlocks) {
      failure = "persistent Data would overlap the authenticated root or reserved tail";
    } else {
      gStoreFirstBlock = gStoreLayout.userdataLast + 1 - kStoreLogReserveBlocks - blocks;
      gStoreBlocks = blocks;
      if (firstLba) *firstLba = gStoreFirstBlock;
    }
  }
  if (why) *why = failure;
  return failure == nullptr;
}

extern "C" int native_ufs_store_read(uint64_t relative, uint32_t blocks, void *destination) {
  if (!destination || !blocks || relative >= gStoreBlocks || blocks > gStoreBlocks - relative) return 0;
  auto *bytes = static_cast<uint8_t *>(destination);
  while (blocks) {
    const uint32_t count = MIN(blocks, uint32_t(kDataMax / VR_BLOCK_BYTES));
    if (hostRead4k(0, gStoreFirstBlock + relative, count, bytes) != kIOReturnSuccess) return 0;
    bytes += count * VR_BLOCK_BYTES;
    relative += count;
    blocks -= count;
  }
  return 1;
}

static int storeWrite(uint64_t relative, uint32_t blocks, const void *source, bool fua) {
  if (!source || native_ufs_store_mode() != 2 || !blocks ||
      relative >= gStoreBlocks || blocks > gStoreBlocks - relative) return 0;
  auto *bytes = static_cast<const uint8_t *>(source);
  while (blocks) {
    const uint32_t count = MIN(blocks, uint32_t(kDataMax / VR_BLOCK_BYTES));
    if (hostWrite4kBuffer(0, gStoreFirstBlock + relative, count, bytes, fua) != kIOReturnSuccess) return 0;
    bytes += count * VR_BLOCK_BYTES;
    relative += count;
    blocks -= count;
  }
  return 1;
}

extern "C" int native_ufs_store_write(uint64_t relative, uint32_t blocks, const void *source) {
  return storeWrite(relative, blocks, source, true);
}

extern "C" int native_ufs_store_write_cached(uint64_t relative, uint32_t blocks, const void *source) {
  return storeWrite(relative, blocks, source, false);
}

extern "C" int native_ufs_store_sync(void) {
  return native_ufs_store_mode() == 2 && gStoreBlocks && hostSyncCache() == kIOReturnSuccess;
}
#endif

extern "C" bool pong_ufs_ready(void) { return __atomic_load_n(&gWifiUfsReady,__ATOMIC_ACQUIRE)!=0; }

extern "C" int pong_ufs_factory_nv(unsigned slot,uint64_t offset,void *destination,
                                    uint32_t bytes,uint64_t *total) {
  return factoryNvRead(slot,offset,destination,bytes,total);
}
