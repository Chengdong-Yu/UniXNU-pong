// SPDX-License-Identifier: BSD-2-Clause-Patent
// macOS 27.3 (Mac17,11 / k114cap) PROLED glowing Apple logo OS compatibility
// layer (AppleARMPWMDevice / IODeviceTree:/arm-io/pwm1@5044000/bklb-backlight@0).
//
// Strictly OS-only: delegates all physical LED I/O through LedBacklightBoardOps
// (weakly resolved from pong_aw20036_board_ops()). Contains zero SoC MMIO, I2C,
// GPIO, or LED-chip register knowledge.
//
// Verified contract sources:
//   - DeviceTree.k114cap.im4p (26C5035r): /arm-io/pwm1/bklb-backlight properties
//     (device_type="pwm1", reg=0, default-hz=25000, device-flags=16,
//      pwm-backlight-control=1, use-enable-pulse=1, nits-to-pwm-percentage-part1/2).
//   - kernelcache.decompressed AppleARMPWMDevice::_setPropertiesGated & _publishValues:
//     accepts set-enabled, set-hz, set-duty-cycle, set-high-ns, set-low-ns,
//     set-one-shot, set-amplitude (plus published/alias keys enabled, high-period,
//     low-period, pwm-frequency, frequency, duty-cycle, amplitude, intensity).
//   - Never sets compatible="fpwm,s5l8920x" on pwm1 or IOName="backlight,pwm" on
//     bklb-backlight so AppleS5L8920XFPWM / AppleARMPWMBacklight do not bind.
//
// Boot-args (preserved for compatibility):
//   pong_glyph=0                disable completely
//   pong_glyph_follow_screen=0  PWM-only (wait strictly for direct writes)
//   pong_glyph_max_fade=1..255  cap board level (default from board ops)
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <kern/clock.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSCollectionIterator.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include <string.h>
#include "LedBacklightBoard.h"
#include "ProledBacklightCompat.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" void ProledBacklightCompatStaticInit(void) __asm__("__GLOBAL__sub_I_ProledBacklightCompat.cpp");
extern "C" const LedBacklightBoardOps *pong_aw20036_board_ops(void) __attribute__((weak_import));

class ProledBacklightCompat;
namespace {
ProledBacklightCompat *volatile gPublishedProled = nullptr;
const OSMetaClass *gApplePwmDeviceClass = nullptr;

uint64_t nowMs() {
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000ull;
}

bool numberValue(const OSObject *obj, uint64_t &out) {
    if (const OSNumber *n = OSDynamicCast(OSNumber, obj)) {
        out = n->unsigned64BitValue();
        return true;
    }
    if (const OSBoolean *b = OSDynamicCast(OSBoolean, obj)) {
        out = b->isTrue() ? 1ull : 0ull;
        return true;
    }
    if (const OSData *d = OSDynamicCast(OSData, obj)) {
        const unsigned len = d->getLength();
        const uint8_t *bytes = static_cast<const uint8_t *>(d->getBytesNoCopy());
        if (!bytes) return false;
        if (len == 1u) { out = bytes[0]; return true; }
        if (len == 4u) { uint32_t v = 0; memcpy(&v, bytes, 4); out = v; return true; }
        if (len == 8u) { uint64_t v = 0; memcpy(&v, bytes, 8); out = v; return true; }
    }
    return false;
}

void setDataU32(IORegistryEntry *entry, const char *key, uint32_t value) {
    const uint8_t le[4] = {
        static_cast<uint8_t>(value & 0xffu),
        static_cast<uint8_t>((value >> 8) & 0xffu),
        static_cast<uint8_t>((value >> 16) & 0xffu),
        static_cast<uint8_t>((value >> 24) & 0xffu)
    };
    if (OSData *data = OSData::withBytes(le, sizeof(le))) {
        entry->setProperty(key, data);
        data->release();
    }
}

void setDataBytes(IORegistryEntry *entry, const char *key, const void *bytes, unsigned len) {
    if (OSData *data = OSData::withBytes(bytes, len)) {
        entry->setProperty(key, data);
        data->release();
    }
}

void applyK114cNodeProperties(IORegistryEntry *entry) {
    static const char kDevType[] = "pwm1";
    setDataBytes(entry, "device_type", kDevType, sizeof(kDevType));
    setDataU32(entry, "reg", 0u);
    setDataU32(entry, "default-hz", PROLED_K114C_DEFAULT_HZ);
    setDataU32(entry, "device-flags", PROLED_K114C_DEVICE_FLAGS);
    setDataU32(entry, "pwm-backlight-control", PROLED_K114C_PWM_BL_CTRL);
    setDataU32(entry, "use-enable-pulse", PROLED_K114C_USE_ENABLE_PULSE);
    setDataBytes(entry, "nits-to-pwm-percentage-part1",
                 kProledK114cNitsPart1, sizeof(kProledK114cNitsPart1));
    setDataBytes(entry, "nits-to-pwm-percentage-part2",
                 kProledK114cPctPart2, sizeof(kProledK114cPctPart2));
}

bool readDutyOrPercent(OSDictionary *dict, const char *k1, const char *k2, uint32_t &dutyQ16) {
    uint64_t val = 0;
    if (numberValue(dict->getObject(k1), val) || (k2 && numberValue(dict->getObject(k2), val))) {
        dutyQ16 = led_duty_q16_from_percent(val);
        return true;
    }
    return false;
}
}  // namespace

