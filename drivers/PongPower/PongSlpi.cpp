// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong SM8475 (CAPE, soc_id=530) SLPI sensor DSP bring-up and QSH/SEE client.
// Ported from ZizhanSlpi.cpp (same SM8475 qcom,waipio-slpi-pas silicon):
// - PAS 12, carveout slpi_region 0x88000000 + 0x1900000 (excluded in board.toml).
// - SMEM 0x80900000 / 2 MiB, APSS 0 / SLPI 3, SMP2P in 481 / out 430, crash 424.
// - IPCC client 4, GLINK desc 478 / TX 479 / RX 480, IPCRTR + fastrpcglink-apps-dsp.
// - FastRPC sdsprpc-smd CB13 SID 0x0541 mapped via ArmSmmu4K stage-1 4K (IOVA 0x80100000).
// - Firmware (pong-slpi, PSLZ) and ZSF1 sensor registry seed (pong-sensors-seed, PFSZ)
//   loaded from /chosen/boot-payload; zero writes to Android partitions.
// - Publishes live readings on IORegistry service "PongSensors" and forwards ambient_light
//   (millilux) to ShengAlsHidService (IOHIDEventService 0xFF00/0x04) for CoreBrightness.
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

#include "../NativeUfs/SmmuTakeover.h"
#include "../PongAdreno/ArmSmmu4K/ArmSmmu4KProgram.h"

extern "C" {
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
}
#include "ZizhanSlpiSensors.h"
#include "ZizhanSlpiStd.h"

namespace {

constexpr uint64_t kSmem = 0x80900000ull, kSmemSize = 0x200000ull;
constexpr uint64_t kMutex = 0x1f40000ull + 3ull * 0x1000ull;
constexpr uint64_t kCmdDb = 0x80860000ull, kCmdDbSize = 0x20000ull;
constexpr uint64_t kSlpiBase = 0x88000000ull, kSlpiSize = 0x1900000ull;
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
uint8_t gIpcrtrStore[0x800 * 4];
uint8_t gFrpcStore[0x400 * 4];
bool gGlinkOn = false, gHelloSent = false, gPdmAnnounced = false, gInGlinkPoll = false;
volatile uint32_t gPending = 0;
volatile int32_t gStage = 0, gErr = 0;
OwnedBlob gFwBlob, gSeedBlob;
IOService *gNode = nullptr;

// Live sensor state (exported to PongSensors IORegistry node)
uint32_t gSnsNode = 0xffffffffu, gSnsPort = 0, gSnsTxn = 0x100u, gSnsStage = 0;
uint64_t gSnsNextMs = 0, gLastPubMs = 0;
bool gAlsFound = false, gAccelFound = false, gGyroFound = false, gMagFound = false, gProxFound = false;
bool gAlsOn = false, gAlsFallback = false, gAccelOn = false, gGyroOn = false, gMagOn = false, gProxOn = false;
uint64_t gAlsLo, gAlsHi, gAccelLo, gAccelHi, gGyroLo, gGyroHi, gMagLo, gMagHi, gProxLo, gProxHi;
uint32_t gAlsSamples, gAccelSamples, gGyroSamples, gMagSamples, gProxSamples;
int32_t gAlsMlux, gAccel[3], gGyro[3], gMag[3], gProxNear;

void setStage(int32_t st, int32_t err = 0) {
    __atomic_store_n(&gStage, st, __ATOMIC_RELEASE);
    if (err) __atomic_store_n(&gErr, err, __ATOMIC_RELEASE);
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
        const uint32_t k = wire == 1 ? 8u : 4u;
        if (in.at + k > in.n) return false;
        for (uint32_t i = 0; i < k; ++i) val |= uint64_t(in.d[in.at + i]) << (8 * i);
        in.at += k;
        return true;
    }
    if (wire == 2) {
        uint64_t l;
        if (!var(l) || in.at + l > in.n) return false;
        ptr = in.d + in.at; len = uint32_t(l); in.at += uint32_t(l);
        return true;
    }
    return false;
}

