#include "OriginalPongUsbXhciABI.h"
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOFilterInterruptEventSource.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pwr_mgt/IOPM.h>
#include <IOKit/pwr_mgt/IOPMPrivate.h>
#include <IOKit/pwr_mgt/IOPMpowerState.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread_call.h>
#include <libkern/OSKextLib.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include <arm/machine_routines.h>

extern kmod_info_t g_kernel_kmod_info;
extern "C" IOReturn armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *);
extern "C" IOReturn armcpu_spi_mask(uint32_t, bool);
extern "C" bool pong_usb_host_dma_mapped(uint64_t address);
extern "C" void pong_usb_host_static_init() __asm__("__GLOBAL__sub_I_PongUsbHost.cpp");

namespace {
constexpr uint32_t ControllerInterrupt = 165;
constexpr uint64_t ControllerBase = 0x0a600000;
constexpr unsigned HostRegisterBytes = 0x8000;
constexpr unsigned ControllerOn = 3;
constexpr unsigned UsbHostCurrentMilliAmps = 900;
constexpr unsigned UsbHostPowerSupplyMilliAmps = 1500;
constexpr const char *kPongPmForcedKey = "pong-usb-pm-forced";

IOPMPowerState hostDomainStates[] = {
    { .version = kIOPMPowerStateVersion1 },
    { .version = kIOPMPowerStateVersion1, .capabilityFlags = kIOPMPowerOn | kIOPMDeviceUsable,
      .outputPowerCharacter = kIOPMPowerOn },
};

volatile uint32_t gSecAttached = 0;
volatile uint64_t gLastDbAbs = 0;
volatile uint32_t gSecPolls = 0;
volatile uint32_t gSecProgress = 0;
volatile uint32_t gPortU3Blocked = 0;
volatile uint32_t gPmPortsForced = 0;
bool gUsbMaxIntrs1 = false;
bool gPortU3Guard = true;
IOMemoryMap *gXhciMap = nullptr;
volatile uint32_t *gXhciRegs = nullptr;

inline uint64_t readReg64LoHi(const volatile uint32_t *reg)
{
    const uint64_t low = reg[0];
    const uint64_t high = reg[1];
    __asm__ volatile("dmb oshld" ::: "memory");
    return low | (high << 32);
}

void mapXhciWindow()
{
    if (gXhciRegs) return;
    OSSharedPtr<IODeviceMemory> mem(IODeviceMemory::withRange(ControllerBase, HostRegisterBytes), OSNoRetain);
    if (!mem) return;
    gXhciMap = mem->map(kIOMapAnywhere | kIOMapInhibitCache);
    if (gXhciMap) gXhciRegs = reinterpret_cast<volatile uint32_t *>(gXhciMap->getVirtualAddress());
}

void unmapXhciWindow()
{
    gXhciRegs = nullptr;
    OSSafeReleaseNULL(gXhciMap);
}

void waitControllerReady()
{
    if (!gXhciRegs) return;
    const uint32_t capLen = gXhciRegs[0] & 0xffu;
    if (capLen < 0x20u || capLen > 0x100u || (capLen & 3u)) return;
    const volatile uint32_t *op = gXhciRegs + capLen / 4;
    for (unsigned attempt = 0; attempt < 200u; ++attempt) {
        if ((op[1] & (1u << 11)) == 0u) return;
        IOSleep(5);
    }
    IOLog("Pong USB host: USBSTS.CNR still set status=%#x\
", op[1]);
}
}

class PongUsbHostProvider : public IOService {
    OSDeclareDefaultStructors(PongUsbHostProvider)
    static PongUsbHostProvider *active;
    static unsigned dispatching;
    static uint32_t irqCount;
    static uint32_t irqEnables;
    static uint32_t irqDisables;
    static bool lineAttached;
    static bool interruptRetirementFailed;
    IOInterruptAction handler = nullptr;
    OSObject *target = nullptr;
    void *context = nullptr;

    static void interrupt(void *)
    {
        __atomic_add_fetch(&dispatching, 1, __ATOMIC_SEQ_CST);
        __atomic_add_fetch(&irqCount, 1, __ATOMIC_RELAXED);
        auto *provider = __atomic_load_n(&active, __ATOMIC_SEQ_CST);
        if (provider) {
            auto action = __atomic_load_n(&provider->handler, __ATOMIC_ACQUIRE);
            if (action) action(provider->target, provider->context, provider, 0);
        }
        __atomic_sub_fetch(&dispatching, 1, __ATOMIC_RELEASE);
    }

public:
    static uint32_t interruptCount()
    {
        return __atomic_load_n(&irqCount, __ATOMIC_RELAXED);
    }

    static void resetInterruptCount()
    {
        __atomic_store_n(&irqCount, 0, __ATOMIC_RELAXED);
        __atomic_store_n(&irqEnables, 0, __ATOMIC_RELAXED);
        __atomic_store_n(&irqDisables, 0, __ATOMIC_RELAXED);
    }

