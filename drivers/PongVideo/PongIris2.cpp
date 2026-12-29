/* SPDX-License-Identifier: GPL-2.0-only */
/* Pong (SM8475, vpu20_4v.mbn) board platform glue for the generic QcomIris driver.
 * All generic HFI Gen 2 queue/protocol/boot/session/MMU/VideoToolbox logic lives in drivers/QcomIris.
 * This file owns only Pong-specific resources:
 *   - MMIO windows (vidc@0x0aa00000, GCC, SM8475 LUCID_OLE VideoCC, APPS SMMU 0x15000000)
 *   - cmd-db / RPMh votes (mxc.lvl, mmcx.lvl, cx.lvl, MM0, MM1)
 *   - SM8475 VideoCC PLL0 + GDSCs + GCC AXI0 reset
 *   - Apps SMMU SID routing (0x2180, 0x2187, mask 0x400; never touches secure SIDs 0x2184/0x2181/0x2183)
 *   - PVFZ boot-payload loader + TrustZone PAS 9 + MP_VIDEO_VAR
 *   - GIC INTID 206 IRQ, work/IRQ threads, and QcomIrisDevice* hooks.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/zlib.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <string.h>
#include <sys/errno.h>

#include "QcomIrisDevice.h"
extern "C" {
#include "PongIrisVideoCc.h"
#include "QcomIrisMmu.h"
#include "QcomIrisVpu.h"
#include "../PongPower/PongPlatformResources.h"
#include "../PongPower/QcomMdt.h"
#include "../PongPower/QcomScm.h"
#include "QcomRpmh.h"

int armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *) __attribute__((weak_import));
void armcpu_spi_mask(uint32_t, bool) __attribute__((weak_import));
void qcom_iris_video_publish(void) __attribute__((weak_import));
int vt_paravirt_attach(void) __attribute__((weak_import));
void pong_macos_gop_boot_sample(void) __attribute__((weak_import));
void pong_macos_metal_boot_sample(void) __attribute__((weak_import));
void pong_dpu_boot_sample(void) __attribute__((weak_import));
extern volatile uint32_t native_legacy_direct[14] __attribute__((weak_import));
extern volatile uint32_t native_legacy_formats[10] __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_stage __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_opens __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_closes __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_messages __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_refused __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_sent __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_dropped __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_buffer_fail __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_notify_calls __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_notify_result __attribute__((weak_import));
extern volatile uint32_t vt_paravirt_selectors[8] __attribute__((weak_import));
extern volatile uint32_t vt_host_sessions __attribute__((weak_import));
extern volatile uint32_t vt_host_frames_in __attribute__((weak_import));
extern volatile uint32_t vt_host_frames_out __attribute__((weak_import));
extern volatile uint32_t vt_host_errors __attribute__((weak_import));
extern volatile uint32_t vt_host_error_stage __attribute__((weak_import));
extern volatile int32_t vt_host_error_value __attribute__((weak_import));
extern volatile uint32_t vt_host_unknown __attribute__((weak_import));
extern volatile uint32_t vt_host_last_unknown __attribute__((weak_import));
extern volatile uint32_t iris_media_stats[14] __attribute__((weak_import));
struct VtParavirtRecordView {
    uint32_t seq, pid, length, surface_count;
    uint32_t type, flags;
    uint64_t request;
    uint8_t uuid[16];
    uint32_t surfaces[5];
    uint32_t reserved;
    uint8_t payload[64];
};
extern VtParavirtRecordView vt_paravirt_log[32] __attribute__((weak_import));

volatile int32_t native_pong_video_stats[24];
char native_pong_video_version[128];
volatile int32_t native_pong_vtpv_stats[4];
}

namespace {

constexpr uint64_t kCmdDbBase    = 0x80860000ull;
constexpr uint32_t kCmdDbSize    = 0x20000u;
constexpr uint32_t kLevelNominal = 256u; /* RPMH_REGULATOR_LEVEL_NOM */
constexpr uint32_t kSvcMp        = 0x0cu;
constexpr uint32_t kMpVideoVar   = 0x08u;
constexpr uint32_t kPollBudget   = 20000u;
constexpr uint32_t kSfrOffset    = 0x3fe000u; /* 8 KiB SFR tail inside 4 MiB UC_REGION */
constexpr uint16_t kSids[2]      = {kPongIrisNsSid, kPongIrisPixelSid};

enum Stage : int32_t {
    StStart = 1, StPayload, StMapped, StDomain, StQueues, StIrq, StThreads, StCoreInit, StReady,
};

struct Window {
    IOMemoryMap *map = nullptr;
    volatile uint8_t *va = nullptr;
    uint32_t bytes = 0;
};

bool mapWindow(Window &w, uint64_t base, uint32_t size, IOOptionBits cache = kIOMapInhibitCache) {
    IODeviceMemory *mem = IODeviceMemory::withRange(base, size);
    if (!mem) return false;
    w.map = mem->map(kIOMapAnywhere | cache);
    mem->release();
    w.va = w.map ? reinterpret_cast<volatile uint8_t *>(w.map->getVirtualAddress()) : nullptr;
    w.bytes = w.va ? size : 0;
    return w.va != nullptr;
}

void unmapWindow(Window &w) {
    if (w.map) w.map->release();
    w = {};
}

uint32_t rd32(const Window &w, uint32_t off) {
    uint32_t val = *reinterpret_cast<volatile uint32_t *>(w.va + off);
    __asm__ volatile("dmb oshld" ::: "memory");
    return val;
}

uint64_t rd64(const Window &w, uint32_t off) {
    uint64_t val = *reinterpret_cast<volatile uint64_t *>(w.va + off);
    __asm__ volatile("dmb oshld" ::: "memory");
    return val;
}

void wr32(const Window &w, uint32_t off, uint32_t val) {
    *reinterpret_cast<volatile uint32_t *>(w.va + off) = val;
    __asm__ volatile("dsb oshst" ::: "memory");
}

void wr64(const Window &w, uint32_t off, uint64_t val) {
    *reinterpret_cast<volatile uint64_t *>(w.va + off) = val;
    __asm__ volatile("dsb oshst" ::: "memory");
}

void barrier() { __asm__ volatile("dsb sy" ::: "memory"); }

void wcZero(volatile void *start, size_t length) {
    volatile uint64_t *p64 = reinterpret_cast<volatile uint64_t *>(start);
    size_t n = length / 8u;
    for (size_t i = 0; i < n; ++i) p64[i] = 0ull;
    volatile uint8_t *p8 = reinterpret_cast<volatile uint8_t *>(start) + n * 8u;
    for (size_t i = 0; i < (length & 7u); ++i) p8[i] = 0u;
    barrier();
}

void cleanToPoc(const volatile void *start, size_t length) {
    uint64_t ctr = 0;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    const uintptr_t line = uintptr_t(4) << ((ctr >> 16) & 15);
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1);
         a < reinterpret_cast<uintptr_t>(start) + length; a += line) {
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    }
    barrier();
}

uint64_t nowMs() {
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000ull;
}

struct OwnedBlob {
    uint8_t *data = nullptr;
    uint32_t size = 0;
    void release() {
        if (data) { IOFreeData(data, size); data = nullptr; size = 0; }
    }
};

struct ZHdr { uint32_t length; alignas(16) uint8_t data[]; };
voidpf zAlloc(voidpf, uInt count, uInt size) {
    size_t len;
    if (__builtin_mul_overflow(size_t(count), size_t(size), &len) ||
        __builtin_add_overflow(len, sizeof(ZHdr), &len) || len > UINT32_MAX) return Z_NULL;
    auto *h = static_cast<ZHdr *>(IOMallocZeroData(len));
    if (!h) return Z_NULL;
    h->length = uint32_t(len - sizeof(ZHdr));
    return h->data;
}
void zFree(voidpf, voidpf addr) {
    if (!addr) return;
    auto *h = reinterpret_cast<ZHdr *>(static_cast<uint8_t *>(addr) - offsetof(ZHdr, data));
    IOFreeData(h, sizeof(ZHdr) + h->length);
}

