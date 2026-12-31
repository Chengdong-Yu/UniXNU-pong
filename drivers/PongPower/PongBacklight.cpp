// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong NT37705 DCS brightness. Register/packet facts are documented in
// README.backlight.md; this work-loop transport does not reset the display,
// reprogram the PLL, or lend a physical DMA buffer to the DSI controller.
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOPlatformExpert.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/OSKextLib.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include "PongPlatformResources.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" void PongBacklightStaticInit(void) __asm__("__GLOBAL__sub_I_PongBacklight.cpp");
extern "C" void pong_proled_glyph_start(IOService *display) __attribute__((weak_import));
extern "C" void pong_proled_glyph_screen_level(uint32_t level, uint32_t max_level, bool dark) __attribute__((weak_import));
class PongBacklight;

namespace {
PongBacklight *gPublishedBacklight;
const OSMetaClass *gAppleBacklightClass;
enum : uint32_t {
    Version = 0x000, Control = 0x004, Status = 0x008,
    DmaControl = 0x03c, DmaLength = 0x04c, AckError = 0x068,
    ReadData0 = 0x06c, ReadData1 = 0x070, TriggerControl = 0x084,
    DmaTrigger = 0x090, InterruptControl = 0x110,
    PatternControl = 0x15c, PatternData = 0x17c,
    ReadControl = 0x1d4, FifoReset = 0x1ec,
    DmaBusy = 1u << 1, DmaDone = 1u, BtaDone = 1u << 20,
    ErrorPending = 1u << 24,
    EnableMask = (1u << 1) | (1u << 9) | (1u << 11) | (1u << 13) |
                 (1u << 15) | (1u << 17) | (1u << 21) | (1u << 25) |
                 (1u << 29) | (1u << 31)
};
// Match UniXNU-sheng macOS 27.3 AppleARMBacklight perceptual curve over NT37705 DBV [10..4095].
// Factory DTB (qcom,mdss_dsi_nt37705_visionox_amoled_120hz_cmd): bl-min=10, bl-max=4095, hbm=4080,
// inverted-dbv=1; AOD refs (5nits=0x0155, 30nits=0x0800, 60nits=0x0fff) confirm OLED exponential response.
constexpr uint32_t kMinNits=6,kMinMilliNits=1355,kVisibleMinMilliNits=5877,kMidNits=165,kMaxNits=500;
constexpr uint32_t kMinDbv=10,kVisibleMinDbv=1024,kMaxDbv=4095;
// 17-entry geometric table from kVisibleMinDbv (5.88 nits) to 500 nits so slider 0.0 is never black.
static const int32_t kMacMarketingTable[17] = {
    0x0005e083, 0x0007c223, 0x000a3df0, 0x000d8546,
    0x0011d94c, 0x00179005, 0x001f1afd, 0x00291019,
    0x0036353b, 0x00478f9c, 0x005e7815, 0x007cb5e4,
    0x00a4a201, 0x00d955c7, 0x011ee88b, 0x017ac0e3,
    (int32_t)(kMaxNits << 16),
};
static uint32_t milliNitsForLevel(uint32_t value) {
    if (value == 0) return 0;
    if (value <= kMinDbv) return kMinMilliNits;
    if (value >= kMaxDbv) return kMaxNits * 1000u;
    static const uint64_t kExpBitQ24[12] = {
    16801509ULL, 16825838ULL, 16874601ULL, 16972551ULL, 17170161ULL, 17572309ULL,
    18405082ULL, 20190897ULL, 24299165ULL, 35193527ULL, 73825379ULL, 324856434ULL
    };
    const uint32_t x = value - kMinDbv;
    uint64_t acc = 1ULL << 24;
    for (unsigned bit = 0; bit < 12; ++bit) {
        if ((x >> bit) & 1u) acc = (acc * kExpBitQ24[bit] + (1ULL << 23)) >> 24;
    }
    const uint32_t milli = (uint32_t)((acc * kMinMilliNits + (1ULL << 23)) >> 24);
    return milli < kMinMilliNits ? kMinMilliNits : milli > kMaxNits * 1000u ? kMaxNits * 1000u : milli;
}
static uint32_t levelForNits(int32_t fixed) {
    if (fixed <= 0 || fixed <= kMacMarketingTable[0]) return kVisibleMinDbv;
    if (fixed >= (int32_t)(kMaxNits << 16)) return kMaxDbv;
    const uint64_t targetMilli = ((uint64_t)(uint32_t)fixed * 1000u + (1ULL << 15)) >> 16;
    uint32_t low = kVisibleMinDbv, high = kMaxDbv;
    while (low < high) {
        const uint32_t mid = low + (high - low + 1u) / 2u;
        if (milliNitsForLevel(mid) <= targetMilli) low = mid;
        else high = mid - 1u;
    }
    return low;
}
struct Board {
    uint64_t base;
    uint32_t span, maximum, minimum, swappedDbv, channel, version;
};
static_assert(sizeof(Board) == 32, "Pong backlight ADT wire size");
uint64_t nowNs() {
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns;
}
}