    static void interruptMaskCounts(uint32_t &enables, uint32_t &disables)
    {
        enables = __atomic_load_n(&irqEnables, __ATOMIC_RELAXED);
        disables = __atomic_load_n(&irqDisables, __ATOMIC_RELAXED);
    }

    static bool interruptRetired()
    {
        return !interruptRetirementFailed && !__atomic_load_n(&active, __ATOMIC_ACQUIRE);
    }

    void retireInterrupt()
    {
        if (__atomic_load_n(&active, __ATOMIC_ACQUIRE) == this) unregisterInterrupt(0);
    }

    bool configure(bool vbusSource)
    {
        OSSharedPtr<IODeviceMemory> registers(IODeviceMemory::withRange(ControllerBase, HostRegisterBytes), OSNoRetain);
        OSSharedPtr<OSArray> ranges(OSArray::withCapacity(1), OSNoRetain);
        uint32_t number = 0, current = vbusSource ? UsbHostCurrentMilliAmps : 0;
        if (!registers || !ranges || !ranges->setObject(registers.get()) ||
            !setProperty("bus-number", &number, sizeof(number)) ||
            !setProperty("usb-port-current-limit", &current, sizeof(current))) return false;
        if (vbusSource) (void)setProperty("kUSBWakeExtraCurrentLimit", 1000ULL, 32);
        setDeviceMemory(ranges.get());
        setName("usb-host0");
        return true;
    }

    bool start(IOService *provider) override
    {
        if (!IOService::start(provider)) return false;
        auto *root = getPMRootDomain();
        if (!root) return false;
        PMinit();
        const auto joined = root->addPowerChild(this);
        const auto states = joined == kIOReturnSuccess
            ? registerPowerDriver(this, hostDomainStates, sizeof(hostDomainStates) / sizeof(hostDomainStates[0]))
            : kIOReturnNotReady;
        const auto requested = states == kIOReturnSuccess ? changePowerStateToPriv(1) : kIOReturnNotReady;
        if (requested != kIOReturnSuccess)
            IOLog("Pong USB host: board PM join/table/request=%#x/%#x/%#x\
", joined, states, requested);
        if (requested == kIOReturnSuccess) {
            for (unsigned attempt = 0; attempt < 100 && getPowerState() != 1; ++attempt) IOSleep(10);
            if (getPowerState() == 1) return true;
            IOLog("Pong USB host: board PM state timed out, current=%u desired=%u root=%u/%u\
",
                  getPowerState(), getDesiredPowerState(), root->getPowerState(), root->getDesiredPowerState());
        }
        PMstop();
        return false;
    }

    void stop(IOService *provider) override
    {
        PMstop();
        IOService::stop(provider);
    }

    void joinPMtree(IOService *driver) override
    {
        const auto result = addPowerChild(driver);
        IOLog("Pong USB host: controller power tree join=%#x board PM=%lu\
",
              result, static_cast<unsigned long>(getPowerState()));
    }

    IOReturn getInterruptType(int source, int *type) override
    {
        if (source != 0 || !type) return kIOReturnNoInterrupt;
        *type = kIOInterruptTypeLevel;
        return kIOReturnSuccess;
    }

    IOReturn registerInterrupt(int source, OSObject *owner, IOInterruptAction action, void *argument) override
    {
        if (source != 0 || !owner || !action) return kIOReturnNoInterrupt;
        if (interruptRetirementFailed) return kIOReturnNotReady;
        if (__atomic_load_n(&active, __ATOMIC_ACQUIRE)) return kIOReturnExclusiveAccess;
        if (!lineAttached) {
            const IOReturn result = armcpu_spi_attach(ControllerInterrupt, false, interrupt, nullptr, nullptr, nullptr);
            if (result != kIOReturnSuccess) return result;
            lineAttached = true;
        }
        armcpu_spi_mask(ControllerInterrupt, true);
        retain();
        owner->retain();
        target = owner;
        context = argument;
        __atomic_store_n(&handler, action, __ATOMIC_RELEASE);
        __atomic_store_n(&active, this, __ATOMIC_RELEASE);
        return kIOReturnSuccess;
    }

    IOReturn unregisterInterrupt(int source) override
    {
        if (source != 0 || __atomic_load_n(&active, __ATOMIC_ACQUIRE) != this) return kIOReturnNoInterrupt;
        armcpu_spi_mask(ControllerInterrupt, true);
        __atomic_store_n(&active, nullptr, __ATOMIC_SEQ_CST);
        for (unsigned attempt = 0; attempt < 10000 && __atomic_load_n(&dispatching, __ATOMIC_SEQ_CST); ++attempt) {
            IODelay(1);
        }
        if (__atomic_load_n(&dispatching, __ATOMIC_ACQUIRE)) {
            interruptRetirementFailed = true;
            return kIOReturnTimeout;
        }
        __atomic_store_n(&handler, nullptr, __ATOMIC_RELEASE);
        OSSafeReleaseNULL(target);
        context = nullptr;
        release();
        return kIOReturnSuccess;
    }

