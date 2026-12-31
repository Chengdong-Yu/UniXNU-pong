// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pong host glue: initializes PianoAne and publishes the upstream ANEDriver, H11ANEIn,
// and PianoAneControl services on IOResources once com.apple.iokit.IOSurface is live.
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <kern/thread.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSMetaClass.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>

extern "C" kern_return_t piano_ane_start(kmod_info_t *, void *);

namespace {
bool gStarted = false;

bool startPersonality(IOService *resources, const char *className, const char *ucClass, bool forwardsWhenReady) {
    OSSharedPtr<const OSSymbol> sym(OSSymbol::withCStringNoCopy(className), OSNoRetain);
    const OSMetaClass *meta = sym ? OSMetaClass::getMetaClassWithName(sym.get()) : nullptr;
    if (!meta) {
        IOLog("PianoAne: metaclass %s unavailable\n", className);
        return false;
    }
    OSSharedPtr<IOService> svc(OSDynamicCast(IOService, meta->alloc()), OSNoRetain);
    if (!svc || !svc->init()) {
        IOLog("PianoAne: %s init failed\n", className);
        return false;
    }
    svc->setName(className);
    svc->setProperty("IOMatchCategory", className);
    svc->setProperty("IOUserClientClass", ucClass);
    svc->setProperty("CFBundleIdentifier", "com.unixnu.driver.PianoAne");
    if (forwardsWhenReady) svc->setProperty("ForwardsWhenReady", kOSBooleanTrue);
    if (!svc->attach(resources)) {
        IOLog("PianoAne: %s attach failed\n", className);
        return false;
    }
    if (!svc->start(resources)) {
        svc->detach(resources);
        IOLog("PianoAne: %s start failed\n", className);
        return false;
    }
    svc.detach();
    IOLog("PianoAne: published %s (uc=%s)\n", className, ucClass);
    return true;
}

void aneWorker(void *, wait_result_t) {
    if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOSurface") != kOSReturnSuccess) {
        IOLog("PianoAne: com.apple.iokit.IOSurface load failed\n");
        thread_terminate(current_thread());
        return;
    }
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching("IOSurfaceRoot"), OSNoRetain);
    OSSharedPtr<IOService> surface(match ? IOService::waitForMatchingService(match.get(), 15000000000ULL) : nullptr,
                                   OSNoRetain);
    if (!surface) {
        IOLog("PianoAne: IOSurfaceRoot unavailable\n");
        thread_terminate(current_thread());
        return;
    }
    IOService *resources = IOService::getResourceService();
    if (!resources) {
        IOLog("PianoAne: IOResources unavailable\n");
        thread_terminate(current_thread());
        return;
    }
    piano_ane_start(nullptr, nullptr);
    (void)startPersonality(resources, "ANEDriver", "H11ANEInUserClient", false);
    (void)startPersonality(resources, "H11ANEIn", "H11ANEInUserClient", false);
    (void)startPersonality(resources, "PianoAneControl", "PianoAneControlUserClient", true);
    thread_terminate(current_thread());
}
} // namespace

extern "C" void pong_macos_ane_start(void) {
    if (__atomic_exchange_n(&gStarted, true, __ATOMIC_ACQ_REL)) return;
    uint32_t en = 1;
    PE_parse_boot_argn("pong_ane", &en, sizeof en);
    if (en != 1) {
        IOLog("PianoAne: disabled by boot-arg (pong_ane=%u)\n", en);
        return;
    }
    thread_t t = nullptr;
    if (kernel_thread_start(aneWorker, nullptr, &t) == KERN_SUCCESS) thread_deallocate(t);
}
