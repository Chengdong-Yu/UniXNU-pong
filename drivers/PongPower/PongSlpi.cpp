// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong SM8475 (CAPE, soc_id=530) SLPI sensor DSP bring-up and QSH/SEE client.
// Ported from ZizhanSlpi.cpp (same SM8475 qcom,waipio-slpi-pas silicon):
// - PAS 12, carveout slpi_region 0x88000000 + 0x1900000 (excluded in board.toml).
// - SMEM 0x80900000 / 2 MiB, APSS 0 / SLPI 3, SMP2P in 481 / out 430, crash 424.
// - IPCC client 4, GLINK desc 478 / TX 479 / RX 480, IPCRTR + fastrpcglink-apps-dsp.
// - FastRPC sdsprpc-smd CB13 SID 0x0541 mapped via ArmSmmu4K stage-1 4K (IOVA 0x80100000).
// - Firmware (pong-slpi, PSLZ) and ZSF1 sensor registry seed (pong-sensors-seed, PFSZ)
//   loaded from /chosen/boot-payload; zero writes to Android partitions.
// - Publishes live readings on IORegistry service "PongSensors" and forwards front
//   ambient_light (millilux) to ShengAlsHidService (IOHIDEventService 0xFF00/0x04)
//   for CoreBrightness.
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/zlib.h>
#include <mach/mach_time.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <string.h>
#include <vm/memory_types.h>

#include "../NativeUfs/SmmuTakeover.h"
#include "../PongAdreno/ArmSmmu4K/ArmSmmu4KProgram.h"

extern "C" {
boolean_t pmap_valid_page(ppnum_t);
void pmap_set_cache_attributes(ppnum_t, unsigned int);
unsigned int pmap_cache_attributes(ppnum_t);
#include "QcomGlink.h"
#include "QcomMdt.h"
#include "QcomRpmh.h"
#include "QcomScm.h"
#include "QcomSmem.h"
#include "QcomSmp2p.h"
#include "PongPlatformResources.h"
#include "ZizhanSlpiPower.h"
int pong_adsp_slpi_load_state(int on);
bool pong_adsp_running(void);
void sheng_als_hid_report_lux(uint32_t mlux) __attribute__((weak_import));
void sheng_als_hid_report_rgb(int32_t r_milli, int32_t g_milli, int32_t b_milli) __attribute__((weak_import));
}
#include "ZizhanSlpiSensors.h"
#include "ZizhanSlpiStd.h"

namespace {

constexpr uint64_t kSmem = 0x80900000ull, kSmemSize = 0x200000ull;
constexpr uint64_t kMutex = 0x1f40000ull + 3ull * 0x1000ull;
constexpr uint64_t kCmdDb = 0x80860000ull, kCmdDbSize = 0x20000ull;
constexpr uint64_t kSlpiBase = 0x88000000ull, kSlpiSize = 0x1900000ull;
constexpr uint64_t kMetaFallbackBase = 0x9ee00000ull, kMetaFallbackSize = 0x10000ull;
constexpr uint64_t kSmmuBase = 0x15000000ull, kSmmuSize = 0x100000ull;
constexpr uint32_t kPas = 12u, kRemote = 3u;
constexpr uint32_t kItemIn = 481u, kItemOut = 430u, kItemCrash = 424u;
constexpr uint32_t kItemGlinkDesc = 478u, kItemGlinkTx = 479u, kItemGlinkRx = 480u;
constexpr uint32_t kGlinkFifo = 0x4000u, kIpccSlpi = 4u;
constexpr uint32_t kReady = 1u << 1, kFatal = 1u, kHandover = 1u << 2;
constexpr uint32_t kFrpcSid = 0x0541u, kSidCb = 1u;
constexpr uint64_t kFrpcIova = 0x80100000ull;
constexpr size_t kFrpcBytes = 0x100000u, kFrpcTableBytes = 0x10000u;
constexpr uint32_t kTgid = 0x2au, kStdHandle = 0x10001u;
constexpr uint32_t kQrtrNodeApps = 1u, kQrtrPortCtrl = 0xfffffffeu;
constexpr uint32_t kPdmPort = 0x4000u, kSlpiNode = 9u;
constexpr uint32_t kSnsService = 400u, kSnsClientPort = 0x4004u;
constexpr uint64_t kSuid = 0xababababababababull;
constexpr uint32_t kEvSmp2p = 1u, kEvGlink = 2u;

struct Win {
    IOMemoryMap *map = nullptr;
    volatile uint8_t *va = nullptr;
    size_t bytes = 0;
    bool open(uint64_t pa, size_t len, IOOptionBits cache = kIOMapInhibitCache) {
        auto *mem = IODeviceMemory::withRange(pa, len);
        if (!mem) return false;
        map = mem->map(kIOMapAnywhere | cache);
        mem->release();
        if (!map || !map->getVirtualAddress() || map->getLength() < len) {
            if (map) { map->release(); map = nullptr; }
            return false;
        }
        va = reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress());
        bytes = len;
        return true;
    }
    void close() {
        if (map) { map->release(); map = nullptr; }
        va = nullptr;
        bytes = 0;
    }
    uint32_t r(size_t off) const {
        const uint32_t v = *reinterpret_cast<const volatile uint32_t *>(va + off);
        __asm__ volatile("dmb oshld" ::: "memory");
        return v;
    }
    void w(size_t off, uint32_t v) const {
        __asm__ volatile("dsb oshst" ::: "memory");
        *reinterpret_cast<volatile uint32_t *>(va + off) = v;
        __asm__ volatile("dsb oshst" ::: "memory");
    }
};

struct OwnedBlob {
    uint8_t *data = nullptr;
    uint32_t size = 0;
    void release() {
        if (data) { IOFreeData(data, size); data = nullptr; size = 0; }
    }
};

struct ZHdr {
    uint32_t length;
    alignas(16) uint8_t data[];
};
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
        packed < 9 || packed > 16u * 1024u * 1024u || memcmp(raw, magic, 4)) return false;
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
        ok = inflate(&zs, Z_FINISH) == Z_STREAM_END && zs.total_out == len && !zs.avail_in;
        inflateEnd(&zs);
    }
    if (!ok) { IOFreeData(dst, len); return false; }
    out.data = dst;
    out.size = len;
    return true;
}

uint64_t nowMs() {
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000ull;
}

void cleanToPoc(const void *start, size_t length) {
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    const uintptr_t line = uintptr_t(4) << ((ctr >> 16) & 15);
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1);
         a < reinterpret_cast<uintptr_t>(start) + length; a += line) {
        __asm__ volatile("dc cvac, %0" :: "r"(a) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

struct ScmResult { int64_t x0; uint64_t x1; };
ScmResult scm(uint32_t command, uint32_t args, uint64_t a0, uint64_t a1, uint64_t a2) {
    ScmResult result = {-1, 0};
    if (!pong_scm_call_lock()) return result;
    for (int tries = 0; tries < 100; ++tries) {
        uint64_t function = qcom_scm_fn(QCOM_SCM_SVC_PIL, command), session = 0;
        for (unsigned resumes = 0;; ) {
            register uint64_t x0 __asm__("x0") = function;
            register uint64_t x1 __asm__("x1") = args;
            register uint64_t x2 __asm__("x2") = a0;
            register uint64_t x3 __asm__("x3") = a1;
            register uint64_t x4 __asm__("x4") = a2;
            register uint64_t x5 __asm__("x5") = 0;
            register uint64_t x6 __asm__("x6") = session;
            register uint64_t x7 __asm__("x7") = 0;
            __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7)
                             :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
            result = {int64_t(x0), x1};
            if (int64_t(x0) != QCOM_SCM_INTERRUPTED || ++resumes > 100000) break;
            function = QCOM_SCM_INTERRUPTED;
            session = x6;
        }
        if (result.x0 != QCOM_SCM_V2_EBUSY) break;
        IOSleep(30);
    }
    pong_scm_call_unlock();
    return result;
}
bool scmOk(const ScmResult &r) { return r.x0 == 0 && r.x1 == 0; }

// ---- Shared state ----
Win gSmemW, gMutex, gSmmu;
QcomSmem gSmem;
QcomSmemPartition gPart;
QcomSmp2p gP2p;
int gStopEntry = -1;
QcomGlink gGlink;
QcomGlinkChannel *gIpcrtr = nullptr, *gFrpcCh = nullptr;
uint8_t gIpcrtrStore[0x4400 * 4];
uint8_t gFrpcStore[0x400 * 4];
bool gGlinkOn = false, gHelloSent = false, gPdmAnnounced = false, gInGlinkPoll = false;
volatile uint32_t gPending = 0;
volatile int32_t gStage = 0, gErr = 0;
OwnedBlob gFwBlob, gSeedBlob;
IOService *gNode = nullptr;

// QRTR RESUME_TX flow control queue (SLPI stops after 10 unanswered confirm_rx packets).
struct PendingResume { bool valid; uint32_t dstNode, dstPort, srcPort; uint32_t payload[5]; };
PendingResume gPendingResumes[8];
uint32_t gQrtrResumes = 0;

// Live sensor state (exported to PongSensors IORegistry node)
uint32_t gSnsNode = 0xffffffffu, gSnsPort = 0, gSnsTxn = 0x100u, gSnsStage = 0;
uint32_t gSnsInd = 0, gSnsResp = 0, gSeedFiles = 0;
uint64_t gSnsNextMs = 0, gLastPubMs = 0;
bool gAlsFound = false, gAlsBackFound = false, gRgbFound = false;
bool gAccelFound = false, gGyroFound = false, gMagFound = false, gProxFound = false;
bool gAlsOn = false, gAlsFallback = false, gAlsBackOn = false, gAlsBackFallback = false;
bool gRgbOn = false, gAccelOn = false, gGyroOn = false, gMagOn = false, gProxOn = false;
uint64_t gAlsLo, gAlsHi, gAlsBackLo, gAlsBackHi, gRgbLo, gRgbHi;
uint64_t gAccelLo, gAccelHi, gGyroLo, gGyroHi, gMagLo, gMagHi, gProxLo, gProxHi;
uint32_t gAlsSamples, gAlsBackSamples, gRgbSamples, gAccelSamples, gGyroSamples, gMagSamples, gProxSamples;
int32_t gAlsMlux, gAlsBackMlux, gRgb[3], gAccel[3], gGyro[3], gMag[3], gProxNear;

void setStage(int32_t st, int32_t err = 0) {
    __atomic_store_n(&gStage, st, __ATOMIC_RELEASE);
    if (err) __atomic_store_n(&gErr, err, __ATOMIC_RELEASE);
    if (st < 0 || st >= 1) {
        IOLog("PongSlpi: stage=%d err=%d\n", st, err);
    }
}

void wake(uint32_t bits) {
    __atomic_fetch_or(&gPending, bits, __ATOMIC_RELEASE);
    thread_wakeup(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gPending)));
}
void ipccIrq(void *ctx) { wake(uint32_t(uintptr_t(ctx))); }
void kickGlink(void *) { (void)pong_ipcc_send(kIpccSlpi, QCOM_IPCC_SIGNAL_GLINK_QMP); }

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
volatile uint8_t *smemItem(uint16_t id, uint32_t *sizeOut) {
    uint32_t off = 0, sz = 0;
    if (qcom_smem_find(&gSmem, &gPart, id, &off, &sz) != QcomSmemOk || off + sz > kSmemSize) return nullptr;
    if (sizeOut) *sizeOut = sz;
    return gSmemW.va + off;
}
bool slaveBits(uint32_t *bits) {
    if (!gP2p.in) {
        uint32_t sz = 0;
        volatile uint8_t *in = smemItem(kItemIn, &sz);
        if (!in || sz < QCOM_SMP2P_ITEM_BYTES) return false;
        gP2p.in = reinterpret_cast<volatile uint32_t *>(in);
    }
    uint32_t value = 0, changed = 0;
    if (qcom_smp2p_service(&gP2p, "slave-kernel", &value, &changed)) {
        (void)pong_ipcc_send(kIpccSlpi, QCOM_IPCC_SIGNAL_SMP2P);
    }
    *bits = value;
    return true;
}