    IOReturn enableInterrupt(int source) override
    {
        if (source != 0 || __atomic_load_n(&active, __ATOMIC_ACQUIRE) != this) return kIOReturnNoInterrupt;
        const auto result = armcpu_spi_mask(ControllerInterrupt, false);
        if (result == kIOReturnSuccess) __atomic_add_fetch(&irqEnables, 1, __ATOMIC_RELAXED);
        return result;
    }

    IOReturn disableInterrupt(int source) override
    {
        if (source != 0 || __atomic_load_n(&active, __ATOMIC_ACQUIRE) != this) return kIOReturnNoInterrupt;
        const auto result = armcpu_spi_mask(ControllerInterrupt, true);
        if (result == kIOReturnSuccess) __atomic_add_fetch(&irqDisables, 1, __ATOMIC_RELAXED);
        return result;
    }
};
OSDefineMetaClassAndStructors(PongUsbHostProvider, IOService)
PongUsbHostProvider *PongUsbHostProvider::active;
unsigned PongUsbHostProvider::dispatching;
uint32_t PongUsbHostProvider::irqCount;
uint32_t PongUsbHostProvider::irqEnables;
uint32_t PongUsbHostProvider::irqDisables;
bool PongUsbHostProvider::lineAttached;
bool PongUsbHostProvider::interruptRetirementFailed;

class PongUsbXhci : public AppleUSBXHCI {
    OSDeclareDefaultStructors(PongUsbXhci)
    bool powerCallbackClaimed = false;
    IOTimerEventSource *secondaryTimer = nullptr;
    IOFilterInterruptEventSource *secondaryIsoSource = nullptr;
    uint64_t lastActivityAbs = 0;
    uint64_t idleWindowAbs = 0;

    static bool secondaryIsoFilter(OSObject *, IOFilterInterruptEventSource *)
    {
        return false;
    }

    static void secondaryIsoAction(OSObject *owner, IOInterruptEventSource *source, int count)
    {
        auto *host = static_cast<PongUsbXhci *>(owner);
        if (!host || host->isInactive() || !gXhciRegs || host->getPowerState() != ControllerOn) return;
        host->AppleUSBXHCI::isochronousInterrupt(source, count);
    }

    static void secondaryTimerAction(OSObject *owner, IOTimerEventSource *timer)
    {
        auto *host = static_cast<PongUsbXhci *>(owner);
        if (!host || host->isInactive() || !__atomic_load_n(&gSecAttached, __ATOMIC_ACQUIRE)) return;
        bool progress = false;
        if (gXhciRegs && host->getPowerState() == ControllerOn) {
            progress = host->serviceSecondaryInterrupts();
        }
        if (!host->isInactive() && __atomic_load_n(&gSecAttached, __ATOMIC_ACQUIRE) && timer) {
            const uint64_t now = mach_absolute_time();
            if (progress) host->lastActivityAbs = now;
            const uint64_t dbAbs = __atomic_load_n(&gLastDbAbs, __ATOMIC_ACQUIRE);
            const uint64_t latest = dbAbs > host->lastActivityAbs ? dbAbs : host->lastActivityAbs;
            if (latest && now >= latest && (now - latest) < host->idleWindowAbs) {
                timer->setTimeoutUS(100);
            } else {
                timer->setTimeoutMS(4);
            }
        }
    }