class ProledBacklightCompat : public IOService {
    OSDeclareDefaultStructors(ProledBacklightCompat)

    const LedBacklightBoardOps *board = nullptr;
    IOWorkLoop *loop = nullptr;
    IOTimerEventSource *timer = nullptr;
    IOSimpleLock *stateLock = nullptr;
    const OSMetaClass *pwmClass = nullptr;
    bool published = false;
    bool hwReady = false;
    bool followScreen = true;
    bool throttlePending = false;
    uint8_t maxLevel = 128u;
    uint32_t initAttempts = 0;
    uint64_t classDeadlineMs = 0;
    uint64_t lastUpdateMs = 0;
    int32_t appliedLevel = -1;
    int32_t lastLoggedLevel = -1;
    volatile uint32_t propCalls = 0;
    volatile uint32_t pfCalls = 0;
    volatile uint32_t openCalls = 0;
    volatile uint32_t ucCalls = 0;
    volatile uint32_t hwUpdates = 0;
    ProledPwmState pwm = {};

    void publishStateLocked(const ProledPwmState &s, uint8_t level) {
        const uint64_t hz = s.period_ns ? (1000000000ull / s.period_ns) : PROLED_K114C_DEFAULT_HZ;
        const uint32_t pct = led_percent_from_duty_q16(s.duty_q16);
        setProperty("enabled", s.enabled);
        setProperty("high-period", s.high_ns, 64);
        setProperty("low-period", s.low_ns, 64);
        setProperty("pwm-frequency", hz, 64);
        setProperty("duty-cycle", pct, 32);
        setProperty("amplitude", pct, 32);
        setProperty("LedBacklightMode", s.direct_mode ? "proled-direct" : (followScreen ? "follow-screen" : "pwm-idle"));
        setProperty("LedBacklightLevel", uint32_t(level), 32);
        setProperty("LedBacklightUpdates", __atomic_load_n(&hwUpdates, __ATOMIC_RELAXED), 32);
    }

    void publishService() {
        if (published) return;
        gApplePwmDeviceClass = pwmClass;
        __atomic_store_n(&gPublishedProled, this, __ATOMIC_RELEASE);
        published = true;
        setProperty("NativeSandboxGrantProcess", "backboardd,WindowServer,corebrightnessd");
        setProperty("built-in", true);
        if (board && board->info) {
            setProperty("LedBacklightChip", board->info->chip_name);
            setProperty("LedBacklightBus", board->info->bus_label);
            setProperty("LedBacklightActiveLeds", board->info->active_leds, 32);
        }
        setProperty("LedBacklightMaxLevel", uint32_t(maxLevel), 32);
        IOSimpleLockLock(stateLock);
        const ProledPwmState snap = pwm;
        IOSimpleLockUnlock(stateLock);
        publishStateLocked(snap, snap.enabled ? led_level_for_duty(snap.duty_q16, maxLevel) : 0u);
        registerService();
        IOLog("ProledBacklightCompat: bklb-backlight@0 registered (class=%s, hz=%u, follow_screen=%u)\n",
              pwmClass ? "AppleARMPWMDevice" : "ProledBacklightCompat",
              PROLED_K114C_DEFAULT_HZ, unsigned(followScreen));
    }

