// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong SM8475 (CAPE, soc_id=530) CDSP / Hexagon HTP v69 remoteproc bring-up
// and GLINK client bridge (PianoCdspGlink.h ABI for FastRPC).
//
// Hardware facts (verified against Pong pong-android-boot.dts and modem_b cdsp.mdt):
//   - remoteproc-cdsp@32300000 (qcom,cape-cdsp-pas -> sm8350_cdsp_resource):
//     single-image PAS 18 (no cdsp_dtb), crash_reason_smem = 601 (global).
//   - Carveout cdsp_region@89900000 + 0x2000000 (32 MiB, reserved in board.toml).
//     cdsp.mdt is relocatable ELF32 Hexagon v69 (e_flags=0x69, LOAD span 0x2000000).
//   - SMEM 0x80900000 / 2 MiB, APSS 0 / CDSP 5, TCSR mutex slot 3 (0x1f43000).
//   - SMP2P in 94 ("slave-kernel"), out 432 ("master-kernel").
//   - IPCC client 6, signal 0 (GLINK), signal 2 (SMP2P).
//   - GLINK SMEM items 478 (desc), 479 (TX), 480 (RX), fifo 0x4000.
//   - Proxy rails: cx.lvl + mxc.lvl (fallback mx.lvl) via cmd-db + Pong RPMh.
//   - Load state: AOSS QMP "{class: image, res: load_state, name: cdsp, val: on}"
//     dispatched through PongAdsp (single AOP mailbox owner).
//   - Firmware loaded strictly read-only from LUN4 modem_b:/image/cdsp.{mdt,bXX}
//     (fallback modem_a) via native_ufs_part_find/read + FatVolume. No firmware
//     embedded in boot.img or committed to git.
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>
#include <string.h>

extern "C" {
#include "FatVolume.h"
#include "PianoCdspGlink.h"
#include "PongPlatformResources.h"
#include "QcomGlink.h"
#include "QcomRpmh.h"
#include "QcomScm.h"
#include "QcomSmem.h"
#include "QcomSmp2p.h"
int native_ufs_part_find(const char *name, uint32_t *lun, uint64_t *first, uint64_t *blocks);
int native_ufs_part_read(uint32_t lun, uint64_t lba, uint32_t blocks, void *dst);
int pong_adsp_cdsp_load_state(int on);
bool pong_adsp_running(void);
void pong_macos_fastrpc_start(void);
void pong_macos_ane_start(void);
}

SYSCTL_DECL(_machdep);

namespace {
constexpr uint64_t kSmem = 0x80900000ull, kSmemSize = 0x200000ull;
constexpr uint64_t kMutex = 0x1f40000ull + 3ull * 0x1000ull;
constexpr uint64_t kCmdDb = 0x80860000ull, kCmdDbSize = 0x20000ull;
constexpr uint64_t kCdspBase = 0x89900000ull, kCdspSize = 0x2000000ull;
constexpr uint64_t kMetaFallbackBase = 0x9ee08000ull, kMetaFallbackSize = 0x8000ull;

constexpr uint32_t kPasCdsp = 18u;
constexpr uint32_t kRemotePid = 5u;
constexpr uint32_t kItemIn = 94u, kItemOut = 432u, kItemCrash = 601u;
constexpr uint32_t kItemGlinkDesc = 478u, kItemGlinkTx = 479u, kItemGlinkRx = 480u;
constexpr uint32_t kGlinkFifo = 0x4000u;
constexpr uint32_t kIpccCdsp = 6u;

constexpr uint32_t kFatal = 1u << 0, kReady = 1u << 1, kHandover = 1u << 2;
constexpr uint32_t kEvSmp2p = 1u, kEvGlink = 2u, kEvSend = 4u;

constexpr unsigned kMaxClients = 4u;
constexpr unsigned kTxQueue = 16u;
constexpr uint32_t kMaxTxMsg = 4096u;
constexpr uint32_t kMaxPhdrs = 32u;

enum Stage : int32_t {
    StNone = 0,
    StMapped = 1,
    StFirmware = 2,
    StSmp2p = 3,
    StDoorbells = 4,
    StLoadState = 5,
    StRails = 6,
    StMeta = 7,
    StPasInit = 8,
    StPasMem = 9,
    StSegments = 10,
    StPasAuth = 11,
    StReady = 12,
    StGlink = 13,
    StHandover = 14,
};

struct Win {
    IOMemoryMap *map = nullptr;
    volatile uint8_t *va = nullptr;
    size_t bytes = 0;
    bool open(uint64_t pa, size_t len, IOOptionBits cache = kIOMapInhibitCache) {
        IODeviceMemory *m = IODeviceMemory::withRange(pa, len);
        map = m ? m->map(kIOMapAnywhere | cache) : nullptr;
        if (m) m->release();
        va = map ? reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress()) : nullptr;
        bytes = len;
        return va != nullptr;
    }
    void close() { if (map) map->release(); map = nullptr; va = nullptr; bytes = 0; }
    uint32_t r(size_t off) const { return *reinterpret_cast<volatile uint32_t *>(va + off); }
    void w(size_t off, uint32_t v) const {
        *reinterpret_cast<volatile uint32_t *>(va + off) = v;
        __asm__ volatile("dsb sy" ::: "memory");
    }
};

uintptr_t cacheLineBytes() {
    uint64_t ctr = 0;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    return uintptr_t(4) << ((ctr >> 16) & 15);
}
void cleanToPoc(const void *start, size_t len) {
    const uintptr_t line = cacheLineBytes();
    const uintptr_t end = reinterpret_cast<uintptr_t>(start) + len;
    __asm__ volatile("dsb sy" ::: "memory");
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1); a < end; a += line)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

void copyOut(volatile uint8_t *to, const uint8_t *from, uint64_t n) {
    while (n && (reinterpret_cast<uintptr_t>(to) & 7u)) { *to++ = *from++; --n; }
    for (; n >= 8; n -= 8, to += 8, from += 8) {
        uint64_t v = 0;
        memcpy(&v, from, 8);
        *reinterpret_cast<volatile uint64_t *>(to) = v;
    }
    while (n--) *to++ = *from++;
}
void zeroOut(volatile uint8_t *to, uint64_t n) {
    while (n && (reinterpret_cast<uintptr_t>(to) & 7u)) { *to++ = 0; --n; }
    for (; n >= 8; n -= 8, to += 8) *reinterpret_cast<volatile uint64_t *>(to) = 0;
    while (n--) *to++ = 0;
}