    bool serviceSecondaryInterrupts()
    {
        const volatile uint32_t *regs = gXhciRegs;
        if (!regs) return false;
        __atomic_fetch_add(&gSecPolls, 1u, __ATOMIC_RELAXED);
        const uint32_t runtimeOffset = regs[0x18 / 4] & ~31u;
        const uint32_t count = (regs[1] >> 8) & 0x7ffu;
        if (runtimeOffset < 0x20 || runtimeOffset > HostRegisterBytes - 0x80 || count < 2) return false;
        const volatile uint32_t *normal = regs + (runtimeOffset + 0x40) / 4;
        const volatile uint32_t *iso = regs + (runtimeOffset + 0x60) / 4;
        const bool normalReady = (normal[2] & 0xffffu) != 0;
        const bool isoReady = count > 2 && (iso[2] & 0xffffu) != 0;
        const uint64_t normalBefore = normalReady ? readReg64LoHi(normal + 6) : 0;
        const uint64_t isoBefore = isoReady ? readReg64LoHi(iso + 6) : 0;
        // SM8475 routes one GIC SPI (165) to Interrupter 0. Service normal (1) and isochronous (2) rings on the work loop.
        if (isoReady && secondaryIsoSource) {
            secondaryIsoAction(this, secondaryIsoSource, 0);
        }
        if (normalReady) {
            uint64_t passBefore = normalBefore;
            for (unsigned pass = 0; pass < 16u; ++pass) {
                AppleUSBXHCI::ioInterrupt(nullptr, 0);
                const uint64_t passAfter = readReg64LoHi(normal + 6);
                if (!((passBefore ^ passAfter) & ~15ull) && !(normal[0] & 1u)) break;
                passBefore = passAfter;
            }
        }
        const uint64_t normalAfter = normalReady ? readReg64LoHi(normal + 6) : 0;
        const uint64_t isoAfter = isoReady ? readReg64LoHi(iso + 6) : 0;
        const bool normalAdvanced = ((normalBefore ^ normalAfter) & ~15ull) != 0ull;
        const bool advanced = normalAdvanced || (((isoBefore ^ isoAfter) & ~15ull) != 0ull);
        if (advanced) __atomic_fetch_add(&gSecProgress, 1u, __ATOMIC_RELAXED);
        static uint32_t loggedFails;
        if (normalAdvanced && (normal[2] & 0xffffu) >= 1u && loggedFails < 8u) {
            const uint64_t erst = readReg64LoHi(normal + 4) & ~63ull;
            if (pong_usb_host_dma_mapped(erst + 15ull)) {
                const uint64_t base = uint64_t(ml_phys_read_word_64(erst)) | (uint64_t(ml_phys_read_word_64(erst + 4)) << 32);
                const uint32_t len = ml_phys_read_word_64(erst + 8) & 0xffffu;
                const uint64_t erdp = normalAfter & ~15ull;
                if (base && len >= 16u && len <= 4096u && erdp >= base && erdp - base < 16ull * len) {
                    const uint64_t prev = erdp == base ? (base + 16ull * (len - 1u)) : (erdp - 16ull);
                    if (pong_usb_host_dma_mapped(prev + 15ull)) {
                        const uint32_t st = ml_phys_read_word_64(prev + 8);
                        const uint32_t ctl = ml_phys_read_word_64(prev + 12);
                        const uint32_t evType = (ctl >> 10) & 63u;
                        const uint32_t cc = st >> 24;
                        if (evType == 32u && cc != 1u && cc != 13u && cc != 21u) {
                            ++loggedFails;
                            const uint64_t trbPa = uint64_t(ml_phys_read_word_64(prev)) | (uint64_t(ml_phys_read_word_64(prev + 4)) << 32);
                            const uint32_t trbCtl = pong_usb_host_dma_mapped(trbPa + 15ull) ? ml_phys_read_word_64(trbPa + 12) : 0u;
                            IOLog("Pong USB host: IR1 fail #%u cc=%u slot=%u ep=%u residue=%u trbType=%u\n",
                                  loggedFails, cc, ctl >> 24, (ctl >> 16) & 31u, st & 0xffffffu, (trbCtl >> 10) & 63u);
                        }
                    }
                }
            }
        }
        return advanced;
    }

public:
    bool start(IOService *provider) override
    {
        mapXhciWindow();
        waitControllerReady();
        if (!AppleUSBXHCI::start(provider)) return false;
        nanoseconds_to_absolutetime(20000000ULL, &idleWindowAbs);
        lastActivityAbs = mach_absolute_time();
        if (gUsbMaxIntrs1) {
            __atomic_store_n(&gSecAttached, 0u, __ATOMIC_RELEASE);
            return true;
        }
        IOWorkLoop *loop = getWorkLoop();
        secondaryIsoSource = IOFilterInterruptEventSource::filterInterruptEventSource(
            this, secondaryIsoAction, secondaryIsoFilter, nullptr, 2);
        secondaryTimer = IOTimerEventSource::timerEventSource(this, secondaryTimerAction);
        if (!loop || !secondaryIsoSource || !secondaryTimer ||
            loop->addEventSource(secondaryIsoSource) != kIOReturnSuccess ||
            loop->addEventSource(secondaryTimer) != kIOReturnSuccess) {
            if (secondaryTimer && secondaryTimer->getWorkLoop()) secondaryTimer->getWorkLoop()->removeEventSource(secondaryTimer);
            if (secondaryIsoSource && secondaryIsoSource->getWorkLoop()) secondaryIsoSource->getWorkLoop()->removeEventSource(secondaryIsoSource);
            OSSafeReleaseNULL(secondaryTimer);
            OSSafeReleaseNULL(secondaryIsoSource);
            __atomic_store_n(&gSecAttached, 0u, __ATOMIC_RELEASE);
            AppleUSBXHCI::stop(provider);
            return false;
        }
        __atomic_store_n(&gSecAttached, 1u, __ATOMIC_RELEASE);
        secondaryTimer->setTimeoutMS(4);
        IOLog("Pong USB host: secondary interrupter timer armed (IR1/IR2 100us/4ms)\
");
        return true;
    }

