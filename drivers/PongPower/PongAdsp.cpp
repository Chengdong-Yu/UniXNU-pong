// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong SM8475 ADSP PAS1 boot and Qualcomm SMEM/SMP2P/GLINK transport.
// Adapted from UniXNU-sheng (0e1f6e5); board addresses and ownership from
// Pong live DT and NothingOSS cape-adsp-pas. No SM8550 PAS36 image is loaded.
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <kern/thread.h>
#include <sys/errno.h>
#include <pexpert/pexpert.h>
#ifdef PONG_USB_ADSP_BOOT_FIRMWARE
#include <arm/pmap_public.h>
extern "C" uint64_t arm_vm_excluded_bytes(pmap_paddr_t, pmap_paddr_t);
extern "C" bool arm_vm_outside_range(unsigned int, pmap_paddr_t *, pmap_paddr_t *);
#endif
extern "C" {
kern_return_t clear_wait(thread_t, wait_result_t);
#include "QcomGlink.h"
#include "QcomMdt.h"
#include "QcomQmp.h"
#include "QcomRpmh.h"
#include "QcomScm.h"
#include "QcomSmem.h"
#include "QcomSmp2p.h"
#include "PongPlatformResources.h"
#include "ShengAdsp.h"
int sheng_fw_open(const char *path, void **handle, uint64_t *size);
extern unsigned long gPhysBase, gPhysSize;
int sheng_fw_read(void *handle, uint64_t offset, void *to, size_t length);
void sheng_fw_close(void *handle);
}

// [0] stage (see Stage; negative: the step that failed), [1] last error, [2] owned IPCC notifications, [3] the DSP's slave-kernel bits (-1 no
// item), [4] items (bit 0 SMP2P in 443, 1 out 429, 2 GLINK 478, 3 479, 4 480, 8 our partition, 9 global partition), [5] QMP state | AOSS
// link bits << 8, [6] RSC DRV id, [7] adsp.mbn KiB, [8] ms from the start call to "ready", [9] GLINK messages in, [10] out, [11] channels
// up (bit per client) | version agreed << 14 | link broken << 15, [12] channel opens nobody serves, [13] last SCM x0, [14] its x1,
// [15] votes: lcx index | lmx index << 8 | RSC done interrupts << 16
extern "C" {volatile int32_t native_adsp_stats[16]; char native_adsp_text[96];}