struct ScmResult { int64_t x0; uint64_t x1; };
ScmResult scm(uint32_t cmd, uint32_t args, uint64_t a0, uint64_t a1, uint64_t a2) {
    ScmResult result = {-1, 0};
    if (!pong_scm_call_lock()) return result;
    for (int tries = 0; tries < 100; ++tries) {
        uint64_t fn = qcom_scm_fn(QCOM_SCM_SVC_PIL, cmd), session = 0;
        for (unsigned resumes = 0;; ) {
            register uint64_t x0 __asm__("x0") = fn;
            register uint64_t x1 __asm__("x1") = args;
            register uint64_t x2 __asm__("x2") = a0;
            register uint64_t x3 __asm__("x3") = a1;
            register uint64_t x4 __asm__("x4") = a2;
            register uint64_t x5 __asm__("x5") = 0;
            register uint64_t x6 __asm__("x6") = session;
            register uint64_t x7 __asm__("x7") = 0;
            __asm__ volatile("smc #0"
                             : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7)
                             :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
            result = {int64_t(x0), x1};
            if (int64_t(x0) != QCOM_SCM_INTERRUPTED || ++resumes > 100000) break;
            fn = QCOM_SCM_INTERRUPTED;
            session = x6;
        }
        if (result.x0 != QCOM_SCM_V2_EBUSY) break;
        IOSleep(30);
    }
    pong_scm_call_unlock();
    return result;
}
bool scmOk(const ScmResult &r) { return r.x0 == 0 && r.x1 == 0; }

// ---- FAT32 firmware reader over read-only LUN4 (modem_b -> modem_a fallback) ----
struct ModemPart {
    uint32_t lun;
    uint64_t first, blocks, cached;
    FatVolume vol;
    uint8_t block[4096];
};
int modemRead(void *ctx, uint64_t off, void *to, size_t len) {
    auto *p = static_cast<ModemPart *>(ctx);
    const uint64_t total = p->blocks * 4096ull;
    if (off > total || len > total - off) return -1;
    uint8_t *out = static_cast<uint8_t *>(to);
    while (len) {
        const uint64_t lba = off / 4096ull;
        const size_t in = size_t(off % 4096ull);
        if (!in && len >= 4096u) {
            const uint32_t n = uint32_t((len / 4096u) > 64u ? 64u : (len / 4096u));
            if (!native_ufs_part_read(p->lun, p->first + lba, n, out)) return -1;
            out += size_t(n) * 4096u;
            off += uint64_t(n) * 4096u;
            len -= size_t(n) * 4096u;
            continue;
        }
        if (p->cached != lba) {
            p->cached = UINT64_MAX;
            if (!native_ufs_part_read(p->lun, p->first + lba, 1, p->block)) return -1;
            p->cached = lba;
        }
        const size_t take = (4096u - in) < len ? (4096u - in) : len;
        memcpy(out, p->block + in, take);
        out += take;
        off += take;
        len -= take;
    }
    return 0;
}

struct ElfPhdr32 {
    uint32_t p_type, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_flags, p_align;
};
uint16_t rd16(const uint8_t *p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t rd32(const uint8_t *p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

// ---- Driver state ----
volatile uint32_t gStarted, gPending, gUp, gFastRpcClients;
volatile int32_t gStage, gErr, gLastScmX0, gLastScmX1;
volatile uint32_t gSlaveBits, gHandoverDone, gGlinkAgreed;
volatile uint64_t gIrqWakes, gSmp2pIrqs, gPollFallbacks;
volatile uint32_t gIrqArmed;
volatile uint32_t gCdspLoadStateOk;
char gCrashReason[96];
char gSourcePart[16];
uint32_t gSegmentsLoaded;
uint32_t gMdtBytes;
uint32_t gBringupMs;
uint32_t gCxIdx, gMxIdx;

Win gSmemW, gMutex;
QcomSmem gSmem;
QcomSmemPartition gPart;
QcomSmp2p gP2p;
int gStopEntry = -1;
QcomGlink gGlink;
bool gGlinkInit;

struct TxMsg { uint32_t len; uint8_t data[kMaxTxMsg]; };
struct GlinkClientSlot {
    bool used, openReq, closeReq, isOpen, rxAttached;
    char name[QCOM_GLINK_NAME];
    uint32_t intentSize, intentCount;
    uint8_t *storage;
    PianoCdspGlinkClient cb;
    void *ctx;
    QcomGlinkChannel *ch;
    uint32_t qHead, qTail, qCount;
    int32_t sendResult;
    uint8_t txBufs[kTxQueue][kMaxTxMsg];
    uint32_t txLens[kTxQueue];
};
IOLock *gBridgeLock;
GlinkClientSlot gClients[kMaxClients];

void setStage(int32_t st, int32_t err = 0) {
    __atomic_store_n(&gStage, st, __ATOMIC_RELEASE);
    if (err) __atomic_store_n(&gErr, err, __ATOMIC_RELEASE);
    IOLog("PongCdsp: stage=%d err=%d\n", st, err);
}

void wake(uint32_t bits) {
    __atomic_fetch_or(&gPending, bits, __ATOMIC_RELEASE);
    thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gPending)));
}
void ipccIrq(void *ctx) {
    const uint32_t b = uint32_t(uintptr_t(ctx));
    if (b & kEvGlink) __atomic_fetch_add(&gIrqWakes, 1, __ATOMIC_RELAXED);
    if (b & kEvSmp2p) __atomic_fetch_add(&gSmp2pIrqs, 1, __ATOMIC_RELAXED);
    wake(b);
}
void kickGlink(void *) { (void)pong_ipcc_send(kIpccCdsp, QCOM_IPCC_SIGNAL_GLINK_QMP); }

bool lockSmem() {
    if (!pong_smem_local_lock()) return false;
    for (int i = 0; i < 10000; ++i) {
        gMutex.w(0, 1);
        if (gMutex.r(0) == 1) return true;
        IODelay(10);
    }
    pong_smem_local_unlock();
    return false;
}
void unlockSmem() {
    gMutex.w(0, 0);
    pong_smem_local_unlock();
}
volatile uint8_t *smemItem(uint16_t id, uint32_t *size = nullptr) {
    uint32_t at = 0, sz = 0;
    if (qcom_smem_find(&gSmem, &gPart, id, &at, &sz) != QcomSmemOk) return nullptr;
    if (size) *size = sz;
    return gSmemW.va + at;
}
void readCrashReason() {
    QcomSmemPartition glob = {};
    uint32_t at = 0, sz = 0;
    if (qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_GLOBAL, QCOM_SMEM_HOST_GLOBAL, &glob) != QcomSmemOk) return;
    if (qcom_smem_find(&gSmem, &glob, kItemCrash, &at, &sz) != QcomSmemOk || !sz) return;
    const uint32_t n = sz < (sizeof gCrashReason - 1) ? sz : uint32_t(sizeof gCrashReason - 1);
    for (uint32_t i = 0; i < n; ++i) {
        const char c = char(gSmemW.va[at + i]);
        if (!c) { gCrashReason[i] = 0; return; }
        gCrashReason[i] = (c >= 32 && c < 127) ? c : '.';
    }
    gCrashReason[n] = 0;
}