    void stop(IOService *provider) override
    {
        __atomic_store_n(&gSecAttached, 0u, __ATOMIC_RELEASE);
        if (secondaryTimer) {
            secondaryTimer->disable();
            secondaryTimer->cancelTimeout();
            if (IOWorkLoop *loop = secondaryTimer->getWorkLoop()) loop->removeEventSource(secondaryTimer);
            OSSafeReleaseNULL(secondaryTimer);
        }
        if (secondaryIsoSource) {
            secondaryIsoSource->disable();
            if (IOWorkLoop *loop = secondaryIsoSource->getWorkLoop()) loop->removeEventSource(secondaryIsoSource);
            OSSafeReleaseNULL(secondaryIsoSource);
        }
        AppleUSBXHCI::stop(provider);
        unmapXhciWindow();
    }

    IOReturn ringDoorbell(uint32_t slot, uint32_t target) override
    {
        if (slot != 0u && gPortU3Guard && gXhciRegs) {
            const uint32_t capLen = gXhciRegs[0] & 0xffu;
            if (capLen >= 0x20u && capLen <= 0x100u && !(capLen & 3u)) {
                const uint32_t numPorts = gXhciRegs[1] >> 24;
                volatile uint32_t *op = gXhciRegs + capLen / 4;
                for (unsigned p = 0; p < numPorts && p < 2u; ++p) {
                    const uint32_t pv = op[(0x400u + p * 0x10u) / 4];
                    if (((pv & 3u) == 3u) && (((pv >> 5) & 0xfu) == 3u)) {
                        op[(0x400u + p * 0x10u) / 4] = (pv & 0x0e00c200u) | (1u << 16);
                        __asm__ volatile("dsb oshst" ::: "memory");
                        IODelay(200);
                    }
                }
            }
        }
        __asm__ volatile("dmb oshst" ::: "memory");
        const IOReturn result = AppleUSBXHCI::ringDoorbell(slot, target);
        if (result == kIOReturnSuccess && gXhciRegs) {
            const uint32_t base = gXhciRegs[0x14 / 4] & ~3u;
            const uint32_t slots = gXhciRegs[1] & 0xffu;
            if (slot <= slots && base >= 0x20 && base <= HostRegisterBytes - 4 - slot * 4) {
                (void)gXhciRegs[base / 4 + slot];
            }
            __atomic_store_n(&gLastDbAbs, mach_absolute_time(), __ATOMIC_RELEASE);
        }
        return result;
    }

    uint32_t XHCI_DESIRED_POWER() override { return ControllerOn; }

    bool configureBusPower(bool vbusSource)
    {
        const unsigned supply = vbusSource ? UsbHostPowerSupplyMilliAmps : 0;
        const unsigned current = vbusSource ? UsbHostCurrentMilliAmps : 0;
        return setProperty("kUSBWakePowerSupply", supply, 32) &&
            setProperty("kUSBWakePortCurrentLimit", current, 32) &&
            setProperty("kUSBWakeExtraCurrentLimit", vbusSource ? 1000ULL : 0ULL, 32) &&
            setProperty("kUSBSleepPowerSupply", uint64_t(0), 32) &&
            setProperty("kUSBSleepPortCurrentLimit", uint64_t(0), 32);
    }

    void registerService(IOOptionBits options) override
    {
        AppleUSBXHCI::registerService(options);
    }

    unsigned long maxCapabilityForDomainState(IOPMPowerFlags domainState) override
    {
        const unsigned long result = (domainState & kIOPMPowerOn)
            ? ControllerOn
            : AppleUSBXHCI::maxCapabilityForDomainState(domainState);
        return result;
    }

    void XHCI_REGISTERED_THREAD_CALL(thread_call_t call) override
    {
        if (__atomic_exchange_n(&powerCallbackClaimed, true, __ATOMIC_ACQ_REL)) {
            if (call) thread_call_free(call);
            release();
            return;
        }
        retain();
        AppleUSBXHCI::XHCI_REGISTERED_THREAD_CALL(call);
        const bool inPowerTree = inPlane(gIOPowerPlane);
        const IOReturn result = initialized && inPowerTree && !isInactive()
            ? changePowerStateToPriv(ControllerOn) : kIOReturnNotReady;
        if (result) IOLog("Pong USB host: PM request=%#x\
", result);
        release();
    }

    IOReturn registerPowerDriver(IOService *driver, IOPMPowerState *states, unsigned long count) override
    {
        if (driver != this) return IOService::registerPowerDriver(driver, states, count);
        const auto interested = registerInterestedDriver(this);
        if (!interested) return kIOReturnNotReady;
        const auto result = IOService::registerPowerDriver(driver, states, count);
        if (result) IOLog("Pong USB host: PM table=%#x\
", result);
        return result;
    }

    IOReturn XHCI_CREATE_PORTS() override
    {
        const auto result = AppleUSBXHCI::XHCI_CREATE_PORTS();
        IOLog("Pong USB host: native createPorts returned %#x\
", result);
        return result;
    }

