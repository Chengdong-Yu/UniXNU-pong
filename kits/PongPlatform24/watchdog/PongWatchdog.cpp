// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <IOKit/IOService.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSSymbol.h>
#include <kern/thread.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>

extern kmod_info_t g_kernel_kmod_info;
#if defined(PONG_MACOS_STORAGE)
extern "C" void PongWatchdogStaticInit(void) __asm__("__GLOBAL__sub_I_PongWatchdog.cpp");
extern "C" void pong_boot_checkpoint(const char *) __attribute__((weak_import));
#else
extern "C" void PongWatchdogStaticInit(void);
#endif
extern "C" kern_return_t OSKextLoadKextWithIdentifier(const char *);

class PongWatchdog;

namespace {
PongWatchdog *gPublishedWatchdog = nullptr;
const OSMetaClass *gAppleWatchdogClass = nullptr;
bool gWatchdogBootComplete = false;

enum : uint32_t {
    kPongWatchdogDaemonCheckEnabled = 0,
    kPongWatchdogDaemonCheckin = 1,
    kPongWatchdogDaemonExpire = 2,
    kPongWatchdogDaemonDisableUserspaceMonitoring = 3,
    kPongWatchdogDaemonReenableUserspaceMonitoring = 4,
    kPongWatchdogDaemonCheckUserspaceDefanged = 5,
    kPongWatchdogDaemonCheckIOKitMonitoringEnabled = 9,
};
}

class PongWatchdog : public IOService {
    OSDeclareDefaultStructors(PongWatchdog)

    bool userspaceEnabled = false;
    bool allowEnable = false;
    uint32_t defangCount = 0;

public:
    bool start(IOService *provider) override;
    void free() override;
    IOReturn setProperties(OSObject *properties) override;
    IOReturn newUserClient(task_t owningTask, void *securityID, UInt32 type,
                           OSDictionary *properties, IOUserClient **handler) override;
    IOReturn newUserClient(task_t owningTask, void *securityID, UInt32 type,
                           IOUserClient **handler) override;

    bool isUserspaceEnabled() const {
        return __atomic_load_n(&userspaceEnabled, __ATOMIC_ACQUIRE);
    }
    void setUserspaceEnabled(bool enabled) {
        __atomic_store_n(&userspaceEnabled, enabled, __ATOMIC_RELEASE);
    }
    bool canEnableUserspace() const { return allowEnable; }
    uint32_t getDefangCount() const {
        return __atomic_load_n(&defangCount, __ATOMIC_ACQUIRE);
    }
};

class PongWatchdogUserClient : public IOUserClient {
    OSDeclareDefaultStructors(PongWatchdogUserClient)

    PongWatchdog *owner = nullptr;

public:
    bool start(IOService *provider) override;
    IOReturn clientClose() override;
    IOReturn clientDied() override;
    void free() override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                            IOExternalMethodDispatch *dispatch, OSObject *target,
                            void *reference) override;
};

PongWatchdog::MetaClass PongWatchdog::gMetaClass;
const OSMetaClass *const PongWatchdog::metaClass = &PongWatchdog::gMetaClass;
const OSMetaClass *const PongWatchdog::superClass = &IOService::gMetaClass;
PongWatchdog::PongWatchdog(const OSMetaClass *meta) : IOService(meta) {}
PongWatchdog::~PongWatchdog() {}
const OSMetaClass *PongWatchdog::getMetaClass() const {
    return __atomic_load_n(&gPublishedWatchdog, __ATOMIC_ACQUIRE) == this
        ? gAppleWatchdogClass
        : &gMetaClass;
}
OSMetaClassConstructorInit(PongWatchdog, IOService, )
OSDefineDefaultStructors(PongWatchdog, IOService)

OSDefineMetaClassAndStructors(PongWatchdogUserClient, IOUserClient)

bool PongWatchdog::start(IOService *provider) {
    if (!IOService::start(provider)) return false;

    int64_t wdtArg = 0;
    const bool hasWdtArg = PE_parse_boot_argn("wdt", &wdtArg, sizeof(wdtArg));
#if defined(PONG_MACOS_STORAGE)
    if (!hasWdtArg || wdtArg != -1) return false;
#else
    unsigned explicitEnable = 0;
    PE_parse_boot_argn("pong_watchdog_enable", &explicitEnable, sizeof(explicitEnable));

    if (hasWdtArg && wdtArg == -1) {
        allowEnable = false;
        userspaceEnabled = false;
    } else if (hasWdtArg && wdtArg != 0 && explicitEnable == 1) {
        allowEnable = true;
        userspaceEnabled = true;
    } else {
        allowEnable = (explicitEnable == 1);
        userspaceEnabled = false;
    }
#endif

    setName("IOWatchdog");
#if !defined(PONG_MACOS_STORAGE)
    setProperty("NativeSandboxGrantProcess", "watchdogd");
#endif
    setProperty("IOPMUPrimary", 1ULL, 32);
    setProperty("IOPMUBootStage", 0ULL, 32);
    setProperty("PanicWatchdogEnabled", false);
    setProperty("IOKitQuiesceWatchdogEnabled", false);
#if defined(PONG_MACOS_STORAGE)
    setProperty("IOKitQuiesceWatchdogSupported", false);
#else
    setProperty("IOKitQuiesceWatchdogSupported", true);
#endif
    setProperty("ShutdownWatchdogEnabled", false);
    return true;
}