    void tick() {
        if (!published) {
            if (!pwmClass) {
                const OSSymbol *name = OSSymbol::withCString("AppleARMPWMDevice");
                pwmClass = name ? OSMetaClass::getMetaClassWithName(name) : nullptr;
                OSSafeReleaseNULL(name);
                if (!pwmClass && nowMs() < classDeadlineMs) {
                    timer->setTimeoutMS(100);
                    return;
                }
                if (pwmClass) IOLog("ProledBacklightCompat: native AppleARMPWMDevice class ready\n");
                else IOLog("ProledBacklightCompat: AppleARMPWMDevice unavailable; registering fallback\n");
            }
            publishService();
        }
        if (!board || !board->init || !board->set_level) return;
        if (!hwReady) {
            if (initAttempts >= 3u) return;
            initAttempts++;
            LedBacklightStatus st = {};
            if (!board->init(initAttempts, &st)) {
                if (initAttempts < 3u) timer->setTimeoutMS(2000);
                return;
            }
            hwReady = true;
            appliedLevel = -1;
            const char *chip = (board->info && board->info->chip_name) ? board->info->chip_name : "board";
            const char *bus = (board->info && board->info->bus_label) ? board->info->bus_label : "local";
            const uint32_t leds = board->info ? board->info->active_leds : 0u;
            IOLog("ProledBacklightCompat: board ready chip=%s id=%#x (%s) leds=%u max=%u slp=%#x gcc=%#x aux=%#x\n",
                  chip, st.chip_id, bus, leds, unsigned(maxLevel), st.sleep_reg, st.global_reg, st.aux_reg);
        }
        IOSimpleLockLock(stateLock);
        const ProledPwmState snap = pwm;
        IOSimpleLockUnlock(stateLock);
        const uint8_t wantLevel = snap.enabled ? led_level_for_duty(snap.duty_q16, maxLevel) : 0u;
        if (appliedLevel != int32_t(wantLevel)) {
            const uint64_t now = nowMs();
            if (lastUpdateMs && now >= lastUpdateMs && (now - lastUpdateMs) < 30ull) {
                IOSimpleLockLock(stateLock);
                throttlePending = true;
                IOSimpleLockUnlock(stateLock);
                timer->setTimeoutMS(uint32_t(30ull - (now - lastUpdateMs)));
                return;
            }
            IOSimpleLockLock(stateLock);
            throttlePending = false;
            IOSimpleLockUnlock(stateLock);
            lastUpdateMs = now;
            LedBacklightStatus st = {};
            if (!board->set_level(wantLevel, &st)) {
                IOLog("ProledBacklightCompat: board update level=%u failed err=%u irq=%#x\n",
                      unsigned(wantLevel), st.error_code, st.error_status);
                return;
            }
            appliedLevel = int32_t(wantLevel);
            __atomic_store_n(&hwUpdates, st.updates, __ATOMIC_RELEASE);
            publishStateLocked(snap, wantLevel);
            const int32_t diff = lastLoggedLevel < 0 ? 255 :
                (int32_t(wantLevel) > lastLoggedLevel ? int32_t(wantLevel) - lastLoggedLevel : lastLoggedLevel - int32_t(wantLevel));
            const uint32_t upd = __atomic_load_n(&hwUpdates, __ATOMIC_RELAXED);
            if (upd <= 12u || (upd <= 64u && (diff >= 8 || wantLevel == 0u || wantLevel == maxLevel))) {
                lastLoggedLevel = int32_t(wantLevel);
                IOLog("ProledBacklightCompat: applied #%u level=%u/%u duty=%u%% en=%u mode=%s slp=%#x gcc=%#x aux=%#x pin=%#x/%#x\n",
                      upd, unsigned(wantLevel), unsigned(maxLevel), led_percent_from_duty_q16(snap.duty_q16),
                      unsigned(snap.enabled), snap.direct_mode ? "direct" : "follow-screen",
                      st.sleep_reg, st.global_reg, st.aux_reg, st.enable_pin_cfg, st.enable_pin_io);
            }
            IOSimpleLockLock(stateLock);
            const uint8_t latestLevel = pwm.enabled ? led_level_for_duty(pwm.duty_q16, maxLevel) : 0u;
            IOSimpleLockUnlock(stateLock);
            if (latestLevel != wantLevel) {
                IOSimpleLockLock(stateLock);
                throttlePending = true;
                IOSimpleLockUnlock(stateLock);
                timer->setTimeoutMS(30);
            }
        }
    }