class PongBacklight : public IOService {
    OSDeclareDefaultStructors(PongBacklight)
    Board board = {};
    IOMemoryMap *mapping = nullptr;
    volatile uint32_t *regs = nullptr;
    IOWorkLoop *loop = nullptr;
    IOTimerEventSource *timer = nullptr;
    const OSMetaClass *appleClass = nullptr;
    bool published = false, stopped = false, inFlight = false;
    bool leaseHeld = false, leaseBusy = false, waitingDmaClear = false;
    uint32_t errorRetries = 0;
    uint64_t retryAfter = 0;
    bool needVerification = false;
    bool lowPowerWrite = true, retriedWrite = false;
    volatile uint32_t dark = 0;
    uint32_t savedUserLevel = 0;
    uint64_t verifyAfter = 0;
    enum Operation { SetReadSize, ReadInitial, WriteLevel, ReadVerify } operation = ReadInitial;
    Operation pendingRead = ReadInitial;
    uint32_t readQuantum = 1;
    uint32_t savedDma = 0, savedLength = 0, savedTrigger = 0, savedPattern = 0, savedControl = 0;
    uint32_t level = 0, sending = 0, from = 0, goal = 0;
    uint64_t deadline = 0, classDeadline = 0, fadeStart = 0, fadeDuration = 0;
    uint64_t request = 0;
    uint32_t requestedFade = 0, requests = 0, writes = 0, reads = 0;