IOReturn PongWatchdog::setProperties(OSObject *properties) {
    OSDictionary *dict = OSDynamicCast(OSDictionary, properties);
    if (!dict) return kIOReturnBadArgument;
    if (OSNumber *stage = OSDynamicCast(OSNumber, dict->getObject("IOPMUBootStage"))) {
        const uint32_t value = stage->unsigned32BitValue();
        setProperty("IOPMUBootStage", value, 32);
        if (value >= 0xffu) {
            __atomic_store_n(&gWatchdogBootComplete, true, __ATOMIC_RELEASE);
        }
        IOLog("Pong Watchdog: IOPMUBootStage=0x%x\n", value);
        if (dict->getCount() == 1) return kIOReturnSuccess;
    }
    return IOService::setProperties(properties);
}

void PongWatchdog::free() {
    if (__atomic_load_n(&gPublishedWatchdog, __ATOMIC_ACQUIRE) == this) {
        __atomic_store_n(&gPublishedWatchdog, static_cast<PongWatchdog *>(nullptr), __ATOMIC_RELEASE);
    }
    IOService::free();
}

IOReturn PongWatchdog::newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                     OSDictionary *properties, IOUserClient **handler) {
    if (!handler) return kIOReturnBadArgument;
    *handler = nullptr;
    if (type != 1) return kIOReturnBadArgument;

    bool allowed = IOUserClient::clientHasPrivilege(securityID, kIOClientPrivilegeAdministrator) == kIOReturnSuccess;
    if (!allowed) {
        OSObject *ent = IOUserClient::copyClientEntitlement(owningTask, "com.apple.private.iowatchdog.user-access");
        allowed = (ent == kOSBooleanTrue);
        OSSafeReleaseNULL(ent);
    }
    if (!allowed) return kIOReturnNotPrivileged;

    PongWatchdogUserClient *uc = OSTypeAlloc(PongWatchdogUserClient);
    if (!uc) return kIOReturnNoMemory;
    if (!uc->initWithTask(owningTask, securityID, type, properties) ||
        !uc->attach(this) ||
        !uc->start(this)) {
        if (uc->getProvider()) uc->detach(this);
        uc->release();
        return kIOReturnError;
    }
    *handler = uc;
    static uint32_t loggedOpen = 0;
    if (!__atomic_exchange_n(&loggedOpen, 1u, __ATOMIC_ACQ_REL)) {
        IOLog("Pong Watchdog: userClient opened\n");
    }
    return kIOReturnSuccess;
}

IOReturn PongWatchdog::newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                     IOUserClient **handler) {
    return newUserClient(owningTask, securityID, type, nullptr, handler);
}

bool PongWatchdogUserClient::start(IOService *provider) {
    PongWatchdog *published = __atomic_load_n(&gPublishedWatchdog, __ATOMIC_ACQUIRE);
    if (!provider || provider != static_cast<IOService *>(published)) return false;
    if (!IOUserClient::start(provider)) return false;
    published->retain();
    owner = published;
    return true;
}

IOReturn PongWatchdogUserClient::clientClose() {
    terminate();
    return kIOReturnSuccess;
}

IOReturn PongWatchdogUserClient::clientDied() {
    return clientClose();
}

void PongWatchdogUserClient::free() {
    OSSafeReleaseNULL(owner);
    IOUserClient::free();
}