// Adapted from UniXNU-sheng AdspProbe.cpp, 0e1f6e5. Board inputs from
// Pong live DT and NothingOSS cape-adsp-pas; protocol identifiers preserved.
namespace {
enum Stage {
    StMapped = 1, StSurveyed = 2, StFirmware = 3, StSmp2p = 4, StDoorbells = 5, StLoadState = 6, StRails = 7, StDtb = 8, StLoaded = 9,
    StStarted = 10, StReady = 11, StGlink = 12, StChannel = 13,
};
constexpr uint64_t kSmem = 0x80900000, kSmemSize = 0x200000, kMutex = 0x1f40000 + 3 * 0x1000, kAoss = 0xc300000;
constexpr uint64_t kRscDrv = 0x17a20000, kRscTcs = 0xd00, kCmdDb = 0x80860000, kCmdDbSize = 0x20000;
constexpr uint64_t kAdspBase = 0x85700000, kAdspSize = 0x2800000, kDtbBase = 0x9e980000, kDtbSize = 0x80000;
constexpr uint32_t kPasAdsp = 1, kPasDtb = 36, kRemotePid = 2, kItemIn = 443, kItemOut = 429, kItemCrash = 423;
constexpr uint32_t kItemGlinkDesc = 478, kItemGlinkTx = 479, kItemGlinkRx = 480, kGlinkFifo = 0x4000;
constexpr uint32_t kSpiRsc = 5;
constexpr uint32_t kFatal = 1u << 0, kReady = 1u << 1, kHandover = 1u << 2;
constexpr uint32_t kEvSmp2p = 1, kEvGlink = 2, kEvAop = 4, kEvRsc = 8, kEvSend = 16;
constexpr unsigned kClients = 4, kQueue = 8;

struct Window {IOMemoryMap *map; volatile uint8_t *va;};
bool mapWindow(Window &w, uint64_t base, uint64_t size, IOOptionBits cache = kIOMapInhibitCache) {
    IODeviceMemory *memory = IODeviceMemory::withRange(base, size);
    w.map = memory ? memory->map(kIOMapAnywhere | cache) : nullptr;
    if (memory) memory->release();
    w.va = w.map ? reinterpret_cast<volatile uint8_t *>(w.map->getVirtualAddress()) : nullptr;
    return w.va != nullptr;
}
void unmap(Window &w) {if (w.map) w.map->release(); w = {};}
uint32_t rd(const Window &w, uint64_t at) {return *reinterpret_cast<volatile uint32_t *>(w.va + at);}
void wr(const Window &w, uint64_t at, uint32_t value) {*reinterpret_cast<volatile uint32_t *>(w.va + at) = value; __asm__ volatile("dsb sy" ::: "memory");}
void fail(int step, int error) {native_adsp_stats[1] = error; native_adsp_stats[0] = -step; IOLog("PongAdsp: failed stage=%d error=%d %s\n",step,error,native_adsp_text);}
void stage(int value) {if(native_adsp_stats[0]!=value){native_adsp_stats[0] = value;IOLog("PongAdsp: stage=%d\n",value);}}
void note(const char *prefix, const char *text) {
    size_t at = 0;
    for (; prefix[at] && at < sizeof native_adsp_text - 1; ++at) native_adsp_text[at] = prefix[at];
    for (size_t i = 0; text[i] && at < sizeof native_adsp_text - 1; ++i) native_adsp_text[at++] = text[i];
    native_adsp_text[at] = 0;
}

Window gSmemW, gMutex, gAoss, gRsc;
QcomSmem gSmem;
QcomSmemPartition gPart;
QcomSmp2p gP2p;
int gStopEntry = -1;
QcomQmp gQmp;
QcomGlink gGlink;
bool gGlinkStarted;
QcomRscLayout gLayout;
uint32_t gRscIrqBits;
volatile uint32_t gPending, gRscDone;
volatile int32_t gModemAopState;
uint64_t gModemAopDeadline;
volatile int32_t gSlpiAopState;
uint64_t gSlpiAopDeadline;
volatile int32_t gCdspAopState;
uint64_t gCdspAopDeadline;

// ---- clients ----
struct Message {uint32_t length; uint8_t data[SHENG_ADSP_MAX_MESSAGE];};
}  // namespace
struct ShengAdspChannel {
    char name[QCOM_GLINK_NAME];
    uint32_t intent_size, intent_count;
    int initiator;
    ShengAdspClient client;
    void *context;
    uint8_t *storage;
    QcomGlinkChannel *glink;
    Message *queue;  // kQueue slots
    uint32_t head, count;
};
namespace {
ShengAdspChannel gClients[kClients];
uint32_t gClientCount;
IOLock *gClientLock;

void wake(uint32_t bits) {
    __atomic_fetch_or(&gPending, bits, __ATOMIC_RELEASE);
    thread_wakeup((event_t)&gPending);
}

// ---- interrupts: acknowledge, record, wake ----
void ipccIrq(void *event) {
    // The shared receiver has already acknowledged just our notification.
    // Do not read/clear MPSS doorbells from the audio handler.
    native_adsp_stats[2] = native_adsp_stats[2] + 1;
    wake(uint32_t(reinterpret_cast<uintptr_t>(event)));
}
void rscIrq(void *) {
    const uint32_t status = rd(gRsc, kRscTcs + gLayout.irq_status) & gRscIrqBits;
    if (!status) return;
    wr(gRsc, kRscTcs + gLayout.irq_clear, status);
    __atomic_fetch_or(&gRscDone, status, __ATOMIC_RELEASE);
    native_adsp_stats[15] = native_adsp_stats[15] + (1 << 16);
    wake(kEvRsc);
}

// Waits for an event up to ms milliseconds; returns the event bits (0: the deadline passed).
uint32_t waitEvents(uint32_t ms) {
    uint32_t bits = __atomic_exchange_n(&gPending, 0, __ATOMIC_ACQ_REL);
    if (bits) return bits;
    assert_wait_timeout((event_t)&gPending, THREAD_UNINT, ms, kMillisecondScale);
    bits = __atomic_exchange_n(&gPending, 0, __ATOMIC_ACQ_REL);
    if (bits) {clear_wait(current_thread(), THREAD_AWAKENED); return bits;}
    thread_block(THREAD_CONTINUE_NULL);
    return __atomic_exchange_n(&gPending, 0, __ATOMIC_ACQ_REL);
}

void ring(uint32_t client, uint32_t signal) {
    if(!pong_ipcc_send(client,signal))fail(StDoorbells,kIOReturnNotReady);
}
void kickAop(void *) {ring(QCOM_IPCC_CLIENT_AOP, QCOM_IPCC_SIGNAL_GLINK_QMP);}
void kickGlink(void *) {ring(QCOM_IPCC_CLIENT_LPASS, QCOM_IPCC_SIGNAL_GLINK_QMP);}
void kickSmp2p() {ring(QCOM_IPCC_CLIENT_LPASS, QCOM_IPCC_SIGNAL_SMP2P);}

// ---- SMEM helpers (allocation under the TCSR hardware mutex) ----
bool lockSmem() {
    if(!pong_smem_local_lock())return false;
    // The mutex is held only for the few writes of one allocation by whichever processor has it; it is tried a bounded number of times.
    for (unsigned i = 0; i < 1000; ++i) {
        wr(gMutex, 0, 1);
        if (rd(gMutex, 0) == 1) return true;
        IODelay(10);
    }
    pong_smem_local_unlock();return false;
}
void unlockSmem() {wr(gMutex, 0, 0);pong_smem_local_unlock();}
int allocItem(uint16_t item, uint32_t size) {
    if (!lockSmem()) return -16;
    const int rc = qcom_smem_alloc(&gSmem, &gPart, item, size);
    unlockSmem();
    return rc == QcomSmemExists ? 0 : rc;
}
volatile uint8_t *item(uint16_t id, uint32_t *size) {
    uint32_t at = 0, bytes = 0;
    if (qcom_smem_find(&gSmem, &gPart, id, &at, &bytes)) return nullptr;
    if (size) *size = bytes;
    return gSmemW.va + at;
}

void readCrashReason() {
    QcomSmemPartition global;
    uint32_t at = 0, size = 0;
    if (qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_GLOBAL, QCOM_SMEM_HOST_GLOBAL, &global) ||
        qcom_smem_find(&gSmem, &global, kItemCrash, &at, &size) || !size)
        return;
    char text[80];
    size_t n = 0;
    for (; n < sizeof text - 1 && n < size; ++n) {const char c = (char)gSmemW.va[at + n]; if (!c) break; text[n] = c >= 32 && c < 127 ? c : '.';}
    text[n] = 0;
    if (n) note("crash: ", text);
}