// ---- QRTR over GLINK IPCRTR ----
void glinkService();
int qrtrSend(uint32_t type, uint32_t dstNode, uint32_t dstPort, uint32_t srcPort, const uint8_t *payload, uint32_t len) {
    if (!gIpcrtr || len > 512) return QcomGlinkTooBig;
    uint8_t pkt[32 + 512];
    const uint32_t h[8] = {1, type, kQrtrNodeApps, srcPort, 0, len, dstNode, dstPort};
    memcpy(pkt, h, 32);
    if (len && payload) memcpy(pkt + 32, payload, len);
    const uint32_t total = 32 + ((len + 3u) & ~3u);
    if (total > 32 + len) memset(pkt + 32 + len, 0, total - (32 + len));
    return qcom_glink_send(&gGlink, gIpcrtr, pkt, total);
}
void qrtrSendHello() {
    const uint32_t pkt[8] = {1, 2, kQrtrNodeApps, kQrtrPortCtrl, 0, 0, 0xffffffffu, kQrtrPortCtrl};
    gHelloSent = qcom_glink_send(&gGlink, gIpcrtr, pkt, sizeof pkt) == QcomGlinkOk;
}
void pdmAnnounce() {
    const uint32_t c[5] = {4, 0x40, 0x101, kQrtrNodeApps, kPdmPort};
    (void)qrtrSend(4, kSlpiNode, kQrtrPortCtrl, kQrtrPortCtrl, reinterpret_cast<const uint8_t *>(c), sizeof c);
    gPdmAnnounced = true;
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
void snsData(const uint8_t *q, uint32_t n) {
    if (n < 7 || q[0] != 4) return;
    const uint16_t len = uint16_t(q[5] | (q[6] << 8));
    if (7u + len > n) return;
    const uint8_t *pb = nullptr;
    uint32_t pbLen = 0;
    for (uint32_t at = 7; at + 3 <= 7u + len;) {
        const uint8_t t = q[at];
        const uint16_t l = uint16_t(q[at + 1] | (q[at + 2] << 8));
        if (at + 3 + l > 7u + len) break;
        if (t == 0x01 && l >= 2) {
            const uint16_t pl = uint16_t(q[at + 3] | (q[at + 4] << 8));
            if (pl <= l - 2) { pb = q + at + 5; pbLen = pl; }
        }
        at += 3 + l;
    }
    if (!pb) return;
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
                char type[40] = ""; uint64_t flo = 0, fhi = 0; unsigned count = 0;
                while (pbNext(s, sf, sw, sv, sp, sl)) {
                    if (sf == 1 && sw == 2) { const uint32_t k = sl < sizeof type - 1 ? sl : sizeof type - 1; memcpy(type, sp, k); type[k] = 0; }
                    if (sf == 2 && sw == 2) {
                        PbIn u = {sp, sl, 0}; uint32_t uf, uw, ul; uint64_t uv; const uint8_t *up;
                        uint64_t a = 0, b = 0;
                        while (pbNext(u, uf, uw, uv, up, ul)) { if (uf == 1 && uw == 1) a = uv; if (uf == 2 && uw == 1) b = uv; }
                        if (!count++) { flo = a; fhi = b; }
                    }
                }
                if (count) {
                    if (!strcmp(type, "ambient_light") && !gAlsFound) { gAlsFound = true; gAlsLo = flo; gAlsHi = fhi; }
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
                        __atomic_add_fetch(&gAlsSamples, 1u, __ATOMIC_RELAXED);
                        if (&sheng_als_hid_report_lux) sheng_als_hid_report_lux(uint32_t(mlux));
                    }
                } else if (gAccelFound && lo == gAccelLo && hi == gAccelHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gAccel[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    __atomic_add_fetch(&gAccelSamples, 1u, __ATOMIC_RELAXED);
                } else if (gGyroFound && lo == gGyroLo && hi == gGyroHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gGyro[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    __atomic_add_fetch(&gGyroSamples, 1u, __ATOMIC_RELAXED);
                } else if (gMagFound && lo == gMagLo && hi == gMagHi && k >= 3) {
                    for (int i = 0; i < 3; ++i) __atomic_store_n(&gMag[i], zizhan_slpi_sensors::milli_from_f32(bits[i]), __ATOMIC_RELEASE);
                    __atomic_add_fetch(&gMagSamples, 1u, __ATOMIC_RELAXED);
                } else if (gProxFound && lo == gProxLo && hi == gProxHi) {
                    const int32_t dm = zizhan_slpi_sensors::milli_from_f32(bits[0]);
                    __atomic_store_n(&gProxNear, zizhan_slpi_sensors::proximity_is_near(msgId, 0, dm) ? 1 : 0, __ATOMIC_RELEASE);
                    __atomic_add_fetch(&gProxSamples, 1u, __ATOMIC_RELAXED);
                }
            } else if ((msgId == 769 || msgId == 1031) && msg && gProxFound && lo == gProxLo && hi == gProxHi) {
                PbIn s2 = {msg, msgLen, 0}; uint32_t f3, w3, l3; uint64_t v3; const uint8_t *p3; uint32_t evType = 0;
                while (pbNext(s2, f3, w3, v3, p3, l3)) if (f3 == 1 && w3 == 0) evType = uint32_t(v3);
                __atomic_store_n(&gProxNear, zizhan_slpi_sensors::proximity_is_near(msgId, evType, 0) ? 1 : 0, __ATOMIC_RELEASE);
                __atomic_add_fetch(&gProxSamples, 1u, __ATOMIC_RELAXED);
            } else if (msgId == 771 && gAlsFound && lo == gAlsLo && hi == gAlsHi && !gAlsFallback) {
                gAlsFallback = true;
                gAlsOn = false;
                snsStream(gAlsLo, gAlsHi, 0x40000000u /* 2 Hz */, gAlsOn);
            }
        }
    }
}