void initGlinkAfterReady() {
    if (gGlinkInit) return;
    uint32_t descSz = 0, txSz = 0;
    if (lockSmem()) {
        (void)qcom_smem_alloc(&gSmem, &gPart, kItemGlinkDesc, 32);
        (void)qcom_smem_alloc(&gSmem, &gPart, kItemGlinkTx, kGlinkFifo);
        unlockSmem();
    }
    volatile uint8_t *desc = smemItem(kItemGlinkDesc, &descSz);
    volatile uint8_t *tx = smemItem(kItemGlinkTx, &txSz);
    if (desc && descSz >= 16 && tx && txSz >= kGlinkFifo) {
        volatile uint32_t *dw = reinterpret_cast<volatile uint32_t *>(desc);
        const QcomGlinkFifo txF = {&dw[1], &dw[0], tx, txSz};
        const QcomGlinkFifo rxF = {&dw[3], &dw[2], nullptr, 0};
        qcom_glink_init(&gGlink, txF, rxF, kickGlink, nullptr);
        gGlinkInit = true;
        IOLog("PongCdsp: GLINK initialized after READY (descSz=%u txSz=%u)\n", descSz, txSz);
    } else {
        IOLog("PongCdsp: GLINK alloc incomplete desc=%p(%u) tx=%p(%u)\n", desc, descSz, tx, txSz);
    }
}

void slotState(void *ctx, QcomGlinkChannel *, int up) {
    auto *s = static_cast<GlinkClientSlot *>(ctx);
    if (!s) return;
    IOLockLock(gBridgeLock);
    s->isOpen = (up != 0);
    const auto cb = s->cb.state;
    void *cctx = s->ctx;
    IOLockUnlock(gBridgeLock);
    if (up) IOLog("PongCdsp: glink channel '%s' UP\n", s->name);
    else IOLog("PongCdsp: glink channel '%s' DOWN\n", s->name);
    if (cb) cb(cctx, up);
}
void slotRecv(void *ctx, QcomGlinkChannel *, const uint8_t *data, uint32_t len) {
    auto *s = static_cast<GlinkClientSlot *>(ctx);
    if (!s) return;
    const auto cb = s->cb.receive;
    void *cctx = s->ctx;
    if (cb) cb(cctx, data, len);
}

void serviceSmp2p() {
    uint32_t sz = 0;
    if (!gP2p.in) {
        volatile uint8_t *in = smemItem(kItemIn, &sz);
        if (in && sz >= QCOM_SMP2P_ITEM_BYTES &&
            qcom_smp2p_check_in(reinterpret_cast<const volatile uint32_t *>(in), 0, kRemotePid) == 0) {
            gP2p.in = reinterpret_cast<volatile uint32_t *>(in);
        }
    }
    if (!gP2p.in) return;
    uint32_t value = 0, changed = 0;
    if (qcom_smp2p_service(&gP2p, "slave-kernel", &value, &changed)) {
        (void)pong_ipcc_send(kIpccCdsp, QCOM_IPCC_SIGNAL_SMP2P);
    }
    if (changed || !__atomic_load_n(&gSlaveBits, __ATOMIC_RELAXED)) {
        __atomic_store_n(&gSlaveBits, value, __ATOMIC_RELEASE);
        if (changed) IOLog("PongCdsp: slave-kernel bits=%#x (changed=%#x)\n", value, changed);
    }
    if (value & kFatal) {
        readCrashReason();
        IOLog("PongCdsp: FATAL from CDSP bits=%#x crash='%s'\n", value, gCrashReason);
        __atomic_store_n(&gUp, 0u, __ATOMIC_RELEASE);
        setStage(-StReady, EIO);
    }
}

uint32_t gSeenUnknownOpens;

void serviceGlink() {
    if (!gGlinkInit) return;
    if (!gGlink.rx.data) {
        uint32_t rsz = 0;
        volatile uint8_t *rx = smemItem(kItemGlinkRx, &rsz);
        if (rx && rsz >= kGlinkFifo) qcom_glink_set_rx(&gGlink, rx, rsz);
    }
    if (gGlink.rx.data) {
        (void)qcom_glink_poll(&gGlink);
    }
    if (gGlink.unknown_opens != gSeenUnknownOpens) {
        gSeenUnknownOpens = gGlink.unknown_opens;
        IOLog("PongCdsp: glink pending opens=%u names='%s'\n", gGlink.unknown_opens, gGlink.unknown_names);
    }
    if (gGlink.broken && __atomic_load_n(&gUp, __ATOMIC_RELAXED)) {
        __atomic_store_n(&gUp, 0u, __ATOMIC_RELEASE);
        return;
    }
    if (gGlink.version_agreed && !__atomic_load_n(&gGlinkAgreed, __ATOMIC_RELAXED)) {
        __atomic_store_n(&gGlinkAgreed, 1u, __ATOMIC_RELEASE);
        __atomic_store_n(&gUp, 1u, __ATOMIC_RELEASE);
        setStage(StGlink, 0);
        IOLog("PongCdsp: GLINK version agreed (features=%#x), bridge UP (FastRPC ready to attach)\n", gGlink.features);
    }
    // Service pending opens / sends / closes (never hold gBridgeLock across qcom_glink_poll)
    for (unsigned i = 0; i < kMaxClients; ++i) {
        auto &s = gClients[i];
        IOLockLock(gBridgeLock);
        const bool used = s.used;
        const bool openReq = s.openReq;
        const bool closeReq = s.closeReq;
        if (openReq && gGlink.version_agreed && !s.ch) {
            s.openReq = false;
            const QcomGlinkClient glue = {slotState, slotRecv};
            char name[QCOM_GLINK_NAME];
            strlcpy(name, s.name, sizeof name);
            uint32_t isz = s.intentSize, icnt = s.intentCount;
            uint8_t *st = s.storage;
            IOLockUnlock(gBridgeLock);
            QcomGlinkChannel *ch = qcom_glink_channel(&gGlink, name, isz, icnt, st, &glue, &s, 1);
            IOLockLock(gBridgeLock);
            s.ch = ch;
            IOLockUnlock(gBridgeLock);
            if (ch) {
                IOLog("PongCdsp: glink open '%s' lcid=%u adopted=%u rcid=%u late=%u\n",
                      name, ch->lcid, ch->ack_due, ch->rcid, gGlink.late_opens);
                if (gGlink.rx.data) (void)qcom_glink_poll(&gGlink);
            }
            continue;
        }
        if (closeReq) {
            QcomGlinkChannel *ch = s.ch;
            IOLockUnlock(gBridgeLock);
            if (ch && qcom_glink_unregister(&gGlink, ch, 1) == QcomGlinkAgain) {
                continue;
            }
            IOLockLock(gBridgeLock);
            s.closeReq = false;
            s.isOpen = false;
            s.used = false;
            s.cb = {};
            s.ctx = nullptr;
            s.ch = nullptr;
            s.qCount = s.qHead = s.qTail = 0;
            IOLockWakeup(gBridgeLock, &s, false);
            IOLockUnlock(gBridgeLock);
            continue;
        }
        if (used && s.ch && s.isOpen && s.qCount > 0) {
            const uint32_t idx = s.qHead;
            const uint32_t len = s.txLens[idx];
            QcomGlinkChannel *ch = s.ch;
            IOLockUnlock(gBridgeLock);
            const int rc = qcom_glink_send(&gGlink, ch, s.txBufs[idx], len);
            if (rc == QcomGlinkOk) {
                if (gGlink.rx.data) (void)qcom_glink_poll(&gGlink);
                IOLockLock(gBridgeLock);
                s.qHead = (s.qHead + 1) % kTxQueue;
                --s.qCount;
                s.sendResult = 0;
                IOLockWakeup(gBridgeLock, &s, false);
                IOLockUnlock(gBridgeLock);
            }
            continue;
        }
        IOLockUnlock(gBridgeLock);
    }
}