bool loadBootPayloadBlob(const char *prop, const char magic[4], uint32_t maxRaw, OwnedBlob &out) {
    DTEntry entry;
    const void *raw = nullptr;
    unsigned packed = 0;
    if (SecureDTLookupEntry(nullptr, "/chosen/boot-payload", &entry) != kSuccess ||
        SecureDTGetProperty(entry, prop, &raw, &packed) != kSuccess ||
        packed < 9 || packed > 8u * 1024u * 1024u || memcmp(raw, magic, 4)) return false;
    const auto *src = static_cast<const uint8_t *>(raw);
    uint32_t len = 0;
    memcpy(&len, src + 4, 4);
    if (!len || len > maxRaw) return false;
    uint8_t *dst = static_cast<uint8_t *>(IOMallocData(len));
    if (!dst) return false;
    z_stream zs = {
        .next_in = const_cast<Bytef *>(src + 8),
        .avail_in = packed - 8,
        .next_out = dst,
        .avail_out = len,
        .zalloc = zAlloc,
        .zfree = zFree,
    };
    bool ok = false;
    if (inflateInit(&zs) == Z_OK) {
        ok = inflate(&zs, Z_FINISH) == Z_STREAM_END && zs.total_out == len;
        inflateEnd(&zs);
    }
    if (!ok) { IOFreeData(dst, len); return false; }
    out = {dst, len};
    return true;
}

struct ScmResult { int64_t x0; uint64_t x1; };
ScmResult scmCall(uint32_t svc, uint32_t cmd, unsigned count,
                  uint64_t a, uint64_t b, uint64_t c, uint64_t d, unsigned rwSecond = 0) {
    ScmResult res = {-1, 0};
    const uint32_t arginfo = qcom_scm_args(count, 0, rwSecond ? QCOM_SCM_RW : 0, 0);
    for (unsigned busy = 0; busy < 20; ++busy) {
        uint64_t fn = qcom_scm_fn(svc, cmd), sess = 0;
        for (unsigned tries = 0;;) {
            register uint64_t x0 __asm__("x0") = fn, x1 __asm__("x1") = arginfo;
            register uint64_t x2 __asm__("x2") = a, x3 __asm__("x3") = b;
            register uint64_t x4 __asm__("x4") = c, x5 __asm__("x5") = d;
            register uint64_t x6 __asm__("x6") = sess, x7 __asm__("x7") = 0;
            __asm__ volatile("smc #0"
                             : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3),
                               "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7)
                             :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
            res = {(int64_t)x0, x1};
            if ((int64_t)x0 != QCOM_SCM_INTERRUPTED || ++tries > 100000) break;
            fn = QCOM_SCM_INTERRUPTED;
            sess = x6;
        }
        if (res.x0 != QCOM_SCM_V2_EBUSY) break;
        IOSleep(30);
    }
    if (res.x0 || res.x1) {
        native_pong_video_stats[12] = (int32_t)res.x0;
        native_pong_video_stats[13] = (int32_t)res.x1;
    }
    return res;
}
bool scmOk(const ScmResult &r) { return r.x0 == 0 && r.x1 == 0; }

struct TablePageNode {
    TablePageNode *next;
    IOBufferMemoryDescriptor *desc;
    uint64_t pa;
    volatile uint64_t *va;
};

struct TablePool {
    TablePageNode *head = nullptr;
    uint64_t limit = UINT64_C(1) << 36;
    ArmSmmu4KTablePages provider = {};

    static int allocate(void *cookie, uint64_t *paOut, volatile uint64_t **vaOut) {
        auto *pool = static_cast<TablePool *>(cookie);
        IOBufferMemoryDescriptor *desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, IOOptionBits(kIODirectionInOut), 4096, (pool->limit - 1) & ~UINT64_C(4095));
        if (!desc) return 1;
        if (desc->prepare() != kIOReturnSuccess) { desc->release(); return 1; }
        IOByteCount seg = 0;
        const uint64_t pa = desc->getPhysicalSegment(0, &seg, kIOMemoryMapperNone);
        auto *va = static_cast<volatile uint64_t *>(desc->getBytesNoCopy());
        if (!pa || (pa & 4095) || seg < 4096 || !va || pa >= pool->limit) {
            desc->complete();
            desc->release();
            return 1;
        }
        for (unsigned i = 0; i < 512; ++i) va[i] = 0;
        cleanToPoc(va, 4096);
        auto *node = IOMallocType(TablePageNode);
        if (!node) { desc->complete(); desc->release(); return 1; }
        *node = {pool->head, desc, pa, va};
        pool->head = node;
        *paOut = pa;
        *vaOut = va;
        return 0;
    }

    static volatile uint64_t *find(void *cookie, uint64_t pa) {
        auto *pool = static_cast<TablePool *>(cookie);
        for (TablePageNode *n = pool->head; n; n = n->next) {
            if (n->pa == pa) return n->va;
        }
        return nullptr;
    }

    static int overlaps(void *cookie, uint64_t pa, uint64_t bytes) {
        auto *pool = static_cast<TablePool *>(cookie);
        for (TablePageNode *n = pool->head; n; n = n->next) {
            if (pa < n->pa + 4096 && n->pa < pa + bytes) return 1;
        }
        return 0;
    }
};

struct State {
    Window vpu, gcc, videocc, smmu;
    OwnedBlob fw;
    IOLock *lock = nullptr;
    IOSimpleLock *irqLock = nullptr;
    int irqDepth = 0;
    uint32_t bank = 0, asid = 0, slotNs = 0, slotPix = 0;
    unsigned outputBits = 36;
    bool voted = false, fwLoaded = false, useWcQueues = false;
    volatile bool ready = false;
    volatile uint32_t irqPending = 0, workPending = 0;
    bool initSignalled = false;
    uint64_t suspendAt = 0, recoveryAt = 0;
    unsigned recoveryRetries = 0;
    struct qcom_iris_vpu_io vpuIo = {};
    struct qcom_iris_mmu mmu = {};
    struct qcom_iris_core core = {};
    TablePool tables = {};
    QcomIrisBuffer uc = {};
    IOMemoryMap *ucMap = nullptr;
} v;

void fail(int32_t stage, int32_t err, const char *msg) {
    native_pong_video_stats[0] = -stage;
    native_pong_video_stats[1] = err;
    IOLog("PongIris: FAIL stage=%d err=%d (%s)\n", stage, err, msg);
}

/* ---- Register & SMMU callbacks ---- */
uint32_t vpuRead(void *, uint32_t off) { return rd32(v.vpu, off); }
void vpuWrite(void *, uint32_t off, uint32_t val) { wr32(v.vpu, off, val); }
void delayUs(void *, unsigned us) { IODelay(us); }

int kitRead32(void *, size_t off, uint32_t *out) { if (off + 4 > v.smmu.bytes) return 1; *out = rd32(v.smmu, (uint32_t)off); return 0; }
int kitRead64(void *, size_t off, uint64_t *out) { if (off + 8 > v.smmu.bytes || (off & 7)) return 1; *out = rd64(v.smmu, (uint32_t)off); return 0; }
int kitWrite32(void *, size_t off, uint32_t val) { if (off + 4 > v.smmu.bytes) return 1; wr32(v.smmu, (uint32_t)off, val); return 0; }
int kitWrite64(void *, size_t off, uint64_t val) { if (off + 8 > v.smmu.bytes || (off & 7)) return 1; wr64(v.smmu, (uint32_t)off, val); return 0; }
int kitBarrier(void *) { barrier(); return 0; }

int publishTable(void *, volatile uint64_t *va, size_t bytes) {
    cleanToPoc(va, bytes);
    return 0;
}

void *hostAllocate(void *, size_t bytes) { return IOMallocData(bytes); }
void hostRelease(void *, void *mem, size_t bytes) { IOFreeData(mem, bytes); }