    static void timerAction(OSObject *owner, IOTimerEventSource *) {
        static_cast<ProledBacklightCompat *>(owner)->tick();
    }

    void applyUpdate(const ProledPwmUpdate &u, bool syncPublish = false) {
        IOSimpleLockLock(stateLock);
        proled_pwm_apply_update(&pwm, &u);
        const ProledPwmState snap = pwm;
        const bool defer = throttlePending;
        IOSimpleLockUnlock(stateLock);
        if (syncPublish) {
            publishStateLocked(snap, snap.enabled ? led_level_for_duty(snap.duty_q16, maxLevel) : 0u);
        }
        if (timer && !defer) timer->setTimeoutMS(1);
    }

public:
    bool prepare(const LedBacklightBoardOps *ops, uint32_t initialLevel = 2048u, uint32_t maxInitial = 4095u) {
        board = ops;
        const uint8_t defMax = (board && board->info && board->info->default_max_level)
                                   ? board->info->default_max_level : 128u;
        unsigned follow = 1u, maxArg = defMax;
        PE_parse_boot_argn("pong_glyph_follow_screen", &follow, sizeof(follow));
        PE_parse_boot_argn("pong_glyph_max_fade", &maxArg, sizeof(maxArg));
        followScreen = follow != 0u;
        if (maxArg < 1u) maxArg = 1u;
        if (maxArg > 255u) maxArg = 255u;
        maxLevel = uint8_t(maxArg);
        proled_pwm_state_init(&pwm);
        stateLock = IOSimpleLockAlloc();
        loop = IOWorkLoop::workLoop();
        timer = IOTimerEventSource::timerEventSource(this, &ProledBacklightCompat::timerAction);
        if (!stateLock || !loop || !timer || loop->addEventSource(timer) != kIOReturnSuccess)
            return false;
        if (followScreen && initialLevel > 0u && maxInitial > 0u) {
            ProledPwmUpdate initU = {};
            initU.has_enabled = true;
            initU.enabled = true;
            initU.has_duty = true;
            initU.duty_q16 = led_duty_q16_from_level(initialLevel, maxInitial);
            proled_pwm_apply_update(&pwm, &initU);
        }
        classDeadlineMs = nowMs() + 30000ull;
        timer->setTimeoutMS(500);
        return true;
    }

    bool handleOpen(IOService *forClient, IOOptionBits options, void *arg) override {
        const uint32_t n = __atomic_add_fetch(&openCalls, 1u, __ATOMIC_RELAXED);
        if (n <= 16u) {
            IOLog("ProledBacklightCompat: open #%u client=%s opts=%#x\n",
                  n, forClient ? forClient->getName() : "null", unsigned(options));
        }
        return IOService::handleOpen(forClient, options, arg);
    }

    IOReturn newUserClient(task_t owningTask, void *securityID, UInt32 type,
                           OSDictionary *properties, IOUserClient **handler) override {
        const uint32_t n = __atomic_add_fetch(&ucCalls, 1u, __ATOMIC_RELAXED);
        if (n <= 16u) {
            IOLog("ProledBacklightCompat: newUserClient #%u type=%u\n", n, unsigned(type));
        }
        return IOService::newUserClient(owningTask, securityID, type, properties, handler);
    }

