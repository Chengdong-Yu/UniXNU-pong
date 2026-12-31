// SPDX-License-Identifier: BSD-2-Clause-Patent
// Native macOS IOHIDEventService for the SM8550 ADSP QSH Ambient Light Sensor.
// Publishes a built-in AppleVendor ALS service (UsagePage 0xFF00 / Usage 0x04, Built-In = true,
// kUSBContainerID matching the built-in display) so CoreBrightness exposes the native
// System Settings "Automatically adjust brightness" switch and consumes live hardware lux events.
#include <IOKit/hid/IOHIDEventService.h>
#include <IOKit/hid/IOHIDEvent.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <kern/clock.h>
#include <mach/mach_time.h>
#include <string.h>
#include "ShengAlsHidCore.h"

// [0] stage (0=off, 1=started, <0=err), [1] reports_in, [2] events_dispatched, [3] copy_events,
// [4] report_interval_sets, [5] last_lux, [6] report_interval_us, [7] color_events_dispatched
extern "C" {
volatile int32_t native_als_hid_stats[8];
}

class ShengAlsHidService;
static ShengAlsHidService *volatile gAlsHidService = nullptr;

class ShengAlsHidService : public IOHIDEventService {
    OSDeclareDefaultStructors(ShengAlsHidService)

    IOWorkLoop *workLoop = nullptr;
    IOTimerEventSource *dispatchTimer = nullptr;
    IOLock *stateLock = nullptr;
    OSString *transportStr = nullptr;
    OSString *manufacturerStr = nullptr;
    OSString *productStr = nullptr;

    ShengAlsHidFilter filter{};
    uint32_t pendingMlux = 0u;
    uint32_t lastMlux = 0u;
    uint32_t lastLux = 0u;
    int32_t lastRMilli = 0;
    int32_t lastGMilli = 0;
    int32_t lastBMilli = 0;
    bool pendingValid = false;
    bool hasSample = false;
    bool hasRgb = false;

    IOHIDEvent *makeAlsEvent(uint32_t mlux, uint32_t lux, bool rgbValid,
                             int32_t rMilli, int32_t gMilli, int32_t bMilli,
                             ShengAlsColorSample *colorOut) {
        if (colorOut) colorOut->valid = 0u;
        const uint32_t ch0 = (rgbValid && rMilli > 0) ? uint32_t(rMilli / 1000) : 0u;
        const uint32_t ch1 = (rgbValid && gMilli > 0) ? uint32_t(gMilli / 1000) : 0u;
        const uint32_t ch2 = (rgbValid && bMilli > 0) ? uint32_t(bMilli / 1000) : 0u;
        IOHIDEvent *ev = IOHIDEvent::ambientLightSensorEvent(
            mach_absolute_time(), lux, ch0, ch1, ch2, 0u, 0u);
        if (!ev || !rgbValid) return ev;

        ShengAlsColorSample cs{};
        if (!sheng_als_rgb_to_xyz_cct(mlux, rMilli, gMilli, bMilli, &cs)) return ev;

        // Verified on macOS 27.3 (26C5035r) IOHIDFamily: ambientLightSensorEvent allocates
        // an 80-byte IOHIDAmbientLightSensorEventData at event->_data (offset +16):
        //   +0 size (u32>=80), +4 type (12), +37 colorSpace (u8),
        //   +40 X (f64), +48 Y (f64), +56 Z (f64), +64 CCT (f64), +72 illuminance (f64).
        // Populate raw IEEE-754 bits with zero kernel FP instructions.
        uint8_t *data = reinterpret_cast<uint8_t **>(ev)[2];
        if (data) {
            uint32_t sz = 0u, ty = 0u;
            memcpy(&sz, data + 0u, 4u);
            memcpy(&ty, data + 4u, 4u);
            if (sz >= 80u && ty == kIOHIDEventTypeAmbientLightSensor) {
                const uint8_t colorSpace = SHENG_ALS_COLOR_SPACE_XYZ;
                const uint64_t xBits = sheng_als_f64_bits_from_ratio(cs.x_mlux, 1000ull);
                const uint64_t yBits = sheng_als_f64_bits_from_ratio(cs.y_mlux, 1000ull);
                const uint64_t zBits = sheng_als_f64_bits_from_ratio(cs.z_mlux, 1000ull);
                const uint64_t cctBits = sheng_als_f64_bits_from_ratio(cs.cct_k, 1ull);
                memcpy(data + 37u, &colorSpace, 1u);
                memcpy(data + 40u, &xBits, 8u);
                memcpy(data + 48u, &yBits, 8u);
                memcpy(data + 56u, &zBits, 8u);
                memcpy(data + 64u, &cctBits, 8u);
                memcpy(data + 72u, &yBits, 8u);
                if (colorOut) *colorOut = cs;
            }
        }
        return ev;
    }

    static uint64_t nowMs() {
        uint64_t ns = 0;
        absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
        return ns / NSEC_PER_MSEC;
    }