/* ---- Pong RPMh votes ---- */
bool voteRails() {
    if (v.voted) return true;
    uint8_t *db = static_cast<uint8_t *>(IOMallocData(kCmdDbSize));
    Window dbw;
    if (!db || !mapWindow(dbw, kCmdDbBase, kCmdDbSize)) {
        if (db) IOFreeData(db, kCmdDbSize);
        return false;
    }
    for (uint32_t i = 0; i < kCmdDbSize; i += 4) {
        const uint32_t w = rd32(dbw, i);
        memcpy(db + i, &w, 4);
    }
    unmapWindow(dbw);

    QcomRpmhResource mxc = {}, mmcx = {}, cx = {}, mm0 = {}, mm1 = {};
    uint32_t mxcIdx = 0, mmcxIdx = 0, cxIdx = 0;
    const int rMxc = qcom_cmd_db_find(db, kCmdDbSize, "mxc.lvl", &mxc);
    const int rMmcx = qcom_cmd_db_find(db, kCmdDbSize, "mmcx.lvl", &mmcx);
    const int rCx = qcom_cmd_db_find(db, kCmdDbSize, "cx.lvl", &cx);
    const int rMm0 = qcom_cmd_db_find(db, kCmdDbSize, "MM0", &mm0);
    const int rMm1 = qcom_cmd_db_find(db, kCmdDbSize, "MM1", &mm1);
    bool ok = true;
    if (!rMxc && !qcom_rpmh_level_index(&mxc, kLevelNominal, &mxcIdx)) ok = ok && pong_rpmh_vote(mxc.address, mxcIdx);
    else ok = false;
    if (!rMmcx && !qcom_rpmh_level_index(&mmcx, kLevelNominal, &mmcxIdx)) ok = ok && pong_rpmh_vote(mmcx.address, mmcxIdx);
    else ok = false;
    if (!rCx && !qcom_rpmh_level_index(&cx, kLevelNominal, &cxIdx)) (void)pong_rpmh_vote(cx.address, cxIdx);
    if (!rMm0) (void)pong_rpmh_vote(mm0.address, (1u << 30) | (1u << 29) | (1u << 14) | 1u);
    if (!rMm1) ok = ok && pong_rpmh_vote(mm1.address, (1u << 30) | (1u << 29) | 1u);
    IOFreeData(db, kCmdDbSize);
    native_pong_video_stats[14] = (int32_t)((rMmcx == 0) | ((rMxc == 0) << 1) | ((rMm1 == 0) << 2));
    if (ok) {
        v.voted = true;
        IOLog("PongIris: RPMh OK mxc=%u mmcx=%u cx=%u MM0=%d MM1=%d\n", mxcIdx, mmcxIdx, cxIdx, rMm0, rMm1);
    }
    return ok;
}

/* ---- SM8475 LUCID_OLE VideoCC + GCC helpers ---- */
bool enableBranch(const Window &w, uint32_t off, bool skipHalt, const char *name) {
    wr32(w, off, rd32(w, off) | 1u);
    if (skipHalt) { IODelay(20); return true; }
    for (unsigned i = 0; i < 500; ++i) {
        if ((rd32(w, off) & 0x80000000u) == 0) return true;
        IODelay(10);
    }
    IOLog("PongIris: WARN clock %s (@%#x) halt timeout val=%#x\n", name, off, rd32(w, off));
    return false;
}

void disableBranch(const Window &w, uint32_t off) {
    wr32(w, off, rd32(w, off) & ~1u);
}

bool enableGdsc(const Window &w, uint32_t off, bool hwCtrlTrigger, const char *name) {
    uint32_t val = rd32(w, off);
    val &= ~kPongGdscWaitMask;
    val |= (2u << kPongGdscEnRestShift) | (2u << kPongGdscEnFewShift) | (6u << kPongGdscClkDisShift) | kPongGdscRetainFf;
    if (hwCtrlTrigger) val &= ~kPongGdscHwCtrl;
    val &= ~kPongGdscSwCollapse;
    wr32(w, off, val);
    for (unsigned i = 0; i < 1000; ++i) {
        val = rd32(w, off);
        if (val & kPongGdscPwrOn) {
            IOLog("PongIris: GDSC %s ON val=%#x\n", name, val);
            return true;
        }
        IODelay(10);
    }
    IOLog("PongIris: FAIL GDSC %s timeout val=%#x\n", name, rd32(w, off));
    return false;
}

void disableGdsc(const Window &w, uint32_t off) {
    wr32(w, off, rd32(w, off) | kPongGdscSwCollapse);
    for (unsigned i = 0; i < 500; ++i) {
        if ((rd32(w, off) & kPongGdscPwrOn) == 0) return;
        IODelay(10);
    }
}

void pllWriteIfNonZero(uint32_t off, uint32_t val) {
    if (val) wr32(v.videocc, off, val);
}

bool enableLucidOlePll0() {
    constexpr uint32_t p = kPongVideoPll0Base;
    uint32_t mode = rd32(v.videocc, p + kPongPllMode);
    if ((mode & kPongPllLockDet) && (mode & kPongPllOutCtrl) && (rd32(v.videocc, p + kPongPllLVal) & 0xffu) == 0x45u) {
        return true;
    }
    /* Exact SM8475 LUCID_OLE PLL0 config (videocc-sm8450.c sm8475_video_cc_pll0_config): 1332 MHz -> MVS0 444 MHz, MVS0C 666 MHz. */
    wr32(v.videocc, p + kPongPllMode, mode & ~kPongPllOutCtrl);
    wr32(v.videocc, p + kPongPllOpmode, kPongPllStandby);
    wr32(v.videocc, p + kPongPllLVal, (kPongTrionCalVal << 24) | (kPongTrionCalVal << 16) | 0x45u);
    wr32(v.videocc, p + kPongPllAlphaVal, 0x6000u);
    wr32(v.videocc, p + kPongPllConfigCtl, 0x20485699u);
    wr32(v.videocc, p + kPongPllConfigCtlU, 0x00182261u);
    wr32(v.videocc, p + kPongPllConfigCtlU1, 0x82aa299cu);
    wr32(v.videocc, p + kPongPllUserCtl, 0x00000000u);
    wr32(v.videocc, p + kPongPllUserCtlU, 0x00000005u);
    wr32(v.videocc, p + kPongPllTestCtl, 0x00000000u);
    wr32(v.videocc, p + kPongPllTestCtlU, 0x00000003u);
    wr32(v.videocc, p + kPongPllTestCtlU1, 0x00009000u);
    wr32(v.videocc, p + kPongPllTestCtlU2, 0x00000034u);
    wr32(v.videocc, p + kPongPllMode, rd32(v.videocc, p + kPongPllMode) | kPongPllResetN);
    wr32(v.videocc, p + kPongPllOpmode, kPongPllRun);
    bool locked = false;
    for (unsigned i = 0; i < 1000; ++i) {
        if (rd32(v.videocc, p + kPongPllMode) & kPongPllLockDet) { locked = true; break; }
        IODelay(10);
    }
    if (!locked) {
        IOLog("PongIris: FAIL PLL0 lock timeout mode=%#x op=%#x sts=%#x\n",
              rd32(v.videocc, p + kPongPllMode), rd32(v.videocc, p + kPongPllOpmode), rd32(v.videocc, p + kPongPllStatus));
        return false;
    }
    wr32(v.videocc, p + kPongPllUserCtl, rd32(v.videocc, p + kPongPllUserCtl) | kPongPllOutMask);
    wr32(v.videocc, p + kPongPllMode, rd32(v.videocc, p + kPongPllMode) | kPongPllOutCtrl);
    IOLog("PongIris: VideoCC PLL0 locked (1332 MHz, MVS0=444MHz) mode=%#x l=%#x alpha=%#x div=%u/%u\n",
          rd32(v.videocc, p + kPongPllMode), rd32(v.videocc, p + kPongPllLVal),
          rd32(v.videocc, p + kPongPllAlphaVal),
          (rd32(v.videocc, kPongVideoMvs0Div) & 0xfu) + 1u,
          (rd32(v.videocc, kPongVideoMvs0cDiv2) & 0xfu) + 1u);
    return true;
}

bool setMvs0RcgPll0() {
    uint32_t cfg = rd32(v.videocc, kPongVideoMvs0CfgRcgr);
    cfg &= ~((0x7u << 8) | 0x1fu);
    cfg |= (1u << 8) | 1u;
    wr32(v.videocc, kPongVideoMvs0CfgRcgr, cfg);
    wr32(v.videocc, kPongVideoMvs0CmdRcgr, rd32(v.videocc, kPongVideoMvs0CmdRcgr) | 1u);
    for (unsigned i = 0; i < 500; ++i) {
        if ((rd32(v.videocc, kPongVideoMvs0CmdRcgr) & 1u) == 0) return true;
        IODelay(10);
    }
    return false;
}