    IOReturn setProperties(OSObject *properties) override {
        OSDictionary *dict = OSDynamicCast(OSDictionary, properties);
        if (!dict) return kIOReturnBadArgument;
        ProledPwmUpdate u = {};
        u.from_direct = true;
        uint64_t val = 0;
        bool hasHigh = false, hasLow = false, hasOneShot = false;
        if (numberValue(dict->getObject("set-enabled"), val) ||
            numberValue(dict->getObject("enabled"), val)) {
            u.has_enabled = true;
            u.enabled = val != 0u;
        }
        if (numberValue(dict->getObject("set-high-ns"), val) ||
            numberValue(dict->getObject("high-period"), val)) {
            hasHigh = true;
            u.high_ns = val;
        }
        if (numberValue(dict->getObject("set-low-ns"), val) ||
            numberValue(dict->getObject("low-period"), val)) {
            hasLow = true;
            u.low_ns = val;
        }
        u.has_periods = hasHigh || hasLow;
        if (numberValue(dict->getObject("set-hz"), val) ||
            numberValue(dict->getObject("pwm-frequency"), val) ||
            numberValue(dict->getObject("frequency"), val)) {
            u.has_freq = true;
            u.hz = val;
        }
        if (readDutyOrPercent(dict, "set-duty-cycle", "duty-cycle", u.duty_q16) ||
            readDutyOrPercent(dict, "set-amplitude", "amplitude", u.duty_q16) ||
            readDutyOrPercent(dict, "intensity", nullptr, u.duty_q16)) {
            u.has_duty = true;
        }
        if (numberValue(dict->getObject("set-one-shot"), val)) {
            hasOneShot = true;
        }
        const uint32_t n = __atomic_add_fetch(&propCalls, 1u, __ATOMIC_RELAXED);
        if (!u.has_enabled && !u.has_periods && !u.has_duty && !u.has_freq) {
            if (n <= 16u) {
                OSCollectionIterator *it = OSCollectionIterator::withCollection(dict);
                if (it) {
                    while (const OSSymbol *k = OSDynamicCast(OSSymbol, it->getNextObject())) {
                        OSObject *v = dict->getObject(k);
                        uint64_t num = 0;
                        const bool isNum = numberValue(v, num);
                        IOLog("ProledBacklightCompat: unhandled setProperties #%u key=%s type=%s val=%#llx(%d)\n",
                              n, k->getCStringNoCopy(),
                              v ? v->getMetaClass()->getClassName() : "null",
                              static_cast<unsigned long long>(num), int(isNum));
                    }
                    it->release();
                }
            }
            return hasOneShot ? kIOReturnSuccess : kIOReturnSuccess;
        }
        if (hasHigh != hasLow) {
            IOSimpleLockLock(stateLock);
            if (!hasHigh) u.high_ns = pwm.high_ns;
            if (!hasLow) u.low_ns = pwm.low_ns;
            IOSimpleLockUnlock(stateLock);
        }
        if (n <= 16u) {
            IOLog("ProledBacklightCompat: setProperties #%u en=%d(%u) high=%llu low=%llu duty=%u%% hz=%llu\n",
                  n, int(u.has_enabled), unsigned(u.enabled),
                  static_cast<unsigned long long>(u.high_ns),
                  static_cast<unsigned long long>(u.low_ns),
                  u.has_duty ? led_percent_from_duty_q16(u.duty_q16) : 0u,
                  static_cast<unsigned long long>(u.hz));
        }
        applyUpdate(u, true);
        return kIOReturnSuccess;
    }