bool dropProxyVotes(const QcomRpmhResource &cx, const QcomRpmhResource &mx) {
    bool ok = true;
    if (cx.address) ok = pong_rpmh_vote(cx.address, 0) && ok;
    if (mx.address) ok = pong_rpmh_vote(mx.address, 0) && ok;
    return ok;
}

void cdspWorker(void *, wait_result_t) {
    const uint64_t tStart = mach_absolute_time();
    uint32_t delaySec = 12, stopAfter = 0;
    PE_parse_boot_argn("pong_cdsp_delay", &delaySec, sizeof delaySec);
    PE_parse_boot_argn("pong_cdsp_stop", &stopAfter, sizeof stopAfter);
    if (delaySec > 60) delaySec = 60;
    IOLog("PongCdsp: worker started (delay=%us stop_after=%u)\n", delaySec, stopAfter);
    IOSleep(delaySec * 1000);

    // Wait for PongAdsp (single owner of AOSS QMP mailbox 0xc300000)
    bool adspReady = false;
    for (unsigned i = 0; i < 150; ++i) {
        if (pong_adsp_running()) { adspReady = true; break; }
        IOSleep(100);
    }
    if (!adspReady) {
        setStage(-StLoadState, ENOTCONN);
        thread_terminate(current_thread());
        return;
    }

    if (!gSmemW.open(kSmem, kSmemSize) || !gMutex.open(kMutex, 0x1000)) {
        setStage(-StMapped, ENOMEM);
        thread_terminate(current_thread());
        return;
    }
    gSmem = {gSmemW.va, uint32_t(kSmemSize)};
    setStage(StMapped);
    if (stopAfter == StMapped) { IOLog("PongCdsp: stopped after stage %u\n", stopAfter); thread_terminate(current_thread()); return; }
    IOLog("PongCdsp: probing LUN4 modem_b/modem_a...\n");

    // Open modem_b (fallback modem_a) read-only via LUN4 GPT + FatVolume
    auto *mp = static_cast<ModemPart *>(IOMallocZeroData(sizeof(ModemPart)));
    if (!mp) { setStage(-StFirmware, ENOMEM); thread_terminate(current_thread()); return; }
    bool mounted = false;
    static const char *const kModemParts[] = {"modem_b", "modem_a"};
    for (const char *name : kModemParts) {
        for (unsigned tries = 0; tries < 25; ++tries) {
            if (native_ufs_part_find(name, &mp->lun, &mp->first, &mp->blocks) && mp->blocks) {
                mp->cached = UINT64_MAX;
                if (fat_mount(&mp->vol, mp->blocks * 4096ull, modemRead, mp) == FatOk) {
                    strlcpy(gSourcePart, name, sizeof gSourcePart);
                    mounted = true;
                    break;
                }
                break;
            }
            IOSleep(200);
        }
        if (mounted) break;
    }
    if (!mounted) {
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, ENOENT);
        thread_terminate(current_thread());
        return;
    }

    FatFile mdtFile = {};
    if (fat_open(&mp->vol, "image/cdsp.mdt", &mdtFile) != FatOk || mdtFile.size < 52 || mdtFile.size > kMetaFallbackSize) {
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, ENOENT);
        thread_terminate(current_thread());
        return;
    }
    uint8_t *mdtBuf = static_cast<uint8_t *>(IOMallocData(size_t(mdtFile.size)));
    if (!mdtBuf || fat_read(&mp->vol, &mdtFile, 0, mdtBuf, size_t(mdtFile.size)) != FatOk) {
        if (mdtBuf) IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, EIO);
        thread_terminate(current_thread());
        return;
    }
    gMdtBytes = mdtFile.size;
    // Validate ELF32 Hexagon header
    if (memcmp(mdtBuf, "\x7f""ELF", 4) || mdtBuf[4] != 1 || mdtBuf[5] != 1) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, EFTYPE);
        thread_terminate(current_thread());
        return;
    }
    const uint32_t phoff = rd32(mdtBuf + 28);
    const uint16_t phentsz = rd16(mdtBuf + 42), phnum = rd16(mdtBuf + 44);
    if (!phnum || phnum > kMaxPhdrs || phentsz < 32 || uint64_t(phoff) + uint64_t(phnum) * phentsz > mdtFile.size) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, EFTYPE);
        thread_terminate(current_thread());
        return;
    }
    ElfPhdr32 ph[kMaxPhdrs] = {};
    uint32_t lo = UINT32_MAX, hi = 0;
    for (unsigned i = 0; i < phnum; ++i) {
        const uint8_t *e = mdtBuf + phoff + i * phentsz;
        ph[i] = {rd32(e), rd32(e + 4), rd32(e + 8), rd32(e + 12), rd32(e + 16), rd32(e + 20), rd32(e + 24), rd32(e + 28)};
        if (ph[i].p_type == 1 && ph[i].p_memsz) {
            if (ph[i].p_paddr < lo) lo = ph[i].p_paddr;
            if (uint64_t(ph[i].p_paddr) + ph[i].p_memsz > hi) hi = uint32_t(ph[i].p_paddr + ph[i].p_memsz);
        }
    }
    if (lo == UINT32_MAX || hi <= lo || uint64_t(hi - lo) > kCdspSize) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StFirmware, EFBIG);
        thread_terminate(current_thread());
        return;
    }
    const uint64_t span = uint64_t(hi - lo);
    IOLog("PongCdsp: opened %s:/image/cdsp.mdt (%u bytes, %u phdrs, span=%#llx, e_flags=%#x)\n",
          gSourcePart, mdtFile.size, phnum, (unsigned long long)span, rd32(mdtBuf + 36));
    setStage(StFirmware);
    if (stopAfter == StFirmware) { IOLog("PongCdsp: stopped after stage %u\n", stopAfter); IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }

    // SMEM + SMP2P setup
    if (qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_APPS, kRemotePid, &gPart) != QcomSmemOk) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StSmp2p, ENODEV);
        thread_terminate(current_thread());
        return;
    }
    int rc = -1;
    if (lockSmem()) {
        rc = qcom_smem_alloc(&gSmem, &gPart, kItemOut, QCOM_SMP2P_ITEM_BYTES);
        unlockSmem();
    }
    uint32_t outSz = 0;
    volatile uint8_t *out = (rc == QcomSmemOk || rc == QcomSmemExists) ? smemItem(kItemOut, &outSz) : nullptr;
    IOLog("PongCdsp: alloc 432 rc=%d outSz=%u part(off=%#x sz=%#x h0=%u h1=%u)\n",
          rc, outSz, gPart.offset, gPart.size, gPart.host0, gPart.host1);
    if (!out || outSz < QCOM_SMP2P_ITEM_BYTES) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StSmp2p, rc ? rc : ENODEV);
        thread_terminate(current_thread());
        return;
    }
    qcom_smp2p_init_out(&gP2p, reinterpret_cast<volatile uint32_t *>(out), 0, kRemotePid);
    gStopEntry = qcom_smp2p_add_entry(&gP2p, "master-kernel");
    if (gStopEntry < 0) {
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StSmp2p, EIO);
        thread_terminate(current_thread());
        return;
    }
    setStage(StSmp2p);

    // IPCC doorbells
    const int s0 = pong_ipcc_subscribe(kIpccCdsp, QCOM_IPCC_SIGNAL_SMP2P, ipccIrq, reinterpret_cast<void *>(uintptr_t(kEvSmp2p)));
    const int s1 = pong_ipcc_subscribe(kIpccCdsp, QCOM_IPCC_SIGNAL_GLINK_QMP, ipccIrq, reinterpret_cast<void *>(uintptr_t(kEvGlink)));
    const bool sk = pong_ipcc_send(kIpccCdsp, QCOM_IPCC_SIGNAL_SMP2P);
    IOLog("PongCdsp: IPCC subscribe client=%u smp2p=%d glink=%d kick=%d\n", kIpccCdsp, s0, s1, sk ? 1 : 0);
    __atomic_store_n(&gIrqArmed, (s0 == 0 && s1 == 0) ? 1u : 0u, __ATOMIC_RELEASE);
    setStage(StDoorbells);
    if (stopAfter == StDoorbells) { IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }
    IOLog("PongCdsp: requesting AOSS load_state cdsp=on...\n");

    // AOSS QMP load_state = on via PongAdsp
    int lr = EAGAIN;
    for (unsigned i = 0; i < 150; ++i) {
        lr = pong_adsp_cdsp_load_state(1);
        if (lr != EAGAIN) break;
        IOSleep(20);
    }
    if (lr != 0) {
        IOLog("PongCdsp: AOSS load_state cdsp=on rc=%d (continuing carefully? aborting)\n", lr);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StLoadState, lr);
        thread_terminate(current_thread());
        return;
    }
    __atomic_store_n(&gCdspLoadStateOk, 1u, __ATOMIC_RELEASE);
    setStage(StLoadState);

    // Proxy power domain votes: cx.lvl + mxc.lvl (fallback mx.lvl)
    Win db = {};
    QcomRpmhResource cx = {}, mx = {};
    uint32_t cxIdx = 0, mxIdx = 0;
    bool railsOk = false;
    if (db.open(kCmdDb, kCmdDbSize)) {
        uint8_t *dbCopy = static_cast<uint8_t *>(IOMallocData(kCmdDbSize));
        if (dbCopy) {
            for (size_t i = 0; i < kCmdDbSize; i += 4) {
                const uint32_t w = db.r(i);
                memcpy(dbCopy + i, &w, 4);
            }
            const bool haveCx = (qcom_cmd_db_find(dbCopy, kCmdDbSize, "cx.lvl", &cx) == 0);
            const bool haveMx = (qcom_cmd_db_find(dbCopy, kCmdDbSize, "mxc.lvl", &mx) == 0) ||
                                (qcom_cmd_db_find(dbCopy, kCmdDbSize, "mx.lvl", &mx) == 0);
            QcomRpmhResource xo = {}, mxPlain = {};
            const bool haveXo = (qcom_cmd_db_find(dbCopy, kCmdDbSize, "xo.lvl", &xo) == 0);
            const bool haveMxPlain = (qcom_cmd_db_find(dbCopy, kCmdDbSize, "mx.lvl", &mxPlain) == 0);
            const int cxRc = haveCx ? qcom_rpmh_level_index(&cx, 384, &cxIdx) : -1;
            const int mxRc = haveMx ? qcom_rpmh_level_index(&mx, 384, &mxIdx) : -1;
            uint32_t mxpIdx = 0;
            const int mxpRc = haveMxPlain ? qcom_rpmh_level_index(&mxPlain, 384, &mxpIdx) : -1;
            IOLog("PongCdsp: cmd-db cx=%d(addr=%#x,cnt=%u,idx=%u,lvl=%u,rc=%d) mxc=%d(addr=%#x,cnt=%u,idx=%u,lvl=%u,rc=%d) mx=%d(%#x,%u) xo=%d(%#x)\n",
                  haveCx ? 1 : 0, cx.address, cx.level_count, cxIdx, cxIdx < cx.level_count ? cx.levels[cxIdx] : 0u, cxRc,
                  haveMx ? 1 : 0, mx.address, mx.level_count, mxIdx, mxIdx < mx.level_count ? mx.levels[mxIdx] : 0u, mxRc,
                  haveMxPlain ? 1 : 0, mxPlain.address, mxpIdx, haveXo ? 1 : 0, xo.address);
            bool extraOk = true;
            if (haveXo) extraOk = pong_rpmh_vote(xo.address, 3) && extraOk;
            if (haveMxPlain && mxpRc == 0 && mxPlain.address != mx.address) extraOk = pong_rpmh_vote(mxPlain.address, mxpIdx) && extraOk;
            QcomRpmhResource co0 = {};
            const bool haveCo0 = (qcom_cmd_db_find(dbCopy, kCmdDbSize, "CO0", &co0) == 0);
            const bool co0Ok = haveCo0 && pong_rpmh_vote(co0.address, 0x60000001u);
            IOLog("PongCdsp: extra votes (xo+mx) ok=%d co0=%d(addr=%#x,ok=%d)\n",
                  extraOk ? 1 : 0, haveCo0 ? 1 : 0, co0.address, co0Ok ? 1 : 0);
            if (haveCx && haveMx && cxRc == 0 && mxRc == 0 &&
                pong_rpmh_vote(cx.address, cxIdx) &&
                pong_rpmh_vote(mx.address, mxIdx)) {
                railsOk = true;
                gCxIdx = cxIdx;
                gMxIdx = mxIdx;
            }
            IOFreeData(dbCopy, kCmdDbSize);
        }
        db.close();
    }
    if (!railsOk) {
        (void)dropProxyVotes(cx, mx);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StRails, EIO);
        thread_terminate(current_thread());
        return;
    }
    setStage(StRails);
    if (stopAfter == StRails) { (void)dropProxyVotes(cx, mx); IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }

    // Stage metadata below 4 GiB for PAS_INIT_IMAGE
    const uint64_t metaBytes = mdtFile.size;
    IOBufferMemoryDescriptor *meta = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryHostPhysicallyContiguous), metaBytes, PAGE_SIZE);
    uint64_t mPhys = 0;
    bool mOk = false;
    if (meta && meta->prepare() == kIOReturnSuccess) {
        IOByteCount mSpan = 0;
        mPhys = meta->getPhysicalSegment(0, &mSpan, kIOMemoryMapperNone);
        uint8_t *mVa = static_cast<uint8_t *>(meta->getBytesNoCopy());
        if (mPhys && !(mPhys & 4095) && mSpan >= metaBytes && mPhys + metaBytes < (1ull << 32)) {
            memcpy(mVa, mdtBuf, size_t(metaBytes));
            cleanToPoc(mVa, size_t(metaBytes));
            mOk = true;
        }
    }
    Win fb = {};
    if (!mOk && metaBytes <= kMetaFallbackSize && fb.open(kMetaFallbackBase, kMetaFallbackSize, kIOMapInhibitCache)) {
        for (uint64_t i = 0; i < metaBytes; i += 4) {
            uint32_t w = 0;
            const size_t rem = size_t(metaBytes - i);
            memcpy(&w, mdtBuf + i, rem >= 4 ? 4 : rem);
            fb.w(size_t(i), w);
        }
        fb.close();
        mPhys = kMetaFallbackBase;
        mOk = true;
    }
    if (!mOk) {
        if (meta) { meta->complete(); meta->release(); }
        fb.close();
        (void)dropProxyVotes(cx, mx);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StMeta, ENOMEM);
        thread_terminate(current_thread());
        return;
    }
    setStage(StMeta);

    IOLog("PongCdsp: meta=%llu phys=%#llx fb=%u; calling PAS_SHUTDOWN(%u) then PAS_INIT_IMAGE\n",
          (unsigned long long)metaBytes, (unsigned long long)mPhys, mPhys == kMetaFallbackBase ? 1u : 0u, kPasCdsp);
    if (stopAfter == StMeta) { if (meta) { meta->complete(); meta->release(); } (void)dropProxyVotes(cx, mx); IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }
    const ScmResult preSd = scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPasCdsp, 0, 0);
    IOLog("PongCdsp: pre PAS_SHUTDOWN(%u) x0=%lld x1=%#llx\n", kPasCdsp, (long long)preSd.x0, (unsigned long long)preSd.x1);
    // PAS_INIT_IMAGE(18, mPhys)
    ScmResult sr = scm(QCOM_SCM_PAS_INIT_IMAGE, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0), kPasCdsp, mPhys, 0);
    IOLog("PongCdsp: PAS_INIT_IMAGE x0=%lld x1=%#llx\n", (long long)sr.x0, (unsigned long long)sr.x1);
    __atomic_store_n(&gLastScmX0, int32_t(sr.x0), __ATOMIC_RELAXED);
    __atomic_store_n(&gLastScmX1, int32_t(sr.x1), __ATOMIC_RELAXED);
    if (!scmOk(sr)) {
        IOLog("PongCdsp: PAS_INIT_IMAGE failed x0=%lld x1=%#llx\n", (long long)sr.x0, (unsigned long long)sr.x1);
        if (meta) { meta->complete(); meta->release(); }
        fb.close();
        (void)dropProxyVotes(cx, mx);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StPasInit, EACCES);
        thread_terminate(current_thread());
        return;
    }
    setStage(StPasInit);

    if (stopAfter == StPasInit) { if (meta) { meta->complete(); meta->release(); } (void)dropProxyVotes(cx, mx); IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }
    IOLog("PongCdsp: calling PAS_MEM_SETUP(%u, %#llx, %#llx)\n", kPasCdsp, (unsigned long long)kCdspBase, (unsigned long long)span);
    // PAS_MEM_SETUP(18, kCdspBase, span)
    sr = scm(QCOM_SCM_PAS_MEM_SETUP, qcom_scm_args(3, 0, 0, 0), kPasCdsp, kCdspBase, span);
    IOLog("PongCdsp: PAS_MEM_SETUP x0=%lld x1=%#llx\n", (long long)sr.x0, (unsigned long long)sr.x1);
    __atomic_store_n(&gLastScmX0, int32_t(sr.x0), __ATOMIC_RELAXED);
    __atomic_store_n(&gLastScmX1, int32_t(sr.x1), __ATOMIC_RELAXED);
    if (!scmOk(sr)) {
        IOLog("PongCdsp: PAS_MEM_SETUP failed x0=%lld x1=%#llx\n", (long long)sr.x0, (unsigned long long)sr.x1);
        if (meta) { meta->complete(); meta->release(); }
        fb.close();
        (void)dropProxyVotes(cx, mx);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StPasMem, EACCES);
        thread_terminate(current_thread());
        return;
    }
    setStage(StPasMem);

    // Load PT_LOAD segments into cdsp_region@89900000 (WriteCombine + bounce buffer, zero DC ZVA/CIVAC)
    if (stopAfter == StPasMem) { if (meta) { meta->complete(); meta->release(); } (void)dropProxyVotes(cx, mx); IOFreeData(mdtBuf, size_t(mdtFile.size)); IOFreeData(mp, sizeof(ModemPart)); thread_terminate(current_thread()); return; }
    IOLog("PongCdsp: mapping carveout %#llx+%#llx WC and loading segments...\n",
          (unsigned long long)kCdspBase, (unsigned long long)kCdspSize);
    constexpr size_t kSegChunk = 256u * 1024u;
    uint8_t *bounce = static_cast<uint8_t *>(IOMallocData(kSegChunk));
    Win carve = {};
    if (!bounce || !carve.open(kCdspBase, kCdspSize, kIOMapWriteCombineCache)) {
        if (bounce) IOFreeData(bounce, kSegChunk);
        (void)scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPasCdsp, 0, 0);
        if (meta) { meta->complete(); meta->release(); }
        fb.close();
        (void)dropProxyVotes(cx, mx);
        IOFreeData(mdtBuf, size_t(mdtFile.size));
        IOFreeData(mp, sizeof(ModemPart));
        setStage(-StSegments, ENOMEM);
        thread_terminate(current_thread());
        return;
    }
    bool segOk = true;
    uint32_t loaded = 0;
    for (unsigned i = 0; i < phnum && segOk; ++i) {
        if (ph[i].p_type != 1 || !ph[i].p_memsz) continue;
        const uint64_t rel = uint64_t(ph[i].p_paddr - lo);
        if (rel + ph[i].p_memsz > kCdspSize || ph[i].p_filesz > ph[i].p_memsz) { segOk = false; break; }
        volatile uint8_t *dst = carve.va + rel;
        if (ph[i].p_filesz) {
            char segPath[32];
            snprintf(segPath, sizeof segPath, "image/cdsp.b%02u", i);
            FatFile sf = {};
            if (fat_open(&mp->vol, segPath, &sf) != FatOk || sf.size < ph[i].p_filesz) {
                IOLog("PongCdsp: segment %s open failed (sz=%u need=%u)\n", segPath, sf.size, ph[i].p_filesz);
                segOk = false;
                break;
            }
            for (uint64_t done = 0; done < ph[i].p_filesz; ) {
                const size_t n = (ph[i].p_filesz - done) < kSegChunk ? size_t(ph[i].p_filesz - done) : kSegChunk;
                if (fat_read(&mp->vol, &sf, done, bounce, n) != FatOk) {
                    IOLog("PongCdsp: segment %s read failed at %llu\n", segPath, (unsigned long long)done);
                    segOk = false;
                    break;
                }
                copyOut(dst + done, bounce, n);
                done += n;
            }
            if (!segOk) break;
            ++loaded;
        }
        if (ph[i].p_memsz > ph[i].p_filesz) zeroOut(dst + ph[i].p_filesz, ph[i].p_memsz - ph[i].p_filesz);
    }
    __asm__ volatile("dsb sy" ::: "memory");
    IOFreeData(bounce, kSegChunk);
    carve.close();
    IOFreeData(mdtBuf, size_t(mdtFile.size));
    IOFreeData(mp, sizeof(ModemPart));
    if (!segOk) {
        (void)scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPasCdsp, 0, 0);
        if (meta) { meta->complete(); meta->release(); }
        fb.close();
        (void)dropProxyVotes(cx, mx);
        setStage(-StSegments, EIO);
        thread_terminate(current_thread());
        return;
    }
    gSegmentsLoaded = loaded;
    setStage(StSegments);

    // GLINK SMEM items 478/479 are allocated after READY (matching PongAdsp/PongSlpi).

    if (stopAfter == StSegments) { if (meta) { meta->complete(); meta->release(); } (void)dropProxyVotes(cx, mx); thread_terminate(current_thread()); return; }
    IOLog("PongCdsp: calling PAS_AUTH_AND_RESET(%u) (%u segments loaded from %s)...\n", kPasCdsp, loaded, gSourcePart);
    // PAS_AUTH_AND_RESET(18) -> boots Hexagon HTP v69!
    sr = scm(QCOM_SCM_PAS_AUTH_AND_RESET, qcom_scm_args(1, 0, 0, 0), kPasCdsp, 0, 0);
    __atomic_store_n(&gLastScmX0, int32_t(sr.x0), __ATOMIC_RELAXED);
    __atomic_store_n(&gLastScmX1, int32_t(sr.x1), __ATOMIC_RELAXED);
    if (meta) { meta->complete(); meta->release(); }
    fb.close();
    if (!scmOk(sr)) {
        IOLog("PongCdsp: PAS_AUTH_AND_RESET failed x0=%lld x1=%#llx\n", (long long)sr.x0, (unsigned long long)sr.x1);
        (void)dropProxyVotes(cx, mx);
        setStage(-StPasAuth, EACCES);
        thread_terminate(current_thread());
        return;
    }
    setStage(StPasAuth);
    IOLog("PongCdsp: PAS_AUTH_AND_RESET OK (%u segments from %s), waiting for READY...\n", loaded, gSourcePart);

    // Event loop: wait for SMP2P READY/HANDOVER and service GLINK
    bool sawReady = false, sawHandover = false;
    uint64_t readyDeadline = 0;
    clock_interval_to_deadline(15000, kMillisecondScale, &readyDeadline);
    for (;;) {
        uint32_t bits = __atomic_exchange_n(&gPending, 0u, __ATOMIC_ACQ_REL);
        serviceSmp2p();
        const uint32_t sb = __atomic_load_n(&gSlaveBits, __ATOMIC_ACQUIRE);
        if (sb & kFatal) { readCrashReason(); IOLog("PongCdsp: fatal slave=%#x crash='%s'\n", sb, gCrashReason); break; }
        if (!sawReady && (sb & kReady)) {
            sawReady = true;
            uint64_t ns = 0;
            absolutetime_to_nanoseconds(mach_absolute_time() - tStart, &ns);
            gBringupMs = uint32_t(ns / 1000000ull);
            setStage(StReady);
            IOLog("PongCdsp: CDSP READY in %u ms (slave=%#x)\n", gBringupMs, sb);
            initGlinkAfterReady();
        }
        if (!sawHandover && (sb & kHandover)) {
            sawHandover = true;
            __atomic_store_n(&gHandoverDone, 1u, __ATOMIC_RELEASE);
            IOLog("PongCdsp: HANDOVER received (shared cx/mxc/CO0 retained for SM8475)\n");
        }
        if (sawReady) serviceGlink();
        if (!sawReady && mach_absolute_time() >= readyDeadline) {
            readCrashReason();
            IOLog("PongCdsp: timeout waiting for READY (slave=%#x crash='%s')\n", sb, gCrashReason);
            setStage(-StReady, ETIMEDOUT);
            break;
        }
        // Sleep until IPCC wake or 20 ms fallback poll (for GLINK RX safety)
        uint64_t dl = 0;
        clock_interval_to_deadline(sawReady ? 20 : 10, kMillisecondScale, &dl);
        assert_wait_deadline(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gPending)), THREAD_UNINT, dl);
        if (!__atomic_load_n(&gPending, __ATOMIC_ACQUIRE)) thread_block(THREAD_CONTINUE_NULL);
        else clear_wait(current_thread(), THREAD_AWAKENED);
        (void)bits;
    }
    thread_terminate(current_thread());
}