    void publishContainerID() {
        uint64_t seed = 0;
        if (IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane)) {
            OSData *id = OSDynamicCast(OSData, chosen->getProperty("unique-chip-id"));
            if (id && id->getLength() >= sizeof(seed)) {
                memcpy(&seed, id->getBytesNoCopy(), sizeof(seed));
            }
            chosen->release();
        }
        char uuid[37];
        sheng_als_format_container_uuid(seed, uuid);
        setProperty("kUSBContainerID", uuid);
    }

    static void dispatchTimerFired(OSObject *owner, IOTimerEventSource *) {
        ShengAlsHidService *self = OSDynamicCast(ShengAlsHidService, owner);
        if (self) self->flushPending();
    }

    void flushPending() {
        if (!stateLock) return;
        uint32_t mlux = 0u;
        bool valid = false;
        IOLockLock(stateLock);
        if (pendingValid) {
            mlux = pendingMlux;
            pendingValid = false;
            valid = true;
        }
        IOLockUnlock(stateLock);
        if (!valid) return;

        const uint32_t lux = sheng_als_mlux_to_lux(mlux);
        const uint64_t ms = nowMs();
        bool emit = false;
        bool rgbValid = false;
        int32_t rMilli = 0, gMilli = 0, bMilli = 0;
        IOLockLock(stateLock);
        lastMlux = mlux;
        lastLux = lux;
        hasSample = true;
        rgbValid = hasRgb;
        rMilli = lastRMilli;
        gMilli = lastGMilli;
        bMilli = lastBMilli;
        emit = sheng_als_hid_filter_accept(&filter, lux, ms) != 0;
        IOLockUnlock(stateLock);

        native_als_hid_stats[5] = static_cast<int32_t>(lux);
        if (!emit) return;

        setProperty("CurrentLux", static_cast<unsigned long long>(lux), 32);
        ShengAlsColorSample cs{};
        IOHIDEvent *event = makeAlsEvent(mlux, lux, rgbValid, rMilli, gMilli, bMilli, &cs);
        if (event) {
            if (cs.valid) {
                setProperty("CurrentCCT", static_cast<unsigned long long>(cs.cct_k), 32);
                char xyBuf[32];
                const uint32_t xTenK = (cs.x_q16 * 10000u + 32768u) >> 16;
                const uint32_t yTenK = (cs.y_q16 * 10000u + 32768u) >> 16;
                snprintf(xyBuf, sizeof(xyBuf), "0.%04u,0.%04u", xTenK, yTenK);
                setProperty("CurrentChromaticity", xyBuf);
                native_als_hid_stats[7] = native_als_hid_stats[7] + 1;
            }
            dispatchEvent(event, 0u);
            event->release();
            native_als_hid_stats[2] = native_als_hid_stats[2] + 1;
        }
    }