    uint32_t rd(uint32_t offset) const { return regs[offset / 4]; }
    void wr(uint32_t offset, uint32_t value) {
        regs[offset / 4] = value;
        __asm__ volatile("dsb sy" ::: "memory");
    }
    uint32_t encodedLevel(uint32_t value) const {
        // Linux's MIPI helper begins with low-byte/high-byte. Pong's DT
        // bl-inverted-dbv swaps those bytes: the actual wire is high/low.
        return board.swappedDbv ? ((value & 0xff) << 8) | (value >> 8) : value;
    }
    uint32_t clamped(uint32_t value) const {
        if (value > board.maximum) value = board.maximum;
        const uint32_t floor = board.minimum > kVisibleMinDbv ? board.minimum : kVisibleMinDbv;
        if (value < floor) value = floor;
        return value;
    }
    void acknowledge(bool clearErrors = false) {
        // Preserve interrupt masks, W1C only our command/BTA completions (and errors when DMA is idle).
        uint32_t bits = DmaDone | BtaDone;
        if (clearErrors) bits |= ErrorPending;
        wr(InterruptControl, (rd(InterruptControl) & EnableMask) | bits);
    }
    bool canBegin() const {
        return !inFlight && !__atomic_load_n(&stopped, __ATOMIC_ACQUIRE) &&
            !(rd(Status) & (DmaBusy | (1u << 2))) && !(rd(PatternControl) & 1u) &&
            (rd(Control) & 1u) && !(rd(InterruptControl) & ErrorPending);
    }
    bool beginTransaction(const uint32_t *words, unsigned count, bool lowPower) {
        leaseBusy = false;
        if (!pong_dsi_lease_try(PongDsiOwnerBacklight)) { leaseBusy = true; return false; }
        leaseHeld = true;
        if (!canBegin()) {
            leaseHeld = false;
            (void)pong_dsi_lease_release(PongDsiOwnerBacklight);
            leaseBusy = true;
            return false;
        }
        savedDma = rd(DmaControl); savedLength = rd(DmaLength);
        savedTrigger = rd(TriggerControl); savedPattern = rd(PatternControl);
        savedControl = rd(Control);
        // Firmware may leave video mode on with CMD_MODE_EN clear. Enable
        // only the command engine; keep DSI_EN and the pixel engine intact.
        wr(Control, savedControl | (1u << 2));
        acknowledge();
        wr(TriggerControl, (savedTrigger & ~0xfu) | 4); // software DMA trigger only
        wr(PatternControl, (3u << 16) | 6); // custom command FIFO, not video TPG
        for (unsigned i = 0; i < count; i++) wr(PatternData, words[i]);
        if (count & 1) wr(PatternData, 0); // hardware requires an even DWORD count
        uint32_t control = savedDma & ~((3u << 30) | (1u << 29) | (1u << 26) | (1u << 24));
        control |= 1u << 28; // embedded command packet
        if (lowPower) control |= 1u << 26;
        wr(DmaControl, control); wr(DmaLength, count * 4);
        deadline = nowNs() + 50000000ULL;
        inFlight = true;
        wr(DmaTrigger, 1);
        return true;
    }
    void restoreTransaction() {
        // A timeout with DMA still busy retains the FIFO and its register
        // state. Reusing/resetting it could corrupt an unfinished transfer.
        if (rd(Status) & DmaBusy) return;
        acknowledge();
        wr(PatternControl, 0); wr(FifoReset, 1); IODelay(1); wr(FifoReset, 0);
        wr(DmaControl, savedDma); wr(DmaLength, savedLength);
        wr(TriggerControl, savedTrigger); wr(PatternControl, savedPattern);
        wr(Control, savedControl);
        inFlight = false;
        if (leaseHeld) {
            leaseHeld = false;
            if (!pong_dsi_lease_release(PongDsiOwnerBacklight)) {
                __atomic_store_n(&stopped, true, __ATOMIC_RELEASE);
                IOLog("PongBacklight: DSI lease ownership mismatch; stopped\n");
            }
        }
    }
    bool startRead(Operation next) {
        leaseBusy = false;
        if (!canBegin()) {
            if (!inFlight && !__atomic_load_n(&stopped, __ATOMIC_ACQUIRE) &&
                (rd(Status) & (DmaBusy | (1u << 2)))) {
                leaseBusy = true;
            }
            return false;
        }
        // DSI resets to a one-byte return limit. Negotiate two bytes as a
        // separate short packet (bit 6 means LONG, not a short-packet flag).
        // Complete it before resetting readback and issuing the BTA query.
        const uint32_t words[] = {0x80370002u};
        if (!beginTransaction(words, 1, true)) return false;
        pendingRead = next; operation = SetReadSize;
        return true;
    }
    bool startQuery() {
        const uint32_t words[] = {0xa0060052u};
        wr(ReadControl, 1); wr(ReadControl, 0);
        if (!beginTransaction(words, 1, true)) return false;
        operation = pendingRead;
        return true;
    }
    bool readLevel(uint32_t &answer) {
        const unsigned count=rd(ReadControl)>>16;
        if(count<4 || count>16)return false;
        uint32_t data = rd(ReadData0);
        uint32_t first = 0, second = 0;
        // The readback register is network byte order; short DCS response
        // 0x22 carries the two bytes immediately after the data type.
        readQuantum = 1;
        if (((data >> 24) & 0x3f) == 0x21) {
            // A panel may implement the standard 8-bit DCS read even with
            // a 12-bit write range. Preserve its measured resolution.
            answer = (((data >> 16) & 0xff) * board.maximum + 127) / 255;
            readQuantum = (board.maximum + 254) / 255;
            return true;
        } else if (((data >> 24) & 0x3f) == 0x22) {
            first = (data >> 16) & 0xff; second = (data >> 8) & 0xff;
        } else {
            // Qualcomm right-aligns a long response across descending
            // DATA registers. Header is DATA1, followed by payload DATA0.
            const uint32_t header = rd(ReadData1);
            if(count<8 || ((header>>24)&0x3f)!=0x1c ||
               ((header>>16)&0xff)!=2 || ((header>>8)&0xff))return false;
            first=data>>24;second=(data>>16)&0xff;
        }
        // NT37705 returns DBV most-significant byte first. services87's
        // successful SET 00 b4 was followed by GET 22 00 b4; interpreting
        // that as little endian disabled the service after its first write.
        // Firmware's inherited DBV can exceed our declared control range.
        // Keep the raw measurement separate; never reinterpret its bytes
        // just to make it fit the range exposed to CoreBrightness.
        const uint32_t native = (first << 8) | second;
        // Pong's NT37705 GET(52) returns the 12-bit SET(51) level in
        // quarter-DBV units. services92: 1604->6416, 787->3148,
        // 3894->15576, 4045->16180. Normalize the read protocol only;
        // shifting the write would change the user's requested brightness.
        if (native > board.maximum * 4u + 3u) return false;
        answer = (native + 2u) >> 2;
        return true;
    }
    // Native 22G100 CoreBrightness unconditionally passes all nine 16.16
    // calibration keys to CFNumberGetValue without a NULL check when
    // backlight-calibration-parameters is published on AppleARMBacklight.
    bool publishCalibration() {
        OSData *marketing=OSData::withBytes(kMacMarketingTable,sizeof kMacMarketingTable);
        OSData *maximum=OSData::withBytes(&kMacMarketingTable[16],sizeof kMacMarketingTable[16]);
        OSNumber *minimum=OSNumber::withNumber(kMinNits,32),*middle=OSNumber::withNumber(kMidNits,32);
        OSDictionary *calibration=OSDictionary::withCapacity(6);
        bool ok=marketing&&maximum&&minimum&&middle&&calibration;
        const struct {const char *key;uint32_t nits;} fields[]={
            {"lMinProduct",(uint32_t)kMacMarketingTable[0]},{"lMidProduct",(uint32_t)kMacMarketingTable[12]},
            {"lMaxProduct",(uint32_t)kMacMarketingTable[16]},{"lMinPanel",(uint32_t)kMacMarketingTable[0]},
            {"lMidPanel",(uint32_t)kMacMarketingTable[12]},{"lMaxPanel",(uint32_t)kMacMarketingTable[16]}};
        for(const auto &field:fields)if(ok) {
            OSNumber *number=OSNumber::withNumber(field.nits,32);
            ok=number&&calibration->setObject(field.key,number);OSSafeReleaseNULL(number);
        }
        if(ok)ok=setProperty("backlight-marketing-table",marketing)&&setProperty("LmaxProduct",maximum)&&
            setProperty("LminProduct",minimum)&&setProperty("LmidProduct",middle)&&
            setProperty("backlight-calibration-parameters",calibration);
        if(ok)setProperty("PongBrightnessScale","NT37705 DBV 1024..4095 exponential curve (visible floor, Sheng macOS 27.3 scale)");
        OSSafeReleaseNULL(marketing);OSSafeReleaseNULL(maximum);OSSafeReleaseNULL(minimum);
        OSSafeReleaseNULL(middle);OSSafeReleaseNULL(calibration);return ok;
    }
    void publishLevel() { publishLevel(level); }
    void publishLevel(uint32_t shown) {
        OSDictionary *parameters=OSDictionary::withCapacity(2);
        const struct {const char *key;uint32_t minimum,maximum,value;} fields[]={
            {"brightness",0,board.maximum,shown},
            {"BrightnessMilliNits",kVisibleMinMilliNits,kMaxNits*1000,milliNitsForLevel(shown)}};
        bool ok=parameters!=nullptr;
        for(const auto &field:fields)if(ok) {
            OSDictionary *item=OSDictionary::withCapacity(3);
            OSNumber *minimum=OSNumber::withNumber(field.minimum,32),*maximum=OSNumber::withNumber(field.maximum,32),
                     *value=OSNumber::withNumber(field.value,32);
            ok=item&&minimum&&maximum&&value&&item->setObject("min",minimum)&&
                item->setObject("max",maximum)&&item->setObject("value",value)&&parameters->setObject(field.key,item);
            OSSafeReleaseNULL(item);OSSafeReleaseNULL(minimum);OSSafeReleaseNULL(maximum);OSSafeReleaseNULL(value);
        }
        if(ok)setProperty("IODisplayParameters",parameters);
        OSSafeReleaseNULL(parameters);
    }
    void fail(const char *reason) {
        __atomic_store_n(&stopped, true, __ATOMIC_RELEASE);
        timer->cancelTimeout();
        if (inFlight) restoreTransaction();
        setProperty("PongBacklightError", reason);
        IOLog("PongBacklight: %s; requests=%u writes=%u reads=%u status=%x irq=%x ack=%x rx=%x data=%08x/%08x\n",
              reason, __atomic_load_n(&requests, __ATOMIC_RELAXED), writes, reads, rd(Status), rd(InterruptControl), rd(AckError),rd(ReadControl),rd(ReadData0),rd(ReadData1));
    }
    void recoverTransient(const char *reason, bool wasInFlight) {
        // Never reset/reuse FIFO while DMA is still busy; park until DMA clears.
        if (wasInFlight && (rd(Status) & DmaBusy)) {
            if (!waitingDmaClear) {
                waitingDmaClear = true;
                setProperty("PongBacklightError", reason);
                IOLog("PongBacklight: %s with DMA busy; waiting for DMA to retire status=%x irq=%x ack=%x\n",
                      reason, rd(Status), rd(InterruptControl), rd(AckError));
            }
            timer->setTimeoutMS(250);
            return;
        }
        waitingDmaClear = false;
        if (inFlight) restoreTransaction();
        if (!(rd(Status) & DmaBusy) && (rd(InterruptControl) & ErrorPending)) acknowledge(true);
        const uint32_t attempt = ++errorRetries;
        setProperty("PongBacklightError", reason);
        if (attempt <= 4 || !(attempt & 15u))
            IOLog("PongBacklight: transient %s (retry=%u); status=%x irq=%x ack=%x\n",
                  reason, attempt, rd(Status), rd(InterruptControl), rd(AckError));
        if (attempt <= 8) {
            const uint32_t shift = attempt > 4 ? 4u : attempt - 1u;
            const uint32_t delayMs = 100u << shift;
            retryAfter = nowNs() + (uint64_t)delayMs * 1000000ULL;
            timer->setTimeoutMS(delayMs > 1000u ? 1000u : delayMs);
        } else {
            // Pause background retries without permanently latching stopped; next OS request retries.
            retryAfter = 0;
            IOLog("PongBacklight: paused auto-retry after %u errors; next brightness request will retry\n", attempt);
        }
    }
    void publishFirst() {
        // Use the actual AppleARMPlatform metaclass for CoreBrightness's
        // conformance query. The getter below is compiled against Darwin24;
        // no vtable-size assumption, fixed slot, or duplicate class name.
        if(!publishCalibration()){fail("native brightness metadata allocation failed");return;}
        gAppleBacklightClass = appleClass;
        __atomic_store_n(&gPublishedBacklight, this, __ATOMIC_RELEASE);
        published = true;
        setName("AppleARMBacklight");
        uint32_t control = 1;
        PE_parse_boot_argn("backlight-control", &control, sizeof control);
        if (control == 1) {
            setProperty("NativeSandboxGrantProcess", "backboardd,WindowServer,corebrightnessd");
            setProperty("backlight-control", true);
            const uint8_t force = 1;
            if (OSData *data = OSData::withBytes(&force, sizeof force)) {
                setProperty("force-brightness-control", data);
                data->release();
            }
        }
        setProperty("built-in", true);
        publishLevel(); registerService();
        IOLog("PongBacklight: NT37705 DCS service ready, level=%u max=%u, readback PASS\n", level, board.maximum);
    }
    void service() {
        if (stopped) return;
        if (!appleClass) {
            // AppleARMPlatform initializes asynchronously after framebuffer
            // startup. Never register its private class name in the kernel:
            // its later real initializer would panic on the duplicate.
            const OSSymbol *name = OSSymbol::withCString("AppleARMBacklight");
            appleClass = name ? OSMetaClass::getMetaClassWithName(name) : nullptr;
            OSSafeReleaseNULL(name);
            if (!appleClass) {
                if (nowNs() >= classDeadline) { fail("native AppleARMBacklight class unavailable"); return; }
                timer->setTimeoutMS(100); return;
            }
            IOLog("PongBacklight: native AppleARMBacklight class ready\n");
        }
        const uint64_t latest = __atomic_exchange_n(&request, 0ULL, __ATOMIC_ACQUIRE);
        if (latest >> 63) {
            from = level; goal = clamped((latest >> 16) & 0xffff);
            fadeStart = nowNs(); fadeDuration = (latest & 0xffff) * 1000000ULL;
            if (!inFlight) needVerification = false; // skip stale readback during active ramps
            retriedWrite = false;
            errorRetries = 0;
            retryAfter = 0;
        }
        if (waitingDmaClear) {
            if (rd(Status) & DmaBusy) { timer->setTimeoutMS(250); return; }
            waitingDmaClear = false;
            if (inFlight) restoreTransaction();
            if (rd(InterruptControl) & ErrorPending) acknowledge(true);
            IOLog("PongBacklight: stalled DMA retired; resuming backlight control\n");
        }
        if (retryAfter) {
            const uint64_t now = nowNs();
            if (now < retryAfter) {
                uint64_t remMs = (retryAfter - now + 999999ULL) / 1000000ULL;
                timer->setTimeoutMS((uint32_t)(remMs > 1000ULL ? 1000ULL : remMs));
                return;
            }
            retryAfter = 0;
        }
        if (inFlight) {
            const uint32_t irq = rd(InterruptControl);
            if (irq & ErrorPending) { recoverTransient("DSI command error", true); return; }
            bool done = (irq & DmaDone) && !(rd(Status) & DmaBusy);
            if (done && (operation == ReadInitial || operation == ReadVerify))
                done = (irq&BtaDone) && (rd(ReadControl)>>16)>=4;
            if (!done) {
                if (nowNs() >= deadline) { recoverTransient("DSI command/readback timeout", true); return; }
                timer->setTimeoutMS(1); return;
            }
            uint32_t returned = 0;
            const bool readOk = operation == WriteLevel || operation == SetReadSize || readLevel(returned);
            restoreTransaction();
            if (!readOk) {
                // The command has retired, so a malformed response does
                // not leave DMA ownership uncertain. Preserve the last
                // measured level and allow a later OS request to retry.
                // An initial read is still required before publication.
                if (!published) { fail("invalid initial DCS brightness response"); return; }
                needVerification = false; goal = from = level; fadeDuration = 0;
                setProperty("PongBacklightError", "invalid DCS brightness response");
                IOLog("PongBacklight: invalid retired GET response; later requests remain available\n");
                return;
            }
            if (operation == SetReadSize) {
                if (!startQuery()) {
                    if (leaseBusy) { timer->setTimeoutMS(4); return; }
                    recoverTransient("DSI BTA engine unavailable", false); return;
                }
                timer->setTimeoutMS(1); return;
            } else if (operation == WriteLevel) {
                writes++;
                level = sending;
                if (!(__atomic_load_n(&request, __ATOMIC_ACQUIRE) >> 63)) {
                    needVerification = true;
                    // DMA completion retires the packet, not the panel's DBV
                    // latch. Let at least two 120 Hz scans pass before GET.
                    verifyAfter = nowNs() + 20000000ULL;
                } else {
                    needVerification = false;
                }
            } else {
                reads++;
                if (operation == ReadVerify && reads <= 6u)
                    IOLog("PongBacklight: verify #%u wanted=%u measured=%u LP=%u\n", reads, sending, returned, lowPowerWrite);
                const uint32_t difference = returned > sending ? returned-sending : sending-returned;
                if (operation == ReadVerify && sending != 0u && difference > readQuantum) {
                    level = clamped(returned); publishLevel(); needVerification = false;
                    // The LP packet path is also used by Pong's original
                    // panel driver. Retry once with the other supported
                    // command signalling mode after the first retired write.
                    // Never disable every later slider request for a value
                    // the panel rejected; only uncertain DMA is fatal.
                    if (!retriedWrite) {
                        retriedWrite = true; lowPowerWrite = !lowPowerWrite;
                    } else {
                        setProperty("PongBacklightError", "DBV not accepted");
                        IOLog("PongBacklight: DBV rejected wanted=%u measured=%u LP=%u; later requests remain available\n",
                              sending, returned, lowPowerWrite);
                        if (!(__atomic_load_n(&request, __ATOMIC_ACQUIRE) >> 63)) {
                            from = goal = level; fadeDuration = 0;
                        }
                    }
                } else {
                    level = clamped(returned);
                    removeProperty("PongBacklightError");
                    retriedWrite = false;
                    errorRetries = 0;
                }
                if (!published) { from = goal = level; publishFirst(); }
                else if (!__atomic_load_n(&dark, __ATOMIC_ACQUIRE) &&
                         !(__atomic_load_n(&request, __ATOMIC_ACQUIRE) >> 63)) publishLevel();
                needVerification = false;
                setProperty("PongBrightnessReadback", returned, 32);
                setProperty("PongBrightnessReadQuantum", readQuantum, 32);
                setProperty("PongBrightnessWrites", writes, 32);
            }
        }
        if (needVerification) {
            if (__atomic_load_n(&request, __ATOMIC_ACQUIRE) >> 63) {
                needVerification = false; // newer target supersedes obsolete readback
                timer->setTimeoutUS(1); return;
            }
            if (nowNs() < verifyAfter) { timer->setTimeoutMS(2); return; }
            if (!startRead(ReadVerify)) {
                if (leaseBusy) { timer->setTimeoutMS(4); return; }
                recoverTransient("DSI readback engine unavailable", false); return;
            }
            timer->setTimeoutMS(1); return;
        }
        if (!published) {
            if (!startRead(ReadInitial)) {
                if (leaseBusy) { timer->setTimeoutMS(4); return; }
                recoverTransient("DSI engine not ready at handoff", false); return;
            }
            timer->setTimeoutMS(1); return;
        }
        uint32_t next = goal;
        if (__atomic_load_n(&dark, __ATOMIC_ACQUIRE)) {
            next = 0u;
        } else {
            const uint64_t elapsed = nowNs() - fadeStart;
            if (fadeDuration && elapsed < fadeDuration)
                next = (uint32_t)((int64_t)from + ((int64_t)goal - from) * (int64_t)elapsed / (int64_t)fadeDuration);
            next = clamped(next);
        }
        if (next != level) {
            sending = next;
            const uint32_t wire = encodedLevel(next);
            const uint32_t words[] = {0xc0390003u, 0xff000051u | (wire << 8)};
            if (!beginTransaction(words, 2, lowPowerWrite)) {
                if (leaseBusy) { timer->setTimeoutMS(4); return; }
                recoverTransient("DSI write engine unavailable", false); return;
            }
            operation = WriteLevel;
            timer->setTimeoutMS(1);
        } else if (next != goal) timer->setTimeoutMS(16);
    }
    static void tick(OSObject *owner, IOTimerEventSource *) {
        static_cast<PongBacklight *>(owner)->service();
    }
public:
    bool prepare() {
        IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
        OSData *data = chosen ? OSDynamicCast(OSData, chosen->getProperty("pong-dsi-backlight")) : nullptr;
        if (data && data->getLength() == sizeof(board)) {
            memcpy(&board, data->getBytesNoCopy(), sizeof(board));
        } else {
            // Verified live NT37705 DT (qcom,mdss_dsi_nt37705_visionox_amoled_120hz_cmd, bl_ctrl_dcs, inverted-dbv).
            board = {0xae94000ull, 0x400u, 4095u, 10u, 1u, 0u, 1u};
        }
        OSSafeReleaseNULL(chosen);
        if (board.version != 1 || board.base != 0xae94000 || board.span != 0x400 ||
            board.maximum != 4095 || board.minimum != 10 || board.swappedDbv != 1 || board.channel) return false;
        IODeviceMemory *memory = IODeviceMemory::withRange(board.base, board.span);
        mapping = memory ? memory->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        OSSafeReleaseNULL(memory);
        regs = mapping ? reinterpret_cast<volatile uint32_t *>(mapping->getVirtualAddress()) : nullptr;
        if (!regs) return false;
        if (!rd(Version) || rd(Version) == ~0u || !(rd(Control) & 1u) || (rd(PatternControl) & 1u)) {
            IOLog("PongBacklight: DSI0 unavailable version=%x control=%x pattern=%x\n",rd(Version),rd(Control),rd(PatternControl));
            return false;
        }
        loop = IOWorkLoop::workLoop();
        timer = IOTimerEventSource::timerEventSource(this, tick);
        if (!loop || !timer || loop->addEventSource(timer)) return false;
        setProperty("PongPanel", "NT37705 Visionox / SM8475 DSI0");
        setProperty("PongDSIVersion", rd(Version), 32);
        classDeadline = nowNs() + 30000000000ULL;
        timer->setTimeoutMS(1);
        return true;
    }
    IOReturn setProperties(OSObject *object) override {
        OSDictionary *properties = OSDynamicCast(OSDictionary, object);
        if (!properties) return kIOReturnBadArgument;
        if (__atomic_load_n(&stopped, __ATOMIC_ACQUIRE)) return kIOReturnNotReady;
        // Ignore unrelated CoreBrightness metadata keys (e.g. brightness-nits-cap) as ShengBacklight does.
        if (!properties->getObject("brightness") && !properties->getObject("brightness-nits") &&
            !properties->getObject("FadePeriod") && !properties->getObject("backlight-level"))
            return kIOReturnSuccess;
        OSNumber *brightness = OSDynamicCast(OSNumber, properties->getObject("brightness"));
        OSNumber *nits = OSDynamicCast(OSNumber, properties->getObject("brightness-nits"));
        OSNumber *fade = OSDynamicCast(OSNumber, properties->getObject("FadePeriod"));
        OSNumber *calibrated = OSDynamicCast(OSNumber, properties->getObject("backlight-level"));
        if ((properties->getObject("brightness") && !brightness) ||
            (properties->getObject("brightness-nits") && !nits) || (brightness && nits) ||
            (properties->getObject("FadePeriod") && !fade) ||
            (properties->getObject("backlight-level") && !calibrated)) return kIOReturnBadArgument;
        const uint64_t fixed = fade ? fade->unsigned64BitValue() : 0;
        const uint64_t ms = fade ? (fixed > 5u * 65536u ? 5000u : (fixed * 1000) >> 16) :
                                  __atomic_load_n(&requestedFade, __ATOMIC_RELAXED);
        __atomic_store_n(&requestedFade, (uint32_t)ms, __ATOMIC_RELAXED);
        if (!brightness && !nits) return kIOReturnSuccess;
        const int32_t fixedNits=nits?(int32_t)nits->unsigned32BitValue():0;
        const uint32_t target = nits ? clamped(levelForNits(fixedNits)) :
            ((int64_t)brightness->unsigned64BitValue() < 0 ? clamped(0) :
             clamped((uint64_t)brightness->unsigned64BitValue() > board.maximum ? board.maximum :
                     (uint32_t)brightness->unsigned64BitValue()));
        const uint64_t effMs = nits ? 0 : ms;
        const uint32_t reqNum = __atomic_add_fetch(&requests, 1u, __ATOMIC_RELAXED);
        if (reqNum <= 5u)
            IOLog("PongBacklight: setProperties #%u nits=%#x brt=%#llx -> level=%u\n",
                  reqNum, unsigned(fixedNits),
                  brightness ? (unsigned long long)brightness->unsigned64BitValue() : 0ULL, target);
        __atomic_store_n(&savedUserLevel, target, __ATOMIC_RELEASE);
        __atomic_store_n(&request, (1ULL << 63) | ((uint64_t)target << 16) | effMs, __ATOMIC_RELEASE);
        publishLevel(target);
        if (pong_proled_glyph_screen_level) pong_proled_glyph_screen_level(target, board.maximum, dark != 0);
        timer->setTimeoutUS(1); // caller never waits on DSI or the work-loop gate
        return kIOReturnSuccess;
    }
    void setDark(bool isDark) {
        if (!published || __atomic_load_n(&stopped, __ATOMIC_ACQUIRE) || !timer) return;
        const uint32_t want = isDark ? 1u : 0u;
        if (__atomic_exchange_n(&dark, want, __ATOMIC_ACQ_REL) == want) return;
        if (isDark) {
            if (goal) __atomic_store_n(&savedUserLevel, goal, __ATOMIC_RELEASE);
        } else {
            const uint32_t restore = __atomic_load_n(&savedUserLevel, __ATOMIC_ACQUIRE);
            if (restore) __atomic_store_n(&request, (1ULL << 63) | ((uint64_t)restore << 16), __ATOMIC_RELEASE);
        }
        errorRetries = 0; retryAfter = 0;
        if (pong_proled_glyph_screen_level)
            pong_proled_glyph_screen_level(isDark ? 0u : __atomic_load_n(&savedUserLevel, __ATOMIC_ACQUIRE), board.maximum, isDark);
        timer->setTimeoutUS(1);
    }
    void free() override {
        if (__atomic_load_n(&gPublishedBacklight, __ATOMIC_ACQUIRE) == this)
            __atomic_store_n(&gPublishedBacklight, (PongBacklight *)nullptr, __ATOMIC_RELEASE);
        if (timer) { timer->cancelTimeout(); if (loop) loop->removeEventSource(timer); }
        OSSafeReleaseNULL(timer); OSSafeReleaseNULL(loop); OSSafeReleaseNULL(mapping);
        IOService::free();
    }
};