// ---- Firmware read callback ----
int fwRead(void *, uint64_t off, void *to, size_t len) {
    if (!gFwBlob.data || off > gFwBlob.size || len > gFwBlob.size - off) return -1;
    memcpy(to, gFwBlob.data + off, len);
    return 0;
}

// ---- Minimal Protobuf encode/decode ----
struct Pb { uint8_t b[400]; uint32_t n; bool bad; };
void pbByte(Pb &p, uint8_t v) { if (p.n < sizeof p.b) p.b[p.n++] = v; else p.bad = true; }
void pbVar(Pb &p, uint64_t v) { do { uint8_t c = v & 0x7f; v >>= 7; pbByte(p, uint8_t(c | (v ? 0x80 : 0))); } while (v); }
void pbKey(Pb &p, uint32_t f, uint32_t w) { pbVar(p, (uint64_t(f) << 3) | w); }
void pbF32(Pb &p, uint32_t f, uint32_t v) { pbKey(p, f, 5); for (int i = 0; i < 4; ++i) pbByte(p, uint8_t(v >> (8 * i))); }
void pbF64(Pb &p, uint32_t f, uint64_t v) { pbKey(p, f, 1); for (int i = 0; i < 8; ++i) pbByte(p, uint8_t(v >> (8 * i))); }
void pbBytes(Pb &p, uint32_t f, const uint8_t *d, uint32_t l) { pbKey(p, f, 2); pbVar(p, l); for (uint32_t i = 0; i < l; ++i) pbByte(p, d[i]); }
void pbVarField(Pb &p, uint32_t f, uint64_t v) { pbKey(p, f, 0); pbVar(p, v); }

struct PbIn { const uint8_t *d; uint32_t n, at; };
bool pbNext(PbIn &in, uint32_t &field, uint32_t &wire, uint64_t &val, const uint8_t *&ptr, uint32_t &len) {
    auto var = [&](uint64_t &v) {
        v = 0;
        for (int sh = 0; sh < 64; sh += 7) {
            if (in.at >= in.n) return false;
            const uint8_t c = in.d[in.at++];
            v |= uint64_t(c & 0x7f) << sh;
            if (!(c & 0x80)) return true;
        }
        return false;
    };
    if (in.at >= in.n) return false;
    uint64_t key;
    if (!var(key)) return false;
    field = uint32_t(key >> 3); wire = uint32_t(key & 7); ptr = nullptr; len = 0; val = 0;
    if (wire == 0) return var(val);
    if (wire == 1 || wire == 5) {
        const uint32_t k = wire == 1 ? 8 : 4;
        if (in.n - in.at < k) return false;
        memcpy(&val, in.d + in.at, k); in.at += k; return true;
    }
    if (wire == 2) {
        uint64_t l;
        if (!var(l) || l > in.n - in.at) return false;
        ptr = in.d + in.at; len = uint32_t(l); in.at += len; return true;
    }
    return false;
}

// ---- QRTR over IPCRTR ----
void glinkService();
int qrtrSend(uint32_t type, uint32_t dstNode, uint32_t dstPort, uint32_t srcPort, const uint8_t *body, uint32_t len) {
    if (!gIpcrtr || !gIpcrtr->up) return QcomGlinkAgain;
    const uint32_t pad = (4u - (len & 3u)) & 3u;
    const uint32_t total = 32u + len + pad;
    if (total > 0x7c0u) return -1;
    static uint8_t pkt[0x800];
    const uint32_t h[8] = {1, type, kQrtrNodeApps, srcPort, 0, len, dstNode, dstPort};
    memcpy(pkt, h, 32);
    if (len) memcpy(pkt + 32, body, len);
    if (pad) memset(pkt + 32 + len, 0, pad);
    return qcom_glink_send(&gGlink, gIpcrtr, pkt, total);
}
void flushPendingResumes() {
    for (auto &r : gPendingResumes) {
        if (!r.valid) continue;
        const int rc = qrtrSend(7, r.dstNode, r.dstPort, r.srcPort,
                                reinterpret_cast<const uint8_t *>(r.payload), sizeof(r.payload));
        if (rc == QcomGlinkOk) { r.valid = false; ++gQrtrResumes; }
    }
}
void qrtrSendHello() {
    uint32_t pkt[8 + 5] = {};
    pkt[0] = 1; pkt[1] = 2;
    pkt[2] = kQrtrNodeApps; pkt[3] = kQrtrPortCtrl;
    pkt[5] = 20;
    pkt[6] = 0xffffffffu; pkt[7] = kQrtrPortCtrl;
    pkt[8] = 2;
    const int rc = qcom_glink_send(&gGlink, gIpcrtr, pkt, sizeof pkt);
    gHelloSent = rc == QcomGlinkOk;
    IOLog("PongSlpi: QRTR hello sent rc=%d\n", rc);
}
void pdmAnnounce() {
    const uint32_t c[5] = {4, 0x40, 0x101, kQrtrNodeApps, kPdmPort};
    if (qrtrSend(4, kSlpiNode, kQrtrPortCtrl, kQrtrPortCtrl, reinterpret_cast<const uint8_t *>(c), sizeof c) == QcomGlinkOk) {
        gPdmAnnounced = true;
        IOLog("PongSlpi: pd-mapper announced on 0x%x\n", kPdmPort);
    }
}
void pdmHandle(uint32_t srcNode, uint32_t srcPort, const uint8_t *q, uint32_t n) {
    if (n < 7) return;
    const uint8_t type = q[0];
    const uint16_t txn = uint16_t(q[1] | (q[2] << 8)), msg = uint16_t(q[3] | (q[4] << 8)), len = uint16_t(q[5] | (q[6] << 8));
    if (type != 0 || 7u + len > n) return;
    char name[80] = "";
    for (uint32_t at = 7; at + 3 <= 7u + len;) {
        const uint8_t t = q[at];
        const uint16_t l = uint16_t(q[at + 1] | (q[at + 2] << 8));
        if (at + 3 + l > 7u + len) break;
        if (t == 0x01) { const uint32_t k = l < sizeof name - 1 ? l : sizeof name - 1; memcpy(name, q + at + 3, k); name[k] = 0; }
        at += 3 + l;
    }
    uint8_t r[256];
    uint32_t o = 7;
    auto tlv = [&](uint8_t t, const uint8_t *v, uint16_t l) {
        r[o] = t; r[o + 1] = uint8_t(l); r[o + 2] = uint8_t(l >> 8); memcpy(r + o + 3, v, l); o += 3 + l;
    };
    const uint8_t ok[4] = {0, 0, 0, 0};
    tlv(0x02, ok, 4);
    const bool ours = msg == 0x21 && !strcmp(name, "tms/servreg");
    const uint16_t total = ours ? 2 : 0, rev = 1;
    if (msg == 0x21) {
        tlv(0x10, reinterpret_cast<const uint8_t *>(&total), 2);
        tlv(0x11, reinterpret_cast<const uint8_t *>(&rev), 2);
        uint8_t list[128];
        uint32_t L = 0;
        list[L++] = uint8_t(total);
        static const char *const doms[2] = {"msm/slpi/root_pd", "msm/slpi/sensor_pd"};
        for (unsigned k = 0; ours && k < 2; ++k) {
            const uint32_t dl = uint32_t(strlen(doms[k])), inst = 90, data = 0;
            list[L++] = uint8_t(dl);
            memcpy(list + L, doms[k], dl); L += dl;
            memcpy(list + L, &inst, 4); L += 4;
            list[L++] = 0;
            memcpy(list + L, &data, 4); L += 4;
        }
        tlv(0x12, list, uint16_t(L));
    }
    r[0] = 2; r[1] = uint8_t(txn); r[2] = uint8_t(txn >> 8); r[3] = uint8_t(msg); r[4] = uint8_t(msg >> 8);
    r[5] = uint8_t(o - 7); r[6] = uint8_t((o - 7) >> 8);
    (void)qrtrSend(1, srcNode, srcPort, kPdmPort, r, o);
    IOLog("PongSlpi: pd-mapper req msg=0x%x name='%s' -> %u domain(s)\n", msg, name, total);
}