    IOReturn callPlatformFunction(const OSSymbol *functionName, bool waitForFunction,
                                  void *p1, void *p2, void *p3, void *p4) override {
        if (functionName) {
            const char *name = functionName->getCStringNoCopy();
            const uintptr_t a1 = reinterpret_cast<uintptr_t>(p1);
            const bool scalar = a1 < 0x100000000ull;
            if (name && scalar) {
                ProledPwmUpdate u = {};
                u.from_direct = true;
                bool handled = false;
                if (!strcmp(name, "set-enabled")) {
                    u.has_enabled = true;
                    u.enabled = a1 != 0u;
                    handled = true;
                } else if (!strcmp(name, "set-duty-cycle") || !strcmp(name, "set-amplitude")) {
                    u.has_duty = true;
                    u.duty_q16 = led_duty_q16_from_percent(uint64_t(a1));
                    handled = true;
                } else if (!strcmp(name, "set-hz")) {
                    u.has_freq = true;
                    u.hz = uint64_t(a1);
                    handled = true;
                } else if (!strcmp(name, "set-high-ns")) {
                    IOSimpleLockLock(stateLock);
                    const uint64_t low = pwm.low_ns;
                    IOSimpleLockUnlock(stateLock);
                    u.has_periods = true;
                    u.high_ns = uint64_t(a1);
                    u.low_ns = low;
                    handled = true;
                } else if (!strcmp(name, "set-low-ns")) {
                    IOSimpleLockLock(stateLock);
                    const uint64_t high = pwm.high_ns;
                    IOSimpleLockUnlock(stateLock);
                    u.has_periods = true;
                    u.high_ns = high;
                    u.low_ns = uint64_t(a1);
                    handled = true;
                }
                if (handled) {
                    const uint32_t n = __atomic_add_fetch(&pfCalls, 1u, __ATOMIC_RELAXED);
                    if (n <= 16u) {
                        IOLog("ProledBacklightCompat: callPlatformFunction #%u %s(%llu)\n",
                              n, name, static_cast<unsigned long long>(a1));
                    }
                    applyUpdate(u);
                    return kIOReturnSuccess;
                }
            }
            const uint32_t n = __atomic_add_fetch(&pfCalls, 1u, __ATOMIC_RELAXED);
            if (n <= 16u) {
                IOLog("ProledBacklightCompat: unhandled callPlatformFunction #%u %s p1=%p p2=%p\n",
                      n, name ? name : "null", p1, p2);
            }
        }
        return IOService::callPlatformFunction(functionName, waitForFunction, p1, p2, p3, p4);
    }

    void onScreenLevel(uint32_t level, uint32_t maxInitial, bool dark) {
        if (!followScreen) return;
        IOSimpleLockLock(stateLock);
        const bool isDirect = pwm.direct_mode;
        IOSimpleLockUnlock(stateLock);
        if (isDirect) return;
        ProledPwmUpdate u = {};
        u.has_enabled = true;
        u.enabled = !dark && level > 0u;
        u.has_duty = true;
        u.duty_q16 = u.enabled ? led_duty_q16_from_level(level, maxInitial) : 0u;
        applyUpdate(u);
    }

    void free() override {
        if (__atomic_load_n(&gPublishedProled, __ATOMIC_ACQUIRE) == this)
            __atomic_store_n(&gPublishedProled, static_cast<ProledBacklightCompat *>(nullptr), __ATOMIC_RELEASE);
        if (timer) {
            timer->cancelTimeout();
            if (loop) loop->removeEventSource(timer);
        }
        OSSafeReleaseNULL(timer);
        OSSafeReleaseNULL(loop);
        if (board && board->close) board->close();
        if (stateLock) IOSimpleLockFree(stateLock);
        IOService::free();
    }
};

ProledBacklightCompat::MetaClass ProledBacklightCompat::gMetaClass;
const OSMetaClass *const ProledBacklightCompat::metaClass = &ProledBacklightCompat::gMetaClass;
const OSMetaClass *const ProledBacklightCompat::superClass = &IOService::gMetaClass;
ProledBacklightCompat::ProledBacklightCompat(const OSMetaClass *meta) : IOService(meta) {}
ProledBacklightCompat::~ProledBacklightCompat() {}
const OSMetaClass *ProledBacklightCompat::getMetaClass() const {
    return __atomic_load_n(&gPublishedProled, __ATOMIC_ACQUIRE) == this ? gApplePwmDeviceClass : &gMetaClass;
}
OSMetaClassConstructorInit(ProledBacklightCompat, IOService, )
OSDefineDefaultStructors(ProledBacklightCompat, IOService)