// ---- sysctl machdep.pong_cdsp_state ----
int sysctlCdspState(struct sysctl_oid *, void *, int, struct sysctl_req *req) {
    if (req->newptr) return EPERM;
    char buf[256];
    const int n = snprintf(buf, sizeof buf,
        "stage=%d err=%d up=%u glink=%u handover=%u src=%s segs=%u mdt=%u ready_ms=%u slave=0x%x scm=0x%x/0x%x irq=%llu clients=%u crash=\"%s\"",
        int(__atomic_load_n(&gStage, __ATOMIC_ACQUIRE)),
        int(__atomic_load_n(&gErr, __ATOMIC_ACQUIRE)),
        unsigned(__atomic_load_n(&gUp, __ATOMIC_ACQUIRE)),
        unsigned(__atomic_load_n(&gGlinkAgreed, __ATOMIC_ACQUIRE)),
        unsigned(__atomic_load_n(&gHandoverDone, __ATOMIC_ACQUIRE)),
        gSourcePart[0] ? gSourcePart : "none",
        gSegmentsLoaded, gMdtBytes, gBringupMs,
        unsigned(__atomic_load_n(&gSlaveBits, __ATOMIC_ACQUIRE)),
        unsigned(__atomic_load_n(&gLastScmX0, __ATOMIC_RELAXED)),
        unsigned(__atomic_load_n(&gLastScmX1, __ATOMIC_RELAXED)),
        (unsigned long long)__atomic_load_n(&gIrqWakes, __ATOMIC_RELAXED),
        unsigned(__atomic_load_n(&gFastRpcClients, __ATOMIC_RELAXED)),
        gCrashReason);
    const size_t len = (n > 0 && size_t(n) < sizeof buf) ? size_t(n) + 1 : sizeof buf;
    return SYSCTL_OUT(req, buf, len);
}
} // namespace