// ---- the survey (sheng-adsp=1 and the first step of 2): reads only ----
void survey() {
    int32_t bits = 0;
    if (!qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_APPS, kRemotePid, &gPart)) {
        bits |= 1 << 8;
        const uint16_t ids[5] = {kItemIn, kItemOut, kItemGlinkDesc, kItemGlinkTx, kItemGlinkRx};
        for (unsigned i = 0; i < 5; ++i) if (item(ids[i], nullptr)) bits |= 1 << i;
    }
    QcomSmemPartition global;
    if (!qcom_smem_partition(&gSmem, QCOM_SMEM_HOST_GLOBAL, QCOM_SMEM_HOST_GLOBAL, &global)) bits |= 1 << 9;
    native_adsp_stats[4] = bits;
    native_adsp_stats[3] = -1;
    if (volatile uint8_t *in = item(kItemIn, nullptr)) {
        QcomSmp2p view = {};
        view.in = reinterpret_cast<volatile uint32_t *>(in);
        view.local_pid = 0; view.remote_pid = kRemotePid;
        const int index = qcom_smp2p_check_in(view.in, 0, kRemotePid) ? -1 : qcom_smp2p_find_in(&view, "slave-kernel");
        if (index >= 0) native_adsp_stats[3] = (int32_t)qcom_smp2p_in_value(&view, index);
    }
    const uint32_t up = 0xffff;
    native_adsp_stats[5] = (rd(gAoss, 0) == 0x4d41494cu ? 1 : 0) << 12 | (rd(gAoss, 0xc) == up) << 8 | (rd(gAoss, 0x24) == up) << 9 |
                           (rd(gAoss, 0x14) == up) << 10 | (rd(gAoss, 0x2c) == up) << 11;
    native_adsp_stats[6] = (int32_t)rd(gRsc, 0);
    readCrashReason();
}

void service(uint32_t bits);

// ---- RPMh proxy votes ----
bool readCmdDb(uint8_t *copy) {
    Window db = {};
    if (!mapWindow(db, kCmdDb, kCmdDbSize)) return false;
    for (uint64_t i = 0; i < kCmdDbSize; i += 4) {const uint32_t w = rd(db, i); memcpy(copy + i, &w, 4);}
    unmap(db);
    return true;
}
QcomRpmhResource gLcx, gLmx;
int gTcs = -1;

// Votes both rails to the given ARC index pair through active TCS 1 and waits up to 100 ms for its done interrupt. The active TCSs are 0
// to 2 (tcs-config lists the active type first); the WiFi bring-up sends through TCS 0, so the two never share one. A request whose done
// interrupt is not seen still counts (bit 15 of [15]): the WiFi rails show such requests take effect.
int vote(uint32_t lcx, uint32_t lmx) {
    // These are shared rails on SM8475. Retain startup minima; never send
    // Sheng's handover zero vote into the GPU/WLAN parents. One board lock
    // serializes active TCS4, while the GPU retains active TCS3.
    if(!lcx && !lmx)return 0;
    return pong_rpmh_vote(gLcx.address,lcx) && pong_rpmh_vote(gLmx.address,lmx)?0:-60;
}

// ---- secure world calls ----
struct ScmResult {int64_t x0; uint64_t x1;};
ScmResult scm(uint32_t command, uint32_t arginfo, uint64_t a, uint64_t b, uint64_t c) {
    ScmResult result = {-1, 0};
    if(!pong_scm_call_lock())return result;
    for (unsigned busy = 0; busy < 20; ++busy) {
        uint64_t function = qcom_scm_fn(QCOM_SCM_SVC_PIL, command), session = 0;
        unsigned resumes = 0;
        for (;;) {
            register uint64_t x0 __asm__("x0") = function, x1 __asm__("x1") = arginfo, x2 __asm__("x2") = a, x3 __asm__("x3") = b,
                              x4 __asm__("x4") = c, x5 __asm__("x5") = 0, x6 __asm__("x6") = session, x7 __asm__("x7") = 0;
            __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7)
                             :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
            result = {(int64_t)x0, x1};
            if ((int64_t)x0 != QCOM_SCM_INTERRUPTED || ++resumes > 100000) break;
            function = QCOM_SCM_INTERRUPTED;  // resume the interrupted call in its session
            session = x6;
        }
        if (result.x0 != QCOM_SCM_V2_EBUSY) break;
        IOSleep(30);
    }
    pong_scm_call_unlock();
    native_adsp_stats[13] = (int32_t)result.x0;
    native_adsp_stats[14] = (int32_t)result.x1;
    return result;
}
bool scmOk(const ScmResult &r) {return r.x0 == 0 && r.x1 == 0;}