/* ---- qcom_iris_core_ops ---- */
int powerOnController(void *) {
    if (!voteRails()) return -EIO;
    enableBranch(v.gcc, kPongGccVideoAhbClk, true, "gcc_video_ahb");
    IODelay(10);
    enableBranch(v.gcc, kPongGccVideoXoClk, true, "gcc_video_xo");
    IODelay(10);
    enableBranch(v.videocc, kPongVideoAhbClk, true, "vcc_ahb");
    enableBranch(v.videocc, kPongVideoXoClk, true, "vcc_xo");
    enableBranch(v.videocc, kPongVideoSleepClk, true, "vcc_sleep");
    if (!enableGdsc(v.videocc, kPongVideoMvs0cGdsc, false, "mvs0c")) return -EIO;
    wr32(v.gcc, kPongGccVideoAxi0Clk, rd32(v.gcc, kPongGccVideoAxi0Clk) | (1u << 2));
    wr32(v.videocc, kPongVideoMvs0cClk, rd32(v.videocc, kPongVideoMvs0cClk) | (1u << 2));
    IODelay(1000);
    wr32(v.gcc, kPongGccVideoAxi0Clk, rd32(v.gcc, kPongGccVideoAxi0Clk) & ~(1u << 2));
    wr32(v.videocc, kPongVideoMvs0cClk, rd32(v.videocc, kPongVideoMvs0cClk) & ~(1u << 2));
    IODelay(1000);
    if (!enableBranch(v.gcc, kPongGccVideoAxi0Clk, true, "gcc_video_axi0")) return -EIO;
    if (!enableLucidOlePll0() || !setMvs0RcgPll0()) return -EIO;
    if (!enableBranch(v.videocc, kPongVideoMvs0cClk, false, "vcc_mvs0c")) return -EIO;
    return 0;
}

int powerOnHardware(void *) {
    if (!enableGdsc(v.videocc, kPongVideoMvs0Gdsc, true, "mvs0")) return -EIO;
    enableBranch(v.videocc, kPongVideoMvs0Clk, true, "vcc_mvs0");
    return 0;
}

int setHwmode(void *) {
    /* Linux iris_vpu_set_hwmode -> gdsc_set_hwmode(MVS0_GDSC, true): let VPU firmware drive MVS0 via X2RPMH. */
    uint32_t val = rd32(v.videocc, kPongVideoMvs0Gdsc);
    val |= kPongGdscHwCtrl;
    wr32(v.videocc, kPongVideoMvs0Gdsc, val);
    IODelay(10);
    static uint32_t hwModeLog = 0;
    if (hwModeLog++ < 4u) {
        IOLog("PongIris: setHwmode(true) mvs0_gdsc=%#x mvs0_clk=%#x mvs0c_clk=%#x wrap_pwr=%#x\n",
              rd32(v.videocc, kPongVideoMvs0Gdsc), rd32(v.videocc, kPongVideoMvs0Clk),
              rd32(v.videocc, kPongVideoMvs0cClk), rd32(v.vpu, 0xb0080u));
    }
    return 0;
}

void powerOffHardware(void *) {
    /* Linux iris_vpu_power_off_hw: exit HW_CTRL and wait for PWR_ON before collapsing MVS0 GDSC and disabling MVS0 clk. */
    uint32_t val = rd32(v.videocc, kPongVideoMvs0Gdsc);
    if (val & kPongGdscHwCtrl) {
        wr32(v.videocc, kPongVideoMvs0Gdsc, val & ~kPongGdscHwCtrl);
        IODelay(10);
        for (unsigned i = 0; i < 1000 && !(rd32(v.videocc, kPongVideoMvs0Gdsc) & kPongGdscPwrOn); ++i) {
            IODelay(10);
        }
    }
    disableGdsc(v.videocc, kPongVideoMvs0Gdsc);
    disableBranch(v.videocc, kPongVideoMvs0Clk);
}

void powerOffController(void *) {
    disableBranch(v.videocc, kPongVideoMvs0cClk);
    disableGdsc(v.videocc, kPongVideoMvs0cGdsc);
    disableBranch(v.gcc, kPongGccVideoAxi0Clk);
}

int blobRead(void *ctx, uint64_t off, void *to, size_t len) {
    const auto *b = static_cast<const OwnedBlob *>(ctx);
    if (!b || off > b->size || len > b->size - off) return -EINVAL;
    memcpy(to, b->data + off, len);
    return 0;
}

int loadFirmware(void *) {
    QcomMdtImage *img = IOMallocType(QcomMdtImage);
    if (!img) return -ENOMEM;
    bzero(img, sizeof(*img));
    int rc = qcom_mdt_parse(img, v.fw.size, blobRead, &v.fw);
    const uint64_t span = rc ? 0 : qcom_mdt_span(img);
    if (rc || !span || span > kPongIrisCarveoutSize) {
        IOFreeType(img, QcomMdtImage);
        return -EINVAL;
    }
    const uint64_t metaBytes = qcom_mdt_metadata_size(img);
    IOBufferMemoryDescriptor *meta = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryHostPhysicallyContiguous),
        metaBytes, PAGE_SIZE);
    bool ok = meta && meta->prepare() == kIOReturnSuccess;
    IOByteCount metaSpan = 0;
    const uint64_t metaPa = ok ? meta->getPhysicalSegment(0, &metaSpan, kIOMemoryMapperNone) : 0;
    if (!ok || !metaPa || (metaPa & 4095) || metaSpan < metaBytes) {
        if (meta) { if (ok) meta->complete(); meta->release(); }
        IOFreeType(img, QcomMdtImage);
        return -ENOMEM;
    }
    uint8_t *metaVa = static_cast<uint8_t *>(meta->getBytesNoCopy());
    if (qcom_mdt_metadata(img, blobRead, &v.fw, metaVa, metaBytes)) {
        meta->complete(); meta->release();
        IOFreeType(img, QcomMdtImage);
        return -EINVAL;
    }
    cleanToPoc(metaVa, metaBytes);

    bool initialized = false;
    ScmResult sr = scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_INIT_IMAGE, 2,
                           kPongIrisPasId, metaPa, 0, 0, 1);
    ok = scmOk(sr);
    if (ok) initialized = true;
    IOLog("PongIris: PAS9 INIT_IMAGE x0=%lld x1=%llu\n", (long long)sr.x0, (unsigned long long)sr.x1);

    if (ok && img->relocatable) {
        sr = scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_MEM_SETUP, 3,
                     kPongIrisPasId, kPongIrisCarveoutBase, span, 0);
        ok = scmOk(sr);
        IOLog("PongIris: PAS9 MEM_SETUP x0=%lld x1=%llu\n", (long long)sr.x0, (unsigned long long)sr.x1);
    }

    Window carve = {};
    if (ok && !mapWindow(carve, kPongIrisCarveoutBase, kPongIrisCarveoutSize, kIOMapWriteCombineCache)) ok = false;
    for (unsigned i = 0; ok && i < img->count; ++i) {
        const QcomMdtSegment &s = img->segment[i];
        if (!s.load) continue;
        uint64_t at = 0;
        if (qcom_mdt_place(img, i, kPongIrisCarveoutBase, kPongIrisCarveoutSize, &at)) { ok = false; break; }
        uint8_t *dst = const_cast<uint8_t *>(carve.va) + at;
        if (s.file_size && blobRead(&v.fw, s.file_offset, dst, s.file_size)) { ok = false; break; }
        if (s.memory_size > s.file_size) wcZero(dst + s.file_size, (size_t)(s.memory_size - s.file_size));
    }
    barrier();
    unmapWindow(carve);

    if (ok) {
        sr = scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_AUTH_AND_RESET, 1, kPongIrisPasId, 0, 0, 0);
        ok = scmOk(sr);
        IOLog("PongIris: PAS9 AUTH_AND_RESET x0=%lld x1=%llu\n", (long long)sr.x0, (unsigned long long)sr.x1);
    }
    if (ok) {
        sr = scmCall(kSvcMp, kMpVideoVar, 4, 0, 0x25800000ull, 0x01000000ull, 0x24800000ull);
        ok = scmOk(sr);
        IOLog("PongIris: MP_VIDEO_VAR x0=%lld x1=%llu\n", (long long)sr.x0, (unsigned long long)sr.x1);
        if (!ok) scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_SHUTDOWN, 1, kPongIrisPasId, 0, 0, 0);
    } else if (initialized) {
        scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_SHUTDOWN, 1, kPongIrisPasId, 0, 0, 0);
    }
    meta->complete();
    meta->release();
    IOFreeType(img, QcomMdtImage);
    v.fwLoaded = ok;
    native_pong_video_stats[10] = ok ? 0 : -EIO;
    return ok ? 0 : -EIO;
}