// ---- PianoCdspGlink.h ABI ----
extern "C" int piano_cdsp_glink_open(const char *name, uint32_t intent_size, uint32_t intent_count, uint8_t *storage,
                                     const PianoCdspGlinkClient *client, void *context) {
    if (!name || !name[0] || strlen(name) >= QCOM_GLINK_NAME || !storage || !client || !gBridgeLock) return -1;
    if (!__atomic_load_n(&gUp, __ATOMIC_ACQUIRE)) return -2;
    IOLockLock(gBridgeLock);
    int slot = -1;
    for (unsigned i = 0; i < kMaxClients; ++i) {
        if (gClients[i].used && !strcmp(gClients[i].name, name)) { slot = int(i); break; }
    }
    if (slot < 0) {
        for (unsigned i = 0; i < kMaxClients; ++i) {
            if (!gClients[i].used) { slot = int(i); break; }
        }
    }
    if (slot < 0) { IOLockUnlock(gBridgeLock); return -3; }
    auto &s = gClients[slot];
    s.used = true;
    strlcpy(s.name, name, sizeof s.name);
    s.intentSize = intent_size;
    s.intentCount = intent_count;
    s.storage = storage;
    s.cb = *client;
    s.ctx = context;
    s.ch = nullptr;
    s.isOpen = false;
    s.closeReq = false;
    s.openReq = true;
    s.qHead = s.qTail = s.qCount = 0;
    IOLockUnlock(gBridgeLock);
    wake(kEvGlink | kEvSend);
    return 0;
}