extern "C" void pong_proled_glyph_start(IOService *display) {
    static ProledBacklightCompat *service = nullptr;
    static bool registered = false;
    unsigned enabled = 1u;
    PE_parse_boot_argn("pong_glyph", &enabled, sizeof(enabled));
    if (!enabled || service) return;
    const LedBacklightBoardOps *ops = pong_aw20036_board_ops ? pong_aw20036_board_ops() : nullptr;
    if (!ops) {
        IOLog("ProledBacklightCompat: no board backend linked; skipping\n");
        return;
    }
    if (!registered) {
        void *handle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
        if (!handle) { IOLog("ProledBacklightCompat: class registration unavailable\n"); return; }
        ProledBacklightCompatStaticInit();
        if (OSMetaClass::postModLoad(handle)) { IOLog("ProledBacklightCompat: class registration failed\n"); return; }
        registered = true;
    }
    ProledBacklightCompat *obj = OSTypeAlloc(ProledBacklightCompat);
    if (!obj) return;
    IOService *platform = IOService::getPlatform();
    if (!platform) platform = display;

    // Build /arm-io/pwm1@5044000/bklb-backlight@0 matching DeviceTree.k114cap.im4p
    // without setting compatible="fpwm,s5l8920x" so AppleS5L8920XFPWM never binds.
    IOService *parent = platform;
    bool createdPwm1 = false;
    IORegistryEntry *armIo = gIODTPlane ? IORegistryEntry::fromPath("/arm-io", gIODTPlane) : nullptr;
    IORegistryEntry *dtPwm1 = gIODTPlane ? IORegistryEntry::fromPath("/arm-io/pwm1", gIODTPlane) : nullptr;
    if (armIo && !dtPwm1) {
        IOService *pwm1 = OSTypeAlloc(IOService);
        if (pwm1 && pwm1->init()) {
            pwm1->setName("pwm1");
            pwm1->setLocation("5044000");
            static const char kPwmType[] = "pwm";
            setDataBytes(pwm1, "device_type", kPwmType, sizeof(kPwmType));
            setDataBytes(pwm1, "reg", kProledK114cPwm1Reg, sizeof(kProledK114cPwm1Reg));
            if (pwm1->attach(platform)) {
                if (pwm1->attachToParent(armIo, gIODTPlane)) {
                    dtPwm1 = pwm1;
                    dtPwm1->retain();
                    parent = pwm1;
                    createdPwm1 = true;
                } else {
                    pwm1->detach(platform);
                }
            }
            pwm1->release();
        }
    } else if (dtPwm1) {
        if (IOService *svc = OSDynamicCast(IOService, dtPwm1)) parent = svc;
    }

    if (!obj->init()) {
        if (createdPwm1) {
            if (armIo) dtPwm1->detachFromParent(armIo, gIODTPlane);
            static_cast<IOService *>(dtPwm1)->detach(platform);
        }
        OSSafeReleaseNULL(dtPwm1);
        OSSafeReleaseNULL(armIo);
        obj->release();
        return;
    }
    obj->setName("bklb-backlight");
    obj->setLocation("0");
    applyK114cNodeProperties(obj);
    if (!obj->attach(parent) || !obj->prepare(ops)) {
        IOLog("ProledBacklightCompat: service setup failed; normal boot retained\n");
        if (obj->getProvider()) obj->detach(parent);
        if (createdPwm1) {
            if (armIo) dtPwm1->detachFromParent(armIo, gIODTPlane);
            static_cast<IOService *>(dtPwm1)->detach(platform);
        }
        OSSafeReleaseNULL(dtPwm1);
        OSSafeReleaseNULL(armIo);
        obj->release();
        return;
    }
    bool dtAttached = false;
    if (dtPwm1) {
        dtAttached = obj->attachToParent(dtPwm1, gIODTPlane);
    }
    OSSafeReleaseNULL(dtPwm1);
    OSSafeReleaseNULL(armIo);
    IOLog("ProledBacklightCompat: DT /arm-io/pwm1@5044000/bklb-backlight@0 attached=%u (pwm1_parent=%u)\n",
          unsigned(dtAttached), unsigned(createdPwm1));
    service = obj;
}

extern "C" void pong_proled_glyph_screen_level(uint32_t level, uint32_t max_level, bool dark) {
    if (ProledBacklightCompat *service = __atomic_load_n(&gPublishedProled, __ATOMIC_ACQUIRE)) {
        service->onScreenLevel(level, max_level, dark);
    }
}