void cleanToPoc(const void *start, size_t length) {
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    const uintptr_t line = static_cast<uintptr_t>(4) << ((ctr >> 16) & 15);
    for (uintptr_t a = reinterpret_cast<uintptr_t>(start) & ~(line - 1); a < reinterpret_cast<uintptr_t>(start) + length; a += line)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

// ---- a firmware image: parsed from its file, metadata handed over, segments written into the carveout ----
struct Image {  // plain data, zero at start: the two live in static storage (a few KiB of header table each, kept off the stack)
    void *file;
    uint64_t size;
    QcomMdtImage mdt;
    IOBufferMemoryDescriptor *meta;
    bool metaPrepared;
};
Image gDtbImage, gAdspImage;
// PAS metadata needs physical continuity. Reserve its small host buffer
// before GPU/WLAN allocate their large pools; firmware itself is read only
// after the root volume exists. No secure carveout is used as host scratch.
constexpr size_t kMetadataReserve=64*1024,kFirmwareChunk=256*1024;
IOBufferMemoryDescriptor *gMetadataReserve,*gFirmwareBounce;
void releaseFirmwareScratch() {
    if(gMetadataReserve){gMetadataReserve->complete();gMetadataReserve->release();gMetadataReserve=nullptr;}
    if(gFirmwareBounce){gFirmwareBounce->complete();gFirmwareBounce->release();gFirmwareBounce=nullptr;}
}
int fileRead(void *context, uint64_t offset, void *to, size_t length) {return sheng_fw_read(context, offset, to, length);}
void release(Image &image) {
    if (image.file) sheng_fw_close(image.file);
    if (image.meta) {if(image.metaPrepared)image.meta->complete();image.meta->release();}
    image.file = nullptr; image.meta = nullptr;image.metaPrepared=false;
}
int openImage(Image &image, const char *path) {
    int rc = sheng_fw_open(path, &image.file, &image.size);
    if (rc) {image.file = nullptr; return rc;}
    rc = qcom_mdt_parse(&image.mdt, image.size, fileRead, image.file);
    return rc ? 1000 - rc : 0;
}
// init_image with the metadata in physically contiguous memory, then the memory setup of a relocatable image.
int authenticateHeader(Image &image, uint32_t pas, uint64_t base) {
    const uint64_t bytes = qcom_mdt_metadata_size(&image.mdt);
    // PAS consumes a physical extent, not an unconstrained mask whose high
    // bits become allocator address-bit policy on Darwin24.
    if(gMetadataReserve && bytes<=gMetadataReserve->getLength()) {
        image.meta=gMetadataReserve;gMetadataReserve=nullptr;image.metaPrepared=true;
    } else {
        image.meta = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
            IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryHostPhysicallyContiguous),bytes,PAGE_SIZE);
        image.metaPrepared=image.meta && image.meta->prepare()==kIOReturnSuccess;
    }
    if (!image.metaPrepared) {note("PAS metadata allocation", "");return -12;}
    IOByteCount span=0;
    const uint64_t phys=image.meta->getPhysicalSegment(0,&span,kIOMemoryMapperNone);
    if(!phys || (phys&4095) || span<bytes || phys+bytes>(1ULL<<36)){note("PAS metadata physical extent", "");return -12;}
    uint8_t *va = static_cast<uint8_t *>(image.meta->getBytesNoCopy());
    if (qcom_mdt_metadata(&image.mdt, fileRead, image.file, va, bytes)) return -5;
    cleanToPoc(va, bytes);
    if (!scmOk(scm(QCOM_SCM_PAS_INIT_IMAGE, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0), pas, phys, 0))) return -1;
    if (image.mdt.relocatable &&
        !scmOk(scm(QCOM_SCM_PAS_MEM_SETUP, qcom_scm_args(3, 0, 0, 0), pas, base, qcom_mdt_span(&image.mdt))))
        return -2;
    return 0;
}
int loadSegments(Image &image, uint64_t base, uint64_t size) {
    constexpr size_t kChunk = kFirmwareChunk;
    auto backing=gFirmwareBounce;gFirmwareBounce=nullptr;
    bool prepared=backing!=nullptr;
    if(!backing) {
        backing=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
            IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryPageable),kChunk,PAGE_SIZE);
        prepared=backing && backing->prepare()==kIOReturnSuccess;
    }
    uint8_t *bounce=prepared?static_cast<uint8_t *>(backing->getBytesNoCopy()):nullptr;
    int rc = bounce ? 0 : -12;
    if(!bounce)note("PAS firmware bounce allocation", "");
    for (unsigned i = 0; !rc && i < image.mdt.count; ++i) {
        const QcomMdtSegment &s = image.mdt.segment[i];
        uint64_t at = 0;
        if (!s.load) continue;
        if (qcom_mdt_place(&image.mdt, i, base, size, &at)) {rc = -7; break;}
        // Map bounded physical slices, including BSS. A whole 40 MiB
        // carveout mapping can fail after launchd/GPU have consumed the
        // kernel's contiguous virtual space; PAS needs no permanent alias.
        for (uint64_t done = 0; !rc && done < s.memory_size;) {
            const size_t n = s.memory_size - done < kChunk ? (size_t)(s.memory_size - done) : kChunk;
            const size_t file = done < s.file_size ?
                (s.file_size - done < n ? (size_t)(s.file_size - done) : n) : 0;
            if (file && sheng_fw_read(image.file, s.file_offset + done, bounce, file)) {rc = -5; break;}
            if (file < n) bzero(bounce + file, n - file);
            const uint64_t physical = base + at + done;
            const uint64_t page = physical & ~UINT64_C(4095);
            const size_t offset = size_t(physical - page);
            const size_t span = (offset + n + 4095) & ~size_t(4095);
            Window slice = {};
            if (physical < base || physical - base > size || n > size - (physical - base) ||
                !mapWindow(slice, page, span, kIOMapWriteCombineCache)) {
                note("PAS segment CPU mapping", "");rc = -12;break;
            }
            memcpy(const_cast<uint8_t *>(slice.va) + offset, bounce, n);
            __asm__ volatile("dsb sy" ::: "memory");
            unmap(slice);
            done += n;
        }
    }
    __asm__ volatile("dsb sy" ::: "memory");
    if(backing){if(prepared)backing->complete();backing->release();}
    return rc;
}

// ---- events ----
uint32_t gSlave;
bool gHandedOver;
void serviceSmp2p() {
    if (!gP2p.in) {
        if (volatile uint8_t *in = item(kItemIn, nullptr)) gP2p.in = reinterpret_cast<volatile uint32_t *>(in);
        else return;
    }
    uint32_t value = 0, changed = 0;
    if (qcom_smp2p_service(&gP2p, "slave-kernel", &value, &changed)) kickSmp2p();
    gSlave = value;
    native_adsp_stats[3] = (int32_t)value;
    if ((changed & value & kFatal)) readCrashReason();
    if ((value & kHandover) && !gHandedOver) {
        gHandedOver = true;
        vote(0, 0);  // the DSP holds its own votes now
    }
}