void unloadFirmware(void *) {
    if (!v.fwLoaded) return;
    (void)scmCall(QCOM_SCM_SVC_PIL, QCOM_SCM_PAS_SHUTDOWN, 1, kPongIrisPasId, 0, 0, 0);
    v.fwLoaded = false;
}

int setRemoteState(void *, bool resume) {
    const ScmResult sr = scmCall(0x01u, 0x0au, 2, resume ? 1u : 0u, kPongIrisPasId, 0, 0);
    static uint32_t srsCalls = 0;
    if (!scmOk(sr) || srsCalls < 12) {
        IOLog("PongIris: setRemoteState(resume=%u, id=%u) -> x0=%lld x1=%llu\n",
              unsigned(resume), kPongIrisPasId, (long long)sr.x0, (unsigned long long)sr.x1);
    }
    ++srsCalls;
    return scmOk(sr) ? 0 : -EIO;
}

void irqDepthChange(int delta) {
    const unsigned long flags = IOSimpleLockLockDisableInterrupt(v.irqLock);
    const int before = v.irqDepth;
    v.irqDepth += delta;
    const int after = v.irqDepth;
    IOSimpleLockUnlockEnableInterrupt(v.irqLock, flags);
    if (!armcpu_spi_mask) return;
    if (before > 0 && after == 0) armcpu_spi_mask(kPongIrisIntid, false);
    else if (before == 0 && after > 0) armcpu_spi_mask(kPongIrisIntid, true);
}

void enableIrq(void *) { irqDepthChange(-1); }
void disableIrq(void *) { irqDepthChange(+1); }

void primary(void *) {
    __atomic_fetch_add(&native_pong_video_stats[3], 1, __ATOMIC_RELAXED);
    const unsigned long flags = IOSimpleLockLockDisableInterrupt(v.irqLock);
    if (v.irqDepth == 0) {
        v.irqDepth = 1;
        if (armcpu_spi_mask) armcpu_spi_mask(kPongIrisIntid, true);
    }
    IOSimpleLockUnlockEnableInterrupt(v.irqLock, flags);
    __atomic_store_n(&v.irqPending, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&v.irqPending);
}

bool waitInit(void *, unsigned ms) {
    uint64_t deadline;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    while (!v.initSignalled && v.core.state == QcomIrisCoreInit && mach_absolute_time() < deadline) {
        IOLockSleepDeadline(v.lock, &v.initSignalled, deadline, THREAD_UNINT);
    }
    const bool ok = v.initSignalled;
    v.initSignalled = false;
    return ok;
}

void signalInit(void *) {
    v.initSignalled = true;
    IOLockWakeup(v.lock, &v.initSignalled, false);
}

void scheduleWork(uint64_t *slot, unsigned ms) {
    *slot = nowMs() + ms;
    if (!*slot) *slot = 1;
    __atomic_store_n(&v.workPending, 1u, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&v.workPending);
}
void scheduleRecovery(void *, unsigned ms) { scheduleWork(&v.recoveryAt, ms); }
void scheduleSuspend(void *, unsigned ms) { scheduleWork(&v.suspendAt, ms); }
uint64_t nowOp(void *) { return nowMs(); }

void dumpInitDiag();

void logText(void *, const char *text) {
    const char *body = text;
    while (*body >= '0' && *body <= '9') ++body;
    if (*body == ':' && body != text) ++body;
    else body = text;
    if (!strncmp(body, "video-firmware", 14) || !strncmp(body, "vfw", 3)) {
        strlcpy(native_pong_video_version, body, sizeof(native_pong_video_version));
    }
    if (!strncmp(body, "iris: skip power collapse", 25)) {
        static uint32_t skipPc = 0;
        if ((skipPc++ % 30u) != 0u) return;
        IOLog("PongIris: %s (x%u)\n", body, skipPc);
        return;
    }
    IOLog("PongIris: %s\n", body);
    if (!strncmp(body, "iris: firmware did not boot", 27) ||
        !strncmp(body, "iris: firmware rejected", 23) ||
        !strncmp(body, "iris: system error", 18)) {
        static uint32_t diagCount = 0;
        if (diagCount++ < 4) dumpInitDiag();
    }
}

const struct qcom_iris_core_ops kOps = {
    nullptr,
    powerOnController, powerOnHardware, setHwmode, powerOffHardware, powerOffController,
    loadFirmware, unloadFirmware, setRemoteState,
    enableIrq, disableIrq,
    waitInit, signalInit,
    scheduleRecovery, scheduleSuspend,
    nowOp, logText,
};

void updateStats() {
    native_pong_video_stats[5] = (int32_t)v.core.state;
    native_pong_video_stats[6] = (int32_t)v.core.last_error;
    native_pong_video_stats[7] = (int32_t)v.core.recoveries;
    native_pong_video_stats[15] = (int32_t)v.mmu.last_status;
    native_pong_video_stats[16] = (int32_t)(v.mmu.iova.allocated / 4096u);
}

void irqThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "pong-video-irq");
    for (;;) {
        assert_wait((event_t)&v.irqPending, THREAD_UNINT);
        if (__atomic_exchange_n(&v.irqPending, 0u, __ATOMIC_ACQ_REL)) clear_wait(current_thread(), THREAD_AWAKENED);
        else { thread_block(THREAD_CONTINUE_NULL); __atomic_store_n(&v.irqPending, 0u, __ATOMIC_RELEASE); }
        IOLockLock(v.lock);
        const bool reenable = qcom_iris_core_thread(&v.core);
        native_pong_video_stats[4] = native_pong_video_stats[4] + 1;
        updateStats();
        IOLockUnlock(v.lock);
        if (reenable) irqDepthChange(-1);
    }
}

void workThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "pong-video-work");
    for (;;) {
        IOLockLock(v.lock);
        const uint64_t now = nowMs();
        if (v.recoveryAt && now >= v.recoveryAt) {
            v.recoveryAt = 0;
            qcom_iris_core_recover(&v.core);
            if (v.core.state == QcomIrisCoreError) {
                if (v.recoveryRetries < 5) {
                    const unsigned delayMs = v.recoveryRetries < 4 ? (1000u << v.recoveryRetries) : 16000u;
                    ++v.recoveryRetries;
                    IOLog("PongIris: recovery failed (attempt %u/5), retrying in %ums\n", v.recoveryRetries, delayMs);
                    v.recoveryAt = nowMs() + delayMs;
                } else {
                    IOLog("PongIris: recovery exhausted after %u retries; parked in error\n", v.recoveryRetries);
                }
            } else {
                v.recoveryRetries = 0;
            }
        }
        if (v.suspendAt && nowMs() >= v.suspendAt) {
            v.suspendAt = 0;
            const bool was = v.core.suspended;
            qcom_iris_core_autosuspend(&v.core);
            if (!was && v.core.suspended) native_pong_video_stats[8] = native_pong_video_stats[8] + 1;
        }
        updateStats();
        uint64_t next = UINT64_MAX;
        if (v.recoveryAt && v.recoveryAt < next) next = v.recoveryAt;
        if (v.suspendAt && v.suspendAt < next) next = v.suspendAt;
        IOLockUnlock(v.lock);
        if (next == UINT64_MAX) assert_wait((event_t)&v.workPending, THREAD_UNINT);
        else {
            const uint64_t t = nowMs();
            uint64_t dl;
            clock_interval_to_deadline(next > t ? (uint32_t)(next - t) : 0, kMillisecondScale, &dl);
            assert_wait_deadline((event_t)&v.workPending, THREAD_UNINT, dl);
        }
        if (__atomic_exchange_n(&v.workPending, 0u, __ATOMIC_ACQ_REL)) clear_wait(current_thread(), THREAD_AWAKENED);
        else { thread_block(THREAD_CONTINUE_NULL); __atomic_store_n(&v.workPending, 0u, __ATOMIC_RELEASE); }
    }
}