    IOReturn setPowerState(unsigned long state, IOService *device) override
    {
        const auto result = AppleUSBXHCI::setPowerState(state, device);
        IOLog("Pong USB host: native setPowerState(%lu) returned %#x\
", state, result);
        return result;
    }

    void ensurePowerRegistration()
    {
        if (__atomic_load_n(&powerCallbackClaimed, __ATOMIC_ACQUIRE)) return;
        retain();
        XHCI_REGISTERED_THREAD_CALL(nullptr);
    }

    uint32_t XHCI_READ32(void *base, uint32_t offset) override
    {
        auto *reg = reinterpret_cast<volatile uint32_t *>(static_cast<uint8_t *>(base) + offset);
        uint32_t val = *reg;
        if (gUsbMaxIntrs1 && gXhciRegs) {
            const uintptr_t addr = reinterpret_cast<uintptr_t>(base) + offset;
            const uintptr_t origin = reinterpret_cast<uintptr_t>(gXhciRegs);
            if (addr >= origin && (addr - origin) == 0x4u) val = (val & ~(0x7ffu << 8)) | (1u << 8);
        }
        return val;
    }

    uint64_t XHCI_READ64(void *base, uint32_t offset) override
    {
        auto *reg = reinterpret_cast<volatile uint32_t *>(static_cast<uint8_t *>(base) + offset);
        const uint64_t low = reg[0];
        const uint64_t high = reg[1];
        __asm__ volatile("dmb oshld" ::: "memory");
        return low | (high << 32);
    }

    void XHCI_WRITE32(void *base, uint32_t offset, uint32_t value) override
    {
        auto *reg = reinterpret_cast<volatile uint32_t *>(static_cast<uint8_t *>(base) + offset);
        uint32_t finalVal = value;
        const uintptr_t addr = reinterpret_cast<uintptr_t>(base) + offset;
        const uintptr_t origin = reinterpret_cast<uintptr_t>(gXhciRegs);
        const uint32_t rel = (gXhciRegs && addr >= origin && (addr - origin) < HostRegisterBytes)
            ? static_cast<uint32_t>(addr - origin) : 0xffffffffu;
        if (gPortU3Guard && (rel == 0x420u || rel == 0x430u)) {
            const uint32_t oldVal = *reg;
            const bool activeConn = (oldVal & 3u) == 3u;
            const bool reqSuspendU3 = ((value & (1u << 9)) != 0u) && ((value & (1u << 16)) != 0u) && (((value >> 5) & 0xfu) == 3u);
            if (activeConn && reqSuspendU3) {
                finalVal = value & ~(1u << 16);
                __atomic_fetch_add(&gPortU3Blocked, 1u, __ATOMIC_RELAXED);
            }
        }
        *reg = finalVal;
        __asm__ volatile("dsb oshst" ::: "memory");
    }

    void XHCI_WRITE64(void *base, uint32_t offset, uint64_t value) override
    {
        auto *reg = reinterpret_cast<volatile uint32_t *>(static_cast<uint8_t *>(base) + offset);
        reg[1] = uint32_t(value >> 32);
        __asm__ volatile("dsb oshst" ::: "memory");
        reg[0] = uint32_t(value);
        __asm__ volatile("dsb oshst" ::: "memory");
    }
};
OSDefineMetaClassAndStructors(PongUsbXhci, AppleUSBXHCI)

static PongUsbHostProvider *hostProvider;
static PongUsbXhci *hostController;