void applyClients();
void pumpSends();
void serviceGlink() {
    if (!gGlinkStarted) return;
    if (!gGlink.rx.data) {
        uint32_t size = 0;
        if (volatile uint8_t *rx = item(kItemGlinkRx, &size)) qcom_glink_set_rx(&gGlink, rx, size);
    }
    qcom_glink_poll(&gGlink);
    pumpSends();
    uint32_t up = 0;
    for (unsigned i = 0; i < gClientCount; ++i) if (gClients[i].glink && gClients[i].glink->up) up |= 1u << i;
    native_adsp_stats[9] = (int32_t)gGlink.rx_messages;
    native_adsp_stats[10] = (int32_t)gGlink.tx_messages;
    native_adsp_stats[11] = (int32_t)(up | (uint32_t)gGlink.version_agreed << 14 | (uint32_t)gGlink.broken << 15);
    native_adsp_stats[12] = (int32_t)gGlink.unknown_opens;
    if (gGlink.unknown_opens && strncmp(native_adsp_text, "crash: ", 7)) note("open: ", gGlink.unknown_names);
    if (gGlink.version_agreed && native_adsp_stats[0] >= StReady && native_adsp_stats[0] < StGlink) stage(StGlink);
    if (up && native_adsp_stats[0] >= StGlink) stage(StChannel);
}
void service(uint32_t bits) {
    if (bits & kEvAop) qcom_qmp_step(&gQmp);
    // One actual AOP mailbox owner. A modem worker must not reset or write
    // the link which also owns the running audio DSP's load-state channel.
    int32_t request=__atomic_load_n(&gModemAopState,__ATOMIC_ACQUIRE);
    if(request==1 && native_adsp_stats[0]>=StReady && gQmp.state==QcomQmpOpen) {
        int sent=qcom_qmp_send(&gQmp,"{class: image, res: load_state, name: modem, val: on}");
        if(sent==QcomQmpSending) {
            clock_interval_to_deadline(1000,kMillisecondScale,&gModemAopDeadline);
            __atomic_store_n(&gModemAopState,2,__ATOMIC_RELEASE);
        } else __atomic_store_n(&gModemAopState,-EIO,__ATOMIC_RELEASE);
    } else if(request==2) {
        int state=qcom_qmp_step(&gQmp);
        if(state==QcomQmpOpen)__atomic_store_n(&gModemAopState,3,__ATOMIC_RELEASE);
        else if(state<0 || mach_absolute_time()>=gModemAopDeadline) {
            qcom_qmp_abandon(&gQmp);
            __atomic_store_n(&gModemAopState,-ETIMEDOUT,__ATOMIC_RELEASE);
        }
    }
    const int32_t sreq=__atomic_load_n(&gSlpiAopState,__ATOMIC_ACQUIRE);
    if(request!=1 && request!=2 && native_adsp_stats[0]>=StReady && gQmp.state==QcomQmpOpen && (sreq==1 || sreq==4)) {
        const char *cmd=sreq==1?"{class: image, res: load_state, name: slpi, val: on}":"{class: image, res: load_state, name: slpi, val: off}";
        int sent=qcom_qmp_send(&gQmp,cmd);
        if(sent==QcomQmpSending) {
            clock_interval_to_deadline(1000,kMillisecondScale,&gSlpiAopDeadline);
            __atomic_store_n(&gSlpiAopState,sreq==1?2:5,__ATOMIC_RELEASE);
        } else __atomic_store_n(&gSlpiAopState,-EIO,__ATOMIC_RELEASE);
    } else if(sreq==2 || sreq==5) {
        int state=qcom_qmp_step(&gQmp);
        if(state==QcomQmpOpen)__atomic_store_n(&gSlpiAopState,sreq==2?3:0,__ATOMIC_RELEASE);
        else if(state<0 || mach_absolute_time()>=gSlpiAopDeadline) {
            qcom_qmp_abandon(&gQmp);
            __atomic_store_n(&gSlpiAopState,-ETIMEDOUT,__ATOMIC_RELEASE);
        }
    }
    const int32_t creq=__atomic_load_n(&gCdspAopState,__ATOMIC_ACQUIRE);
    if(request!=1 && request!=2 && sreq!=1 && sreq!=2 && sreq!=4 && sreq!=5 &&
       native_adsp_stats[0]>=StReady && gQmp.state==QcomQmpOpen && (creq==1 || creq==4)) {
        const char *cmd=creq==1?"{class: image, res: load_state, name: cdsp, val: on}":"{class: image, res: load_state, name: cdsp, val: off}";
        int sent=qcom_qmp_send(&gQmp,cmd);
        if(sent==QcomQmpSending) {
            clock_interval_to_deadline(1000,kMillisecondScale,&gCdspAopDeadline);
            __atomic_store_n(&gCdspAopState,creq==1?2:5,__ATOMIC_RELEASE);
        } else __atomic_store_n(&gCdspAopState,-EIO,__ATOMIC_RELEASE);
    } else if(creq==2 || creq==5) {
        int state=qcom_qmp_step(&gQmp);
        if(state==QcomQmpOpen)__atomic_store_n(&gCdspAopState,creq==2?3:0,__ATOMIC_RELEASE);
        else if(state<0 || mach_absolute_time()>=gCdspAopDeadline) {
            qcom_qmp_abandon(&gQmp);
            __atomic_store_n(&gCdspAopState,-ETIMEDOUT,__ATOMIC_RELEASE);
        }
    }
    if (bits & (kEvSmp2p | kEvGlink)) serviceSmp2p();
    if (bits & (kEvGlink | kEvSend)) {applyClients(); serviceGlink();}
}
// Runs events until done() holds or ms pass; returns done().
template <typename F> bool waitUntil(uint32_t ms, F done) {
    uint64_t deadline;
    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    while (!done()) {
        const uint64_t now = mach_absolute_time();
        if (now >= deadline) return done();
        uint64_t left = 0;
        absolutetime_to_nanoseconds(deadline - now, &left);
        service(waitEvents((uint32_t)(left / 1000000) + 1));
    }
    return true;
}