void ipcrtrState(void *, QcomGlinkChannel *, int up) {
    if (up && !gHelloSent) qrtrSendHello();
    if (up && !gPdmAnnounced) pdmAnnounce();
}
void ipcrtrReceive(void *, QcomGlinkChannel *, const uint8_t *d, uint32_t n) {
    if (n < 32) return;
    uint32_t h[8];
    memcpy(h, d, 32);
    if (h[0] != 1) return;
    if (h[1] == 1) { // DATA
        if (h[7] == kPdmPort && h[5] <= n - 32) pdmHandle(h[2], h[3], d + 32, h[5]);
        else if (h[7] == kSnsClientPort && h[5] <= n - 32) snsData(d + 32, h[5]);
        return;
    }
    if (h[1] == 2 && !gHelloSent) qrtrSendHello();
    if (h[1] == 4 && h[5] >= 20 && n >= 52) {
        uint32_t c[5];
        memcpy(c, d + 32, 20);
        if (c[0] == 4 && c[1] == kSnsService) { gSnsNode = c[3]; gSnsPort = c[4]; gSnsNextMs = 0; }
    }
}

// ---- FastRPC + apps_std (SMMU stage-1 4K on SID 0x0541 -> IOVA 0x80100000) ----
namespace frpc {
IOBufferMemoryDescriptor *bufDesc = nullptr, *tblDesc = nullptr;
uint8_t *bufVa = nullptr;
uint64_t bufPa = 0;
uint32_t cbBank = 0, smmuPages = 0;
bool up = false, done = false, serving = false;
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
    if (!bufDesc || !tblDesc || bufDesc->prepare() != kIOReturnSuccess || tblDesc->prepare() != kIOReturnSuccess) return false;
    IOByteCount bLen = 0, tLen = 0;
    bufPa = bufDesc->getPhysicalSegment(0, &bLen, kIOMemoryMapperNone);
    const uint64_t tblPa = tblDesc->getPhysicalSegment(0, &tLen, kIOMemoryMapperNone);
    if (!bufPa || !tblPa || bLen < kFrpcBytes || tLen < kFrpcTableBytes || (bufPa & 4095) || (tblPa & 4095)) return false;
    bufVa = static_cast<uint8_t *>(bufDesc->getBytesNoCopy());
    uint8_t *tblVa = static_cast<uint8_t *>(tblDesc->getBytesNoCopy());
    bzero(bufVa, kFrpcBytes);
    bzero(tblVa, kFrpcTableBytes);
    cleanToPoc(bufVa, kFrpcBytes);
    cleanToPoc(tblVa, kFrpcTableBytes);
    if (!gSmmu.open(kSmmuBase, kSmmuSize)) return false;
    struct Lease { bool h; Lease() : h(pong_smmu_lease_lock()) {} ~Lease() { if (h) pong_smmu_lease_unlock(); } } lease;
    auto plan = planUfsSmmu(uint16_t(kFrpcSid), kFrpcIova, kFrpcBytes, [](unsigned o) { return gSmmu.r(o); }, 78, 120);
    if (plan.error) return false;
    ArmSmmu4KConfig bc = {32, 36, tblPa, uint32_t(kFrpcBytes / 4096)};
    ArmSmmu4KRange rng = {kFrpcIova, bufPa, kFrpcBytes, 3, 0, 2};
    ArmSmmu4KResult br = {};
    if (ArmSmmu4KBuild(&bc, &rng, 1, reinterpret_cast<uint64_t *>(tblVa), kFrpcTableBytes / 4096, &br) != ArmSmmu4KSuccess) return false;
    ArmSmmu4KContextConfig cc = {};
    cc.lower = &bc; cc.lower_tables = &br; cc.id0 = gSmmu.r(0x20); cc.id2 = gSmmu.r(0x28);
    ArmSmmu4KIo io = {nullptr, gSmmu.bytes, smmuR32, smmuR64, smmuW32, smmuW64, smmuBar, 1};
    ArmSmmu4KProgramResult pr = {};
    if (ArmSmmu4KProgramDisabledContext(&io, plan.bank, &cc, 20000, &pr) != ArmSmmu4KSuccess) return false;
    gSmmu.w(0xc00 + 4 * plan.slot, plan.bank);
    if (!plan.migrate && !plan.reuse) gSmmu.w(0x800 + 4 * plan.slot, 0x80000000u | kFrpcSid);
    if (gSmmu.r(0xc00 + 4 * plan.slot) != plan.bank || gSmmu.r(0x800 + 4 * plan.slot) != (0x80000000u | kFrpcSid)) return false;
    cbBank = plan.bank;
    smmuPages = plan.pages;
    return true;
}