/* ---- Apps SMMU picker & router for Pong SIDs 0x2180 / 0x2187 (mask 0x400) ---- */
int setupSmmuDomain() {
    if (!pong_smmu_lease_lock()) return -EBUSY;
    struct Lease { ~Lease() { pong_smmu_lease_unlock(); } } lease;

    const uint32_t id0 = rd32(v.smmu, 0x20);
    const uint32_t id1 = rd32(v.smmu, 0x24);
    const uint32_t id2 = rd32(v.smmu, 0x28);
    const uint32_t numSmrg = id0 & 0xffu;
    const uint32_t numCb = id1 & 0xffu;
    const uint32_t pgShift = (id1 >> 31) ? 16u : 12u;
    const uint32_t numPages = 1u << (((id1 >> 28) & 7u) + 1u);
    const uint32_t cbBase = numPages * (1u << pgShift);
    static const uint8_t kOas[6] = {32, 36, 40, 42, 44, 48};
    const unsigned oasCode = (id2 >> 4) & 15u;
    v.outputBits = oasCode < 6 ? kOas[oasCode] : 0;
    if (!v.outputBits) return -ENOTSUP;

    bool cbUsed[128] = {};
    int slots[2] = {-1, -1};
    int freeSlot[2] = {-1, -1};
    for (uint32_t s = 0; s < numSmrg && s < 128; ++s) {
        const uint32_t smr = rd32(v.smmu, 0x800 + 4 * s);
        const uint32_t s2cr = rd32(v.smmu, 0xc00 + 4 * s);
        if (smr & 0x80000000u) {
            if (((s2cr >> 16) & 3u) == 0 && (s2cr & 0xffu) < 128) cbUsed[s2cr & 0xffu] = true;
            const uint32_t sid = smr & 0x7fffu;
            const uint32_t mask = (smr >> 16) & 0x7fffu;
            for (unsigned k = 0; k < 2; ++k) {
                if (sid == kSids[k] && mask == kPongIrisSidMask) slots[k] = (int)s;
            }
        } else {
            if (freeSlot[0] < 0) freeSlot[0] = (int)s;
            else if (freeSlot[1] < 0) freeSlot[1] = (int)s;
        }
    }
    if (slots[0] < 0) slots[0] = freeSlot[0];
    if (slots[1] < 0) slots[1] = freeSlot[1];
    if (slots[0] < 0 || slots[1] < 0 || slots[0] == slots[1]) return -ENOSPC;

    int chosenBank = -1;
    const uint32_t scanEnd = numCb < 120u ? numCb : 120u;
    for (int b = (int)scanEnd - 1; b >= 40; --b) {
        if (cbUsed[b]) continue;
        if ((rd32(v.smmu, cbBase + uint32_t(b) * (1u << pgShift)) & 1u) == 0) { chosenBank = b; break; }
    }
    if (chosenBank < 0) return -ENOSPC;

    v.bank = (uint32_t)chosenBank;
    v.asid = (uint32_t)(0x60u + (chosenBank & 0x3fu));
    v.slotNs = (uint32_t)slots[0];
    v.slotPix = (uint32_t)slots[1];
    v.tables.limit = UINT64_C(1) << v.outputBits;
    v.tables.provider = {&v.tables, TablePool::allocate, TablePool::find, TablePool::overlaps};

    const struct qcom_iris_mmu_memory mem = {nullptr, hostAllocate, hostRelease};
    const ArmSmmu4KLiveVisibility vis = {nullptr, publishTable};
    int rc = qcom_iris_mmu_prepare(&v.mmu, &mem, &v.tables.provider, &vis, v.outputBits);
    if (rc) return rc;

    /* Pong DT marks both non_secure_cb & non_secure_pixel_cb dma-coherent: default WB-IS (1, 3).
     * Boot-arg pong_video_nc=1 selects WC CPU + NC-OSH SMMU (0, 2) if needed. */
    const struct qcom_iris_mmu_options opts = {
        .coherent_walk = 1u,
        .polled_faults = 1u,
        .shared_asid = 1u,
        .ignore_top_byte = 1u,
        .writeback = v.useWcQueues ? 0u : 1u,
        .shareability = v.useWcQueues ? 2u : 3u,
    };
    qcom_iris_mmu_configure(&v.mmu, &opts);
    v.mmu.context.id0 = id0;
    v.mmu.context.id2 = id2;

    const ArmSmmu4KIo kit = {nullptr, (size_t)v.smmu.bytes, kitRead32, kitRead64, kitWrite32, kitWrite64, kitBarrier, 1};
    rc = qcom_iris_mmu_program(&v.mmu, &kit, v.bank, v.asid, kPollBudget);
    if (rc) return rc;

    const uint32_t smrNs = 0x80000000u | (kPongIrisSidMask << 16) | kSids[0];
    const uint32_t smrPix = 0x80000000u | (kPongIrisSidMask << 16) | kSids[1];
    wr32(v.smmu, 0xc00 + 4 * v.slotNs, v.bank);
    wr32(v.smmu, 0x800 + 4 * v.slotNs, smrNs);
    wr32(v.smmu, 0xc00 + 4 * v.slotPix, v.bank);
    wr32(v.smmu, 0x800 + 4 * v.slotPix, smrPix);
    if (rd32(v.smmu, 0x800 + 4 * v.slotNs) != smrNs || rd32(v.smmu, 0x800 + 4 * v.slotPix) != smrPix) return -EIO;

    native_pong_video_stats[2] = (int32_t)(v.bank | (v.asid << 8) | (v.outputBits << 24));
    IOLog("PongIris: SMMU CB%u asid=%#x oas=%u attr=%s SMR[%u]=%#x SMR[%u]=%#x OK\n",
          v.bank, v.asid, v.outputBits, v.useWcQueues ? "NC-OSH" : "WB-IS",
          v.slotNs, smrNs, v.slotPix, smrPix);
    return 0;
}

int mapPrepared(IOMemoryDescriptor *memory, uint64_t first, uint64_t end, uint32_t align, uint32_t *iova) {
    size_t count = 0;
    const uint64_t physLimit = UINT64_C(1) << v.mmu.arena.config.output_bits;
    for (uint64_t at = first; at < end;) {
        IOByteCount len = 0;
        const addr64_t pa = memory->getPhysicalSegment(at, &len, kIOMemoryMapperNone);
        if (!pa || (pa & 4095) || !len || pa + len > physLimit) return -EFAULT;
        at += len > end - at ? end - at : len;
        ++count;
    }
    auto *segs = IONewData(struct qcom_iris_segment, count);
    if (!segs) return -ENOMEM;
    size_t i = 0;
    for (uint64_t at = first; at < end;) {
        IOByteCount len = 0;
        const addr64_t pa = memory->getPhysicalSegment(at, &len, kIOMemoryMapperNone);
        const uint64_t take = len > end - at ? end - at : len;
        segs[i++] = {pa, (take + 4095) & ~UINT64_C(4095)};
        at += take;
    }
    const int rc = qcom_iris_mmu_map(&v.mmu, segs, count, align, iova);
    IODeleteData(segs, struct qcom_iris_segment, count);
    return rc;
}