// ---- client glue (DSP thread side) ----
void clientState(void *context, QcomGlinkChannel *, int up) {
    ShengAdspChannel *c = static_cast<ShengAdspChannel *>(context);
    if (c->client.state) c->client.state(c->context, up);
}
void clientReceive(void *context, QcomGlinkChannel *, const uint8_t *data, uint32_t length) {
    ShengAdspChannel *c = static_cast<ShengAdspChannel *>(context);
    if (c->client.receive) c->client.receive(c->context, data, length);
}
void applyClients() {
    if (!gGlinkStarted) return;
    const QcomGlinkClient glue = {clientState, clientReceive};
    IOLockLock(gClientLock);
    for (unsigned i = 0; i < gClientCount; ++i) {
        ShengAdspChannel &c = gClients[i];
        if (!c.glink) c.glink = qcom_glink_channel(&gGlink, c.name, c.intent_size, c.intent_count, c.storage, &glue, &c, c.initiator);
    }
    IOLockUnlock(gClientLock);
}
void pumpSends() {
    for (unsigned i = 0; i < gClientCount; ++i) {
        ShengAdspChannel &c = gClients[i];
        if (!c.glink || !c.glink->up) continue;
        for (;;) {
            IOLockLock(gClientLock);
            if (!c.count) {IOLockUnlock(gClientLock); break;}
            Message *m = &c.queue[c.head];
            IOLockUnlock(gClientLock);
            // Only this thread takes messages off the queue, so m stays valid while the lock is dropped for the send.
            if (qcom_glink_send(&gGlink, c.glink, m->data, m->length) != QcomGlinkOk) break;
            IOLockLock(gClientLock);
            c.head = (c.head + 1) % kQueue;
            c.count--;
            IOLockUnlock(gClientLock);
        }
    }
}

// ---- the bring-up ----
bool gIrq;
bool attachIrqs() {
    int rc = 0;
    for (unsigned tries = 0;; ++tries) {  // the GIC driver may not have started yet (as ButtonProbe found)
        rc=pong_ipcc_subscribe(QCOM_IPCC_CLIENT_LPASS,QCOM_IPCC_SIGNAL_SMP2P,ipccIrq,reinterpret_cast<void *>(uintptr_t(kEvSmp2p)));
        if (rc != kIOReturnNotReady || tries == 240) break;
        IOSleep(250);
    }
    if (rc) {fail(StDoorbells, rc); return false;}
    // TCS4 is polled by the shared Pong RPMh owner; no RSC IRQ theft.
    rc=pong_ipcc_subscribe(QCOM_IPCC_CLIENT_LPASS,QCOM_IPCC_SIGNAL_GLINK_QMP,ipccIrq,reinterpret_cast<void *>(uintptr_t(kEvGlink)));
    if(!rc)rc=pong_ipcc_subscribe(QCOM_IPCC_CLIENT_AOP,QCOM_IPCC_SIGNAL_GLINK_QMP,ipccIrq,reinterpret_cast<void *>(uintptr_t(kEvAop)));
    if(rc){fail(StDoorbells,rc);return false;}
    gIrq = true;
    return true;
}

// Pong uses one signed PAS1 image, staged on its actual OS filesystem.
// Honour the board's explicit directory override; there is no SM8550 DTB
// fallback or implicit access to an Android firmware partition.
int openFirmware(Image &,Image &adsp,char *path,size_t size,const char *directory) {
    const char *base=directory?directory:"/pong/firmware";
    if(base[0]!='/')return EINVAL;
    int length=snprintf(path,size,"%s/adsp.mbn",base);
    if(length<0 || (size_t)length>=size)return ENAMETOOLONG;
    int rc=ENOENT;
    for(unsigned n=0;n<90;n++) {
        rc=openImage(adsp,path);if(!rc || (rc!=ENOENT&&rc!=ENXIO&&rc!=EIO))break;
        IOSleep(1000);
    }
    return rc;
}

void shutdownDsp(bool dtb, bool adsp) {
    if (adsp) scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPasAdsp, 0, 0);
    if (dtb) scm(QCOM_SCM_PAS_SHUTDOWN, qcom_scm_args(1, 0, 0, 0), kPasDtb, 0, 0);
}