extern "C" int piano_cdsp_glink_send(const char *name, const void *data, uint32_t length) {
    if (!name || !data || !length || length > kMaxTxMsg || !gBridgeLock) return -2;
    if (!__atomic_load_n(&gUp, __ATOMIC_ACQUIRE)) return -2;
    uint64_t deadline = 0;
    clock_interval_to_deadline(2000, kMillisecondScale, &deadline);
    IOLockLock(gBridgeLock);
    int slot = -1;
    for (unsigned i = 0; i < kMaxClients; ++i) {
        if (gClients[i].used && !strcmp(gClients[i].name, name)) { slot = int(i); break; }
    }
    if (slot < 0 || !gClients[slot].isOpen) { IOLockUnlock(gBridgeLock); return -2; }
    auto &s = gClients[slot];
    while (s.qCount >= kTxQueue && s.isOpen && __atomic_load_n(&gUp, __ATOMIC_ACQUIRE)) {
        if (IOLockSleepDeadline(gBridgeLock, &s, deadline, THREAD_UNINT) == THREAD_TIMED_OUT) {
            IOLockUnlock(gBridgeLock);
            return -1;
        }
    }
    if (!s.isOpen || !__atomic_load_n(&gUp, __ATOMIC_ACQUIRE)) { IOLockUnlock(gBridgeLock); return -2; }
    const uint32_t idx = s.qTail;
    memcpy(s.txBufs[idx], data, length);
    s.txLens[idx] = length;
    s.qTail = (s.qTail + 1) % kTxQueue;
    ++s.qCount;
    IOLockUnlock(gBridgeLock);
    wake(kEvSend);
    return 0;
}