void *fsAlloc(uint32_t n) { return IOMallocData(n); }
void fsFree(void *p, uint32_t n) { if (p) IOFreeData(p, n); }
void fsLog(const char *) {}
void fsSetup() {
    if (fsReady) return;
    fsReady = true;
    memset(&fs, 0, sizeof fs);
    fs.alloc = fsAlloc;
    fs.release = fsFree;
    fs.print = fsLog;
    fs.ramLimit = 4u * 1024u * 1024u;
    if (gSeedBlob.data && gSeedBlob.size) {
        unsigned files = 0;
        (void)zizhan_slpi_std::mountSeed(fs, gSeedBlob.data, gSeedBlob.size, &files);
    }
}

void state(void *, QcomGlinkChannel *, int u) { up = u != 0; if (up) upMs = nowMs(); }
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
    const uint64_t meta = 40ull * n;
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
bool attach(Listener &l) {
    curPd = l.pd;
    callTid = int32_t(kTgid);
    if (l.pd == 2) {
        uint32_t inP[2] = {0, 0}, outP[2] = {};
        char name[] = "sensorspd";
        Arg in[2] = {{inP, 8}, {name, uint32_t(sizeof name)}}, out[1] = {{outP, 8}};
        if (invokeAt(0, l.client, 0, sc(0, 2, 1), in, 2, out, 1, 2000) != 0) return false;
    }
    if (invokeAt(0, l.client, 3, sc(0, 0, 0), nullptr, 0, nullptr, 0, 2000) != 0) return false;
    if (!next2(l, 0, 0, 0)) return false;
    l.registered = true;
    return true;
}
void serveOne(Listener &l) {
    uint32_t outPrim[4] = {};
    if (!l.at[2] || !l.at[3]) { (void)next2(l, 0, 0, 0); return; }
    memcpy(outPrim, bufVa + l.at[2], 16);
    const uint32_t rctx = outPrim[0], handle = outPrim[1], rsc = outPrim[2], need = outPrim[3];
    const uint32_t method = rsc >> 24, nin = (rsc >> 16) & 0xffu, nout = (rsc >> 8) & 0xffu;
    if (nin > 16 || nout > 16 || need > kSeqCap) { (void)next2(l, rctx, 0xe, 0); return; }
    memcpy(replyBuf, bufVa + l.at[3], need);
    uint8_t *inP[16] = {}, *outP[16] = {};
    uint32_t inLen[16] = {}, outLen[16] = {};
    uint32_t pos = 0;
    bool bad = false;
    for (unsigned i = 0; i < nin; ++i) {
        if (pos + 4 > need) { bad = true; break; }
        memcpy(&inLen[i], replyBuf + pos, 4); pos += 4;
        if (inLen[i]) {
            pos = (pos + 7u) & ~7u;
            if (pos + inLen[i] > need) { bad = true; break; }
            inP[i] = replyBuf + pos;
            pos += inLen[i];
        }
    }
    uint32_t rpos = 0;
    for (unsigned i = 0; i < nout && !bad; ++i) {
        if (pos + 4 > need) { bad = true; break; }
        memcpy(&outLen[i], replyBuf + pos, 4); pos += 4;
        if (rpos + 4 > kReplyCap) { bad = true; break; }
        memcpy(replyBuf + rpos, &outLen[i], 4); rpos += 4;
        if (outLen[i]) {
            rpos = (rpos + 7u) & ~7u;
            if (rpos + outLen[i] > kReplyCap) { bad = true; break; }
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
    } else if (handle == 0 && method == 1) {
        result = 0;
    } else if (handle == kStdHandle) {
        uint32_t m = method;
        if (m == 31 && inP[0] && inLen[0] >= 4) memcpy(&m, inP[0], 4);
        fsSetup();
        const zizhan_slpi_std::Call call{inP, inLen, nin, outP, outLen, nout};
        result = zizhan_slpi_std::invoke(fs, m, call);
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
        }
    }
    serving = false;
}
void step() {
    if (!up || done) return;
    static bool initTried = false, rootOk = false, snsOk = false;
    static uint64_t nextRetryMs = 0;
    static unsigned tries = 0;
    if (!initTried) {
        initTried = true;
        if (!setupDmaAndSmmu()) { done = true; return; }
        fsSetup();
    }
    if (!rootOk) rootOk = attach(gL[0]);
    if (!snsOk && nowMs() >= nextRetryMs && tries < 40) {
        ++tries;
        nextRetryMs = nowMs() + 500;
        snsOk = attach(gL[1]);
    }
    serviceListeners();
    if (rootOk && (snsOk || tries >= 40)) { /* keep serving listeners */ }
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
    if (!desc || !tx || dSz < 16 || tSz < 64) return;
    volatile uint32_t *d = reinterpret_cast<volatile uint32_t *>(desc);
    const QcomGlinkFifo txF = {&d[1], &d[0], tx, tSz}, rxF = {&d[3], &d[2], nullptr, 0};
    qcom_glink_init(&gGlink, txF, rxF, kickGlink, nullptr);
    gIpcrtr = qcom_glink_channel(&gGlink, "IPCRTR", 0x800, 4, gIpcrtrStore, &kIpcrtrClient, nullptr, 0);
    frpc::bufDesc = nullptr;
    gFrpcCh = qcom_glink_channel(&gGlink, "fastrpcglink-apps-dsp", 0x400, 4, gFrpcStore, &frpc::kClient, nullptr, 0);
    gGlinkOn = true;
    glinkService();
}