bool start() {
    char dir[80] = "";
    const bool chosen = PE_parse_boot_argn("pong_adsp-fw", dir, sizeof dir) && dir[0];
    char path[112] = "";
    Image &dtb = gDtbImage, &adsp = gAdspImage;
    int rc = openFirmware(dtb, adsp, path, sizeof path, chosen ? dir : nullptr);
    if (rc) {note("fw: ", path); fail(StFirmware, rc); return false;}
    native_adsp_stats[7] = (int32_t)(adsp.size >> 10);
    stage(StFirmware);
    // The carveout must be reserved outside DarwinBoot's actual owned RAM.
    const uint64_t overlapStart = gPhysBase > kAdspBase ? gPhysBase : kAdspBase;
    const uint64_t overlapEnd = gPhysBase+gPhysSize < kAdspBase+kAdspSize ?
        gPhysBase+gPhysSize : kAdspBase+kAdspSize;
    bool overlaps = overlapStart < overlapEnd;
#ifdef PONG_USB_ADSP_BOOT_FIRMWARE
    if (overlaps) overlaps = arm_vm_excluded_bytes(overlapStart, overlapEnd) != overlapEnd-overlapStart;
    pmap_paddr_t bankStart, bankEnd;
    for (unsigned index=0; !overlaps && arm_vm_outside_range(index,&bankStart,&bankEnd); ++index)
        overlaps = bankStart < kAdspBase+kAdspSize && kAdspBase < bankEnd;
#endif
    if (overlaps) {
        IOLog("PongAdsp: carveout overlaps XNU RAM base=%lx size=%lx\n",gPhysBase,gPhysSize);
        fail(StFirmware,-16);release(adsp);return false;
    }
    if (qcom_mdt_span(&adsp.mdt)>kAdspSize) {fail(StFirmware,-7);release(adsp);return false;}
    // A firmware-started DSP cannot share the old host GLINK state. Reset
    // this PAS owner before reinitializing APSS's SMP2P/FIFO descriptors.
    if (native_adsp_stats[3] > 0 && !scmOk(scm(QCOM_SCM_PAS_SHUTDOWN,qcom_scm_args(1,0,0,0),kPasAdsp,0,0))) {
        fail(StFirmware,-114);release(adsp);return false;
    }

    // Our SMP2P item, before the DSP starts (it looks for it at boot).
    if ((rc = allocItem(kItemOut, QCOM_SMP2P_ITEM_BYTES))) {fail(StSmp2p, rc); release(dtb); release(adsp); return false;}
    qcom_smp2p_init_out(&gP2p, reinterpret_cast<volatile uint32_t *>(item(kItemOut, nullptr)), 0, kRemotePid);
    gStopEntry = qcom_smp2p_add_entry(&gP2p, "master-kernel");
    stage(StSmp2p);
    if (!attachIrqs()) {release(dtb); release(adsp); return false;}
    kickSmp2p();
    stage(StDoorbells);

    qcom_qmp_init(&gQmp, reinterpret_cast<volatile uint32_t *>(gAoss.va), 0x400, kickAop, nullptr);
    for (int phase = 0; phase < 4 && qcom_qmp_step(&gQmp) > 0 && gQmp.state != QcomQmpOpen; ++phase)
        waitUntil(1000, [] {return qcom_qmp_step(&gQmp) == QcomQmpOpen || gQmp.state < 0;});
    native_adsp_stats[5] = (native_adsp_stats[5] & ~0xff) | (gQmp.state & 0xff);
    if (gQmp.state != QcomQmpOpen) {fail(StLoadState, gQmp.state); release(dtb); release(adsp); return false;}
    qcom_qmp_send(&gQmp, "{class: image, res: load_state, name: adsp, val: on}");
    if (!waitUntil(1000, [] {return qcom_qmp_step(&gQmp) == QcomQmpOpen;})) {
        qcom_qmp_abandon(&gQmp);
        fail(StLoadState, -60); release(dtb); release(adsp); return false;
    }
    stage(StLoadState);

    static uint8_t db[kCmdDbSize];
    uint32_t lcx = 0, lmx = 0;
    if (!readCmdDb(db) || qcom_cmd_db_find(db, sizeof db, "lcx.lvl", &gLcx) || qcom_cmd_db_find(db, sizeof db, "lmx.lvl", &gLmx) ||
        qcom_rpmh_level_index(&gLcx, 0xffffffffu, &lcx) || qcom_rpmh_level_index(&gLmx, 0xffffffffu, &lmx)) {
        fail(StRails, -2); release(dtb); release(adsp); return false;
    }
    if ((rc = vote(lcx, lmx))) {fail(StRails, rc); release(dtb); release(adsp); return false;}
    stage(StRails);

    // cape-adsp-pas uses PAS1 and one signed adsp.mdt image. No PAS36
    // adsp_dtb carveout exists in Pong DT; never load the SM8550 image.
    if ((rc = authenticateHeader(adsp, kPasAdsp, kAdspBase)) || (rc = loadSegments(adsp, kAdspBase, kAdspSize))) {
        fail(StLoaded, rc); shutdownDsp(false, false); vote(0, 0); release(dtb); release(adsp); return false;
    }
    stage(StLoaded);
    const uint64_t began = mach_absolute_time();
    if (!scmOk(scm(QCOM_SCM_PAS_AUTH_AND_RESET, qcom_scm_args(1, 0, 0, 0), kPasAdsp, 0, 0))) {
        fail(StStarted, -3); shutdownDsp(false, false); vote(0, 0); release(dtb); release(adsp); return false;
    }
    stage(StStarted);
    const bool ready = waitUntil(5000, [] {return (gSlave & (kReady | kFatal)) != 0;});
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time() - began, &ns);
    native_adsp_stats[8] = (int32_t)(ns / 1000000);
    release(dtb);
    release(adsp);  // the metadata may go once the images are authenticated
    if (!ready || (gSlave & kFatal)) {
        readCrashReason();
        fail(StReady, ready ? -5 : -60);
        shutdownDsp(false, true);
        if (!gHandedOver) vote(0, 0);
        return false;
    }
    stage(StReady);
    return true;
}

bool startGlink() {
    int rc = allocItem(kItemGlinkDesc, 32);
    if (!rc) rc = allocItem(kItemGlinkTx, kGlinkFifo);
    uint32_t size = 0;
    volatile uint8_t *desc = item(kItemGlinkDesc, nullptr), *txf = item(kItemGlinkTx, &size);
    if (rc || !desc || !txf) {fail(StGlink, rc ? rc : -2); return false;}
    volatile uint32_t *d = reinterpret_cast<volatile uint32_t *>(desc);
    // Descriptor words: our FIFO's tail and head, then the DSP's FIFO's tail and head.
    const QcomGlinkFifo tx = {&d[1], &d[0], txf, size}, rx = {&d[3], &d[2], nullptr, 0};
    qcom_glink_init(&gGlink, tx, rx, kickGlink, nullptr);
    gGlinkStarted = true;
    applyClients();
    serviceGlink();
    return true;
}

void adspThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "pong_adsp");
    unsigned mode = 0;
    PE_parse_boot_argn("pong_adsp", &mode, sizeof mode);
    if (!mapWindow(gSmemW, kSmem, kSmemSize) || !mapWindow(gMutex, kMutex, 0x1000) ||
        !mapWindow(gAoss, kAoss, 0x1000) || !mapWindow(gRsc, kRscDrv, 0x10000)) {
        fail(StMapped, -12);releaseFirmwareScratch();
        return;
    }
    gSmem = {gSmemW.va, (uint32_t)kSmemSize};
    gLayout = qcom_rsc_layout(rd(gRsc, 0));
    stage(StMapped);
    survey();
    stage(StSurveyed);
    const bool loaded=mode>=2 && start();
    releaseFirmwareScratch();
    if (!loaded || !startGlink()) return;
    // From here on the thread only answers doorbells and client sends; with nothing pending it sleeps without a deadline, except while
    // a send waits for an intent or FIFO room (then it looks again every second).
    for (;;) {
        bool pending = false;
        for (unsigned i = 0; i < gClientCount; ++i) pending |= gClients[i].count != 0;
        service(waitEvents(100) | kEvSmp2p | kEvGlink | (pending ? kEvSend : 0));
        if(gSlave & kFatal){IOLog("PongAdsp: fatal %s\n",native_adsp_text);for(unsigned i=0;i<gClientCount;i++)if(gClients[i].client.state)gClients[i].client.state(gClients[i].context,0);return;}
    }
}
}  // namespace