// ---- QSH / SEE Sensor Client ----
bool snsSend(uint64_t lo, uint64_t hi, uint32_t msgId, const uint8_t *msg, uint32_t msgLen) {
    if (gSnsNode == 0xffffffffu) return false;
    static Pb uid, cfg, body, req;
    uid.n = cfg.n = body.n = req.n = 0;
    uid.bad = cfg.bad = body.bad = req.bad = false;
    pbF64(uid, 1, lo); pbF64(uid, 2, hi);
    pbVarField(cfg, 1, 1); pbVarField(cfg, 2, 0);
    if (msgLen) pbBytes(body, 2, msg, msgLen);
    pbBytes(req, 1, uid.b, uid.n); pbF32(req, 2, msgId); pbBytes(req, 3, cfg.b, cfg.n); pbBytes(req, 4, body.b, body.n);
    if (req.bad) return false;
    static uint8_t q[7 + 3 + 2 + sizeof req.b + 4];
    uint32_t o = 7;
    q[o++] = 0x01;
    const uint16_t tl = uint16_t(2 + req.n);
    q[o++] = uint8_t(tl); q[o++] = uint8_t(tl >> 8);
    q[o++] = uint8_t(req.n); q[o++] = uint8_t(req.n >> 8);
    memcpy(q + o, req.b, req.n); o += req.n;
    q[o++] = 0x10; q[o++] = 1; q[o++] = 0; q[o++] = 1;
    const uint16_t txn = uint16_t(gSnsTxn++);
    q[0] = 0; q[1] = uint8_t(txn); q[2] = uint8_t(txn >> 8); q[3] = 0x20; q[4] = 0;
    q[5] = uint8_t(o - 7); q[6] = uint8_t((o - 7) >> 8);
    int rc = qrtrSend(1, gSnsNode, gSnsPort, kSnsClientPort, q, o);
    for (unsigned tries = 0; rc == QcomGlinkAgain && !gInGlinkPoll && tries < 25u; ++tries) {
        glinkService();
        IOSleep(2);
        rc = qrtrSend(1, gSnsNode, gSnsPort, kSnsClientPort, q, o);
    }
    return rc == QcomGlinkOk;
}
void snsSuid(const char *type) {
    Pb m = {};
    pbBytes(m, 1, reinterpret_cast<const uint8_t *>(type), uint32_t(strlen(type)));
    pbVarField(m, 2, 1); pbVarField(m, 3, 1);
    (void)snsSend(kSuid, kSuid, 512, m.b, m.n);
}
void snsStream(uint64_t lo, uint64_t hi, uint32_t rateBits, bool &on) {
    if (on) return;
    Pb m = {};
    pbF32(m, 1, rateBits);
    if (snsSend(lo, hi, 513, m.b, m.n)) on = true;
}
void snsEvent(const uint8_t *pb, uint32_t pbLen) {
    if (!pb || !pbLen) return;
    PbIn top = {pb, pbLen, 0};
    uint32_t f, w, l; uint64_t v; const uint8_t *p;
    uint64_t lo = 0, hi = 0;
    while (pbNext(top, f, w, v, p, l)) {
        if (f == 1 && w == 2) {
            PbIn uid = {p, l, 0}; uint32_t uf, uw, ul; uint64_t uv; const uint8_t *up;
            while (pbNext(uid, uf, uw, uv, up, ul)) {
                if (uf == 1 && uw == 1) lo = uv;
                if (uf == 2 && uw == 1) hi = uv;
            }
        } else if (f == 2 && w == 2) {
            PbIn ev = {p, l, 0}; uint32_t ef, ew, el; uint64_t evv; const uint8_t *ep;
            uint32_t msgId = 0, msgLen = 0; const uint8_t *msg = nullptr;
            while (pbNext(ev, ef, ew, evv, ep, el)) {
                if (ef == 1 && (ew == 5 || ew == 0)) msgId = uint32_t(evv);
                if (ef == 3 && ew == 2) { msg = ep; msgLen = el; }
            }
            if (msgId == 768 && msg && lo == kSuid && hi == kSuid) {
                PbIn s = {msg, msgLen, 0}; uint32_t sf, sw, sl; uint64_t sv; const uint8_t *sp;
                char type[48] = ""; uint64_t flo = 0, fhi = 0; unsigned count = 0;
                while (pbNext(s, sf, sw, sv, sp, sl)) {
                    if (sf == 1 && sw == 2) { const uint32_t k = sl < sizeof type - 1 ? sl : sizeof type - 1; memcpy(type, sp, k); type[k] = 0; }
                    if (sf == 2 && sw == 2) {
                        PbIn u = {sp, sl, 0}; uint32_t uf, uw, ul; uint64_t uv; const uint8_t *up;
                        uint64_t a = 0, b = 0;
                        while (pbNext(u, uf, uw, uv, up, ul)) { if (uf == 1 && uw == 1) a = uv; if (uf == 2 && uw == 1) b = uv; }
                        if (!count++) { flo = a; fhi = b; }
                    }
                }
                IOLog("PongSlpi: suid '%s' count=%u first=%016llx%016llx\n",
                      type, count, (unsigned long long)fhi, (unsigned long long)flo);
                if (count) {
                    if (!strcmp(type, "ambient_light") && !gAlsFound) { gAlsFound = true; gAlsLo = flo; gAlsHi = fhi; }
                    else if (!strcmp(type, "ambient_light_back") && !gAlsBackFound) { gAlsBackFound = true; gAlsBackLo = flo; gAlsBackHi = fhi; }
                    else if (!strcmp(type, "rgb") && !gRgbFound) { gRgbFound = true; gRgbLo = flo; gRgbHi = fhi; }
                    else if (!strcmp(type, "accel") && !gAccelFound) { gAccelFound = true; gAccelLo = flo; gAccelHi = fhi; }
                    else if (!strcmp(type, "gyro") && !gGyroFound) { gGyroFound = true; gGyroLo = flo; gGyroHi = fhi; }
                    else if (!strcmp(type, "mag") && !gMagFound) { gMagFound = true; gMagLo = flo; gMagHi = fhi; }
                    else if (!strcmp(type, "proximity") && !gProxFound) { gProxFound = true; gProxLo = flo; gProxHi = fhi; }
                }
            } else if (msgId == 1025 && msg) {
                uint32_t bits[3] = {};
                unsigned k = 0;
                PbIn s2 = {msg, msgLen, 0}; uint32_t f3, w3, l3; uint64_t v3; const uint8_t *p3;
                while (pbNext(s2, f3, w3, v3, p3, l3)) {
                    if (f3 == 1 && w3 == 5 && k < 3) bits[k++] = uint32_t(v3);
                    if (f3 == 1 && w3 == 2) {
                        for (uint32_t i = 0; i + 4 <= l3 && k < 3; i += 4) memcpy(&bits[k++], p3 + i, 4);
                    }
                }
                if (gAlsFound && lo == gAlsLo && hi == gAlsHi) {
                    const int32_t mlux = zizhan_slpi_sensors::milli_from_f32(bits[0]);
                    if (mlux >= 0) {
                        __atomic_store_n(&gAlsMlux, mlux, __ATOMIC_RELEASE);
                        const uint32_t n = __atomic_add_fetch(&gAlsSamples, 1u, __ATOMIC_RELAXED);
                        if (n == 1u) IOLog("PongSlpi: first ambient_light sample mlux=%d\n", mlux);
                        if (&sheng_als_hid_report_lux) sheng_als_hid_report_lux(uint32_t(mlux));
                    }
                } else if (gAlsBackFound && lo == gAlsBackLo && hi == gAlsBackHi) {
                    const int32_t mlux = zizhan_slpi_sensors::milli_from_f32(bits[0]);
                    if (mlux >= 0) {
                        __atomic_store_n(&gAlsBackMlux, mlux, __ATOMIC_RELEASE);
                        const uint32_t n = __atomic_add_fetch(&gAlsBackSamples, 1u, __ATOMIC_RELAXED);
                        if (n == 1u) IOLog("PongSlpi: first ambient_light_back sample mlux=%d\n", mlux);
                    }
                } else if (gRgbFound && lo == gRgbLo && hi == gRgbHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gRgb[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    const uint32_t n = __atomic_add_fetch(&gRgbSamples, 1u, __ATOMIC_RELAXED);
                    if (n == 1u) IOLog("PongSlpi: first rgb sample (%d,%d,%d)\n", gRgb[0], gRgb[1], gRgb[2]);
                    if (&sheng_als_hid_report_rgb) sheng_als_hid_report_rgb(gRgb[0], gRgb[1], gRgb[2]);
                } else if (gAccelFound && lo == gAccelLo && hi == gAccelHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gAccel[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    const uint32_t n = __atomic_add_fetch(&gAccelSamples, 1u, __ATOMIC_RELAXED);
                    if (n == 1u) IOLog("PongSlpi: first accel sample (%d,%d,%d)\n", gAccel[0], gAccel[1], gAccel[2]);
                } else if (gGyroFound && lo == gGyroLo && hi == gGyroHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gGyro[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    const uint32_t n = __atomic_add_fetch(&gGyroSamples, 1u, __ATOMIC_RELAXED);
                    if (n == 1u) IOLog("PongSlpi: first gyro sample (%d,%d,%d)\n", gGyro[0], gGyro[1], gGyro[2]);
                } else if (gMagFound && lo == gMagLo && hi == gMagHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gMag[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    const uint32_t n = __atomic_add_fetch(&gMagSamples, 1u, __ATOMIC_RELAXED);
                    if (n == 1u) IOLog("PongSlpi: first mag sample (%d,%d,%d)\n", gMag[0], gMag[1], gMag[2]);
                } else if (gProxFound && lo == gProxLo && hi == gProxHi) {
                    const int32_t dm = zizhan_slpi_sensors::milli_from_f32(bits[0]);
                    __atomic_store_n(&gProxNear, zizhan_slpi_sensors::proximity_is_near(msgId, 0, dm) ? 1 : 0, __ATOMIC_RELEASE);
                    const uint32_t n = __atomic_add_fetch(&gProxSamples, 1u, __ATOMIC_RELAXED);
                    if (n == 1u) IOLog("PongSlpi: first proximity sample near=%d\n", gProxNear);
                }
            } else if ((msgId == 769 || msgId == 1031) && msg && gProxFound && lo == gProxLo && hi == gProxHi) {
                PbIn s2 = {msg, msgLen, 0}; uint32_t f3, w3, l3; uint64_t v3; const uint8_t *p3; uint32_t evType = 0;
                while (pbNext(s2, f3, w3, v3, p3, l3)) if (f3 == 1 && w3 == 0) evType = uint32_t(v3);
                __atomic_store_n(&gProxNear, zizhan_slpi_sensors::proximity_is_near(msgId, evType, 0) ? 1 : 0, __ATOMIC_RELEASE);
                const uint32_t n = __atomic_add_fetch(&gProxSamples, 1u, __ATOMIC_RELAXED);
                if (n == 1u) IOLog("PongSlpi: first proximity event near=%d\n", gProxNear);
            } else if (msgId == 771) {
                if (gAlsFound && lo == gAlsLo && hi == gAlsHi && !gAlsFallback) {
                    gAlsFallback = true; gAlsOn = false;
                    snsStream(gAlsLo, gAlsHi, 0x40000000u /* 2 Hz */, gAlsOn);
                } else if (gAlsBackFound && lo == gAlsBackLo && hi == gAlsBackHi && !gAlsBackFallback) {
                    gAlsBackFallback = true; gAlsBackOn = false;
                    snsStream(gAlsBackLo, gAlsBackHi, 0x40000000u /* 2 Hz */, gAlsBackOn);
                }
            }
        }
    }
}
void snsData(const uint8_t *q, uint32_t n) {
    if (n < 7) return;
    const uint8_t type = q[0];
    const uint16_t msg = uint16_t(q[3] | (q[4] << 8));
    const uint16_t len = uint16_t(q[5] | (q[6] << 8));
    if (7u + len > n) return;
    if (type == 2) {
        ++gSnsResp;
        uint16_t result = 0xffffu, err = 0xffffu;
        for (uint32_t at = 7; at + 3 <= 7u + len;) {
            const uint8_t t = q[at];
            const uint16_t l = uint16_t(q[at + 1] | (q[at + 2] << 8));
            if (at + 3 + l > 7u + len) break;
            if (t == 0x02 && l >= 4) { memcpy(&result, q + at + 3, 2); memcpy(&err, q + at + 5, 2); }
            at += 3 + l;
        }
        if (result || gSnsResp <= 12) {
            IOLog("PongSlpi: sns resp msg=0x%x result=%u err=%u\n", msg, result, err);
        }
        return;
    }
    if (type != 4) return;
    for (uint32_t at = 7; at + 3 <= 7u + len;) {
        const uint8_t t = q[at];
        const uint16_t l = uint16_t(q[at + 1] | (q[at + 2] << 8));
        if (at + 3 + l > 7u + len) break;
        const uint8_t *v = q + at + 3;
        if ((msg == 0x21 && t == 0x01 && l >= 2) || (msg == 0x22 && t == 0x02 && l >= 2)) {
            uint16_t pl = 0;
            memcpy(&pl, v, 2);
            if (2u + pl <= l) {
                snsEvent(v + 2, pl);
                ++gSnsInd;
            }
        }
        at += 3 + l;
    }
}

void ipcrtrState(void *, QcomGlinkChannel *, int up) {
    IOLog("PongSlpi: GLINK IPCRTR %s\n", up ? "up" : "down");
    if (up && !gHelloSent) qrtrSendHello();
    if (up && gHelloSent && !gPdmAnnounced) pdmAnnounce();
}
void ipcrtrReceive(void *, QcomGlinkChannel *, const uint8_t *d, uint32_t n) {
    if (n < 32) return;
    uint32_t h[8];
    memcpy(h, d, 32);
    if (h[0] != 1) return;
    /* Flow control: answer confirm_rx with RESUME_TX (7) for the target port. */
    if (h[4]) {
        const uint32_t resume[5] = {7, h[6], h[7], 0, 0};
        const int rrc = qrtrSend(7, h[2], h[3], h[7], reinterpret_cast<const uint8_t *>(resume), sizeof(resume));
        if (rrc == QcomGlinkOk) {
            ++gQrtrResumes;
        } else if (rrc == QcomGlinkAgain) {
            for (auto &r : gPendingResumes) {
                if (!r.valid) {
                    r.valid = true; r.dstNode = h[2]; r.dstPort = h[3]; r.srcPort = h[7];
                    memcpy(r.payload, resume, sizeof(resume));
                    break;
                }
            }
        }
    }
    if (h[1] == 1) { // DATA
        if (h[7] == kPdmPort && h[5] <= n - 32) pdmHandle(h[2], h[3], d + 32, h[5]);
        else if (h[7] == kSnsClientPort && h[5] <= n - 32) snsData(d + 32, h[5]);
        return;
    }
    if (h[1] == 2) {
        if (!gHelloSent) qrtrSendHello();
        if (gHelloSent && !gPdmAnnounced) pdmAnnounce();
        return;
    }
    uint32_t c[5] = {};
    const uint32_t copyLen = (n - 32 < sizeof c) ? (n - 32) : uint32_t(sizeof c);
    memcpy(c, d + 32, copyLen);
    static unsigned ctlLogs = 0;
    if (ctlLogs++ < 40) {
        IOLog("PongSlpi: qrtr ctrl type=%u from %u:%x cmd=%u svc=%u inst=%#x node=%u port=%#x\n",
              h[1], h[2], h[3], c[0], c[1], c[2], c[3], c[4]);
    }
    if (h[1] == 4 && c[0] == 4 && c[1] == kSnsService) {
        gSnsNode = c[3]; gSnsPort = c[4]; gSnsNextMs = 0;
        IOLog("PongSlpi: SSC service %u discovered at %u:%x\n", kSnsService, gSnsNode, gSnsPort);
    }
}

// ---- FastRPC + apps_std (SMMU stage-1 4K on SID 0x0541 -> IOVA 0x80100000) ----
namespace frpc {
IOBufferMemoryDescriptor *bufDesc = nullptr, *tblDesc = nullptr;
uint8_t *bufVa = nullptr;
uint64_t bufPa = 0;
uint32_t cbBank = 0, smmuPages = 0;
bool up = false, done = false, serving = false;
bool initTried = false, rootOk = false, snsOk = false;
uint64_t upMs = 0, ctxSeq = 1, lastCtx = 0;
int32_t callTid = int32_t(kTgid);
uint32_t curPd = 2;
struct DoneEnt { bool used; uint64_t ctx; int32_t ret; };
DoneEnt doneTab[16];
constexpr uint32_t kSeqCap = 0x10000u, kReplyCap = 0x20000u;
struct Listener { const char *name; uint64_t base; uint32_t client, pd; uint64_t ctx; bool armed, registered; uint32_t prim[4]; uint64_t at[4]; };
Listener gL[2] = {{"root", 0x80000u, kTgid + 1u, 0, 0, false, false, {}, {}},
                  {"sensors", 0x40000u, kTgid, 2, 0, false, false, {}, {}}};
uint8_t replyBuf[kReplyCap];
zizhan_slpi_std::Fs fs;
bool fsReady = false;

int smmuR32(void *, size_t off, uint32_t *out) { if (!out || (off & 3) || off > gSmmu.bytes - 4) return -1; *out = gSmmu.r(off); return 0; }
int smmuR64(void *, size_t off, uint64_t *out) { if (!out || (off & 7) || off > gSmmu.bytes - 8) return -1; *out = *reinterpret_cast<volatile uint64_t *>(gSmmu.va + off); return 0; }
int smmuW32(void *, size_t off, uint32_t v) { if ((off & 3) || off > gSmmu.bytes - 4) return -1; gSmmu.w(off, v); return 0; }
int smmuW64(void *, size_t off, uint64_t v) { if ((off & 7) || off > gSmmu.bytes - 8) return -1; *reinterpret_cast<volatile uint64_t *>(gSmmu.va + off) = v; return 0; }
int smmuBar(void *) { __asm__ volatile("dsb sy" ::: "memory"); return 0; }

bool setupDmaAndSmmu() {
    if (bufDesc) return true;
    const auto flags = IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryHostPhysicallyContiguous);
    bufDesc = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, flags, kFrpcBytes, PAGE_SIZE);
    tblDesc = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, flags, kFrpcTableBytes, PAGE_SIZE);
    if (!bufDesc || !tblDesc || bufDesc->prepare() != kIOReturnSuccess || tblDesc->prepare() != kIOReturnSuccess) {
        IOLog("PongSlpi: FastRPC DMA alloc/prepare failed\n");
        return false;
    }
    IOByteCount bLen = 0, tLen = 0;
    bufPa = bufDesc->getPhysicalSegment(0, &bLen, kIOMemoryMapperNone);
    const uint64_t tblPa = tblDesc->getPhysicalSegment(0, &tLen, kIOMemoryMapperNone);
    if (!bufPa || !tblPa || bLen < kFrpcBytes || tLen < kFrpcTableBytes || (bufPa & 4095) || (tblPa & 4095) ||
        bufPa + kFrpcBytes >= (1ull << 36) || tblPa + kFrpcTableBytes >= (1ull << 36)) {
        IOLog("PongSlpi: FastRPC DMA PA invalid bufPa=%#llx tblPa=%#llx\n",
              (unsigned long long)bufPa, (unsigned long long)tblPa);
        return false;
    }
    bufVa = static_cast<uint8_t *>(bufDesc->getBytesNoCopy());
    uint8_t *tblVa = static_cast<uint8_t *>(tblDesc->getBytesNoCopy());
    bzero(bufVa, kFrpcBytes);
    bzero(tblVa, kFrpcTableBytes);
    cleanToPoc(bufVa, kFrpcBytes);
    cleanToPoc(tblVa, kFrpcTableBytes);
    for (uint64_t off = 0; off < kFrpcBytes; off += PAGE_SIZE) {
        if (!pmap_valid_page(ppnum_t((bufPa + off) >> PAGE_SHIFT))) {
            IOLog("PongSlpi: FastRPC DMA invalid page pa=%#llx\n", (unsigned long long)(bufPa + off));
            return false;
        }
        pmap_set_cache_attributes(ppnum_t((bufPa + off) >> PAGE_SHIFT), VM_WIMG_WCOMB);
        if ((pmap_cache_attributes(ppnum_t((bufPa + off) >> PAGE_SHIFT)) & VM_WIMG_MASK) != VM_WIMG_WCOMB) {
            IOLog("PongSlpi: FastRPC DMA WC attr failed pa=%#llx\n", (unsigned long long)(bufPa + off));
            return false;
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    if (!gSmmu.open(kSmmuBase, kSmmuSize)) { IOLog("PongSlpi: SMMU map failed\n"); return false; }
    struct Lease { bool h; Lease() : h(pong_smmu_lease_lock()) {} ~Lease() { if (h) pong_smmu_lease_unlock(); } } lease;
    if (!lease.h) { IOLog("PongSlpi: SMMU lease lock failed\n"); return false; }
    auto plan = planUfsSmmu(uint16_t(kFrpcSid), kFrpcIova, kFrpcBytes, [](unsigned o) { return gSmmu.r(o); }, 78, 120);
    IOLog("PongSlpi: FastRPC SMMU plan sid=%#x slot=%u bank=%u reuse=%u migrate=%u err=%s\n",
          kFrpcSid, plan.slot, plan.bank, plan.reuse ? 1u : 0u, plan.migrate ? 1u : 0u, plan.error ? plan.error : "none");
    if (plan.error) return false;
    ArmSmmu4KConfig bc = {32, 36, tblPa, uint32_t(kFrpcBytes / 4096)};
    ArmSmmu4KRange rng = {kFrpcIova, bufPa, kFrpcBytes, 3, 0, 2};
    ArmSmmu4KResult br = {};
    const auto built = ArmSmmu4KBuild(&bc, &rng, 1, reinterpret_cast<uint64_t *>(tblVa), kFrpcTableBytes / 4096, &br);
    if (built != ArmSmmu4KSuccess) {
        IOLog("PongSlpi: FastRPC SMMU table build failed status=%u\n", unsigned(built));
        return false;
    }
    ArmSmmu4KContextConfig cc = {};
    cc.lower = &bc; cc.lower_tables = &br; cc.id0 = gSmmu.r(0x20); cc.id2 = gSmmu.r(0x28);
    cc.asid = kFrpcSid; cc.coherent_walk = 1; cc.polled_faults = 1; cc.ignore_top_byte = 1; cc.shared_asid = 1;
    cleanToPoc(tblVa, size_t(br.table_pages) * 4096u);
    ArmSmmu4KIo io = {nullptr, gSmmu.bytes, smmuR32, smmuR64, smmuW32, smmuW64, smmuBar, 1};
    ArmSmmu4KProgramResult pr = {};
    const auto st = ArmSmmu4KProgramDisabledContext(&io, plan.bank, &cc, 20000, &pr);
    if (st != ArmSmmu4KSuccess) {
        IOLog("PongSlpi: FastRPC SMMU program bank=%u failed status=%u phase=%u fsr=%#x\n",
              plan.bank, unsigned(st), pr.phase, pr.fault_status);
        return false;
    }
    gSmmu.w(0xc00 + 4 * plan.slot, plan.bank);
    if (!plan.migrate && !plan.reuse) gSmmu.w(0x800 + 4 * plan.slot, 0x80000000u | kFrpcSid);
    if (gSmmu.r(0xc00 + 4 * plan.slot) != plan.bank || gSmmu.r(0x800 + 4 * plan.slot) != (0x80000000u | kFrpcSid)) {
        IOLog("PongSlpi: FastRPC SMMU readback mismatch\n");
        return false;
    }
    cbBank = plan.bank;
    smmuPages = plan.pages;
    IOLog("PongSlpi: FastRPC SMMU OK bank=%u slot=%u bufPa=%#llx iova=%#llx\n",
          cbBank, plan.slot, (unsigned long long)bufPa, (unsigned long long)kFrpcIova);
    return true;
}

void *fsAlloc(uint32_t n) { return IOMallocData(n); }
void fsFree(void *p, uint32_t n) { if (p) IOFreeData(p, n); }
void fsLog(const char *s) { if (s && s[0]) IOLog("PongSlpi[std]: %s\n", s); }
void fsSetup() {
    if (fsReady) return;
    fsReady = true;
    memset(&fs, 0, sizeof fs);
    fs.alloc = fsAlloc;
    fs.release = fsFree;
    fs.print = fsLog;
    fs.ramLimit = 16u * 1024u * 1024u;
    if (gSeedBlob.data && gSeedBlob.size) {
        unsigned files = 0;
        const bool ok = zizhan_slpi_std::mountSeed(fs, gSeedBlob.data, gSeedBlob.size, &files);
        gSeedFiles = files;
        IOLog("PongSlpi: mounted ZSF1 seed ok=%u files=%u bytes=%u\n", ok ? 1u : 0u, files, gSeedBlob.size);
    } else {
        IOLog("PongSlpi: warning - pong-sensors-seed missing\n");
    }
}

void state(void *, QcomGlinkChannel *, int u) {
    up = u != 0; upMs = nowMs();
    IOLog("PongSlpi: fastrpc channel %s\n", up ? "up" : "down");
}
void rx(void *, QcomGlinkChannel *, const uint8_t *d, uint32_t n) {
    if (n < 12) return;
    uint64_t ctx = 0; int32_t ret = 0;
    memcpy(&ctx, d, 8);
    memcpy(&ret, d + 8, 4);
    for (auto &e : doneTab) if (!e.used) { e = {true, ctx, ret}; break; }
}
const QcomGlinkClient kClient = {state, rx};

struct Arg { void *p; uint32_t len; };
constexpr uint32_t sc(uint32_t m, uint32_t in, uint32_t out) { return (m << 24) | (in << 16) | (out << 8); }
bool takeDone(uint64_t ctx, int32_t *ret) {
    for (auto &e : doneTab) if (e.used && e.ctx == ctx) { *ret = e.ret; e.used = false; return true; }
    return false;
}
void serviceListeners();
int invokeAt(uint64_t base, uint32_t clientId, uint32_t handle, uint32_t s, const Arg *in, unsigned nin, Arg *out, unsigned nout, uint32_t timeoutMs) {
    const unsigned n = nin + nout;
    if (n > 16 || !bufVa) return -2;
    const uint64_t meta = (16ull + 8ull + 16ull) * uint64_t(n) + 8ull * 16ull + 4ull * 64ull + 4ull;
    bzero(bufVa + base, (meta + 3) & ~3ull);
    uint64_t off = base + ((meta + 127) & ~127ull), at[16] = {};
    for (unsigned i = 0; i < n; ++i) {
        const uint32_t len = i < nin ? in[i].len : out[i - nin].len;
        const uint64_t ra = base + 16ull * i, li = base + 16ull * n + 8ull * i, pg = base + 24ull * n + 16ull * i;
        *reinterpret_cast<uint32_t *>(bufVa + li + 4) = i;
        if (!len) continue;
        off = (off + 127) & ~127ull;
        if (off + len > kFrpcBytes) return -3;
        at[i] = off;
        *reinterpret_cast<uint64_t *>(bufVa + ra) = uint64_t(uintptr_t(bufVa + off));
        *reinterpret_cast<uint64_t *>(bufVa + ra + 8) = len;
        *reinterpret_cast<uint32_t *>(bufVa + li) = 1;
        const uint64_t first = (kFrpcIova + off) & ~0xfffull, last = (kFrpcIova + off + len - 1) & ~0xfffull;
        *reinterpret_cast<uint64_t *>(bufVa + pg) = (uint64_t(kSidCb) << 32) | first;
        *reinterpret_cast<uint64_t *>(bufVa + pg + 8) = last - first + 0x1000;
        if (i < nin && in[i].p) memcpy(bufVa + off, in[i].p, len);
        off += len;
    }
    cleanToPoc(bufVa + base, size_t(off - base));
    struct __attribute__((packed)) { int32_t client; int32_t tid; uint64_t ctx; uint32_t handle, sc; uint64_t addr, size; } msg = {
        int32_t(clientId), callTid, (ctxSeq++ << 8) | curPd, handle, s,
        (uint64_t(kSidCb) << 32) | (kFrpcIova + base), (off - base + 0xfff) & ~0xfffull
    };
    lastCtx = msg.ctx;
    int rc = qcom_glink_send(&gGlink, gFrpcCh, &msg, sizeof msg);
    for (uint64_t s0 = nowMs(); rc == QcomGlinkAgain && nowMs() - s0 < 2000;) {
        glinkService();
        IOSleep(2);
        rc = qcom_glink_send(&gGlink, gFrpcCh, &msg, sizeof msg);
    }
    if (rc != QcomGlinkOk) return -4;
    if (!timeoutMs) return 0;
    const uint64_t t0 = nowMs();
    int32_t ret = 0;
    bool got = false;
    while (!(got = takeDone(msg.ctx, &ret)) && nowMs() - t0 < timeoutMs) {
        glinkService();
        serviceListeners();
        IOSleep(1);
    }
    if (!got) return -5;
    for (unsigned i = nin; i < n; ++i) {
        if (!at[i] || !out[i - nin].p) continue;
        memcpy(out[i - nin].p, bufVa + at[i], out[i - nin].len);
    }
    return ret;
}
bool next2(Listener &l, uint32_t rctx, int32_t result, uint32_t replyLen) {
    l.prim[0] = rctx; l.prim[1] = uint32_t(result); l.prim[2] = replyLen; l.prim[3] = kSeqCap;
    uint32_t outPrim[4] = {};
    Arg in[2] = {{l.prim, 16}, {replyBuf, replyLen}}, out[2] = {{outPrim, 16}, {replyBuf, kSeqCap}};
    curPd = l.pd;
    callTid = int32_t(l.client + 0x100);
    const int r = invokeAt(l.base, l.client, 3, sc(4, 2, 2), in, 2, out, 2, 0);
    callTid = int32_t(kTgid);
    l.ctx = lastCtx;
    l.armed = r == 0;
    for (unsigned i = 0; i < 4; ++i) {
        const uint64_t ra = l.base + 16ull * i;
        const uint64_t va = *reinterpret_cast<uint64_t *>(bufVa + ra);
        l.at[i] = (va >= uintptr_t(bufVa) && va < uintptr_t(bufVa + kFrpcBytes)) ? va - uintptr_t(bufVa) : 0;
    }
    return l.armed;
}
bool registerDefault(Listener &l) {
    static const char name[] = "adsp_default_listener";
    static uint8_t dlerr[256];
    uint32_t prim[2] = {uint32_t(sizeof name), uint32_t(sizeof dlerr)}, outPrim[2] = {0, 0xffffffffu};
    Arg in[2] = {{prim, 8}, {const_cast<char *>(name), uint32_t(sizeof name)}},
        out[2] = {{outPrim, 8}, {dlerr, uint32_t(sizeof dlerr)}};
    curPd = l.pd;
    callTid = int32_t(kTgid);
    int r = invokeAt(0, l.client, 0, sc(0, 2, 2), in, 2, out, 2, 5000);
    dlerr[sizeof dlerr - 1] = 0;
    IOLog("PongSlpi: FastRPC %s open %s rc=%d handle=%#x err=%d [%.60s]\n",
          l.name, name, r, outPrim[0], int32_t(outPrim[1]), reinterpret_cast<const char *>(dlerr));
    if (r || outPrim[1]) return false;
    curPd = l.pd;
    r = invokeAt(0, l.client, outPrim[0], sc(0, 0, 0), nullptr, 0, nullptr, 0, 5000);
    IOLog("PongSlpi: FastRPC %s default_listener_register rc=%d\n", l.name, r);
    return r == 0;
}
bool attach(Listener &l) {
    int32_t id = int32_t(l.client);
    Arg a = {&id, 4};
    curPd = l.pd;
    callTid = int32_t(kTgid);
    const int r = invokeAt(0, 0, 1, sc(0, 1, 0), &a, 1, nullptr, 0, 3000);
    if (r != 0) {
        IOLog("PongSlpi: FastRPC %s pd attach rc=%d (%#x)\n", l.name, r, uint32_t(r));
        return false;
    }
    IOLog("PongSlpi: FastRPC %s pd attached\n", l.name);
    curPd = l.pd;
    callTid = int32_t(l.client + 0x100);
    const int r2 = invokeAt(0, l.client, 3, sc(3, 0, 0), nullptr, 0, nullptr, 0, 3000);
    callTid = int32_t(kTgid);
    IOLog("PongSlpi: FastRPC %s listener_init2 rc=%d\n", l.name, r2);
    if (r2 != 0 || !next2(l, 0, -1, 0)) return false;
    l.registered = registerDefault(l);
    IOLog("PongSlpi: FastRPC listener %s registered=%u\n", l.name, l.registered ? 1u : 0u);
    return l.registered;
}
void serveOne(Listener &l) {
    static uint8_t inCopy[kSeqCap];
    static unsigned openLogs = 0;
    uint32_t outPrim[4] = {};
    if (!l.at[2] || !l.at[3]) { (void)next2(l, 0, -1, 0); return; }
    memcpy(outPrim, bufVa + l.at[2], 16);
    const uint32_t rctx = outPrim[0], handle = outPrim[1], rsc = outPrim[2], need = outPrim[3];
    uint32_t method = (rsc >> 24) & 0x1fu;
    const uint32_t nin = (rsc >> 16) & 0xffu, nout = (rsc >> 8) & 0xffu;
    if (nin > 16 || nout > 16 || need > kSeqCap) { (void)next2(l, rctx, 0x14, 0); return; }
    memcpy(inCopy, bufVa + l.at[3], need);
    uint8_t *inP[16] = {}, *outP[16] = {};
    uint32_t inLen[16] = {}, outLen[16] = {};
    uint32_t pos = 0;
    bool bad = false;
    for (unsigned i = 0; i < nin; ++i) {
        if (pos + 4 > need) { bad = true; break; }
        memcpy(&inLen[i], inCopy + pos, 4); pos += 4;
        if (inLen[i]) {
            pos = (pos + 7u) & ~7u;
            if (pos > need || inLen[i] > need - pos) { bad = true; break; }
            inP[i] = inCopy + pos;
            pos += inLen[i];
        }
    }
    for (unsigned i = 0; i < nout && !bad; ++i) {
        if (pos + 4 > need) { bad = true; break; }
        memcpy(&outLen[i], inCopy + pos, 4); pos += 4;
    }
    uint32_t rpos = 0;
    for (unsigned i = 0; i < nout && !bad; ++i) {
        if (rpos + 4 > kReplyCap) { bad = true; break; }
        memcpy(replyBuf + rpos, &outLen[i], 4); rpos += 4;
        if (outLen[i]) {
            rpos = (rpos + 7u) & ~7u;
            if (rpos > kReplyCap || outLen[i] > kReplyCap - rpos) { bad = true; break; }
            outP[i] = replyBuf + rpos;
            memset(outP[i], 0, outLen[i]);
            rpos += outLen[i];
        }
    }
    if (bad) { (void)next2(l, rctx, 0xe, 0); return; }
    auto str = [&](unsigned i) -> const char * {
        if (i >= nin || !inP[i] || !inLen[i] || inP[i][inLen[i] - 1]) return "";
        return reinterpret_cast<const char *>(inP[i]);
    };
    auto put32 = [&](unsigned o, unsigned word, uint32_t v) {
        if (o < nout && outP[o] && outLen[o] >= 4 * word + 4) memcpy(outP[o] + 4 * word, &v, 4);
    };
    int32_t result = 0x14;
    if (handle == 0 && method == 0) {
        const bool isStd = !strcmp(str(1), "apps_std");
        put32(0, 0, isStd ? kStdHandle : 0);
        put32(0, 1, isStd ? 0 : 0x3eu);
        result = isStd ? 0 : 0x3eu;
        IOLog("PongSlpi: FastRPC %s open module '%s' -> %d\n", l.name, str(1), result);
    } else if (handle == 0 && method == 1) {
        result = 0;
    } else if (handle == kStdHandle) {
        if (method == 31 && inP[0] && inLen[0] >= 4) memcpy(&method, inP[0], 4);
        fsSetup();
        const zizhan_slpi_std::Call call{inP, inLen, nin, outP, outLen, nout};
        result = zizhan_slpi_std::invoke(fs, method, call);
        if ((method == 0 || method == 19 || (result && method != 4 && method != 5 && method != 28 && method != 3 && method != 10 && method != 12)) && openLogs < 24) {
            ++openLogs;
            const char *name = method == 19 ? str(3) : str(1);
            IOLog("PongSlpi: apps_std %s(%u) [%.96s] -> %d\n", zizhan_slpi_std::methodName(method), method, name, result);
        }
    }
    (void)next2(l, rctx, result, result ? 0 : rpos);
}
void serviceListeners() {
    if (serving) return;
    serving = true;
    for (auto &l : gL) {
        int32_t ret = 0;
        if (l.armed && takeDone(l.ctx, &ret)) {
            l.armed = false;
            if (ret == 0) serveOne(l);
            else (void)next2(l, 0, -1, 0);
        }
    }
    serving = false;
}
void step() {
    if (!up || done) return;
    static uint64_t nextRootMs = 0, nextSnsMs = 0;
    static unsigned rootTries = 0, snsTries = 0;
    if (!initTried) {
        initTried = true;
        if (!setupDmaAndSmmu()) { done = true; return; }
        fsSetup();
    }
    const uint64_t now = nowMs();
    if (!rootOk && now >= nextRootMs && rootTries < 20) {
        ++rootTries;
        nextRootMs = now + 500;
        rootOk = attach(gL[0]);
    }
    if (!snsOk && now >= nextSnsMs && snsTries < 40) {
        ++snsTries;
        nextSnsMs = now + 500;
        snsOk = attach(gL[1]);
    }
    serviceListeners();
}
} // namespace frpc

void glinkService() {
    if (!gGlinkOn || gInGlinkPoll) return;
    if (!gGlink.rx.data) {
        uint32_t rSz = 0;
        if (volatile uint8_t *rx = smemItem(kItemGlinkRx, &rSz)) qcom_glink_set_rx(&gGlink, rx, rSz);
    }
    gInGlinkPoll = true;
    qcom_glink_poll(&gGlink);
    flushPendingResumes();
    gInGlinkPoll = false;
}

void glinkStart() {
    static const QcomGlinkClient kIpcrtrClient = {ipcrtrState, ipcrtrReceive};
    if (lockSmem()) {
        (void)qcom_smem_alloc(&gSmem, &gPart, kItemGlinkDesc, 32);
        (void)qcom_smem_alloc(&gSmem, &gPart, kItemGlinkTx, kGlinkFifo);
        unlockSmem();
    }
    uint32_t dSz = 0, tSz = 0;
    volatile uint8_t *desc = smemItem(kItemGlinkDesc, &dSz);
    volatile uint8_t *tx = smemItem(kItemGlinkTx, &tSz);
    if (!desc || !tx || dSz < 16 || tSz < 64) {
        IOLog("PongSlpi: glinkStart missing items desc=%p(%u) tx=%p(%u)\n", desc, dSz, tx, tSz);
        return;
    }
    volatile uint32_t *d = reinterpret_cast<volatile uint32_t *>(desc);
    const QcomGlinkFifo txF = {&d[1], &d[0], tx, tSz}, rxF = {&d[3], &d[2], nullptr, 0};
    qcom_glink_init(&gGlink, txF, rxF, kickGlink, nullptr);
    gIpcrtr = qcom_glink_channel(&gGlink, "IPCRTR", 0x4400, 4, gIpcrtrStore, &kIpcrtrClient, nullptr, 1);
    frpc::bufDesc = nullptr;
    gFrpcCh = qcom_glink_channel(&gGlink, "fastrpcglink-apps-dsp", 0x400, 4, gFrpcStore, &frpc::kClient, nullptr, 0);
    gGlinkOn = true;
    glinkService();
}

void publishSensors() {
    if (!gNode) return;
    gNode->setProperty("PongSlpiStage", uint64_t(__atomic_load_n(&gStage, __ATOMIC_ACQUIRE)), 32);
    gNode->setProperty("PongSlpiError", uint64_t(uint32_t(__atomic_load_n(&gErr, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongSeedFiles", uint64_t(gSeedFiles), 32);
    gNode->setProperty("PongFsOpens", uint64_t(frpc::fs.opens), 32);
    gNode->setProperty("PongFsMissing", uint64_t(frpc::fs.missing), 32);
    gNode->setProperty("PongFsReadBytes", uint64_t(frpc::fs.readBytes), 32);
    gNode->setProperty("PongFsWrittenBytes", uint64_t(frpc::fs.writtenBytes), 32);
    if (frpc::fs.lastMissing[0]) gNode->setProperty("PongFsLastMissing", frpc::fs.lastMissing);
    gNode->setProperty("PongFrpcUp", frpc::up);
    gNode->setProperty("PongFrpcRootOk", frpc::rootOk);
    gNode->setProperty("PongFrpcSnsOk", frpc::snsOk);
    gNode->setProperty("PongFrpcBank", uint64_t(frpc::cbBank), 32);
    gNode->setProperty("PongQrtrResumes", uint64_t(gQrtrResumes), 32);
    gNode->setProperty("PongSnsNode", uint64_t(gSnsNode), 32);
    gNode->setProperty("PongSnsPort", uint64_t(gSnsPort), 32);
    gNode->setProperty("PongSnsInd", uint64_t(gSnsInd), 32);
    gNode->setProperty("PongSnsResp", uint64_t(gSnsResp), 32);
    gNode->setProperty("PongAlsFound", gAlsFound);
    gNode->setProperty("PongAlsMillilux", uint64_t(uint32_t(__atomic_load_n(&gAlsMlux, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongAlsSamples", uint64_t(__atomic_load_n(&gAlsSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongAlsBackFound", gAlsBackFound);
    gNode->setProperty("PongAlsBackMillilux", uint64_t(uint32_t(__atomic_load_n(&gAlsBackMlux, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongAlsBackSamples", uint64_t(__atomic_load_n(&gAlsBackSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongRgbSamples", uint64_t(__atomic_load_n(&gRgbSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongAccelFound", gAccelFound);
    gNode->setProperty("PongAccelSamples", uint64_t(__atomic_load_n(&gAccelSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongGyroFound", gGyroFound);
    gNode->setProperty("PongGyroSamples", uint64_t(__atomic_load_n(&gGyroSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongMagFound", gMagFound);
    gNode->setProperty("PongMagSamples", uint64_t(__atomic_load_n(&gMagSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongProxFound", gProxFound);
    gNode->setProperty("PongProxNear", uint64_t(uint32_t(__atomic_load_n(&gProxNear, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongProxSamples", uint64_t(__atomic_load_n(&gProxSamples, __ATOMIC_RELAXED)), 32);
    char buf[64];
    snprintf(buf, sizeof buf, "%d,%d,%d", gRgb[0], gRgb[1], gRgb[2]);
    gNode->setProperty("PongRgbMilli", buf);
    snprintf(buf, sizeof buf, "%d,%d,%d", gAccel[0], gAccel[1], gAccel[2]);
    gNode->setProperty("PongAccelMilliMS2", buf);
    snprintf(buf, sizeof buf, "%d,%d,%d", gGyro[0], gGyro[1], gGyro[2]);
    gNode->setProperty("PongGyroMilliRadS", buf);
    snprintf(buf, sizeof buf, "%d,%d,%d", gMag[0], gMag[1], gMag[2]);
    gNode->setProperty("PongMagMilliUT", buf);
}

void slpiWorker(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "pong_slpi");
    IOLog("PongSlpi: worker started, waiting for ADSP\n");
    for (unsigned i = 0; i < 600 && !pong_adsp_running(); ++i) IOSleep(100);
    if (!pong_adsp_running()) { setStage(-1, ETIMEDOUT); return; }

    gNode = OSTypeAlloc(IOService);
    if (gNode && gNode->init()) {
        gNode->setName("PongSensors");
        if (gNode->attach(IOService::getPlatform())) {
            gNode->registerService();
            IOLog("PongSlpi: PongSensors node registered\n");
        } else {
            IOLog("PongSlpi: PongSensors attach failed\n");
            gNode->release();
            gNode = nullptr;
        }
    } else {
        IOLog("PongSlpi: PongSensors alloc/init failed\n");
        if (gNode) { gNode->release(); gNode = nullptr; }
    }

    setStage(1);
    if (!loadBootPayloadBlob("pong-slpi", "PSLZ", 16u * 1024u * 1024u, gFwBlob)) {
        setStage(-2, ENOENT); publishSensors(); return;
    }
    const bool gotSeed = loadBootPayloadBlob("pong-sensors-seed", "PFSZ", 2u * 1024u * 1024u, gSeedBlob);
    IOLog("PongSlpi: payloads fw=%u seed=%u(ok=%u)\n", gFwBlob.size, gSeedBlob.size, gotSeed ? 1u : 0u);

    QcomMdtImage mdt = {};
    if (qcom_mdt_parse(&mdt, gFwBlob.size, fwRead, nullptr) != QcomMdtOk || qcom_mdt_span(&mdt) > kSlpiSize) {
        setStage(-3, EFTYPE); gFwBlob.release(); publishSensors(); return;
    }
    if (!gSmemW.open(kSmem, kSmemSize) || !gMutex.open(kMutex, 0x1000)) {
        setStage(-4, ENOMEM); gFwBlob.release(); publishSensors(); return;
    }
    gSmem = {gSmemW.va, uint32_t(kSmemSize)};
    if (qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_APPS, kRemote, &gPart) != QcomSmemOk) {
        setStage(-5, ENODEV); gFwBlob.release(); publishSensors(); return;
    }
    int rc = -1;
    if (lockSmem()) {
        rc = qcom_smem_alloc(&gSmem, &gPart, kItemOut, QCOM_SMP2P_ITEM_BYTES);
        unlockSmem();
    }
    if (rc != QcomSmemOk && rc != QcomSmemExists) {
        setStage(-6, rc); gFwBlob.release(); publishSensors(); return;
    }
    uint32_t outSz = 0;
    volatile uint8_t *out = smemItem(kItemOut, &outSz);
    if (!out || outSz < QCOM_SMP2P_ITEM_BYTES) {
        setStage(-7, ENODEV); gFwBlob.release(); publishSensors(); return;
    }
    qcom_smp2p_init_out(&gP2p, reinterpret_cast<volatile uint32_t *>(out), 0, kRemote);
    gStopEntry = qcom_smp2p_add_entry(&gP2p, "master-kernel");
    if (gStopEntry < 0) { setStage(-8, EIO); gFwBlob.release(); publishSensors(); return; }
    (void)pong_ipcc_subscribe(kIpccSlpi, QCOM_IPCC_SIGNAL_SMP2P, ipccIrq, reinterpret_cast<void *>(uintptr_t(kEvSmp2p)));
    (void)pong_ipcc_subscribe(kIpccSlpi, QCOM_IPCC_SIGNAL_GLINK_QMP, ipccIrq, reinterpret_cast<void *>(uintptr_t(kEvGlink)));
    (void)pong_ipcc_send(kIpccSlpi, QCOM_IPCC_SIGNAL_SMP2P);

    setStage(2);
    int lr = EAGAIN;
    for (unsigned i = 0; i < 150; ++i) {
        lr = pong_adsp_slpi_load_state(1);
        if (lr == 0) break;
        if (lr != EAGAIN) break;
        IOSleep(20);
    }
    if (lr != 0) { setStage(-9, lr); gFwBlob.release(); publishSensors(); return; }

    Win db = {};
    if (!db.open(kCmdDb, kCmdDbSize)) { setStage(-10, ENOMEM); gFwBlob.release(); publishSensors(); return; }
    uint8_t *dbCopy = static_cast<uint8_t *>(IOMallocData(kCmdDbSize));
    if (!dbCopy) { db.close(); setStage(-10, ENOMEM); gFwBlob.release(); publishSensors(); return; }
    for (size_t i = 0; i < kCmdDbSize; i += 4) { const uint32_t w = db.r(i); memcpy(dbCopy + i, &w, 4); }
    db.close();
    QcomRpmhResource cx = {}, mx = {};
    uint32_t cxIdx = 0, mxIdx = 0;
    const bool railsOk = !qcom_cmd_db_find(dbCopy, kCmdDbSize, "lcx.lvl", &cx) &&
                         !qcom_cmd_db_find(dbCopy, kCmdDbSize, "lmx.lvl", &mx) &&
                         !qcom_rpmh_level_index(&cx, 384, &cxIdx) &&
                         !qcom_rpmh_level_index(&mx, 384, &mxIdx) &&
                         pong_rpmh_vote(cx.address, cxIdx) && pong_rpmh_vote(mx.address, mxIdx);
    IOFreeData(dbCopy, kCmdDbSize);
    if (!railsOk) { setStage(-11, EIO); gFwBlob.release(); publishSensors(); return; }

    setStage(3);
    const uint64_t metaBytes = qcom_mdt_metadata_size(&mdt);
    IOBufferMemoryDescriptor *meta = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryHostPhysicallyContiguous), metaBytes, PAGE_SIZE);
    uint64_t mPhys = 0;
    bool mOk = false;
    bool usedFallback = false;
    if (meta && meta->prepare() == kIOReturnSuccess) {
        IOByteCount mSpan = 0;
        mPhys = meta->getPhysicalSegment(0, &mSpan, kIOMemoryMapperNone);
        uint8_t *mVa = static_cast<uint8_t *>(meta->getBytesNoCopy());
        if (mPhys && !(mPhys & 4095) && mSpan >= metaBytes && mPhys + metaBytes < (1ull << 32)) {
            mOk = qcom_mdt_metadata(&mdt, fwRead, nullptr, mVa, metaBytes) == QcomMdtOk;
            if (mOk) cleanToPoc(mVa, size_t(metaBytes));
        }
    }
    if (!mOk && metaBytes <= kMetaFallbackSize) {
        Win fb = {};
        uint8_t *staging = static_cast<uint8_t *>(IOMallocData(size_t(metaBytes)));
        if (staging && fb.open(kMetaFallbackBase, size_t(kMetaFallbackSize), kIOMapInhibitCache) &&
            qcom_mdt_metadata(&mdt, fwRead, nullptr, staging, metaBytes) == QcomMdtOk) {
            for (uint64_t i = 0; i < metaBytes; i += 4) {
                uint32_t w = 0;
                memcpy(&w, staging + i, metaBytes - i < 4 ? size_t(metaBytes - i) : 4);
                fb.w(size_t(i), w);
            }
            mPhys = kMetaFallbackBase;
            mOk = true;
            usedFallback = true;
        }
        fb.close();
        if (staging) IOFreeData(staging, size_t(metaBytes));
    }
    const ScmResult preSd = scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPas, 0, 0);
    const ScmResult initR = mOk ? scm(QCOM_SCM_PAS_INIT_IMAGE, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0), kPas, mPhys, 0) : ScmResult{-1, 0};
    const bool initOk = mOk && scmOk(initR);
    const ScmResult memR = (initOk && mdt.relocatable) ? scm(QCOM_SCM_PAS_MEM_SETUP, qcom_scm_args(3, 0, 0, 0), kPas, kSlpiBase, qcom_mdt_span(&mdt)) : ScmResult{0, 0};
    const bool memOk = initOk && (!mdt.relocatable || scmOk(memR));
    IOLog("PongSlpi: PAS12 meta=%llu phys=%#llx fb=%u pre=%lld/%#llx init=%lld/%#llx mem=%lld/%#llx\n",
          (unsigned long long)metaBytes, (unsigned long long)mPhys, usedFallback ? 1u : 0u,
          (long long)preSd.x0, (unsigned long long)preSd.x1,
          (long long)initR.x0, (unsigned long long)initR.x1,
          (long long)memR.x0, (unsigned long long)memR.x1);
    if (meta) { meta->complete(); meta->release(); }
    if (!mOk) { setStage(-12, ENOMEM); gFwBlob.release(); publishSensors(); return; }
    if (!memOk) { setStage(-13, EIO); gFwBlob.release(); publishSensors(); return; }

    Win region = {};
    if (!region.open(kSlpiBase, kSlpiSize, kIOMapWriteCombineCache)) {
        setStage(-14, ENOMEM); gFwBlob.release(); publishSensors(); return;
    }
    for (unsigned i = 0; i < mdt.count; ++i) {
        const QcomMdtSegment &s = mdt.segment[i];
        uint64_t at = 0;
        if (!s.load) continue;
        if (qcom_mdt_place(&mdt, i, kSlpiBase, kSlpiSize, &at) != QcomMdtOk) {
            region.close(); setStage(-15, EFTYPE); gFwBlob.release(); publishSensors(); return;
        }
        volatile uint8_t *dst = region.va + at;
        for (size_t k = 0; k < size_t(s.file_size); ++k) dst[k] = gFwBlob.data[s.file_offset + k];
        if (s.memory_size > s.file_size) {
            volatile uint8_t *z = dst + s.file_size;
            size_t rem = size_t(s.memory_size - s.file_size);
            size_t j = 0;
            for (; ((uintptr_t(z + j) & 7u) == 0) && j + 8 <= rem; j += 8) *reinterpret_cast<volatile uint64_t *>(z + j) = 0;
            for (; j < rem; ++j) z[j] = 0;
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    region.close();
    gFwBlob.release();

    setStage(4);
    const ScmResult authR = scm(QCOM_SCM_PAS_AUTH_AND_RESET, qcom_scm_args(1, 0, 0, 0), kPas, 0, 0);
    if (!scmOk(authR)) {
        IOLog("PongSlpi: auth_and_reset failed x0=%lld x1=%#llx\n", (long long)authR.x0, (unsigned long long)authR.x1);
        setStage(-16, EACCES); publishSensors(); return;
    }
    IOLog("PongSlpi: PAS12 authenticated and started (SLPI @ %#llx)\n", (unsigned long long)kSlpiBase);

    uint32_t bits = 0, lastBits = 0xffffffffu;
    bool ready = false;
    for (;;) {
        if (slaveBits(&bits) && bits != lastBits) {
            lastBits = bits;
            IOLog("PongSlpi: slave bits=%#x\n", bits);
            if (bits & kFatal) { setStage(-17, EIO); publishSensors(); return; }
            if ((bits & kReady) && !ready) {
                ready = true;
                setStage(5);
                glinkStart();
                IOLog("PongSlpi: PASS ready, GLINK + QRTR + FastRPC active\n");
                publishSensors();
            }
        }
        glinkService();
        if (frpc::up) frpc::step();
        const uint64_t now = nowMs();
        if (gSnsNode != 0xffffffffu && gIpcrtr && gIpcrtr->up && now >= gSnsNextMs) {
            switch (gSnsStage) {
            case 0: snsSuid("registry"); gSnsNextMs = now + 150; gSnsStage = 1; break;
            case 1: snsSuid("ambient_light"); gSnsNextMs = now + 150; gSnsStage = 2; break;
            case 2: snsSuid("ambient_light_back"); gSnsNextMs = now + 150; gSnsStage = 3; break;
            case 3: snsSuid("rgb"); gSnsNextMs = now + 150; gSnsStage = 4; break;
            case 4: snsSuid("accel"); gSnsNextMs = now + 150; gSnsStage = 5; break;
            case 5: snsSuid("gyro"); gSnsNextMs = now + 150; gSnsStage = 6; break;
            case 6: snsSuid("mag"); gSnsNextMs = now + 150; gSnsStage = 7; break;
            case 7: snsSuid("proximity"); gSnsNextMs = now + 250; gSnsStage = 8; break;
            default:
                if (gAlsFound && !gAlsOn) {
                    if (snsSend(gAlsLo, gAlsHi, 514, nullptr, 0)) gAlsOn = true;
                }
                if (gAlsBackFound && !gAlsBackOn) {
                    if (snsSend(gAlsBackLo, gAlsBackHi, 514, nullptr, 0)) gAlsBackOn = true;
                }
                if (gRgbFound && !gRgbOn) {
                    if (snsSend(gRgbLo, gRgbHi, 514, nullptr, 0)) gRgbOn = true;
                }
                if (gAccelFound && !gAccelOn) snsStream(gAccelLo, gAccelHi, 0x41200000u /* 10 Hz */, gAccelOn);
                if (gGyroFound && !gGyroOn) snsStream(gGyroLo, gGyroHi, 0x41200000u /* 10 Hz */, gGyroOn);
                if (gMagFound && !gMagOn) snsStream(gMagLo, gMagHi, 0x41200000u /* 10 Hz */, gMagOn);
                if (gProxFound && !gProxOn) {
                    if (snsSend(gProxLo, gProxHi, 514, nullptr, 0)) gProxOn = true;
                }
                gSnsNextMs = now + 1000;
                break;
            }
        }
        if (now - gLastPubMs >= 1000) {
            gLastPubMs = now;
            publishSensors();
        }
        uint64_t dl = 0;
        const uint32_t waitMs = (!ready) ? 25u : ((!gAlsOn && !gAccelOn) ? 5u : 50u);
        clock_interval_to_deadline(waitMs, kMillisecondScale, &dl);
        assert_wait_deadline(reinterpret_cast<event_t>(const_cast<uint32_t *>(&gPending)), THREAD_UNINT, dl);
        if (__atomic_exchange_n(&gPending, 0u, __ATOMIC_ACQ_REL)) {
            clear_wait(current_thread(), THREAD_AWAKENED);
        } else {
            thread_block(THREAD_CONTINUE_NULL);
            (void)__atomic_exchange_n(&gPending, 0u, __ATOMIC_ACQ_REL);
        }
    }
}

} // namespace

extern "C" void pong_slpi_probe(void) {
    unsigned enabled = 0;
    PE_parse_boot_argn("pong_slpi", &enabled, sizeof enabled);
    IOLog("PongSlpi: probe enabled=%u\n", enabled);
    if (enabled != 1) return;
    static uint32_t started = 0;
    if (__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) return;
    thread_t th = nullptr;
    const kern_return_t kr = kernel_thread_start(slpiWorker, nullptr, &th);
    if (kr == KERN_SUCCESS) thread_deallocate(th);
    else IOLog("PongSlpi: kernel_thread_start failed kr=%d\n", kr);
}