static void walkHostTreePower(IOService *parent, unsigned depth)
{
    if (!parent || depth > 16u) return;
    OSIterator *it = parent->getChildIterator(gIOServicePlane);
    if (!it) return;
    while (OSObject *obj = it->getNextObject()) {
        IOService *svc = OSDynamicCast(IOService, obj);
        if (!svc || svc->isInactive() || svc->metaCast("IOUserClient")) continue;
        const bool hasPm = (svc->getProperty("IOPowerManagement") != nullptr);
        if (svc->metaCast("AppleUSBHostPort")) {
            if (hasPm) {
                const bool first = !svc->getProperty(kPongPmForcedKey);
                if (first || svc->getPowerState() < 3) {
                    svc->makeUsable();
                    (void)svc->changePowerStateTo(3);
                    (void)svc->changePowerStateToPriv(3);
                    if (first) {
                        if (svc->getPowerState() < 3) {
                            (void)svc->powerStateWillChangeTo(kIOPMPowerOn, 3, svc);
                            (void)svc->setPowerState(3, svc);
                            (void)svc->powerStateDidChangeTo(kIOPMPowerOn, 3, svc);
                        }
                        svc->setProperty(kPongPmForcedKey, kOSBooleanTrue);
                        __atomic_fetch_add(&gPmPortsForced, 1u, __ATOMIC_RELAXED);
                    }
                }
            }
        } else if (svc->metaCast("IOUSBHostDevice")) {
            if (hasPm && svc->getPowerState() < 2) {
                svc->makeUsable();
                (void)svc->changePowerStateTo(2);
                (void)svc->changePowerStateToPriv(2);
                if (!svc->getProperty(kPongPmForcedKey)) {
                    (void)svc->powerStateDidChangeTo(kIOPMPowerOn, 3, parent);
                    (void)svc->setPowerState(2, svc);
                    svc->setProperty(kPongPmForcedKey, kOSBooleanTrue);
                }
            }
        } else if (svc->metaCast("AppleUSBHub") || svc->metaCast("AppleUSBHostHub")) {
            if (hasPm) {
                const unsigned long targetPs = svc->maxCapabilityForDomainState(kIOPMPowerOn);
                if (targetPs > 0 && svc->getPowerState() < targetPs) {
                    svc->makeUsable();
                    (void)svc->changePowerStateTo(targetPs);
                    (void)svc->changePowerStateToPriv(targetPs);
                    if (!svc->getProperty(kPongPmForcedKey)) {
                        (void)svc->powerStateWillChangeTo(kIOPMPowerOn, targetPs, svc);
                        (void)svc->setPowerState(targetPs, svc);
                        (void)svc->powerStateDidChangeTo(kIOPMPowerOn, targetPs, svc);
                        svc->setProperty(kPongPmForcedKey, kOSBooleanTrue);
                    }
                }
            }
        } else if (hasPm && !svc->getProperty(kPongPmForcedKey)) {
            const unsigned long targetPs = svc->maxCapabilityForDomainState(kIOPMPowerOn);
            if (targetPs > 0 && svc->getPowerState() < targetPs) {
                svc->makeUsable();
                (void)svc->changePowerStateTo(targetPs);
                (void)svc->changePowerStateToPriv(targetPs);
                (void)svc->powerStateWillChangeTo(kIOPMPowerOn, targetPs, svc);
                (void)svc->setPowerState(targetPs, svc);
                (void)svc->powerStateDidChangeTo(kIOPMPowerOn, targetPs, svc);
            }
            svc->setProperty(kPongPmForcedKey, kOSBooleanTrue);
        }
        walkHostTreePower(svc, depth + 1u);
    }
    it->release();
}

extern "C" bool pong_usb_host_start(bool vbusSource);
extern "C" bool pong_usb_host_root_awake(void);
extern "C" bool pong_usb_host_stop(void);
extern "C" unsigned long pong_usb_host_power_state(void);
extern "C" uint32_t pong_usb_host_irq_count(void);
extern "C" void pong_usb_host_irq_mask_counts(uint32_t &, uint32_t &);
extern "C" void pong_usb_host_poll_diagnostics(void);
extern "C" IOReturn pong_usb_host_run_action(IOWorkLoop::Action, void *);

bool pong_usb_host_root_awake(void)
{
    auto *root = IOService::getPMRootDomain();
    return root && root->getPowerState() == ON_STATE && root->getDesiredPowerState() == ON_STATE;
}

bool pong_usb_host_start(bool vbusSource)
{
    if (hostProvider) return true;
    uint32_t maxIntrs1 = 0;
    PE_parse_boot_argn("pong_usb_max_intrs1", &maxIntrs1, sizeof(maxIntrs1));
    gUsbMaxIntrs1 = maxIntrs1 != 0;
    uint32_t quirks = 0x0eu;
    PE_parse_boot_argn("pong_usb_host_quirks", &quirks, sizeof(quirks));
    gPortU3Guard = (quirks & (1u << 17)) == 0u;
    PongUsbHostProvider::resetInterruptCount();
    __atomic_store_n(&gSecPolls, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&gSecProgress, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&gPortU3Blocked, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&gPmPortsForced, 0u, __ATOMIC_RELAXED);
    static bool registered;
    if (!registered) {
        const auto load = OSKextLoadKextWithIdentifier("com.apple.driver.usb.AppleUSBXHCI");
        if (load != kOSReturnSuccess) {
            IOLog("Pong USB host: AppleUSBXHCI kext load failed %#x\
", load);
            return false;
        }
        OSSharedPtr<const OSSymbol> name(OSSymbol::withCStringNoCopy("AppleUSBXHCI"), OSNoRetain);
        const OSMetaClass *parent = name ? OSMetaClass::getMetaClassWithName(name.get()) : nullptr;
        if (!parent || parent->getClassSize() != sizeof(AppleUSBXHCI)) {
            IOLog("Pong USB host: AppleUSBXHCI metaclass size=%u expected=%zu\
",
                  parent ? parent->getClassSize() : 0, sizeof(AppleUSBXHCI));
            return false;
        }
        void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
        if (!registration) return false;
        pong_usb_host_static_init();
        if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess) return false;
        registered = true;
    }

    OSSharedPtr<PongUsbHostProvider> provider(OSTypeAlloc(PongUsbHostProvider), OSNoRetain);
    OSSharedPtr<PongUsbXhci> controller(OSTypeAlloc(PongUsbXhci), OSNoRetain);
    auto *platform = IOService::getPlatform();
    if (!platform || !provider || !controller || !controller->init() || !controller->configureBusPower(vbusSource) ||
        !provider->init() || !provider->configure(vbusSource) || !provider->attach(platform)) return false;
    if (!provider->start(platform)) {
        provider->detach(platform);
        return false;
    }
    provider->registerService();
    const bool attached = controller->attach(provider.get());
    if (!attached || !controller->start(provider.get())) {
        IOLog("Pong USB host: native controller start failed, attached=%u\
", unsigned(attached));
        provider->retireInterrupt();
        if (attached) controller->detach(provider.get());
        provider->terminate(kIOServiceSynchronous);
        return false;
    }
    provider->retain();
    hostProvider = provider.get();
    controller->retain();
    hostController = controller.get();
    controller->ensurePowerRegistration();
    controller->makeUsable();
    IOLog("Pong USB host: AppleUSBXHCI started (secTimer=%u u3Guard=%u)\
",
          unsigned(!gUsbMaxIntrs1), unsigned(gPortU3Guard));
    return true;
}