void dumpInitDiag() {
    uint32_t ctrl = 0, wrap = 0, tzCpu = 0, ctlAxi = 0, h2x = 0;
    qcom_iris_vpu_diag(&v.vpuIo, &ctrl, &wrap, &tzCpu, &ctlAxi, &h2x);
    const uint32_t id1 = rd32(v.smmu, 0x24);
    const uint32_t pgShift = (id1 >> 31) ? 16u : 12u;
    const uint32_t numPages = 1u << (((id1 >> 28) & 7u) + 1u);
    const uint32_t cbOff = (numPages + v.bank) * (1u << pgShift);
    const auto *tbl = reinterpret_cast<const volatile struct qcom_iris_queue_table *>(v.uc.cpu);
    IOLog("PongIris: DIAG ctrl=%#x wrap=%#x tz_cpu=%#x ctl_axi=%#x h2x=%#x irq=%d thr=%d CB%u fsr=%#x fsynr0=%#x far=%#llx\n",
          ctrl, wrap, tzCpu, ctlAxi, h2x,
          native_pong_video_stats[3], native_pong_video_stats[4],
          v.bank, rd32(v.smmu, cbOff + 0x58), rd32(v.smmu, cbOff + 0x68),
          (unsigned long long)rd64(v.smmu, cbOff + 0x60));
    IOLog("PongIris: DIAG vcc mvs0_gdsc=%#x mvs0_clk=%#x mvs0c_gdsc=%#x mvs0c_clk=%#x wrap_pwr=%#x wrap_clk=%#x idle=%#x/%#x\n",
          rd32(v.videocc, kPongVideoMvs0Gdsc), rd32(v.videocc, kPongVideoMvs0Clk),
          rd32(v.videocc, kPongVideoMvs0cGdsc), rd32(v.videocc, kPongVideoMvs0cClk),
          rd32(v.vpu, 0xb0080u), rd32(v.vpu, 0xb0088u),
          rd32(v.vpu, 0x00070u), rd32(v.vpu, 0x00074u));
    IOLog("PongIris: DIAG q0 r=%u w=%u st=%u addr=%#x | q1 r=%u w=%u | q2 r=%u w=%u\n",
          tbl->q_hdr[0].read_idx, tbl->q_hdr[0].write_idx, tbl->q_hdr[0].status, tbl->q_hdr[0].start_addr,
          tbl->q_hdr[1].read_idx, tbl->q_hdr[1].write_idx,
          tbl->q_hdr[2].read_idx, tbl->q_hdr[2].write_idx);
    if (v.core.sfr) {
        char buf[128] = {};
        const auto *raw = reinterpret_cast<const volatile uint8_t *>(v.core.sfr);
        for (unsigned k = 0; k < 120; ++k) {
            const uint8_t ch = raw[4 + k];
            if (!ch) break;
            buf[k] = (ch >= 32 && ch < 127) ? (char)ch : '.';
        }
        if (buf[0]) IOLog("PongIris: SFR '%s'\n", buf);
    }
    /* Drain any pending firmware debug queue entries (q2 has rx_req=0 so it does not raise an IRQ). */
    static uint8_t dbgBuf[1024];
    for (unsigned k = 0; k < 24u; ++k) {
        const int n = qcom_iris_queue_read(&v.core.queues, QcomIrisDbgQ, dbgBuf, sizeof(dbgBuf) - 1);
        if (n <= 0) break;
        const auto *dh = reinterpret_cast<const struct hfi_debug_header *>(dbgBuf);
        if (dh->size < sizeof(*dh) + 2u || dh->size >= sizeof(dbgBuf)) continue;
        dbgBuf[dh->size] = 0;
        IOLog("PongIris: Q2 %s\n", reinterpret_cast<const char *>(dbgBuf + sizeof(*dh) + 1));
    }
}


void liveSampleThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "pong-live-sample");
    uint32_t irisDiagDone = 0;
    for (unsigned i = 1; i <= 30; ++i) {
        IOSleep(15000);
        IOLog("Pong LIVE #%u:\n", i);
        if (&pong_macos_gop_boot_sample) pong_macos_gop_boot_sample();
        if (&pong_macos_metal_boot_sample) pong_macos_metal_boot_sample();
        (void)irisDiagDone;
    }
}

void irisWorker(void *, wait_result_t) {
    IOSleep(2000);
    unsigned ncMode = 0;
    PE_parse_boot_argn("pong_video_nc", &ncMode, sizeof(ncMode));
    v.useWcQueues = (ncMode != 0);
    native_pong_video_stats[0] = StStart;

    if (!loadBootPayloadBlob("pong-video", "PVFZ", 8u * 1024u * 1024u, v.fw)) {
        fail(StPayload, -ENOENT, "pong-video payload missing/corrupt");
        return;
    }
    IOLog("PongIris: loaded vpu20_4v.mbn %u bytes (QcomIris Iris2 mode, %s)\n",
          v.fw.size, v.useWcQueues ? "WC+NC-OSH" : "WB-IS coherent");
    native_pong_video_stats[0] = StPayload;

    if (!mapWindow(v.vpu, kPongIrisBase, kPongIrisSize) ||
        !mapWindow(v.gcc, kPongGccBase, kPongGccSize) ||
        !mapWindow(v.videocc, kPongVideoCcBase, kPongVideoCcSize) ||
        !mapWindow(v.smmu, kPongIrisSmmuBase, kPongIrisSmmuSize)) {
        fail(StMapped, -ENOMEM, "MMIO map failed");
        return;
    }
    v.lock = IOLockAlloc();
    v.irqLock = IOSimpleLockAlloc();
    if (!v.lock || !v.irqLock) { fail(StMapped, -ENOMEM, "lock alloc failed"); return; }
    v.vpuIo = {nullptr, vpuRead, vpuWrite, delayUs};
    native_pong_video_stats[0] = StMapped;

    int rc = setupSmmuDomain();
    if (rc) { fail(StDomain, rc, "SMMU domain setup failed"); return; }
    native_pong_video_stats[0] = StDomain;

    const uint32_t region = qcom_iris_uc_region_size();
    IOBufferMemoryDescriptor *mem = v.useWcQueues
        ? IOBufferMemoryDescriptor::inTaskWithOptions(
              kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPhysicallyContiguous) | IOOptionBits(kIOMemoryMapperNone) | IOOptionBits(kIOMapWriteCombineCache),
              region, PAGE_SIZE)
        : IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
              kernel_task, IOOptionBits(kIODirectionInOut),
              region, ((UINT64_C(1) << v.mmu.arena.config.output_bits) - 1) & ~UINT64_C(4095));
    if (!mem || mem->prepare() != kIOReturnSuccess) {
        if (mem) mem->release();
        fail(StQueues, -ENOMEM, "UC region alloc failed");
        return;
    }
    uint8_t *base = static_cast<uint8_t *>(mem->getBytesNoCopy());
    if (v.useWcQueues) {
        v.ucMap = mem->createMappingInTask(kernel_task, 0, kIOMapAnywhere | kIOMapWriteCombineCache);
        if (!v.ucMap) { mem->complete(); mem->release(); fail(StQueues, -ENOMEM, "UC WC map failed"); return; }
        base = reinterpret_cast<uint8_t *>(v.ucMap->getVirtualAddress());
        wcZero(base, region);
    } else {
        bzero(base, region);
        cleanToPoc(base, region);
    }
    uint32_t iova = 0;
    rc = mapPrepared(mem, 0, region, 1u << 20, &iova);
    if (rc) {
        if (v.ucMap) { v.ucMap->release(); v.ucMap = nullptr; }
        mem->complete(); mem->release();
        fail(StQueues, rc, "UC region SMMU map failed");
        return;
    }
    v.uc = {mem, iova, 0, region, base, v.ucMap};
    const struct qcom_iris_queues queues = {base, v.uc.iova};
    qcom_iris_core_setup(&v.core, &kOps, &v.vpuIo, &queues,
                         reinterpret_cast<volatile uint32_t *>(base + kSfrOffset),
                         v.uc.iova + kSfrOffset, 4);
    qcom_iris_core_set_vpu_gen(&v.core, 2);
    uint32_t dbg = 0;
    PE_parse_boot_argn("pong_video_debug", &dbg, sizeof(dbg));
    if (dbg) v.core.debug_level = 1u | 2u | 4u | 8u | 16u;
    native_pong_video_stats[0] = StQueues;

    v.irqDepth = 1;
    if (!armcpu_spi_attach || !armcpu_spi_mask ||
        armcpu_spi_attach(kPongIrisIntid, false, primary, nullptr, nullptr, nullptr)) {
        fail(StIrq, -EIO, "armcpu_spi_attach(206) failed");
        return;
    }
    armcpu_spi_mask(kPongIrisIntid, true);
    native_pong_video_stats[0] = StIrq;

    thread_t thr = nullptr;
    if (kernel_thread_start(irqThread, nullptr, &thr) != KERN_SUCCESS) { fail(StThreads, -ENOMEM, "irqThread"); return; }
    thread_deallocate(thr);
    if (kernel_thread_start(workThread, nullptr, &thr) != KERN_SUCCESS) { fail(StThreads, -ENOMEM, "workThread"); return; }
    thread_deallocate(thr);
    native_pong_video_stats[0] = StThreads;

    /* Run real Milestone 1 HFI Gen 2 init immediately so hardware handshake is verified at boot. */
    IOLockLock(v.lock);
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        v.core.usage++;
        rc = qcom_iris_core_init(&v.core);
        updateStats();
        if (!rc) break;
        dumpInitDiag();
        qcom_iris_core_deinit(&v.core);
        if (attempt < 2) {
            IOLog("PongIris: core_init attempt %u/3 failed (%d); retrying\n", attempt + 1, rc);
            IOLockUnlock(v.lock);
            IOSleep(1000);
            IOLockLock(v.lock);
        }
    }
    if (rc) {
        IOLockUnlock(v.lock);
        fail(StCoreInit, rc, "qcom_iris_core_init failed");
        return;
    }
    IOLog("PongIris: MILESTONE 1 PASS irq=%d thr=%d fw='%s' CB%u\n",
          native_pong_video_stats[3], native_pong_video_stats[4],
          native_pong_video_version, v.bank);
    qcom_iris_core_put(&v.core);
    IOLockUnlock(v.lock);

    __atomic_store_n(&v.ready, true, __ATOMIC_RELEASE);
    native_pong_video_stats[0] = StReady;
    if (qcom_iris_video_publish) qcom_iris_video_publish();
    thread_t samp = nullptr;
    if (kernel_thread_start(liveSampleThread, nullptr, &samp) == KERN_SUCCESS && samp) {
        thread_deallocate(samp);
    }
}

} // namespace