public:
    IOWorkLoop *getWorkLoop() const override {
        return workLoop;
    }

    bool handleStart(IOService *provider) override {
        if (!IOHIDEventService::handleStart(provider)) return false;

        stateLock = IOLockAlloc();
        workLoop = IOWorkLoop::workLoop();
        if (!stateLock || !workLoop) return false;

        dispatchTimer = IOTimerEventSource::timerEventSource(this, &ShengAlsHidService::dispatchTimerFired);
        if (!dispatchTimer || workLoop->addEventSource(dispatchTimer) != kIOReturnSuccess) {
            OSSafeReleaseNULL(dispatchTimer);
            return false;
        }

        transportStr = OSString::withCString("SLPI");
        manufacturerStr = OSString::withCString("Nothing");
        productStr = OSString::withCString("als");
        if (!transportStr || !manufacturerStr || !productStr) return false;

        sheng_als_hid_filter_init(&filter, SHENG_ALS_HID_DEFAULT_INTERVAL_US);

        setProperty("Built-In", true);
        setProperty("HIDServiceSupport", true);
        setProperty("Orientation", 1ULL, 32);
        setProperty("Placement", 1ULL, 32);
        setProperty("ALSSensorType", 0ULL, 32);
        setProperty("ColorSupport", true);
        setProperty("crgb", 1ULL, 32);
        publishContainerID();

        native_als_hid_stats[6] = static_cast<int32_t>(filter.report_interval_us);
        __atomic_store_n(&gAlsHidService, this, __ATOMIC_RELEASE);
        native_als_hid_stats[0] = 1;
        return true;
    }

    void handleStop(IOService *provider) override {
        ShengAlsHidService *expected = this;
        (void)__atomic_compare_exchange_n(&gAlsHidService, &expected, nullptr, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
        native_als_hid_stats[0] = 0;
        if (dispatchTimer) {
            dispatchTimer->cancelTimeout();
            if (workLoop) workLoop->removeEventSource(dispatchTimer);
            OSSafeReleaseNULL(dispatchTimer);
        }
        IOHIDEventService::handleStop(provider);
    }

    void free() override {
        ShengAlsHidService *expected = this;
        (void)__atomic_compare_exchange_n(&gAlsHidService, &expected, nullptr, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
        if (dispatchTimer) {
            dispatchTimer->cancelTimeout();
            if (workLoop) workLoop->removeEventSource(dispatchTimer);
            OSSafeReleaseNULL(dispatchTimer);
        }
        OSSafeReleaseNULL(transportStr);
        OSSafeReleaseNULL(manufacturerStr);
        OSSafeReleaseNULL(productStr);
        OSSafeReleaseNULL(workLoop);
        if (stateLock) {
            IOLockFree(stateLock);
            stateLock = nullptr;
        }
        IOHIDEventService::free();
    }

    OSString *getTransport() override { return transportStr; }
    OSString *getManufacturer() override { return manufacturerStr; }
    OSString *getProduct() override { return productStr; }
    UInt32 getLocationID() override { return 5u; }
    UInt32 getVendorID() override { return 0u; }
    UInt32 getProductID() override { return 0u; }
    UInt32 getPrimaryUsagePage() override { return SHENG_ALS_HID_USAGE_PAGE_APPLE_VENDOR; }
    UInt32 getPrimaryUsage() override { return SHENG_ALS_HID_USAGE_ALS; }

    UInt32 getReportInterval() override {
        if (!stateLock) return SHENG_ALS_HID_DEFAULT_INTERVAL_US;
        IOLockLock(stateLock);
        const UInt32 interval = filter.report_interval_us;
        IOLockUnlock(stateLock);
        return interval;
    }

    IOReturn setSystemProperties(OSDictionary *properties) override {
        if (properties && stateLock) {
            if (OSNumber *ri = OSDynamicCast(OSNumber, properties->getObject("ReportInterval"))) {
                const uint32_t clamped = sheng_als_clamp_report_interval_us(ri->unsigned32BitValue());
                IOLockLock(stateLock);
                sheng_als_hid_filter_set_interval(&filter, clamped);
                IOLockUnlock(stateLock);
                setProperty("ReportInterval", static_cast<unsigned long long>(clamped), 32);
                native_als_hid_stats[4] = native_als_hid_stats[4] + 1;
                native_als_hid_stats[6] = static_cast<int32_t>(clamped);
            }
        }
        return IOHIDEventService::setSystemProperties(properties);
    }

    IOHIDEvent *copyEvent(IOHIDEventType type, IOHIDEvent *, IOOptionBits) override {
        if (type != kIOHIDEventTypeAmbientLightSensor || !stateLock) return nullptr;
        IOLockLock(stateLock);
        const bool ok = hasSample;
        const uint32_t mlux = lastMlux;
        const uint32_t lux = lastLux;
        const bool rgbValid = hasRgb;
        const int32_t rMilli = lastRMilli;
        const int32_t gMilli = lastGMilli;
        const int32_t bMilli = lastBMilli;
        IOLockUnlock(stateLock);
        if (!ok) return nullptr;
        native_als_hid_stats[3] = native_als_hid_stats[3] + 1;
        return makeAlsEvent(mlux, lux, rgbValid, rMilli, gMilli, bMilli, nullptr);
    }

    IOHIDEvent *copyMatchingEvent(OSDictionary *matching) override {
        if (matching) {
            if (OSNumber *typeNum = OSDynamicCast(OSNumber, matching->getObject("EventType"))) {
                if (typeNum->unsigned32BitValue() != kIOHIDEventTypeAmbientLightSensor) return nullptr;
            }
        }
        return copyEvent(kIOHIDEventTypeAmbientLightSensor, nullptr, 0u);
    }

    void onLuxSample(uint32_t mlux) {
        if (!stateLock || !dispatchTimer) return;
        IOLockLock(stateLock);
        pendingMlux = mlux;
        pendingValid = true;
        IOLockUnlock(stateLock);
        native_als_hid_stats[1] = native_als_hid_stats[1] + 1;
        dispatchTimer->setTimeoutUS(1);
    }

    void onRgbSample(int32_t rMilli, int32_t gMilli, int32_t bMilli) {
        if (!stateLock) return;
        IOLockLock(stateLock);
        lastRMilli = rMilli;
        lastGMilli = gMilli;
        lastBMilli = bMilli;
        hasRgb = (rMilli > 0 || gMilli > 0 || bMilli > 0);
        IOLockUnlock(stateLock);
    }
};

OSDefineMetaClassAndStructors(ShengAlsHidService, IOHIDEventService)

extern "C" IOService *sheng_als_hid_allocate(void) {
    return new ShengAlsHidService;
}

extern "C" int sheng_als_hid_active(void) {
    return __atomic_load_n(&gAlsHidService, __ATOMIC_ACQUIRE) != nullptr ? 1 : 0;
}

extern "C" void sheng_als_hid_report_lux(uint32_t mlux) {
    ShengAlsHidService *svc = __atomic_load_n(&gAlsHidService, __ATOMIC_ACQUIRE);
    if (svc) svc->onLuxSample(mlux);
}

extern "C" void sheng_als_hid_report_rgb(int32_t r_milli, int32_t g_milli, int32_t b_milli) {
    ShengAlsHidService *svc = __atomic_load_n(&gAlsHidService, __ATOMIC_ACQUIRE);
    if (svc) svc->onRgbSample(r_milli, g_milli, b_milli);
}