extern "C" int pong_aop_modem_power_on(void) {
    if(native_adsp_stats[0]<0)return ENXIO;
    if(native_adsp_stats[0]<StReady)return EAGAIN;
    int32_t state=__atomic_load_n(&gModemAopState,__ATOMIC_ACQUIRE);
    if(!state) {
        int32_t empty=0;
        (void)__atomic_compare_exchange_n(&gModemAopState,&empty,1,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
        wake(kEvAop);return EAGAIN;
    }
    return state==3?0:state<0?-state:EAGAIN;
}
extern "C" int pong_adsp_slpi_load_state(int on) {
    if(native_adsp_stats[0]<0)return ENXIO;
    if(native_adsp_stats[0]<StReady)return EAGAIN;
    const int32_t state=__atomic_load_n(&gSlpiAopState,__ATOMIC_ACQUIRE);
    if(on) {
        if(!state) {
            int32_t empty=0;
            (void)__atomic_compare_exchange_n(&gSlpiAopState,&empty,1,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
            wake(kEvAop);return EAGAIN;
        }
        return state==3?0:state<0?-state:EAGAIN;
    }
    if(state==3) {
        int32_t live=3;
        (void)__atomic_compare_exchange_n(&gSlpiAopState,&live,4,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
        wake(kEvAop);return EAGAIN;
    }
    return state==0?0:state<0?-state:EAGAIN;
}
extern "C" int pong_adsp_cdsp_load_state(int on) {
    if(native_adsp_stats[0]<0)return ENXIO;
    if(native_adsp_stats[0]<StReady)return EAGAIN;
    const int32_t state=__atomic_load_n(&gCdspAopState,__ATOMIC_ACQUIRE);
    if(on) {
        if(!state) {
            int32_t empty=0;
            (void)__atomic_compare_exchange_n(&gCdspAopState,&empty,1,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
            wake(kEvAop);return EAGAIN;
        }
        return state==3?0:state<0?-state:EAGAIN;
    }
    if(state==3) {
        int32_t live=3;
        (void)__atomic_compare_exchange_n(&gCdspAopState,&live,4,false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
        wake(kEvAop);return EAGAIN;
    }
    return state==0?0:state<0?-state:EAGAIN;
}
extern "C" bool pong_adsp_running(void) {
    return __atomic_load_n(&native_adsp_stats[0],__ATOMIC_ACQUIRE)>=StReady&&
        !(__atomic_load_n(&gSlave,__ATOMIC_ACQUIRE)&kFatal);
}

extern "C" ShengAdspChannel *sheng_adsp_channel(const char *name, uint32_t intent_size, uint32_t intent_count, int initiator,
                                                const ShengAdspClient *client, void *context) {
    if (!gClientLock || !name || !client || !intent_size || !intent_count || intent_count > QCOM_GLINK_MAX_LOCAL_INTENTS) return nullptr;
    uint8_t *storage = static_cast<uint8_t *>(IOMallocData((vm_size_t)intent_size * intent_count));
    Message *queue = static_cast<Message *>(IOMallocData(sizeof(Message) * kQueue));
    IOLockLock(gClientLock);
    ShengAdspChannel *c = gClientCount < kClients && storage && queue ? &gClients[gClientCount] : nullptr;
    if (c) {
        bzero(c, sizeof *c);
        strlcpy(c->name, name, sizeof c->name);
        c->intent_size = intent_size; c->intent_count = intent_count; c->initiator = initiator;
        c->client = *client; c->context = context; c->storage = storage; c->queue = queue;
        __atomic_store_n(&gClientCount, gClientCount + 1, __ATOMIC_RELEASE);
    }
    IOLockUnlock(gClientLock);
    if (!c) {
        if (storage) IOFreeData(storage, (vm_size_t)intent_size * intent_count);
        if (queue) IOFreeData(queue, sizeof(Message) * kQueue);
        return nullptr;
    }
    wake(kEvSend);
    return c;
}

extern "C" int sheng_adsp_send(ShengAdspChannel *c, const void *data, uint32_t length) {
    if (!c || !data || !length) return -2;
    if (length > SHENG_ADSP_MAX_MESSAGE) return -1;
    IOLockLock(gClientLock);
    if (c->count == kQueue) {IOLockUnlock(gClientLock); return -1;}
    Message &m = c->queue[(c->head + c->count) % kQueue];
    memcpy(m.data, data, length);
    m.length = length;
    c->count++;
    IOLockUnlock(gClientLock);
    wake(kEvSend);
    return 0;
}

extern "C" void sheng_adsp_probe(void) {
    unsigned mode = 0;
    if (!PE_parse_boot_argn("pong_adsp", &mode, sizeof mode) || !mode || native_adsp_stats[0]) return;
    gClientLock = IOLockAlloc();
    gMetadataReserve=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
        IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryHostPhysicallyContiguous),kMetadataReserve,PAGE_SIZE);
    if(gMetadataReserve && gMetadataReserve->prepare()!=kIOReturnSuccess){gMetadataReserve->release();gMetadataReserve=nullptr;}
    gFirmwareBounce=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,
        IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryPageable),kFirmwareChunk,PAGE_SIZE);
    if(gFirmwareBounce && gFirmwareBounce->prepare()!=kIOReturnSuccess){gFirmwareBounce->release();gFirmwareBounce=nullptr;}

    thread_t thread = nullptr;
    if (!gClientLock || kernel_thread_start(adspThread, nullptr, &thread) != KERN_SUCCESS) {fail(StMapped, -7);releaseFirmwareScratch();return;}
    thread_deallocate(thread);
}
