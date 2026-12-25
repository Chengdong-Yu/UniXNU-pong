// SPDX-License-Identifier: BSD-2-Clause-Patent
// Load the original family and register the owned subclass after BSD IOKit init.
#include "PongInput.h"
#include <IOKit/IOCatalogue.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSNumber.h>
#include <kern/thread.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>

extern kmod_info_t g_kernel_kmod_info;
extern "C" void pong_macos_buttons_start(void);
extern "C" void pong_macos_goodix_start(void);
extern "C" void pong_macos_hid_static_init(void) __asm__("__GLOBAL__sub_I_NativeHidInput.cpp");
extern "C" void sheng_als_hid_static_init(void) __asm__("__GLOBAL__sub_I_ShengAlsHidService.cpp");
extern "C" IOService *sheng_als_hid_allocate(void);
extern "C" IOService *native_hid_input_allocate(void);
extern "C" IOService *native_hid_touch_allocate(void);
extern "C" IOService *native_hid_serial_allocate(void);
extern "C" unsigned native_hid_parent_size(void);

static bool requested(const char *name,unsigned enabled=1)
{
    PE_parse_boot_argn(name, &enabled, sizeof(enabled));
    return enabled == 1;
}

static bool registerPongEventDriver()
{
    OSSharedPtr<const OSSymbol> name(OSSymbol::withCStringNoCopy("IOHIDEventDriver"), OSNoRetain);
    if (!name || !OSMetaClass::getMetaClassWithName(name.get())) return false;

    OSSharedPtr<OSDictionary> parent(IOService::serviceMatching("NativeHidInput"), OSNoRetain);
    OSSharedPtr<OSDictionary> personality(IOService::serviceMatching("IOHIDInterface"), OSNoRetain);
    OSSharedPtr<OSArray> personalities(OSArray::withCapacity(1), OSNoRetain);
    OSSharedPtr<const OSSymbol> bundle(OSSymbol::withCStringNoCopy("com.apple.iokit.IOHIDFamily"), OSNoRetain);
    OSSharedPtr<OSNumber> score(OSNumber::withNumber(4000, 32), OSNoRetain);
    return parent && personality && personalities && bundle && score &&
        personality->setObject(gIOParentMatchKey, parent.get()) &&
        personality->setObject("IOClass", name.get()) &&
        personality->setObject("CFBundleIdentifier", bundle.get()) &&
        personality->setObject("IOProbeScore", score.get()) &&
        personalities->setObject(personality.get()) &&
        gIOCatalogue->addDrivers(personalities.get());
}

static void startHid(void *, wait_result_t)
{
    if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOHIDFamily") != kOSReturnSuccess) {
        IOLog("Pong macOS HID: original family unavailable\n");
        return;
    }
    OSSharedPtr<const OSSymbol> name(OSSymbol::withCStringNoCopy("IOHIDDevice"), OSNoRetain);
    const OSMetaClass *parent = name ? OSMetaClass::getMetaClassWithName(name.get()) : nullptr;
    if (!parent || parent->getClassSize() != native_hid_parent_size()) {
        IOLog("Pong macOS HID: original parent layout differs\n");
        return;
    }
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching("IOHIDResource"), OSNoRetain);
    OSSharedPtr<IOService> resource(match ? IOService::waitForMatchingService(match.get(), 30000000000ULL) : nullptr,
                                    OSNoRetain);
    if (!resource) {
        IOLog("Pong macOS HID: IOHIDResource unavailable\n");
        return;
    }
    void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!registration) return;
    pong_macos_hid_static_init();
    if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess) return;
    if (!registerPongEventDriver()) {
        IOLog("Pong macOS HID: native IOHIDEventDriver matching failed\n");
        return;
    }

    const bool touch = requested("pong_touch"), buttons = requested("pong_buttons");
    if (requested("pong_usb_keyboard",0)) {
        OSSharedPtr<IOService> keyboard(native_hid_serial_allocate(), OSNoRetain);
        const bool attached = keyboard && keyboard->init() && keyboard->attach(resource.get());
        if (!attached || !keyboard->start(resource.get())) {
            if (attached) keyboard->detach(resource.get());
            IOLog("Pong macOS HID: CDC keyboard could not start\n");
        } else {
            IOLog("Pong macOS HID: CDC keyboard service started\n");
        }
    }
    if (requested("pong_slpi", 0)) {
        void *alsReg = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
        if (alsReg) {
            sheng_als_hid_static_init();
            if (OSMetaClass::postModLoad(alsReg) == kOSReturnSuccess) {
                OSSharedPtr<IOService> als(sheng_als_hid_allocate(), OSNoRetain);
                const bool attached = als && als->metaCast("IOHIDEventService") && als->init() && als->attach(resource.get());
                if (!attached || !als->start(resource.get())) {
                    if (attached) als->detach(resource.get());
                    IOLog("Pong macOS HID: ALS service could not start\n");
                } else {
                    IOLog("Pong macOS HID: built-in ALS service started\n");
                }
            }
        }
    }
    if (buttons) pong_macos_buttons_start();
    if (touch) pong_macos_goodix_start();
    struct Source { unsigned kind; const char *name; IOService *(*allocate)(void); bool pending; };
    Source sources[] = {
        {0, "Goodix digitizer", native_hid_touch_allocate, touch},
        {1, "PMIC power and volume keys", native_hid_input_allocate, buttons},
    };
    for (unsigned attempt = 0; attempt < 300; ++attempt) {
        bool waiting = false;
        for (auto &source : sources) {
            if (!source.pending) continue;
            if (!pong_input_is_ready(source.kind)) { waiting = true; continue; }
            source.pending = false;
            OSSharedPtr<IOService> device(source.allocate(), OSNoRetain);
            const bool attached = device && device->init() && device->attach(resource.get());
            if (!attached || !device->start(resource.get())) {
                if (attached) device->detach(resource.get());
                IOLog("Pong macOS HID: %s service could not start\n", source.name);
                continue;
            }
            IOLog("Pong macOS HID: %s service started\n", source.name);
        }
        if (!waiting) break;
        IOSleep(100);
    }
    for (auto &source : sources)
        if (source.pending) IOLog("Pong macOS HID: no verified %s source\n", source.name);
}

extern "C" void pong_macos_hid_start(void)
{
    if (!requested("pong_buttons") && !requested("pong_touch") && !requested("pong_usb_keyboard",0) && !requested("pong_slpi",0)) return;
    thread_t worker = nullptr;
    if (kernel_thread_start(startHid, nullptr, &worker) == KERN_SUCCESS) thread_deallocate(worker);
}