// Expand the ordinary metaclass definition so the conformance getter is
// selected in source, rather than replacing a guessed Darwin17 vtable slot.
PongBacklight::MetaClass PongBacklight::gMetaClass;
const OSMetaClass *const PongBacklight::metaClass = &PongBacklight::gMetaClass;
const OSMetaClass *const PongBacklight::superClass = &IOService::gMetaClass;
PongBacklight::PongBacklight(const OSMetaClass *meta) : IOService(meta) {}
PongBacklight::~PongBacklight() {}
const OSMetaClass *PongBacklight::getMetaClass() const {
    return __atomic_load_n(&gPublishedBacklight, __ATOMIC_ACQUIRE) == this ? gAppleBacklightClass : &gMetaClass;
}
OSMetaClassConstructorInit(PongBacklight, IOService, )
OSDefineDefaultStructors(PongBacklight, IOService)

extern "C" void pong_backlight_start(IOService *display) {
    static PongBacklight *backlight;
    static bool registered;
    unsigned enabled = 1;
    PE_parse_boot_argn("pong_backlight", &enabled, sizeof(enabled));
    if (!enabled || backlight || !display) return;
    if (!registered) {
        void *handle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
        if (!handle) { IOLog("PongBacklight: class registration unavailable\n"); return; }
        PongBacklightStaticInit();
        if (OSMetaClass::postModLoad(handle)) { IOLog("PongBacklight: class registration failed\n"); return; }
        registered = true;
    }
    PongBacklight *service = OSTypeAlloc(PongBacklight);
    if (!service) return;
    IOService *parent = IOService::getPlatform();
    if (!parent) parent = display;
    if (!service->init() || !service->attach(parent) || !service->prepare()) {
        IOLog("PongBacklight: unavailable DT, AppleARMBacklight ABI or running DSI0; keep current panel brightness\n");
        if (service->getProvider()) service->detach(parent);
        service->release(); return;
    }
    backlight = service; // the service and hardware handoff persist until reboot
    if (pong_proled_glyph_start) pong_proled_glyph_start(display);
}

extern "C" void pong_backlight_set_dark(bool dark) {
    if (PongBacklight *service = __atomic_load_n(&gPublishedBacklight, __ATOMIC_ACQUIRE)) {
        service->setDark(dark);
    }
}