extern "C" int piano_cdsp_glink_up(void) {
    return __atomic_load_n(&gUp, __ATOMIC_ACQUIRE) ? 1 : 0;
}

extern "C" void piano_cdsp_glink_fastrpc_clients(uint32_t count) {
    __atomic_store_n(&gFastRpcClients, count, __ATOMIC_RELEASE);
}

extern "C" void piano_cdsp_glink_stats(PianoCdspGlinkStats *out) {
    if (!out) return;
    out->irq_wakes = __atomic_load_n(&gIrqWakes, __ATOMIC_RELAXED);
    out->poll_fallbacks = __atomic_load_n(&gPollFallbacks, __ATOMIC_RELAXED);
    out->requested = 1u;
    out->armed = __atomic_load_n(&gIrqArmed, __ATOMIC_RELAXED);
}

extern "C" int piano_cdsp_glink_close(const char *name) {
    if (!name || !gBridgeLock) return -1;
    IOLockLock(gBridgeLock);
    int slot = -1;
    for (unsigned i = 0; i < kMaxClients; ++i) {
        if (gClients[i].used && !strcmp(gClients[i].name, name)) { slot = int(i); break; }
    }
    if (slot < 0) { IOLockUnlock(gBridgeLock); return 0; }
    auto &s = gClients[slot];
    s.closeReq = true;
    wake(kEvGlink);
    uint64_t deadline = 0;
    clock_interval_to_deadline(2000, kMillisecondScale, &deadline);
    while (s.used) {
        if (IOLockSleepDeadline(gBridgeLock, &s, deadline, THREAD_UNINT) == THREAD_TIMED_OUT) break;
    }
    IOLockUnlock(gBridgeLock);
    return 0;
}

extern "C" void pong_macos_npu_start(void) {
    if (__atomic_exchange_n(&gStarted, 1u, __ATOMIC_ACQ_REL)) return;
    static struct sysctl_oid cdspOid;
    cdspOid.oid_parent = &sysctl__machdep_children;
    cdspOid.oid_number = OID_AUTO;
    cdspOid.oid_kind = int(CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED | CTLFLAG_OID2);
    cdspOid.oid_name = "pong_cdsp_state";
    cdspOid.oid_handler = sysctlCdspState;
    cdspOid.oid_fmt = "A";
    cdspOid.oid_descr = "Pong SM8475 CDSP / Hexagon HTP v69 state";
    cdspOid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&cdspOid);

    uint32_t en = 1;
    PE_parse_boot_argn("pong_cdsp", &en, sizeof en);
    PE_parse_boot_argn("piano-cdsp", &en, sizeof en);
    if (en != 1) {
        IOLog("PongCdsp: disabled by boot-arg (pong_cdsp=%u)\n", en);
        return;
    }
    gBridgeLock = IOLockAlloc();
    if (!gBridgeLock) return;
    thread_t t = nullptr;
    if (kernel_thread_start(cdspWorker, nullptr, &t) == KERN_SUCCESS) thread_deallocate(t);
    pong_macos_fastrpc_start();
    pong_macos_ane_start();
}