IOReturn PongWatchdogUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                                                IOExternalMethodDispatch *, OSObject *, void *) {
    if (!owner || !args || args->structureInputDescriptor || args->structureOutputDescriptor) {
        return kIOReturnBadArgument;
    }
    switch (selector) {
    case kPongWatchdogDaemonCheckEnabled: {
        if (!args->scalarOutput || args->scalarOutputCount < 1) return kIOReturnBadArgument;
        const uint32_t enabledVal = owner->isUserspaceEnabled() ? 1u : 0u;
        args->scalarOutput[0] = enabledVal;
        args->scalarOutputCount = 1;
        static uint32_t loggedCheck = 0;
        if (!__atomic_exchange_n(&loggedCheck, 1u, __ATOMIC_ACQ_REL)) {
            IOLog("Pong Watchdog: CheckEnabled -> %u\n", enabledVal);
        }
        return kIOReturnSuccess;
    }
    case kPongWatchdogDaemonCheckin:
    case kPongWatchdogDaemonExpire:
#if defined(PONG_MACOS_STORAGE)
        return kIOReturnUnsupported;
#else
        return kIOReturnSuccess;
#endif
    case kPongWatchdogDaemonDisableUserspaceMonitoring:
        owner->setUserspaceEnabled(false);
        return kIOReturnSuccess;
    case kPongWatchdogDaemonReenableUserspaceMonitoring:
        if (!owner->canEnableUserspace()) return kIOReturnInvalid;
        owner->setUserspaceEnabled(true);
        return kIOReturnSuccess;
    case kPongWatchdogDaemonCheckUserspaceDefanged:
        if (!args->scalarOutput || args->scalarOutputCount < 1) return kIOReturnBadArgument;
        args->scalarOutput[0] = owner->getDefangCount() > 0 ? 1 : 0;
        args->scalarOutputCount = 1;
        return kIOReturnSuccess;
    case 6:
    case 7:
    case 8:
        return kIOReturnUnsupported;
    case kPongWatchdogDaemonCheckIOKitMonitoringEnabled:
        if (!args->structureOutput || args->structureOutputSize < 2) return kIOReturnBadArgument;
        memset(args->structureOutput, 0, 2);
        args->structureOutputSize = 2;
        return kIOReturnSuccess;
    default:
        return kIOReturnBadArgument;
    }
}

static void registerPongWatchdog(void *, wait_result_t) {
    (void)OSKextLoadKextWithIdentifier("com.apple.driver.AppleARMWatchdogTimer");

    const OSMetaClass *appleClass = nullptr;
    IOService *platform = nullptr;
    for (unsigned i = 0; i < 100; ++i) {
        const OSSymbol *sym = OSSymbol::withCStringNoCopy("IOWatchdog");
        appleClass = sym ? OSMetaClass::getMetaClassWithName(sym) : nullptr;
        OSSafeReleaseNULL(sym);
        platform = IOService::getPlatform();
        if (appleClass && platform) break;
        IOSleep(50);
    }
    if (!appleClass || !platform) {
        IOLog("Pong Watchdog: IOWatchdog parent metaclass or platform unavailable; skipped\n");
        thread_terminate(current_thread());
        return;
    }

    void *handle = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!handle) {
        IOLog("Pong Watchdog: class registration handle unavailable\n");
        thread_terminate(current_thread());
        return;
    }
    PongWatchdogStaticInit();
    if (OSMetaClass::postModLoad(handle)) {
        IOLog("Pong Watchdog: class registration failed\n");
        thread_terminate(current_thread());
        return;
    }

    PongWatchdog *wdt = OSTypeAlloc(PongWatchdog);
    if (!wdt || !wdt->init() || !wdt->attach(platform)) {
        OSSafeReleaseNULL(wdt);
        IOLog("Pong Watchdog: allocation/attach failed\n");
        thread_terminate(current_thread());
        return;
    }
    if (!wdt->start(platform)) {
        wdt->detach(platform);
        wdt->release();
        IOLog("Pong Watchdog: start failed\n");
        thread_terminate(current_thread());
        return;
    }

    int64_t wdtArg = 0;
    (void)PE_parse_boot_argn("wdt", &wdtArg, sizeof(wdtArg));
    gAppleWatchdogClass = appleClass;
    __atomic_store_n(&gPublishedWatchdog, wdt, __ATOMIC_RELEASE);
    wdt->registerService();
#if defined(PONG_MACOS_STORAGE)
    if (&pong_boot_checkpoint) pong_boot_checkpoint("watchdog provider PASS: monitoring disabled");
#endif
    IOLog("Pong Watchdog: IOWatchdog service published (userspace_monitoring=%u, wdt=%lld)\n",
          wdt->isUserspaceEnabled() ? 1u : 0u, wdtArg);
    thread_terminate(current_thread());
}

extern "C" bool pong_watchdog_boot_complete(void) {
    return __atomic_load_n(&gWatchdogBootComplete, __ATOMIC_ACQUIRE);
}

extern "C" void pong_watchdog_start_optional(void) {
    static uint32_t started = 0;
    if (__atomic_exchange_n(&started, 1u, __ATOMIC_ACQ_REL)) return;
    thread_t worker = THREAD_NULL;
    if (kernel_thread_start(registerPongWatchdog, nullptr, &worker) == KERN_SUCCESS) {
        thread_deallocate(worker);
    } else {
        IOLog("Pong Watchdog: worker creation failed\n");
    }
}