/* ---- QcomIrisDevice interface ---- */
bool QcomIrisDeviceReady(void) { return __atomic_load_n(&v.ready, __ATOMIC_ACQUIRE); }
IOLock *QcomIrisDeviceLock(void) { return v.lock; }
struct qcom_iris_core *QcomIrisDeviceCore(void) { return QcomIrisDeviceReady() ? &v.core : nullptr; }

int QcomIrisDeviceAllocate(uint64_t bytes, QcomIrisBuffer *b) {
    *b = {};
    bytes = (bytes + 4095) & ~UINT64_C(4095);
    const uint64_t limit = UINT64_C(1) << v.mmu.arena.config.output_bits;
    IOBufferMemoryDescriptor *mem = limit >= (UINT64_C(1) << 36)
        ? IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPageable), bytes, 4096)
        : IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, IOOptionBits(kIODirectionInOut), bytes, (limit - 1) & ~UINT64_C(4095));
    if (!mem) return -ENOMEM;
    if (mem->prepare() != kIOReturnSuccess) { mem->release(); return -ENOMEM; }
    bzero(mem->getBytesNoCopy(), (size_t)bytes);
    cleanToPoc(mem->getBytesNoCopy(), (size_t)bytes);
    uint32_t iova = 0;
    const int rc = mapPrepared(mem, 0, bytes, 4096, &iova);
    if (rc) { mem->complete(); mem->release(); return rc; }
    *b = {mem, iova, 0, bytes, mem->getBytesNoCopy(), nullptr};
    native_pong_video_stats[17] = native_pong_video_stats[17] + 1;
    return 0;
}

int QcomIrisDeviceMap(IOMemoryDescriptor *mem, uint64_t offset, uint64_t length, QcomIrisBuffer *b) {
    *b = {};
    if (!mem || !length || offset + length > mem->getLength() || offset + length < offset) return -EINVAL;
    const uint64_t first = offset & ~UINT64_C(4095), end = (offset + length + 4095) & ~UINT64_C(4095);
    if (mem->prepare(kIODirectionInOut) != kIOReturnSuccess) return -ENOMEM;
    mem->retain();
    uint32_t iova = 0;
    const int rc = mapPrepared(mem, first, end > mem->getLength() ? mem->getLength() : end, 4096, &iova);
    if (rc) { mem->complete(kIODirectionInOut); mem->release(); return rc; }
    *b = {mem, iova, first, end - first, nullptr, nullptr};
    native_pong_video_stats[17] = native_pong_video_stats[17] + 1;
    return 0;
}

void QcomIrisDeviceRelease(QcomIrisBuffer *b) {
    if (!b->memory) return;
    if (qcom_iris_mmu_unmap(&v.mmu, b->iova, (b->bytes + 4095) & ~UINT64_C(4095))) { *b = {}; return; }
    b->memory->complete(kIODirectionInOut);
    b->memory->release();
    native_pong_video_stats[17] = native_pong_video_stats[17] - 1;
    *b = {};
}

int QcomIrisDeviceSend(const void *message, uint32_t size) { return qcom_iris_core_send(&v.core, message, size); }
bool QcomIrisDeviceWait(struct qcom_iris_session *s, unsigned ms) {
    uint64_t dl;
    clock_interval_to_deadline(ms, kMillisecondScale, &dl);
    while (!s->responded && s->state != QcomIrisError && mach_absolute_time() < dl)
        IOLockSleepDeadline(v.lock, s, dl, THREAD_UNINT);
    return s->responded;
}
void QcomIrisDeviceSignal(struct qcom_iris_session *s) { IOLockWakeup(v.lock, s, false); }

int QcomIrisDeviceAllocateInternal(uint32_t bytes, uint64_t *device_addr, void **handle) {
    QcomIrisBuffer *b = IOMallocType(QcomIrisBuffer);
    if (!b) return -ENOMEM;
    const int rc = QcomIrisDeviceAllocate(bytes, b);
    if (rc) { IOFreeType(b, QcomIrisBuffer); return rc; }
    *device_addr = b->iova;
    *handle = b;
    return 0;
}
void QcomIrisDeviceReleaseInternal(void *handle) {
    auto *b = static_cast<QcomIrisBuffer *>(handle);
    if (!b) return;
    QcomIrisDeviceRelease(b);
    IOFreeType(b, QcomIrisBuffer);
}

extern "C" void qcom_iris_video_publish(void) {
    if (!vt_paravirt_attach) return;
    const int rc = vt_paravirt_attach();
    native_pong_vtpv_stats[0] = rc ? -1 : 1;
    IOLog("PongIris: VideoToolbox paravirt publish rc=%d\n", rc);
}

extern "C" void pong_video_boot_sample(void) {
    if (!&vt_paravirt_stage) return;
    IOLog("PongIris VT: st=%u open=%u close=%u msg=%u ref=%u sent=%u drop=%u bfail=%u ncall=%u nres=%#x sel=%u/%u/%u/%u/%u\n",
          vt_paravirt_stage, vt_paravirt_opens, vt_paravirt_closes, vt_paravirt_messages,
          vt_paravirt_refused, vt_paravirt_sent, vt_paravirt_dropped, vt_paravirt_buffer_fail,
          vt_paravirt_notify_calls, vt_paravirt_notify_result,
          vt_paravirt_selectors[0], vt_paravirt_selectors[1], vt_paravirt_selectors[2],
          vt_paravirt_selectors[3], vt_paravirt_selectors[4]);
    if (&vt_host_sessions) {
        IOLog("PongIris HOST: sess=%u in=%u out=%u err=%u(%u/%d) unk=%u(%#x) iris_state=%d rec=%d susp=%d\n",
              vt_host_sessions, vt_host_frames_in, vt_host_frames_out,
              vt_host_errors, vt_host_error_stage, vt_host_error_value,
              vt_host_unknown, vt_host_last_unknown,
              native_pong_video_stats[5], native_pong_video_stats[7], native_pong_video_stats[8]);
    }
    if (&iris_media_stats) {
        IOLog("PongIris MEDIA: open=%u close=%u srcchg=%u unsup=%u fail=%u(%#x) drop=%u depth=%u wh=%#x qin=%u qout=%u dq=%u errb=%u ioc=%#x\n",
              iris_media_stats[0], iris_media_stats[1], iris_media_stats[2], iris_media_stats[3],
              iris_media_stats[4], iris_media_stats[5], iris_media_stats[6], iris_media_stats[7],
              iris_media_stats[8], iris_media_stats[9], iris_media_stats[10], iris_media_stats[11],
              iris_media_stats[12], iris_media_stats[13]);
    }
    if (&vt_paravirt_log && vt_paravirt_messages) {
        const uint32_t total = vt_paravirt_messages;
        const uint32_t start = total > 8 ? total - 8 : 0;
        for (uint32_t i = start; i < total; ++i) {
            const auto &r = vt_paravirt_log[i % 32];
            const uint32_t t = r.type;
            IOLog("PongIris MSG[%u]: pid=%u '%c%c%c%c' fl=%#x len=%u surf=%u\n",
                  r.seq, r.pid, char(t >> 24), char(t >> 16), char(t >> 8), char(t),
                  r.flags, r.length, r.surface_count);
        }
    }
}

extern "C" void pong_video_probe(void) {
    unsigned enabled = 0;
    PE_parse_boot_argn("pong_video", &enabled, sizeof(enabled));
    if (!enabled) return;
    static uint32_t started = 0;
    if (__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) return;
    thread_t t = nullptr;
    if (kernel_thread_start(irisWorker, nullptr, &t) == KERN_SUCCESS && t) thread_deallocate(t);
}