unsigned long pong_usb_host_power_state(void)
{
    return hostController ? hostController->getPowerState() : 0;
}

IOReturn pong_usb_host_run_action(IOWorkLoop::Action action, void *context)
{
    auto *workLoop = hostController ? hostController->getWorkLoop() : nullptr;
    return workLoop ? workLoop->runAction(action, hostController, context) : kIOReturnNotReady;
}

uint32_t pong_usb_host_irq_count(void)
{
    return PongUsbHostProvider::interruptCount();
}

void pong_usb_host_irq_mask_counts(uint32_t &enables, uint32_t &disables)
{
    PongUsbHostProvider::interruptMaskCounts(enables, disables);
}

void pong_usb_host_poll_diagnostics(void)
{
    if (!hostController) return;
    walkHostTreePower(hostController, 0);
    static unsigned long lastPm = ~0ul;
    static uint64_t lastSig = ~0ull;
    const unsigned long pm = hostController->getPowerState();
    unsigned nodes = 0;
    uint64_t sig = 0x9e3779b97f4a7c15ull;
    if (auto *iter = IORegistryIterator::iterateOver(hostController, gIOServicePlane, kIORegistryIterateRecursively)) {
        while (auto *entry = iter->getNextObject()) {
            ++nodes;
            sig = (sig * 1315423911ull) ^ entry->getRegistryEntryID() ^ (reinterpret_cast<uintptr_t>(entry->getMetaClass()) >> 3);
        }
        iter->release();
    }
    if (pm == lastPm && sig == lastSig) return;
    lastPm = pm;
    lastSig = sig;
    IOLog("Pong USB host: tree PM=%lu irq=%u sec=%u/%u u3blk=%u pmForced=%u nodes=%u\
",
          pm, PongUsbHostProvider::interruptCount(),
          __atomic_load_n(&gSecPolls, __ATOMIC_RELAXED),
          __atomic_load_n(&gSecProgress, __ATOMIC_RELAXED),
          __atomic_load_n(&gPortU3Blocked, __ATOMIC_RELAXED),
          __atomic_load_n(&gPmPortsForced, __ATOMIC_RELAXED),
          nodes);
    if (auto *iter = IORegistryIterator::iterateOver(hostController, gIOServicePlane, kIORegistryIterateRecursively)) {
        unsigned printed = 0;
        while (auto *entry = iter->getNextObject()) {
            if (++printed > 16) break;
            const char *cls = entry->getMetaClass() ? entry->getMetaClass()->getClassName() : "?";
            const char *name = entry->getName();
            const char *loc = entry->getLocation();
            auto *vid = OSDynamicCast(OSNumber, entry->getProperty("idVendor"));
            auto *pid = OSDynamicCast(OSNumber, entry->getProperty("idProduct"));
            auto *prod = OSDynamicCast(OSString, entry->getProperty("USB Product Name"));
            IOLog("Pong USB host:  [%u] %s name=%s loc=%s vid=%#x pid=%#x prod=%s\
",
                  printed, cls, name ? name : "-", loc ? loc : "-",
                  vid ? vid->unsigned32BitValue() : 0u,
                  pid ? pid->unsigned32BitValue() : 0u,
                  prod ? prod->getCStringNoCopy() : "-");
        }
        iter->release();
    }
}

bool pong_usb_host_stop(void)
{
    if (!hostProvider) return PongUsbHostProvider::interruptRetired();
    if (!hostProvider->terminate(kIOServiceSynchronous) || !PongUsbHostProvider::interruptRetired()) return false;
    OSSafeReleaseNULL(hostController);
    OSSafeReleaseNULL(hostProvider);
    return true;
}