void publishSensors() {
    if (!gNode) return;
    gNode->setProperty("PongSlpiStage", uint64_t(__atomic_load_n(&gStage, __ATOMIC_ACQUIRE)), 32);
    gNode->setProperty("PongSlpiError", uint64_t(uint32_t(__atomic_load_n(&gErr, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongAlsMillilux", uint64_t(uint32_t(__atomic_load_n(&gAlsMlux, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongAlsSamples", uint64_t(__atomic_load_n(&gAlsSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongAccelSamples", uint64_t(__atomic_load_n(&gAccelSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongGyroSamples", uint64_t(__atomic_load_n(&gGyroSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongMagSamples", uint64_t(__atomic_load_n(&gMagSamples, __ATOMIC_RELAXED)), 32);
    gNode->setProperty("PongProxNear", uint64_t(uint32_t(__atomic_load_n(&gProxNear, __ATOMIC_ACQUIRE))), 32);
    gNode->setProperty("PongProxSamples", uint64_t(__atomic_load_n(&gProxSamples, __ATOMIC_RELAXED)), 32);
    char buf[64];
    snprintf(buf, sizeof buf, "%d,%d,%d", gAccel[0], gAccel[1], gAccel[2]);
    gNode->setProperty("PongAccelMilliMS2", buf);
    snprintf(buf, sizeof buf, "%d,%d,%d", gGyro[0], gGyro[1], gGyro[2]);
    gNode->setProperty("PongGyroMilliRadS", buf);
    snprintf(buf, sizeof buf, "%d,%d,%d", gMag[0], gMag[1], gMag[2]);
    gNode->setProperty("PongMagMilliUT", buf);
}

void slpiWorker(void *, wait_result_t) {
    // Wait until ADSP is ready so shared AOP QMP / RPMh / SMEM owners are live.
    for (unsigned i = 0; i < 600 && !pong_adsp_running(); ++i) IOSleep(100);
    if (!pong_adsp_running()) { setStage(-1, ETIMEDOUT); return; }

    gNode = new IOService;
    if (gNode && gNode->init()) {
        gNode->setName("PongSensors");
        gNode->attach(IOService::getPlatform());
        gNode->registerService();
    } else if (gNode) { gNode->release(); gNode = nullptr; }

    setStage(1);
    if (!loadBootPayloadBlob("pong-slpi", "PSLZ", 16u * 1024u * 1024u, gFwBlob)) {
        setStage(-2, ENOENT); IOLog("PongSlpi: pong-slpi payload missing\n"); publishSensors(); return;
    }
    (void)loadBootPayloadBlob("pong-sensors-seed", "PFSZ", 2u * 1024u * 1024u, gSeedBlob);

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
    for (unsigned i = 0; i < 100; ++i) {
        const int lr = pong_adsp_slpi_load_state(1);
        if (lr == 0) break;
        if (lr != EAGAIN) { setStage(-9, lr); gFwBlob.release(); publishSensors(); return; }
        IOSleep(20);
    }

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
    auto *meta = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryHostPhysicallyContiguous), metaBytes, PAGE_SIZE);
    if (!meta || meta->prepare() != kIOReturnSuccess) {
        if (meta) meta->release();
        setStage(-12, ENOMEM); gFwBlob.release(); publishSensors(); return;
    }
    IOByteCount mSpan = 0;
    const uint64_t mPhys = meta->getPhysicalSegment(0, &mSpan, kIOMemoryMapperNone);
    uint8_t *mVa = static_cast<uint8_t *>(meta->getBytesNoCopy());
    const bool mOk = mPhys && !(mPhys & 4095) && mSpan >= metaBytes && mPhys + metaBytes < (1ull << 36) &&
                     qcom_mdt_metadata(&mdt, fwRead, nullptr, mVa, metaBytes) == QcomMdtOk;
    if (mOk) cleanToPoc(mVa, size_t(metaBytes));
    (void)scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPas, 0, 0);
    const bool initOk = mOk && scmOk(scm(QCOM_SCM_PAS_INIT_IMAGE, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0), kPas, mPhys, 0));
    const bool memOk = initOk && (!mdt.relocatable ||
        scmOk(scm(QCOM_SCM_PAS_MEM_SETUP, qcom_scm_args(3, 0, 0, 0), kPas, kSlpiBase, qcom_mdt_span(&mdt))));
    meta->complete();
    meta->release();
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
    if (!scmOk(scm(QCOM_SCM_PAS_AUTH_AND_RESET, qcom_scm_args(1, 0, 0, 0), kPas, 0, 0))) {
        setStage(-16, EACCES); publishSensors(); return;
    }
    IOLog("PongSlpi: PAS12 authenticated and started (SLPI @ %#llx)\n", (unsigned long long)kSlpiBase);

    uint32_t bits = 0, lastBits = 0xffffffffu;
    bool ready = false;
    for (;;) {
        if (slaveBits(&bits) && bits != lastBits) {
            lastBits = bits;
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
            case 2: snsSuid("accel"); gSnsNextMs = now + 150; gSnsStage = 3; break;
            case 3: snsSuid("gyro"); gSnsNextMs = now + 150; gSnsStage = 4; break;
            case 4: snsSuid("mag"); gSnsNextMs = now + 150; gSnsStage = 5; break;
            case 5: snsSuid("proximity"); gSnsNextMs = now + 250; gSnsStage = 6; break;
            default:
                if (gAlsFound && !gAlsOn) {
                    if (snsSend(gAlsLo, gAlsHi, 514, nullptr, 0)) gAlsOn = true;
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
    if (enabled != 1) return;
    static uint32_t started = 0;
    if (__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) return;
    thread_t th = nullptr;
    if (kernel_thread_start(slpiWorker, nullptr, &th) == KERN_SUCCESS) thread_deallocate(th);
}
