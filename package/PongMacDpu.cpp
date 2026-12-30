// SPDX-License-Identifier: BSD-2-Clause-Patent
// SM8475 (CAPE) DPU 8.1 zero-copy 4-layer hardware scanout backend for Pong
// (NT37705 1080x2412 command-mode AMOLED, native portrait orientation).
//
// Owns:
//   - Dedicated display apps SMMU context bank (SID 0x2800, mask 0x402, CB3)
//     programmed into AArch64 stage-1 4 KiB translation via ArmSmmu4K while
//     identity-mapping the inherited UEFI splash window (0xb8000000..0xbaffffff)
//     and dynamically mapping up to 12 IOSurface slots (0x10000000 + slot*64MiB).
//   - NativeDpuBackendOps ABI v2 4-layer scanout (VIG0..3 -> LM0 stages 0..3 ->
//     CTL0 -> INTF1 -> DSI0) with live VIG0 QoS/LUT/CDP/CLK inheritance,
//     same-layout fast-flip, 3-stage preparing->armed->shown busy tracking,
//     dynamic 120/90/60 Hz NT37705 DCS refresh switching, and INTF1 frameCounter.
//   - No single-layer rotated CPU fallback in multi-layer mode.
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <kern/clock.h>
#include <kern/thread_call.h>
#include <libkern/libkern.h>
#include <mach/vm_param.h>
#include <pexpert/pexpert.h>
#include "PongMacDisplayMode.h"
#include "NativeDpuBackend.h"
#include "ArmSmmu4KProgram.h"
#include "../drivers/PongPower/PongPlatformResources.h"

extern "C" void pong_boot_checkpoint(const char *) __attribute__((weak_import));
extern "C" IOReturn armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *);
extern "C" IOReturn armcpu_spi_mask(uint32_t, bool);
extern "C" void flush_dcache64(addr64_t addr, unsigned count, int phys);
extern "C" void native_adreno_scanout_released(void) __attribute__((weak_import));
extern "C" void pong_backlight_set_dark(bool) __attribute__((weak_import));
extern "C" volatile uint32_t sheng_system_sleeping;
static IOReturn pongSleepWake(void *, void *, UInt32 msg, IOService *, void *, vm_size_t) {
    switch (msg) {
    case kIOMessageSystemWillSleep:
        __atomic_store_n(&sheng_system_sleeping, 1u, __ATOMIC_RELEASE);
        if (&pong_backlight_set_dark) pong_backlight_set_dark(true);
        IOLog("Pong sleep: entering (governors quiesced, panel darkened)\n");
        break;
    case kIOMessageSystemWillNotSleep:
    case kIOMessageSystemHasPoweredOn:
        __atomic_store_n(&sheng_system_sleeping, 0u, __ATOMIC_RELEASE);
        if (&pong_backlight_set_dark) pong_backlight_set_dark(false);
        IOLog("Pong sleep: %s (governors resumed)\n",
              msg == kIOMessageSystemWillNotSleep ? "cancelled" : "woke");
        break;
    default:
        break;
    }
    return kIOReturnSuccess;
}

extern "C" volatile uint32_t native_ufs_dpu_state = 0;

namespace {
constexpr uint32_t PageBytes = 4096U;
constexpr uint32_t SplashBase = 0xb8000000U;
constexpr uint32_t SplashMapBase = 0xb8000000U;
constexpr uint32_t SplashMapBlocks = 24U; // 24 * 2 MiB = 48 MiB (>= SplashBytes)

// Dedicated display SMMU stage-1 slot window: 12 slots * 64 MiB = 768 MiB (0x10000000..0x3fffffff).
constexpr uint32_t SlotCount = native_dpu::kMaxDirectSlots; // 12
constexpr uint32_t SlotBytes = 0x04000000U;                 // 64 MiB
constexpr uint32_t SlotPages = SlotBytes / PageBytes;       // 16384
constexpr uint32_t SlotL3Count = SlotPages / 512U;          // 32 L3 tables per slot
constexpr uint32_t SlotIovaBase = 0x10000000U;
constexpr uint16_t DisplayAsid = 0x0103U;

constexpr uint32_t DisplaySid = 0x2800U, DisplayMask = 0x402U;
constexpr uint32_t CtlBase = 0x16000U, CtlCount = 6U, FetchActive = 0xfcU;
constexpr uint32_t CtlPrepare = 0xd0U, CtlStatus = 0x64U, CtlFlush = 0x18U, CtlStart = 0x1cU;
constexpr uint32_t CtlBorderEn = 1U << 24;
constexpr uint32_t CtlFlushLm0 = 1U << 6, CtlFlushCtl = 1U << 17, CtlFlushIntfSummary = 1U << 31;
constexpr uint32_t InterfaceActive = 0xf4U, InterfaceFlush = 0x110U;
constexpr uint32_t MixerBase = 0x45000U, MixerOpMode = 0x00U, MixerSize = 0x04U, MixerBorder0 = 0x08U, MixerBorder1 = 0x10U;
constexpr uint32_t BlendFirst = 0x20U, BlendStep = 0x18U, BlendStages = 11U;
constexpr uint32_t BlendOpOpaque = 0x00000100U;
constexpr uint32_t BlendOpPremul = 0x00000600U;
constexpr uint32_t BlendConstOpaque = 0x00ff0000U;

constexpr uint32_t PanelInterface = 0x36000U, PanelInterfaceMask = 1U << 1, InterfaceMux = 0x25cU;
constexpr uint32_t InterfaceFrameCount = 0xacU;
constexpr uint32_t InterfaceAutoRefresh = 0x2b4U;
constexpr uint32_t TearVsync = 0x288U, TearWriteCount = 0x290U;
constexpr uint32_t AutoRefreshEnable = 1U << 31;
constexpr uint32_t MdpTop = 0x1000U, DsppDebugControl = 0x348U, DsppDebugStatus = 0x34cU, PeripheralDebugControl = 0x418U;
constexpr uint32_t Intf1AutoRefreshTest = (64U << 4) | (2U << 1) | 1U, AutoRefreshActive = 1U << 7;
constexpr uint32_t InterfaceUnderflow = 1U << 26, MdssInterrupt = 115U, MdssInterruptStatus = 0x10U;
constexpr uint32_t InterruptEnable = 0x1010U, InterruptStatus = 0x1014U, InterruptClear = 0x1018U;
constexpr uint32_t InterruptStatus2 = 0x100cU;

constexpr uint32_t DsiControl = 0x04U, DsiStatus = 0x08U, DsiFifo = 0x0cU, DsiInterrupt = 0x110U;
constexpr uint32_t DsiStream0Control = 0x58U, DsiStream0Total = 0x5cU, DsiStreamCompression = 0x2a8U;
constexpr uint32_t DsiCommandEnabled = 5U, DsiMdpBusy = 1U << 2;
constexpr uint32_t DsiStreamDone = 1U << 10, DsiStreamEnabled = DsiStreamDone << 1;
constexpr uint32_t DsiDmaBusy = 1U << 1, DsiDmaDone = 1U, DsiBtaDone = 1U << 20, DsiErrorPending = 1U << 24;
constexpr uint32_t DsiDmaControl = 0x3cU, DsiDmaLength = 0x4cU, DsiTriggerControl = 0x84U, DsiDmaTrigger = 0x90U;
constexpr uint32_t DsiPatternControl = 0x15cU, DsiPatternData = 0x17cU, DsiFifoReset = 0x1ecU;
constexpr uint32_t DsiIrqEnableMask = (1U << 1) | (1U << 9) | (1U << 11) | (1U << 13) | (1U << 15) |
    (1U << 17) | (1U << 19) | (1U << 21) | (1U << 25);
constexpr uint32_t DsiFifoFaults = (1U << 7) | 0xcccc0000U;
constexpr uint32_t DsiLatched = 1U | (1U << 8) | DsiStreamDone | (1U << 12) | (1U << 14) | (1U << 16) |
    (1U << 18) | DsiBtaDone | DsiErrorPending;
constexpr uint32_t FaultBits = 0xc00001feU;
constexpr uint32_t AutoRefreshStableMs = 25U, AutoRefreshTimeoutMs = 1000U, TransferTimeoutMs = 45U;

// SSPP offsets relative to pipe base (VIG0..3 = 0x5000..0xb000, DMA0..3 = 0x25000..0x2b000).
constexpr uint32_t SsppSrcSize = 0x00U;
constexpr uint32_t SsppSrcImgSize = 0x04U;
constexpr uint32_t SsppSrcXy = 0x08U;
constexpr uint32_t SsppOutSize = 0x0cU;
constexpr uint32_t SsppOutXy = 0x10U;
constexpr uint32_t SsppSrc0Addr = 0x14U;
constexpr uint32_t SsppSrcYstride0 = 0x24U;
constexpr uint32_t SsppSrcFormat = 0x30U;
constexpr uint32_t SsppSrcUnpackPat = 0x34U;
constexpr uint32_t SsppSrcOpMode = 0x38U;
constexpr uint32_t SsppFetchConfig = 0x48U;
constexpr uint32_t SsppDangerLut = 0x60U;
constexpr uint32_t SsppSafeLut = 0x64U;
constexpr uint32_t SsppQosCtrl = 0x6cU;
constexpr uint32_t SsppCreqLut0 = 0x74U;
constexpr uint32_t SsppCreqLut1 = 0x78U;
constexpr uint32_t SsppCdpCntl = 0x130U;
constexpr uint32_t SsppSwPixExtC0Lr = 0x100U, SsppSwPixExtC0Tb = 0x104U, SsppSwPixExtC0Req = 0x108U;
constexpr uint32_t SsppSwPixExtC1Lr = 0x110U, SsppSwPixExtC1Tb = 0x114U, SsppSwPixExtC1Req = 0x118U;
constexpr uint32_t SsppSwPixExtC3Lr = 0x120U, SsppSwPixExtC3Tb = 0x124U, SsppSwPixExtC3Req = 0x128U;
constexpr uint32_t SsppClkCtrl = 0x330U;
constexpr uint32_t SsppScalerBase = 0x0a00U;
constexpr uint32_t QseedHwVersion = SsppScalerBase + 0x00U;
constexpr uint32_t QseedOpMode = SsppScalerBase + 0x04U;
constexpr uint32_t QseedPhaseStepYH = SsppScalerBase + 0x10U;
constexpr uint32_t QseedPhaseStepYV = SsppScalerBase + 0x14U;
constexpr uint32_t QseedPhaseStepUvH = SsppScalerBase + 0x18U;
constexpr uint32_t QseedPhaseStepUvV = SsppScalerBase + 0x1cU;
constexpr uint32_t QseedPreload = SsppScalerBase + 0x20U;
constexpr uint32_t QseedSrcSizeYRgbA = SsppScalerBase + 0x40U;
constexpr uint32_t QseedSrcSizeUv = SsppScalerBase + 0x44U;
constexpr uint32_t QseedDstSize = SsppScalerBase + 0x48U;
constexpr uint32_t QseedPhaseInitYH = SsppScalerBase + 0x90U;
constexpr uint32_t QseedPhaseInitYV = SsppScalerBase + 0x94U;
constexpr uint32_t QseedPhaseInitUvH = SsppScalerBase + 0x98U;
constexpr uint32_t QseedPhaseInitUvV = SsppScalerBase + 0x9cU;

// CTL_LAYER registers for LM0..3
constexpr uint32_t CtlLayer0 = 0x00U;
constexpr uint32_t CtlLayer0Ext = 0x40U;
constexpr uint32_t CtlLayer0Ext2 = 0x70U;
constexpr uint32_t CtlLayer0Ext3 = 0xa0U;
constexpr uint32_t CtlLayer0Ext4 = 0xb8U;

// SMMU context bank registers (relative to selected CB base)
constexpr uint32_t CbFsr = 0x58U;
constexpr uint32_t CbFarLo = 0x60U;
constexpr uint32_t CbFarHi = 0x64U;
constexpr uint32_t CbFsynr0 = 0x68U;
constexpr uint32_t CbTlbiall = 0x618U;
constexpr uint32_t CbTlbsync = 0x7f0U;
constexpr uint32_t CbTlbstatus = 0x7f4U;

struct Pipe {
    uint32_t offset, flush, layerRegister, layerShift, layerMask, fetchBit;
};
constexpr Pipe Pipes[] = {
    {0x5000U,  1U << 0,  0, 0,  7U, 1U << 16}, // VIG0
    {0x7000U,  1U << 1,  0, 3,  7U, 1U << 17}, // VIG1
    {0x9000U,  1U << 2,  0, 6,  7U, 1U << 18}, // VIG2
    {0xb000U,  1U << 18, 0, 26, 7U, 1U << 19}, // VIG3
    {0x25000U, 1U << 11, 0, 18, 7U, 1U << 0},  // DMA0
    {0x27000U, 1U << 12, 0, 21, 7U, 1U << 1},  // DMA1
    {0x29000U, 1U << 24, 2, 0,  15U, 1U << 2}, // DMA2
    {0x2b000U, 1U << 25, 2, 4,  15U, 1U << 3}, // DMA3
};
constexpr unsigned int PipeCount = sizeof(Pipes) / sizeof(Pipes[0]);
constexpr unsigned int MaxHwLayers = native_dpu::kMaxLayers; // 4 (VIG0..3)

struct Vig0Snapshot {
    uint32_t srcFormat = 0x000237ffU;
    uint32_t unpackPat = 0x03020001U;
    uint32_t opMode = 0U;
    uint32_t fetchCfg = 0U;
    uint32_t dangerLut = 0U;
    uint32_t safeLut = 0U;
    uint32_t qosCtrl = 0U;
    uint32_t creq0 = 0U;
    uint32_t creq1 = 0U;
    uint32_t cdpCntl = 0U;
    uint32_t clkCtrl = 0U;
};

struct PageTableMem {
    IOBufferMemoryDescriptor *desc = nullptr;
    uint64_t *va = nullptr;
    uint64_t pa = 0;
    size_t bytes = 0;

    bool alloc(size_t size) {
        desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPhysicallyContiguous), size, 0xfffffffffULL);
        if (!desc) {
            IOLog("Pong DPU PT alloc FAIL: inTaskWithPhysicalMask returned NULL (size=%zu)\n", size);
            return false;
        }
        desc->prepare(kIODirectionInOut);
        pa = desc->getPhysicalSegment(0, nullptr, kIOMemoryMapperNone);
        va = reinterpret_cast<uint64_t *>(desc->getBytesNoCopy());
        bytes = size;
        if (!pa || !va || (pa & 4095ULL) || pa >= (1ULL << 36)) {
            IOLog("Pong DPU PT alloc FAIL: bad seg size=%zu pa=%#llx va=%p\n", size, (unsigned long long)pa, va);
            free();
            return false;
        }
        memset(va, 0, bytes);
        flush_dcache64(reinterpret_cast<addr64_t>(va), static_cast<unsigned>(bytes), 0);
        __asm__ volatile("dsb sy" ::: "memory");
        return true;
    }

    void free() {
        if (desc) {
            desc->complete();
            desc->release();
            desc = nullptr;
        }
        va = nullptr;
        pa = 0;
        bytes = 0;
    }
};

// 3-stage preparing -> armed -> shown scanout busy tracking (aligned with ShengDpu9Backend).
struct BusyTracker {
    native_dpu::SurfaceKey shown[MaxHwLayers] = {};
    native_dpu::SurfaceKey armed[MaxHwLayers] = {};
    native_dpu::SurfaceKey preparing[MaxHwLayers] = {};
    uint32_t shownCount = 0, armedCount = 0, preparingCount = 0;

    static bool matchKey(const native_dpu::SurfaceKey &k, uint64_t query) {
        if (!query) return false;
        return k.first == query || k.middle == query ||
               k.last == query || k.anchorPa == query;
    }
    bool isBusy(uint64_t key) const {
        for (uint32_t i = 0; i < shownCount; ++i) if (matchKey(shown[i], key)) return true;
        for (uint32_t i = 0; i < armedCount; ++i) if (matchKey(armed[i], key)) return true;
        for (uint32_t i = 0; i < preparingCount; ++i) if (matchKey(preparing[i], key)) return true;
        return false;
    }
    void setPreparing(const native_dpu::SurfaceKey *keys, uint32_t count) {
        preparingCount = count < MaxHwLayers ? count : MaxHwLayers;
        for (uint32_t i = 0; i < preparingCount; ++i) preparing[i] = keys[i];
    }
    void arm(const native_dpu::SurfaceKey *keys, uint32_t count) {
        armedCount = count < MaxHwLayers ? count : MaxHwLayers;
        for (uint32_t i = 0; i < armedCount; ++i) armed[i] = keys[i];
        preparingCount = 0;
    }
    bool promoteArmedToShown() {
        const bool hadShown = (shownCount > 0);
        shownCount = armedCount;
        for (uint32_t i = 0; i < armedCount; ++i) shown[i] = armed[i];
        armedCount = 0;
        return hadShown;
    }
    bool clearAll() {
        const bool had = (shownCount > 0 || armedCount > 0 || preparingCount > 0);
        shownCount = armedCount = preparingCount = 0;
        return had;
    }
    uint32_t copyActive(native_dpu::SurfaceKey *out, uint32_t maxKeys) const {
        uint32_t n = 0;
        auto push = [&](const native_dpu::SurfaceKey *src, uint32_t count) {
            for (uint32_t i = 0; i < count && n < maxKeys; ++i) {
                if (src[i].first) out[n++] = src[i];
            }
        };
        push(shown, shownCount);
        push(armed, armedCount);
        push(preparing, preparingCount);
        return n;
    }
};

IOMemoryMap *mdpMap, *dsiMap, *smmuMap;
volatile uint32_t *mdp, *dsi, *smmu, *context;
uint32_t ctl, pipeMask, flushMask, doneMask, selectedBank, selectedStream;
uint32_t smmuContextOffset, smmuBytes;
uint32_t interfaceMux, completionStatus, completedFrames;
uint32_t inheritedAutoRefresh, inheritedTear, inheritedWriteCount;
uint32_t scanoutStages[4];
unsigned int panelHz = PongMacDisplayMode::DefaultHz;
uint64_t deadline, autoRefreshStableAfter;
bool pending, started, failed, watchDsi, autoDraining, manualMode, recoveredDsi;
bool smmuStage1Active, backendStarted, backendBlanked;
bool initedPipes[MaxHwLayers];
bool pipeScaled[MaxHwLayers];
struct ViewportRect { uint32_t dx, dy, dw, dh; bool active; };
ViewportRect gViewport;
uint32_t activePipeMask, lastBorder0, lastBorder1;
bool hasBorderApplied;
Vig0Snapshot vig0Qos;
BusyTracker gBusy;
IOLock *gHwLock;
IOLock *gSmmuMapLock;
bool dsiDisplayLeaseHeld;
uint32_t gLoggedRejects, gLoggedFaults, gLoggedPresents, gLoggedMl2Presents, gLoggedScaledPresents, gLoggedVp, gLoggedPresentFail, gLoggedIncomplete;

PageTableMem gL1, gL2Slots, gL2Splash, gSlotL3[SlotCount];
uint32_t gSlotMappedPages[SlotCount];

thread_call_t completeCall;
void (*completeHook)(void *);
void *completeHookCtx;

uint32_t read(volatile uint32_t *base, uint32_t offset)
{
    const uint32_t value = base[offset / sizeof(*base)];
    __asm__ volatile("dmb oshld" ::: "memory");
    return value;
}

void write(volatile uint32_t *base, uint32_t offset, uint32_t value)
{
    base[offset / sizeof(*base)] = value;
    __asm__ volatile("dmb oshst" ::: "memory");
}

void flushRange(const void *va, size_t bytes)
{
    if (!va || !bytes) return;
    flush_dcache64(reinterpret_cast<addr64_t>(va), static_cast<unsigned>(bytes), 0);
    __asm__ volatile("dsb sy" ::: "memory");
}

IOMemoryMap *map(uint64_t base, uint64_t length, IOOptionBits options = kIOMapInhibitCache)
{
    auto *memory = IODeviceMemory::withRange(base, length);
    if (!memory) return nullptr;
    auto *mapping = memory->map(kIOMapAnywhere | options);
    memory->release();
    return mapping;
}

void record(const char *message)
{
    IOLog("%s\n", message);
    if (&pong_boot_checkpoint) pong_boot_checkpoint(message);
}

void completeCallRun(thread_call_param_t, thread_call_param_t)
{
    if (auto *hook = __atomic_load_n(&completeHook, __ATOMIC_ACQUIRE)) {
        hook(__atomic_load_n(&completeHookCtx, __ATOMIC_RELAXED));
    }
}

void displayInterrupt(void *)
{
    const uint32_t status = read(mdp, InterruptStatus) & (doneMask | InterfaceUnderflow);
    if (!status) return;
    write(mdp, InterruptClear, status);
    write(mdp, InterruptEnable, read(mdp, InterruptEnable) & ~status);
    __atomic_fetch_or(&completionStatus, status, __ATOMIC_RELEASE);
    if (auto *call = __atomic_load_n(&completeCall, __ATOMIC_ACQUIRE)) {
        if (__atomic_load_n(&completeHook, __ATOMIC_ACQUIRE)) thread_call_enter(call);
    }
}

void logSmmuFaultIfAny(const char *where)
{
    if (!context) return;
    const uint32_t fsr = read(context, CbFsr);
    if (!(fsr & FaultBits)) return;
    if (gLoggedFaults++ < 8) {
        IOLog("Pong DPU SMMU FAULT (%s): CB%u FSR=%#x FAR=%#x:%08x FSYNR0=%#x\n",
              where, selectedBank, fsr, read(context, CbFarHi), read(context, CbFarLo), read(context, CbFsynr0));
    }
}

void displayState(const char *event, uint32_t status)
{
    IOLog("Pong DPU %s: ctl=%#x flush=%#x start=%#x ctl_status=%#x intf=%#x mux=%#x "
          "irq=%#x irq2=%#x observed=%#x frame=%u line=%u smmu=%#x dsi=%#x dsi_irq=%#x fifo=%#x auto=%#x\n",
          event, ctl, read(mdp, ctl + CtlFlush), read(mdp, ctl + CtlStart), read(mdp, ctl + CtlStatus),
          read(mdp, ctl + InterfaceActive), read(mdp, PanelInterface + InterfaceMux),
          read(mdp, InterruptStatus), read(mdp, InterruptStatus2), status,
          read(mdp, PanelInterface + 0xac), read(mdp, PanelInterface + 0xb0), read(context, CbFsr),
          read(dsi, DsiStatus), read(dsi, DsiInterrupt), read(dsi, DsiFifo),
          read(mdp, PanelInterface + InterfaceAutoRefresh));
}

void measureRefresh()
{
    const uint64_t start = mach_absolute_time();
    const uint32_t first = read(mdp, PanelInterface + InterfaceFrameCount);
    IOSleep(200);
    const uint32_t frames = read(mdp, PanelInterface + InterfaceFrameCount) - first;
    uint64_t elapsed = 0;
    absolutetime_to_nanoseconds(mach_absolute_time() - start, &elapsed);
    const uint64_t measured = elapsed ? (uint64_t(frames) * NSEC_PER_SEC + elapsed / 2) / elapsed : 0;
    constexpr unsigned int modes[] = {60, 90, 120};
    bool matched = false;
    for (const unsigned int hz : modes) {
        if (measured + 8 < hz || measured > hz + 8) continue;
        panelHz = hz;
        matched = true;
        break;
    }
    IOLog("Pong DPU mode: panel=%ux%u pitch=%u stream0=%#x/%#x dsc=%#x refresh=%uHz %s (rate=%lluHz)\n",
          PongMacDisplayMode::Width, PongMacDisplayMode::Height, PongMacDisplayMode::Pitch,
          read(dsi, DsiStream0Control), read(dsi, DsiStream0Total), read(dsi, DsiStreamCompression),
          panelHz, matched ? "from INTF1 frame count" : "fallback", (unsigned long long)measured);
}

bool controlIdle()
{
    return !(read(mdp, ctl + CtlFlush) || (read(mdp, ctl + CtlStart) & 1U));
}

bool commandIdle()
{
    return controlIdle() && !(read(dsi, DsiStatus) & DsiMdpBusy);
}

uint32_t autoRefreshStatus()
{
    const uint32_t peripheral = read(mdp, MdpTop + PeripheralDebugControl);
    const uint32_t dspp = read(mdp, MdpTop + DsppDebugControl);
    write(mdp, MdpTop + PeripheralDebugControl, Intf1AutoRefreshTest);
    write(mdp, MdpTop + DsppDebugControl, 0x7001U);
    const uint32_t status = read(mdp, MdpTop + DsppDebugStatus);
    write(mdp, MdpTop + PeripheralDebugControl, peripheral);
    write(mdp, MdpTop + DsppDebugControl, dspp);
    return status;
}

bool advanceManualMode()
{
    if (manualMode) return !(read(mdp, PanelInterface + InterfaceAutoRefresh) & AutoRefreshEnable);
    if (!autoDraining) {
        inheritedAutoRefresh = read(mdp, PanelInterface + InterfaceAutoRefresh);
        if (!(inheritedAutoRefresh & AutoRefreshEnable)) {
            manualMode = true;
            return true;
        }
        inheritedTear = read(mdp, PanelInterface + TearVsync);
        inheritedWriteCount = read(mdp, PanelInterface + TearWriteCount);
        write(mdp, PanelInterface + InterfaceAutoRefresh, inheritedAutoRefresh & ~AutoRefreshEnable);
        autoDraining = true;
        autoRefreshStableAfter = 0;
        return false;
    }
    const bool idle = commandIdle() && !(read(mdp, PanelInterface + InterfaceAutoRefresh) & AutoRefreshEnable) &&
        !(autoRefreshStatus() & AutoRefreshActive);
    if (!idle) {
        autoRefreshStableAfter = 0;
        return false;
    }
    const uint64_t now = mach_absolute_time();
    if (!autoRefreshStableAfter) {
        clock_interval_to_deadline(AutoRefreshStableMs, NSEC_PER_MSEC, &autoRefreshStableAfter);
        return false;
    }
    if (now < autoRefreshStableAfter) return false;
    manualMode = true;
    autoDraining = false;
    IOLog("Pong DPU: inherited automatic refresh %#x drained, TE=%#x write_line=%u status=%#x\n",
          inheritedAutoRefresh, read(mdp, PanelInterface + TearVsync),
          read(mdp, PanelInterface + TearWriteCount), autoRefreshStatus());
    return true;
}

bool drainAutoRefreshBlocking(uint32_t timeoutMs)
{
    uint64_t end = 0;
    clock_interval_to_deadline(timeoutMs, NSEC_PER_MSEC, &end);
    while (!advanceManualMode()) {
        if (mach_absolute_time() >= end) return false;
        IOSleep(2);
    }
    return true;
}

bool recoverDsiUnderrun()
{
    if (recoveredDsi || !(read(dsi, DsiFifo) & DsiFifoFaults) || !(read(dsi, DsiStatus) & DsiMdpBusy)) return false;
    write(dsi, DsiFifoReset, 1);
    IODelay(1);
    write(dsi, DsiFifoReset, 0);
    if (!commandIdle()) return false;
    recoveredDsi = true;
    IOLog("Pong DPU: cleared stalled DSI0 FIFO after underflow\n");
    return true;
}

struct DsiPacket { uint32_t count; uint32_t words[4]; };
bool sendTimingPacketLocked(const DsiPacket &pkt, bool &retainLease)
{
    uint64_t end = 0;
    clock_interval_to_deadline(50, kMillisecondScale, &end);
    while (read(dsi, DsiStatus) & (DsiDmaBusy | DsiMdpBusy)) {
        if (mach_absolute_time() >= end) return false;
        IODelay(20);
    }
    if ((read(dsi, DsiPatternControl) & 1u) || !(read(dsi, DsiControl) & 1u) ||
        (read(dsi, DsiInterrupt) & DsiErrorPending)) return false;
    const uint32_t savedControl = read(dsi, DsiControl);
    const uint32_t savedDma = read(dsi, DsiDmaControl);
    const uint32_t savedLen = read(dsi, DsiDmaLength);
    const uint32_t savedTrig = read(dsi, DsiTriggerControl);
    const uint32_t savedPat = read(dsi, DsiPatternControl);
    write(dsi, DsiControl, savedControl | (1u << 2));
    write(dsi, DsiInterrupt, (read(dsi, DsiInterrupt) & DsiIrqEnableMask) | DsiDmaDone | DsiBtaDone);
    write(dsi, DsiTriggerControl, (savedTrig & ~0xfu) | 4u);
    write(dsi, DsiPatternControl, (3u << 16) | 6u);
    for (uint32_t i = 0; i < pkt.count; ++i) write(dsi, DsiPatternData, pkt.words[i]);
    if (pkt.count & 1u) write(dsi, DsiPatternData, 0u);
    uint32_t dmaCtrl = savedDma & ~((3u << 30) | (1u << 29) | (1u << 26) | (1u << 24));
    dmaCtrl |= (1u << 28) | (1u << 26);
    write(dsi, DsiDmaControl, dmaCtrl);
    write(dsi, DsiDmaLength, pkt.count * 4u);
    write(dsi, DsiDmaTrigger, 1u);
    clock_interval_to_deadline(50, kMillisecondScale, &end);
    bool done = false, err = false;
    do {
        const uint32_t irq = read(dsi, DsiInterrupt);
        err = (irq & DsiErrorPending) != 0;
        done = (irq & DsiDmaDone) && !(read(dsi, DsiStatus) & DsiDmaBusy);
        if (err || done) break;
        IODelay(20);
    } while (mach_absolute_time() < end);
    if (read(dsi, DsiStatus) & DsiDmaBusy) {
        retainLease = true;
        return false;
    }
    write(dsi, DsiInterrupt, (read(dsi, DsiInterrupt) & DsiIrqEnableMask) | DsiDmaDone | DsiBtaDone);
    write(dsi, DsiPatternControl, 0u);
    write(dsi, DsiFifoReset, 1u);
    IODelay(1);
    write(dsi, DsiFifoReset, 0u);
    write(dsi, DsiDmaControl, savedDma);
    write(dsi, DsiDmaLength, savedLen);
    write(dsi, DsiTriggerControl, savedTrig);
    write(dsi, DsiPatternControl, savedPat);
    write(dsi, DsiControl, savedControl);
    return done && !err;
}

bool matchPipes(const PE_Video &video, uint32_t candidate, uint32_t &mask, uint32_t &flush, uint32_t &done,
                uint32_t (&stages)[4])
{
    mask = flush = done = 0;
    const uint32_t fetch = read(mdp, candidate + FetchActive);
    const uint32_t mode = read(mdp, candidate + 0x14);
    const uint32_t intf = read(mdp, candidate + InterfaceActive);
    IOLog("Pong DPU CTL %#x: lm0=%#x lm1=%#x lm2=%#x lm3=%#x fetch=%#x top=%#x intf=%#x\n",
          candidate, read(mdp, candidate), read(mdp, candidate + 4), read(mdp, candidate + 8),
          read(mdp, candidate + 12), fetch, mode, intf);
    if ((mode & (7U << 15)) != (1U << 17) || intf != PanelInterfaceMask || read(mdp, candidate + 0xec)) return false;
    const uint32_t mux = read(mdp, PanelInterface + InterfaceMux) & 0xf000f;
    if ((mux & 0xf) >= 4 || ((mux >> 16) != 0 && (mux >> 16) != 15)) {
        IOLog("Pong DPU: unsupported INTF1 ping-pong mux %#x\n", mux);
        return false;
    }
    uint32_t widths[2] = {}, starts[2] = {};
    unsigned int segments = 0;
    for (unsigned int mixer = 0; mixer != 6; ++mixer) {
        uint32_t layers[] = {read(mdp, candidate + (mixer == 5 ? 0x24 : 4 * mixer)) & ~0x01000000U,
                             read(mdp, candidate + 0x40 + 4 * mixer), read(mdp, candidate + 0x70 + 4 * mixer),
                             read(mdp, candidate + 0xa0 + 4 * mixer), read(mdp, candidate + 0xb8 + 4 * mixer)};
        if (!(layers[0] | layers[1] | layers[2] | layers[3] | layers[4])) continue;
        unsigned int pipeIndex = PipeCount;
        uint32_t stage = 0;
        for (unsigned int index = 0; index != PipeCount; ++index) {
            const auto &pipe = Pipes[index];
            const uint32_t field = pipe.layerMask << pipe.layerShift;
            if (!(layers[pipe.layerRegister] & field)) continue;
            if (pipeIndex != PipeCount || (mask & (1U << index))) return false;
            pipeIndex = index;
            stage = (layers[pipe.layerRegister] & field) >> pipe.layerShift;
            layers[pipe.layerRegister] &= ~field;
        }
        if (pipeIndex == PipeCount || segments == 2 || mixer >= 4 ||
            stage > BlendStages + 1 || (layers[0] | layers[1] | layers[2] | layers[3] | layers[4])) return false;
        const auto &pipe = Pipes[pipeIndex];
        const uint32_t extent = read(mdp, pipe.offset), offset = read(mdp, pipe.offset + 8);
        const uint32_t format = read(mdp, pipe.offset + 0x30), order = read(mdp, pipe.offset + 0x34);
        const uint32_t addr = read(mdp, pipe.offset + 0x14), stride = read(mdp, pipe.offset + 0x24);
        IOLog("Pong DPU pipe %#x: lm%u xy=%#x size=%#x fmt=%#x unpack=%#x addr=%#x stride=%#x\n",
              pipe.offset, mixer, offset, extent, format, order, addr, stride);
        if (addr != video.v_baseAddr || stride != video.v_rowBytes || offset >= video.v_width ||
            (extent >> 16) != video.v_height || !(extent & 0xffff) || (extent & 0xffff) > video.v_width - offset ||
            (format & 0xfffdfeffU) != 0x000036ffU || order != 0x03020001 ||
            (read(mdp, pipe.offset + 0x38) & 1) || read(mdp, pipe.offset + 0x170) ||
            read(mdp, pipe.offset + 0x0c) != extent) return false;
        const uint32_t mixerExtent = read(mdp, MixerBase + mixer * PageBytes + MixerSize);
        if (mixerExtent == extent) {
            stages[mixer] = stage;
        } else {
            IOLog("Pong DPU LM%u: inherited output size %#x differs from pipe %#x, blend kept\n",
                  mixer, mixerExtent, extent);
        }
        starts[segments] = offset;
        widths[segments++] = extent & 0xffff;
        mask |= 1U << pipeIndex;
        flush |= pipe.flush | (1U << (6 + mixer));
    }
    const unsigned int left = starts[0] ? 1 : 0;
    const unsigned int right = left ^ 1;
    const bool coversDisplay = segments == 1 ? !starts[0] && widths[0] == video.v_width :
        segments == 2 && !starts[left] && starts[right] == widths[left] && widths[0] + widths[1] == video.v_width;
    done = 1U << (8 + (mux & 0xf));
    return coversDisplay && !(read(mdp, InterruptEnable) & (done | InterfaceUnderflow)) &&
           !read(mdp, candidate + CtlFlush) && !(read(mdp, candidate + CtlStart) & 1);
}

bool displayStreamBypassed()
{
    return !(read(context, 0) & 1) && !(read(context, CbFsr) & FaultBits) &&
        read(smmu, 0x800 + 4 * selectedStream) == (0x80000000U | (DisplayMask << 16) | DisplaySid) &&
        (read(smmu, 0xc00 + 4 * selectedStream) & 0x300ff) == selectedBank;
}

bool findContext()
{
    const uint32_t id0 = read(smmu, 0x20), id1 = read(smmu, 0x24);
    const unsigned int banks = id1 & 255, groups = id0 & 255;
    const unsigned int globalPages = 1U << (((id1 >> 28) & 7) + 1);
    if (!(id0 & (1U << 30)) || (id1 >> 31) || !banks || banks > 78 || !groups || groups > 120 ||
        (globalPages + banks) * PageBytes > 0x100000) return false;
    unsigned int found = groups;
    for (unsigned int slot = 0; slot != groups; ++slot) {
        const uint32_t smr = read(smmu, 0x800 + 4 * slot);
        if (!(smr >> 31)) continue;
        const uint32_t mask = (smr >> 16) & 0x7fff;
        if (((smr ^ DisplaySid) & 0xffff & ~(mask | DisplayMask)) != 0) continue;
        const uint32_t route = read(smmu, 0xc00 + 4 * slot);
        IOLog("Pong DPU SMMU: slot=%u smr=%#x route=%#x\n", slot, smr, route);
        if (found != groups || (smr & 0xffff) != DisplaySid || mask != DisplayMask ||
            (route & 0x30000) || (route & 255) >= banks) return false;
        found = slot;
        selectedBank = route & 255;
    }
    if (found == groups) return false;
    for (unsigned int slot = 0; slot != groups; ++slot) {
        if (slot == found || !(read(smmu, 0x800 + 4 * slot) >> 31)) continue;
        if ((read(smmu, 0xc00 + 4 * slot) & 0x300ff) == selectedBank) return false;
    }
    if ((read(smmu, 0x1000 + 4 * selectedBank) & 0x30000) != 0x10000 ||
        !(read(smmu, 0x1800 + 4 * selectedBank) & 1)) return false;
    selectedStream = found;
    smmuContextOffset = (globalPages + selectedBank) * PageBytes;
    smmuBytes = 0x100000U;
    context = smmu + smmuContextOffset / sizeof(*smmu);
    return displayStreamBypassed();
}

int dpuSmmuRead32(void *, size_t off, uint32_t *out)
{
    if (!smmu || off + 4 > smmuBytes || (off & 3)) return -1;
    *out = read(smmu, static_cast<uint32_t>(off));
    return 0;
}
int dpuSmmuRead64(void *, size_t off, uint64_t *out)
{
    if (!smmu || off + 8 > smmuBytes || (off & 7)) return -1;
    const volatile uint64_t *p = reinterpret_cast<volatile uint64_t *>(reinterpret_cast<volatile uint8_t *>(smmu) + off);
    *out = *p;
    __asm__ volatile("dmb oshld" ::: "memory");
    return 0;
}
int dpuSmmuWrite32(void *, size_t off, uint32_t val)
{
    if (!smmu || off + 4 > smmuBytes || (off & 3)) return -1;
    write(smmu, static_cast<uint32_t>(off), val);
    return 0;
}
int dpuSmmuWrite64(void *, size_t off, uint64_t val)
{
    if (!smmu || off + 8 > smmuBytes || (off & 7)) return -1;
    volatile uint64_t *p = reinterpret_cast<volatile uint64_t *>(reinterpret_cast<volatile uint8_t *>(smmu) + off);
    *p = val;
    __asm__ volatile("dmb oshst" ::: "memory");
    return 0;
}
int dpuSmmuBarrier(void *)
{
    __asm__ volatile("dsb sy" ::: "memory");
    return 0;
}

void tlbInvalidateAllLocked()
{
    write(context, CbTlbiall, 0U);
    __asm__ volatile("dsb sy" ::: "memory");
    write(context, CbTlbsync, 0U);
    __asm__ volatile("dsb sy" ::: "memory");
    for (unsigned i = 0; i < 10000U; ++i) {
        if (!(read(context, CbTlbstatus) & 1U)) return;
        IODelay(1);
    }
    IOLog("Pong DPU SMMU: TLBSYNC timeout on CB%u\n", selectedBank);
}

bool setupSmmuStage1()
{
    if (smmuStage1Active) return true;
    if (!gL1.alloc(PageBytes) || !gL2Slots.alloc(PageBytes) || !gL2Splash.alloc(PageBytes)) {
        record("Pong DPU SMMU FAIL: L1/L2 page table alloc failed");
        return false;
    }
    for (unsigned s = 0; s < SlotCount; ++s) {
        if (!gSlotL3[s].alloc(SlotL3Count * PageBytes)) {
            record("Pong DPU SMMU FAIL: slot L3 page table alloc failed");
            return false;
        }
        const uint32_t l2BaseIdx = (SlotIovaBase + s * SlotBytes) >> 21; // 128..511
        for (unsigned t = 0; t < SlotL3Count; ++t) {
            const uint64_t l3Pa = gSlotL3[s].pa + uint64_t(t) * PageBytes;
            gL2Slots.va[l2BaseIdx + t] = (l3Pa & 0x0000000ffffff000ULL) | 0x3ULL;
        }
    }
    // L1[0]: 0x00000000..0x3fffffff -> L2Slots (IOSurface slots 0..11 @ 0x10000000..0x3fffffff)
    gL1.va[0] = (gL2Slots.pa & 0x0000000ffffff000ULL) | 0x3ULL;
    // L2Splash covers 0x80000000..0xbfffffff; identity-map SplashBase (0xb8000000..0xbaffffff) as 2 MiB NC blocks.
    const uint32_t splashL2Idx = (SplashMapBase - 0x80000000U) >> 21;
    constexpr uint64_t kBlockNcAttr = (1ULL << 10) /*AF*/ | (2ULL << 8) /*SH=OSH*/ | (1ULL << 6) /*AP=RW*/ | 0x1ULL /*BLOCK*/;
    for (unsigned b = 0; b < SplashMapBlocks; ++b) {
        const uint64_t pa = uint64_t(SplashMapBase) + uint64_t(b) * 0x200000ULL;
        gL2Splash.va[splashL2Idx + b] = (pa & 0x0000000fffe00000ULL) | kBlockNcAttr;
    }
    gL1.va[2] = (gL2Splash.pa & 0x0000000ffffff000ULL) | 0x3ULL;
    flushRange(gL2Slots.va, gL2Slots.bytes);
    flushRange(gL2Splash.va, gL2Splash.bytes);
    flushRange(gL1.va, gL1.bytes);

    if (!pong_smmu_lease_lock()) return false;
    ArmSmmu4KConfig lc = {32, 36, gL1.pa, SlotCount * SlotPages};
    ArmSmmu4KResult lr = {};
    lr.root_physical = gL1.pa;
    lr.mair = 0xff44;
    lr.table_pages = 3 + SlotCount * SlotL3Count;
    lr.leaf_pages = SplashMapBlocks;
    lr.start_level = 1;
    lr.upper_region = 0;

    ArmSmmu4KContextConfig cc = {};
    cc.lower = &lc;
    cc.lower_tables = &lr;
    cc.id0 = read(smmu, 0x20);
    cc.id2 = read(smmu, 0x28);
    cc.asid = DisplayAsid;
    cc.coherent_walk = 1;
    cc.polled_faults = 1;
    cc.shared_asid = 1;     // SM8475 APPS SMMU hardwires ASIDPNE=0 (SCTLR=0x27), matching PongAudio/PongWifi.
    cc.ignore_top_byte = 1; // SM8475 APPS SMMU hardwires TCR2.TBI0/TBI1=1 (0x38071), matching PongAudio.
    ArmSmmu4KIo io = {nullptr, smmuBytes, dpuSmmuRead32, dpuSmmuRead64, dpuSmmuWrite32, dpuSmmuWrite64, dpuSmmuBarrier, 1};
    ArmSmmu4KProgramResult pr = {};
    const auto st = ArmSmmu4KProgramDisabledContext(&io, selectedBank, &cc, 20000, &pr);
    pong_smmu_lease_unlock();
    if (st != ArmSmmu4KSuccess) {
        ArmSmmu4KContextImage exp = {};
        cc.id0 = pr.id0; cc.id2 = pr.id2;
        (void)ArmSmmu4KEncodeContext(&cc, &exp);
        IOLog("Pong DPU SMMU FAIL: CB%u status=%u phase=%u FSR=%#x\n"
              "  OBS: cbar=%#x cba2r=%#x tcr=%#x tcr2=%#x ttbr0=%#llx ttbr1=%#llx mair0=%#x sctlr=%#x\n"
              "  EXP: cbar=%#x cba2r=%#x tcr=%#x tcr2=%#x ttbr0=%#llx ttbr1=%#llx mair0=%#x sctlr=%#x\n",
              selectedBank, unsigned(st), pr.phase, pr.fault_status,
              pr.readback.cbar, pr.readback.cba2r, pr.readback.tcr, pr.readback.tcr2,
              (unsigned long long)pr.readback.ttbr0, (unsigned long long)pr.readback.ttbr1,
              pr.readback.mair0, pr.readback.sctlr,
              exp.cbar, exp.cba2r, exp.tcr, exp.tcr2,
              (unsigned long long)exp.ttbr0, (unsigned long long)exp.ttbr1,
              exp.mair0, exp.sctlr);
        return false;
    }
    const uint32_t fsr = read(context, CbFsr);
    if (fsr & FaultBits) {
        logSmmuFaultIfAny("post-enable");
        return false;
    }
    smmuStage1Active = true;
    __atomic_store_n(&native_ufs_dpu_state, (1U << 31) | (selectedBank & 0xffU), __ATOMIC_RELEASE);
    IOLog("Pong DPU SMMU: CB%u stage-1 4K enabled (ASID=%#x L1=%#llx slots=%u x 64MiB @ %#x, splash=%#x id-mapped)\n",
          selectedBank, DisplayAsid, (unsigned long long)gL1.pa, SlotCount, SlotIovaBase, SplashMapBase);
    return true;
}

// Pack 0xAARRGGBB into LM_BORDER_COLOR_0/1 (GBR+A 12-bit per channel, matching ShengDpu9Backend).
inline void packBorderColor(uint32_t argb, uint32_t &c0, uint32_t &c1)
{
    if ((argb & 0x00ffffffU) == 0U) { c0 = 0U; c1 = 0U; return; }
    auto e12 = [](uint32_t c) -> uint32_t { return ((c & 0xffU) << 4) | ((c & 0xffU) >> 4); };
    const uint32_t a = e12(argb >> 24), r = e12(argb >> 16), g = e12(argb >> 8), b = e12(argb);
    c0 = g | (b << 16);
    c1 = r | (a << 16);
}

void hwLock() { if (gHwLock) IOLockLock(gHwLock); }
void hwUnlock() { if (gHwLock) IOLockUnlock(gHwLock); }

void snapshotVig0()
{
    const uint32_t base = Pipes[0].offset;
    vig0Qos.srcFormat = read(mdp, base + SsppSrcFormat);
    vig0Qos.unpackPat = read(mdp, base + SsppSrcUnpackPat);
    // SM8475 DPU 8.1 REQUIRES PE_OVERRIDE (bit 31, 0x80000000) with explicit
    // SW_PIX_EXT_C{0,1,3}_{LR,TB,REQ} matching each layer's (sh<<16)|sw (fix48c proved
    // clearing PE_OVERRIDE stalls even VIG0 frame #1 at ctl_status=0x30).
    const uint32_t rawOp = read(mdp, base + SsppSrcOpMode);
    vig0Qos.opMode = (rawOp & ~1U) | (1U << 31);
    vig0Qos.fetchCfg = read(mdp, base + SsppFetchConfig);
    vig0Qos.dangerLut = read(mdp, base + SsppDangerLut);
    vig0Qos.safeLut = read(mdp, base + SsppSafeLut);
    vig0Qos.qosCtrl = read(mdp, base + SsppQosCtrl);
    vig0Qos.creq0 = read(mdp, base + SsppCreqLut0);
    vig0Qos.creq1 = read(mdp, base + SsppCreqLut1);
    vig0Qos.cdpCntl = read(mdp, base + SsppCdpCntl);
    vig0Qos.clkCtrl = read(mdp, base + SsppClkCtrl);
    initedPipes[0] = true;
    IOLog("Pong DPU VIG0 QSEED4: ver=%#x op=%#x lm_op=%#x\n", read(mdp, base + QseedHwVersion), read(mdp, base + QseedOpMode), read(mdp, MixerBase + MixerOpMode));
    IOLog("Pong DPU VIG0 snapshot: fmt=%#x unpack=%#x raw_op=%#x pe0=%#x/%#x/%#x pe1=%#x pe3=%#x danger=%#x safe=%#x creq=%#x/%#x fetch=%#x qos=%#x cdp=%#x clk=%#x\n",
          vig0Qos.srcFormat, vig0Qos.unpackPat, rawOp,
          read(mdp, base + SsppSwPixExtC0Lr), read(mdp, base + SsppSwPixExtC0Tb), read(mdp, base + SsppSwPixExtC0Req),
          read(mdp, base + SsppSwPixExtC1Req), read(mdp, base + SsppSwPixExtC3Req),
          vig0Qos.dangerLut, vig0Qos.safeLut, vig0Qos.creq0, vig0Qos.creq1,
          vig0Qos.fetchCfg, vig0Qos.qosCtrl, vig0Qos.cdpCntl, vig0Qos.clkCtrl);
}

void initPipeQosIfNeeded(unsigned p)
{
    if (p >= MaxHwLayers || initedPipes[p]) return;
    const uint32_t base = Pipes[p].offset;
    write(mdp, base + SsppFetchConfig, vig0Qos.fetchCfg);
    write(mdp, base + SsppDangerLut, vig0Qos.dangerLut);
    write(mdp, base + SsppSafeLut, vig0Qos.safeLut);
    write(mdp, base + SsppQosCtrl, vig0Qos.qosCtrl);
    write(mdp, base + SsppCreqLut0, vig0Qos.creq0);
    write(mdp, base + SsppCreqLut1, vig0Qos.creq1);
    write(mdp, base + SsppCdpCntl, vig0Qos.cdpCntl);
    write(mdp, base + SsppClkCtrl, vig0Qos.clkCtrl);
    write(mdp, base + SsppSwPixExtC0Lr, 0U);
    write(mdp, base + SsppSwPixExtC0Tb, 0U);
    write(mdp, base + SsppSwPixExtC0Req, 0U);
    write(mdp, base + SsppSwPixExtC1Lr, 0U);
    write(mdp, base + SsppSwPixExtC1Tb, 0U);
    write(mdp, base + SsppSwPixExtC1Req, 0U);
    write(mdp, base + SsppSwPixExtC3Lr, 0U);
    write(mdp, base + SsppSwPixExtC3Tb, 0U);
    write(mdp, base + SsppSwPixExtC3Req, 0U);
    write(mdp, base + QseedOpMode, 0U);
    pipeScaled[p] = false;
    initedPipes[p] = true;
    IOLog("Pong DPU pipe%u init: base=%#x fmt=%#x op=%#x fetch=%#x qos=%#x clk=%#x\n",
          p, base, read(mdp, base + SsppSrcFormat), read(mdp, base + SsppSrcOpMode),
          read(mdp, base + SsppFetchConfig), read(mdp, base + SsppQosCtrl), read(mdp, base + SsppClkCtrl));
}

bool normalizeViewportGeom(uint32_t layerIdx, const native_dpu::Geometry &in, native_dpu::Geometry &out)
{
    if (!gViewport.active || !gViewport.dw || !gViewport.dh) {
        out = in;
        return in.sw > 0U && in.sh > 0U && in.dw > 0U && in.dh > 0U;
    }
    native_dpu::Geometry g = in;
    if (layerIdx == 0U && g.sx == 0U && g.sy == 0U &&
        g.dx == gViewport.dx && g.dy == gViewport.dy &&
        g.dw == gViewport.dw && g.dh == gViewport.dh) {
        g.dx = 0U; g.dy = 0U;
        g.dw = PongMacDisplayMode::Width; g.dh = PongMacDisplayMode::Height;
        out = g;
        return true;
    }
    const int64_t relX = int64_t(g.dx) - int64_t(gViewport.dx);
    const int64_t relY = int64_t(g.dy) - int64_t(gViewport.dy);
    const int64_t vpW = int64_t(gViewport.dw);
    const int64_t vpH = int64_t(gViewport.dh);
    int64_t ndx = (relX >= 0)
        ? ((relX * int64_t(PongMacDisplayMode::Width) + vpW / 2) / vpW)
        : -(((-relX) * int64_t(PongMacDisplayMode::Width) + vpW / 2) / vpW);
    int64_t ndy = (relY >= 0)
        ? ((relY * int64_t(PongMacDisplayMode::Height) + vpH / 2) / vpH)
        : -(((-relY) * int64_t(PongMacDisplayMode::Height) + vpH / 2) / vpH);
    int64_t ndw = int64_t((uint64_t(g.dw) * PongMacDisplayMode::Width + uint64_t(vpW / 2)) / uint64_t(vpW));
    int64_t ndh = int64_t((uint64_t(g.dh) * PongMacDisplayMode::Height + uint64_t(vpH / 2)) / uint64_t(vpH));
    if (ndw <= 0 || ndh <= 0) return false;
    // Snap near-1:1 overlays (e.g. cursor) before clipping so they stay crisp without QSEED4 blur.
    if (ndw + 2 >= int64_t(g.sw) && int64_t(g.sw) + 2 >= ndw) ndw = int64_t(g.sw);
    if (ndh + 2 >= int64_t(g.sh) && int64_t(g.sh) + 2 >= ndh) ndh = int64_t(g.sh);

    const int64_t origW = ndw, origH = ndh;
    const uint64_t origSx = g.sx, origSy = g.sy, origSw = g.sw, origSh = g.sh;
    int64_t x0 = ndx, y0 = ndy, x1 = ndx + ndw, y1 = ndy + ndh;
    const int64_t panelW = int64_t(PongMacDisplayMode::Width);
    const int64_t panelH = int64_t(PongMacDisplayMode::Height);
    if (x1 <= 0 || y1 <= 0 || x0 >= panelW || y0 >= panelH) return false;
    const int64_t cx0 = x0 < 0 ? 0 : x0;
    const int64_t cy0 = y0 < 0 ? 0 : y0;
    const int64_t cx1 = x1 > panelW ? panelW : x1;
    const int64_t cy1 = y1 > panelH ? panelH : y1;
    if (cx1 <= cx0 || cy1 <= cy0) return false;
    if (cx0 != x0 || cx1 != x1) {
        const uint64_t trimL = uint64_t(cx0 - x0);
        const uint64_t newDw = uint64_t(cx1 - cx0);
        const uint64_t srcOff = (trimL * origSw + uint64_t(origW) / 2ULL) / uint64_t(origW);
        uint64_t newSw = (newDw * origSw + uint64_t(origW) / 2ULL) / uint64_t(origW);
        if (srcOff >= origSw || newSw == 0ULL) return false;
        if (srcOff + newSw > origSw) newSw = origSw - srcOff;
        g.sx = uint32_t(origSx + srcOff);
        g.sw = uint32_t(newSw);
        x0 = cx0;
        ndw = int64_t(newDw);
    }
    if (cy0 != y0 || cy1 != y1) {
        const uint64_t trimT = uint64_t(cy0 - y0);
        const uint64_t newDh = uint64_t(cy1 - cy0);
        const uint64_t srcOff = (trimT * origSh + uint64_t(origH) / 2ULL) / uint64_t(origH);
        uint64_t newSh = (newDh * origSh + uint64_t(origH) / 2ULL) / uint64_t(origH);
        if (srcOff >= origSh || newSh == 0ULL) return false;
        if (srcOff + newSh > origSh) newSh = origSh - srcOff;
        g.sy = uint32_t(origSy + srcOff);
        g.sh = uint32_t(newSh);
        y0 = cy0;
        ndh = int64_t(newDh);
    }
    if (g.sw == 0U || g.sh == 0U || ndw <= 0 || ndh <= 0) return false;
    g.dx = uint32_t(x0); g.dy = uint32_t(y0);
    g.dw = uint32_t(ndw); g.dh = uint32_t(ndh);
    out = g;
    return true;
}

void programPipeQseed(unsigned k, uint32_t base, uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh)
{
    if (sw == dw && sh == dh) {
        if (pipeScaled[k]) {
            write(mdp, base + QseedOpMode, 0U);
            pipeScaled[k] = false;
        }
        return;
    }
    // Linux mainline dpu_hw_util.c / dpu_plane.c QSEED3 v3.1 (DPU 8.1 SM8475):
    // bilinear filter for Y/RGB (3 << 16) and alpha (1 << 29), !DX (BIT 14), alpha_en (BIT 10), blend_cfg (BIT 31).
    const uint32_t stepX = uint32_t((uint64_t(sw) << 21) / dw) & 0x00ffffffU;
    const uint32_t stepY = uint32_t((uint64_t(sh) << 21) / dh) & 0x00ffffffU;
    const uint32_t srcSize = (sw & 0x1ffffU) | ((sh & 0x1ffffU) << 16);
    const uint32_t dstSize = (dw & 0x1ffffU) | ((dh & 0x1ffffU) << 16);
    const uint32_t preload = 0x04U | (0x02U << 8) | (0x04U << 16) | (0x02U << 24);
    const uint32_t opMode = (1U << 0) | (3U << 16) | (1U << 31) | (1U << 14) | (1U << 10) | (1U << 29);
    write(mdp, base + QseedPhaseInitYH, 0U);
    write(mdp, base + QseedPhaseInitYV, 0U);
    write(mdp, base + QseedPhaseInitUvH, 0U);
    write(mdp, base + QseedPhaseInitUvV, 0U);
    write(mdp, base + QseedPhaseStepYH, stepX);
    write(mdp, base + QseedPhaseStepYV, stepY);
    write(mdp, base + QseedPhaseStepUvH, stepX);
    write(mdp, base + QseedPhaseStepUvV, stepY);
    write(mdp, base + QseedPreload, preload);
    write(mdp, base + QseedSrcSizeYRgbA, srcSize);
    write(mdp, base + QseedSrcSizeUv, srcSize);
    write(mdp, base + QseedDstSize, dstSize);
    write(mdp, base + QseedOpMode, opMode);
    pipeScaled[k] = true;
    if (gLoggedScaledPresents < 6) {
        ++gLoggedScaledPresents;
        IOLog("Pong DPU QSEED4 scale #%u VIG%u: %ux%u -> %ux%u step=%#x/%#x op=%#x\n",
              gLoggedScaledPresents, k, sw, sh, dw, dh, stepX, stepY, opMode);
    }
}

bool layerSupported(const native_dpu::LayerDesc &L)
{
    if (!L.active) return true;
    const bool fmtOk = (L.format == native_dpu::kFmtBgra8 || L.format == 0x26424741U /* '&BGA' */);
    if (!fmtOk || L.video.enabled() || L.ubwc.active) return false;
    if (!L.iova || !L.stride || L.stride > 0xffffU) return false;
    if (!L.geom.sw || !L.geom.sh || !L.geom.dw || !L.geom.dh) return false;
    if (uint64_t(L.geom.dw) > uint64_t(L.geom.sw) * 4ULL || uint64_t(L.geom.sw) > uint64_t(L.geom.dw) * 4ULL) return false;
    if (uint64_t(L.geom.dh) > uint64_t(L.geom.sh) * 4ULL || uint64_t(L.geom.sh) > uint64_t(L.geom.dh) * 4ULL) return false;
    if (uint64_t(L.geom.dx) + L.geom.dw > PongMacDisplayMode::Width) return false;
    if (uint64_t(L.geom.dy) + L.geom.dh > PongMacDisplayMode::Height) return false;
    if ((uint64_t(L.geom.sx) + L.geom.sw) * 4ULL > L.stride) return false;
    return true;
}

bool pongOpsStart(void *, uint32_t width, uint32_t height, uint32_t hz)
{
    if (!mdp || !dsi || !smmuStage1Active) return false;
    if (width != PongMacDisplayMode::Width || height != PongMacDisplayMode::Height) {
        IOLog("Pong DPU ML SKIP: expected native portrait %ux%u, got %ux%u\n",
              PongMacDisplayMode::Width, PongMacDisplayMode::Height, width, height);
        return false;
    }
    hwLock();
    if (!backendStarted) {
        snapshotVig0();
        if (hz == 60U || hz == 90U || hz == 120U) {
            __atomic_store_n(&panelHz, hz, __ATOMIC_RELEASE);
        }
        activePipeMask = pipeMask;
        hasBorderApplied = false;
        backendBlanked = false;
        backendStarted = true;
        IOLog("Pong DPU ML STARTED: SM8475 DPU 8.1 zero-copy 4-layer (VIG0..3 -> LM0 %ux%u, CTL=%#x, CB%u)\n",
              width, height, ctl, selectedBank);
    }
    hwUnlock();
    return true;
}

void pongOpsStop(void *)
{
    hwLock();
    backendStarted = false;
    backendBlanked = false;
    pending = false;
    if (dsiDisplayLeaseHeld) {
        (void)pong_dsi_lease_release(PongDsiOwnerDisplay);
        dsiDisplayLeaseHeld = false;
    }
    const bool wake = gBusy.clearAll();
    hwUnlock();
    if (wake && native_adreno_scanout_released) native_adreno_scanout_released();
}

bool pongOpsCanScanout(void *, const native_dpu::LayerDesc *layers, uint32_t layerCount)
{
    if (!backendStarted || !layers || layerCount > MaxHwLayers) return false;
    unsigned active = 0;
    for (uint32_t i = 0; i < layerCount; ++i) {
        if (!layers[i].active) continue;
        if (!layerSupported(layers[i])) {
            if (gLoggedRejects++ < 16) {
                IOLog("Pong DPU ML reject L%u: fmt=%#x stride=%u iova=%#x src=(%u,%u %ux%u) dst=(%u,%u %ux%u) ubwc=%u vid=%u\n",
                      i, layers[i].format, layers[i].stride, layers[i].iova,
                      layers[i].geom.sx, layers[i].geom.sy, layers[i].geom.sw, layers[i].geom.sh,
                      layers[i].geom.dx, layers[i].geom.dy, layers[i].geom.dw, layers[i].geom.dh,
                      unsigned(layers[i].ubwc.active), unsigned(layers[i].video.enabled()));
            }
            return false;
        }
        ++active;
    }
    return active > 0 || layerCount == 0;
}

void kickoffCmdLocked(uint32_t flushBits)
{
    const uint32_t watch = doneMask | InterfaceUnderflow;
    write(mdp, InterruptClear, watch);
    const uint32_t fifoFaults = read(dsi, DsiFifo) & DsiFifoFaults;
    if (fifoFaults) write(dsi, DsiFifo, fifoFaults);
    const uint32_t dsiInterrupt = read(dsi, DsiInterrupt);
    watchDsi = !(dsiInterrupt & DsiStreamEnabled);
    if (watchDsi) {
        write(dsi, DsiInterrupt, (dsiInterrupt & ~DsiLatched) | DsiStreamDone);
        watchDsi = !(read(dsi, DsiInterrupt) & DsiStreamDone);
    }
    __atomic_store_n(&completionStatus, 0U, __ATOMIC_RELEASE);
    (void)armcpu_spi_mask(MdssInterrupt, false);
    write(mdp, InterruptEnable, read(mdp, InterruptEnable) | watch);
    write(mdp, ctl + InterfaceFlush, PanelInterfaceMask);
    write(mdp, ctl + CtlFlush, flushBits | CtlFlushLm0 | CtlFlushCtl | CtlFlushIntfSummary);
    write(mdp, ctl + CtlStart, 1U);
    clock_interval_to_deadline(TransferTimeoutMs, NSEC_PER_MSEC, &deadline);
    started = true;
    pending = true;
}

bool waitIdleLocked(uint32_t timeoutMs)
{
    if (commandIdle()) return true;
    uint64_t end = 0;
    clock_interval_to_deadline(timeoutMs, NSEC_PER_MSEC, &end);
    while (!commandIdle()) {
        if (mach_absolute_time() >= end) return false;
        IODelay(50);
    }
    return true;
}

void dumpActivePipeRegs(const char *tag)
{
    const uint32_t l0 = read(mdp, ctl + CtlLayer0);
    const uint32_t fa = read(mdp, ctl + FetchActive);
    IOLog("Pong DPU %s pipes: ctl_l0=%#x fetch_act=%#x activeMask=%#x\n", tag, l0, fa, activePipeMask);
    for (unsigned p = 0; p < 2U; ++p) {
        const uint32_t b = Pipes[p].offset;
        IOLog("  VIG%u: src=%#x img=%#x sxy=%#x out=%#x oxy=%#x addr=%#x str=%#x fmt=%#x op=%#x pe=%#x\n",
              p, read(mdp, b + SsppSrcSize), read(mdp, b + SsppSrcImgSize), read(mdp, b + SsppSrcXy),
              read(mdp, b + SsppOutSize), read(mdp, b + SsppOutXy), read(mdp, b + SsppSrc0Addr),
              read(mdp, b + SsppSrcYstride0), read(mdp, b + SsppSrcFormat),
              read(mdp, b + SsppSrcOpMode), read(mdp, b + SsppSwPixExtC0Req));
    }
}

bool acquireDisplayDsiLeaseLocked(uint32_t timeoutMs)
{
    if (dsiDisplayLeaseHeld) return true;
    uint64_t end = 0;
    clock_interval_to_deadline(timeoutMs, NSEC_PER_MSEC, &end);
    for (;;) {
        if (pong_dsi_lease_try(PongDsiOwnerDisplay)) {
            dsiDisplayLeaseHeld = true;
            return true;
        }
        if (mach_absolute_time() >= end) return false;
        IODelay(50);
    }
}

void releaseDisplayDsiLeaseLocked()
{
    if (dsiDisplayLeaseHeld) {
        (void)pong_dsi_lease_release(PongDsiOwnerDisplay);
        dsiDisplayLeaseHeld = false;
    }
}

bool pongOpsPresentWithBackground(void *, const native_dpu::LayerDesc *layers, uint32_t layerCount,
                                  uint32_t backgroundArgb, bool fastFlip, uint64_t *)
{
    if (!backendStarted || !smmuStage1Active || layerCount > MaxHwLayers) {
        if (gLoggedPresentFail++ < 8)
            IOLog("Pong DPU ML fail(gate): started=%u smmu=%u cnt=%u\n",
                  unsigned(backendStarted), unsigned(smmuStage1Active), layerCount);
        return false;
    }
    hwLock();
    if (!manualMode && !drainAutoRefreshBlocking(AutoRefreshTimeoutMs)) {
        if (gLoggedPresentFail++ < 8) displayState("ML fail(auto)", 0U);
        hwUnlock();
        return false;
    }
    if (!waitIdleLocked(25U)) {
        if (recoverDsiUnderrun()) (void)waitIdleLocked(10U);
        if (!commandIdle()) {
            if (gLoggedPresentFail++ < 8) {
                displayState("ML fail(busy)", 0U);
                dumpActivePipeRegs("busy");
            }
            hwUnlock();
            return false;
        }
    }
    recoveredDsi = false;

    uint32_t activeIdx[MaxHwLayers] = {};
    uint32_t activeCount = 0;
    native_dpu::SurfaceKey newKeys[MaxHwLayers] = {};
    for (uint32_t i = 0; i < layerCount; ++i) {
        if (!layers || !layers[i].active) continue;
        if (!layerSupported(layers[i])) {
            if (gLoggedPresentFail++ < 8) {
                const auto &L = layers[i];
                IOLog("Pong DPU ML fail(L%u): fmt=%#x str=%u iova=%#x src=(%u,%u %ux%u) dst=(%u,%u %ux%u) ubwc=%u vid=%u\n",
                      i, L.format, L.stride, L.iova,
                      L.geom.sx, L.geom.sy, L.geom.sw, L.geom.sh,
                      L.geom.dx, L.geom.dy, L.geom.dw, L.geom.dh,
                      unsigned(L.ubwc.active), unsigned(L.video.enabled()));
            }
            hwUnlock();
            return false;
        }
        activeIdx[activeCount] = i;
        newKeys[activeCount] = layers[i].surface;
        ++activeCount;
    }
    if (!acquireDisplayDsiLeaseLocked(5U)) {
        if (gLoggedPresentFail++ < 8) IOLog("Pong DPU ML fail(dsi_lease)\n");
        hwUnlock();
        return false;
    }

    write(mdp, ctl + CtlPrepare, 1U);
    uint32_t newPipeMask = 0;
    uint32_t flushBits = 0;
    uint32_t fetchActive = 0;

    bool forceFull = false;
    if (activeCount > 0 && activeIdx[0] == 0U) {
        const auto &G0 = layers[0].geom;
        ViewportRect want = gViewport;
        static uint32_t sLoggedL0Geom;
        if (sLoggedL0Geom < 4U) {
            static uint32_t lastSw, lastSh, lastDx, lastDy, lastDw, lastDh;
            if (sLoggedL0Geom == 0U || G0.sw != lastSw || G0.sh != lastSh ||
                G0.dx != lastDx || G0.dy != lastDy || G0.dw != lastDw || G0.dh != lastDh) {
                ++sLoggedL0Geom;
                lastSw = G0.sw; lastSh = G0.sh; lastDx = G0.dx; lastDy = G0.dy; lastDw = G0.dw; lastDh = G0.dh;
                IOLog("Pong DPU L0 geom #%u: src=(%u,%u %ux%u) dst=(%u,%u %ux%u)\n",
                      sLoggedL0Geom, G0.sx, G0.sy, G0.sw, G0.sh, G0.dx, G0.dy, G0.dw, G0.dh);
            }
        }
        const bool fullSrc = (G0.sx == 0U && G0.sy == 0U &&
                              G0.sw >= 540U && G0.sh >= 1200U);
        if (fullSrc) {
            if (G0.dx == 0U && G0.dy == 0U &&
                G0.dw == PongMacDisplayMode::Width && G0.dh == PongMacDisplayMode::Height) {
                want = {0U, 0U, PongMacDisplayMode::Width, PongMacDisplayMode::Height, false};
            } else if (G0.dw >= (PongMacDisplayMode::Width * 4U) / 5U &&
                       G0.dh >= (PongMacDisplayMode::Height * 4U) / 5U) {
                want = {G0.dx, G0.dy, G0.dw, G0.dh, true};
            }
        }
        if (want.active != gViewport.active || want.dx != gViewport.dx ||
            want.dy != gViewport.dy || want.dw != gViewport.dw || want.dh != gViewport.dh) {
            gViewport = want;
            forceFull = true;
            if (gLoggedVp < 6) {
                ++gLoggedVp;
                IOLog("Pong DPU viewport normalize #%u: active=%u (%u,%u %ux%u) -> full %ux%u\n",
                      gLoggedVp, unsigned(want.active), want.dx, want.dy, want.dw, want.dh,
                      PongMacDisplayMode::Width, PongMacDisplayMode::Height);
            }
        }
    }
    uint32_t hwCount = 0U;
    native_dpu::SurfaceKey armedKeys[MaxHwLayers] = {};
    native_dpu::Geometry normGeoms[MaxHwLayers] = {};
    uint32_t armedLayerIdx[MaxHwLayers] = {};
    for (uint32_t k = 0; k < activeCount; ++k) {
        native_dpu::Geometry g{};
        if (!normalizeViewportGeom(activeIdx[k], layers[activeIdx[k]].geom, g)) continue;
        armedLayerIdx[hwCount] = activeIdx[k];
        armedKeys[hwCount] = newKeys[k];
        normGeoms[hwCount] = g;
        ++hwCount;
    }

    if (fastFlip && !forceFull && !backendBlanked && hwCount > 0U && hwCount == activeCount) {
        for (uint32_t k = 0; k < hwCount; ++k) {
            const auto &L = layers[armedLayerIdx[k]];
            const Pipe &P = Pipes[k];
            write(mdp, P.offset + SsppSrc0Addr, L.iova);
            write(mdp, P.offset + SsppSrcYstride0, L.stride & 0xffffU);
            newPipeMask |= 1U << k;
            flushBits |= P.flush;
            fetchActive |= P.fetchBit;
        }
    } else {
        uint32_t c0 = 0U, c1 = 0U;
        packBorderColor(backgroundArgb, c0, c1);
        if (!hasBorderApplied || c0 != lastBorder0 || c1 != lastBorder1) {
            write(mdp, MixerBase + MixerBorder0, c0);
            write(mdp, MixerBase + MixerBorder1, c1);
            lastBorder0 = c0;
            lastBorder1 = c1;
            hasBorderApplied = true;
        }
        write(mdp, MixerBase + MixerSize, (PongMacDisplayMode::Height << 16) | PongMacDisplayMode::Width);

        uint32_t ctlLayer0 = CtlBorderEn;
        uint32_t mixerOpMode = 0U;
        for (uint32_t k = 0; k < hwCount; ++k) {
            const auto &L = layers[armedLayerIdx[k]];
            const Pipe &P = Pipes[k];
            initPipeQosIfNeeded(k);
            const native_dpu::Geometry &g = normGeoms[k];
            const uint32_t imgW = g.sx + g.sw;
            const uint32_t imgH = g.sy + g.sh;
            write(mdp, P.offset + SsppSrcSize, (g.sh << 16) | g.sw);
            write(mdp, P.offset + SsppSrcImgSize, (imgH << 16) | imgW);
            write(mdp, P.offset + SsppSrcXy, (g.sy << 16) | g.sx);
            write(mdp, P.offset + SsppOutSize, (g.dh << 16) | g.dw);
            write(mdp, P.offset + SsppOutXy, (g.dy << 16) | g.dx);
            write(mdp, P.offset + SsppSrc0Addr, L.iova);
            write(mdp, P.offset + SsppSrcYstride0, L.stride & 0xffffU);
            const uint32_t reqSize = (g.sh << 16) | g.sw;
            write(mdp, P.offset + SsppSrcFormat, vig0Qos.srcFormat);
            write(mdp, P.offset + SsppSrcUnpackPat, vig0Qos.unpackPat);
            write(mdp, P.offset + SsppSwPixExtC0Lr, 0U);
            write(mdp, P.offset + SsppSwPixExtC0Tb, 0U);
            write(mdp, P.offset + SsppSwPixExtC0Req, reqSize);
            write(mdp, P.offset + SsppSwPixExtC1Lr, 0U);
            write(mdp, P.offset + SsppSwPixExtC1Tb, 0U);
            write(mdp, P.offset + SsppSwPixExtC1Req, reqSize);
            write(mdp, P.offset + SsppSwPixExtC3Lr, 0U);
            write(mdp, P.offset + SsppSwPixExtC3Tb, 0U);
            write(mdp, P.offset + SsppSwPixExtC3Req, reqSize);
            write(mdp, P.offset + SsppSrcOpMode, vig0Qos.opMode);
            programPipeQseed(k, P.offset, g.sw, g.sh, g.dw, g.dh);

            const uint32_t stage = 2U + k; // STAGE0=2, STAGE1=3, STAGE2=4, STAGE3=5
            ctlLayer0 |= (stage << P.layerShift);
            mixerOpMode |= (1U << (1U + k)); // DPU_STAGE_0=1..DPU_STAGE_3=4 -> LM_OP_MODE COLOR3_OUT
            const uint32_t blendBase = MixerBase + BlendFirst + k * BlendStep;
            write(mdp, blendBase + 0x04U, BlendConstOpaque);
            write(mdp, blendBase + 0x00U, (armedLayerIdx[k] == 0U) ? BlendOpOpaque : BlendOpPremul);
            newPipeMask |= 1U << k;
            flushBits |= P.flush;
            fetchActive |= P.fetchBit;
        }
        // Flush any previously active pipes that are now detached from LM0.
        for (unsigned p = 0; p < PipeCount; ++p) {
            if ((activePipeMask & (1U << p)) && !(newPipeMask & (1U << p))) {
                if (p < MaxHwLayers && pipeScaled[p]) {
                    write(mdp, Pipes[p].offset + QseedOpMode, 0U);
                    pipeScaled[p] = false;
                }
                flushBits |= Pipes[p].flush;
            }
        }
        for (unsigned stg = hwCount; stg < BlendStages; ++stg) {
            const uint32_t blendBase = MixerBase + BlendFirst + stg * BlendStep;
            write(mdp, blendBase + 0x00U, 0U);
            write(mdp, blendBase + 0x04U, 0U);
        }
        const uint32_t oldLmOp = read(mdp, MixerBase + MixerOpMode);
        write(mdp, MixerBase + MixerOpMode, (oldLmOp & (3U << 30)) | mixerOpMode);
        write(mdp, ctl + CtlLayer0, ctlLayer0);
        write(mdp, ctl + CtlLayer0Ext, 0U);
        write(mdp, ctl + CtlLayer0Ext2, 0U);
        write(mdp, ctl + CtlLayer0Ext3, 0U);
        write(mdp, ctl + CtlLayer0Ext4, 0U);
        write(mdp, ctl + FetchActive, fetchActive);
        activePipeMask = newPipeMask;
        backendBlanked = (hwCount == 0U);
    }

    gBusy.arm(armedKeys, hwCount);
    kickoffCmdLocked(flushBits);
    if (gLoggedPresents < 6) {
        IOLog("Pong DPU ML present #%u: layers=%u hw=%u fast=%u pipeMask=%#x bg=%#x lm_op=%#x\n",
              gLoggedPresents + 1, activeCount, hwCount, unsigned(fastFlip), activePipeMask, backgroundArgb, read(mdp, MixerBase + MixerOpMode));
    }
    bool interestingMl = (hwCount >= 3U);
    for (uint32_t k = 1U; k < hwCount && !interestingMl; ++k) {
        const auto &g = normGeoms[k];
        if (g.sw > 128U || g.sh > 128U || g.sw != g.dw || g.sh != g.dh) interestingMl = true;
    }
    static uint32_t sLoggedInterestingMl;
    if ((hwCount > 1U && gLoggedMl2Presents < 4) || (interestingMl && sLoggedInterestingMl < 6)) {
        if (interestingMl) ++sLoggedInterestingMl;
        else ++gLoggedMl2Presents;
        IOLog("Pong DPU ML2 present #%u (total #%u): layers=%u hw=%u fast=%u pipeMask=%#x bg=%#x lm_op=%#x\n",
              interestingMl ? sLoggedInterestingMl : gLoggedMl2Presents, gLoggedPresents + 1,
              activeCount, hwCount, unsigned(fastFlip), activePipeMask, backgroundArgb, read(mdp, MixerBase + MixerOpMode));
        for (uint32_t k = 0; k < hwCount; ++k) {
            const auto &L = layers[armedLayerIdx[k]];
            const auto &g = normGeoms[k];
            IOLog("  L%u->VIG%u: fmt=%#x str=%u iova=%#x src=(%u,%u %ux%u) dst=(%u,%u %ux%u) norm=(%u,%u %ux%u -> %u,%u %ux%u)\n",
                  armedLayerIdx[k], k, L.format, L.stride, L.iova,
                  L.geom.sx, L.geom.sy, L.geom.sw, L.geom.sh,
                  L.geom.dx, L.geom.dy, L.geom.dw, L.geom.dh,
                  g.sx, g.sy, g.sw, g.sh, g.dx, g.dy, g.dw, g.dh);
        }
    }
    ++gLoggedPresents;
    hwUnlock();
    return true;
}

bool pongOpsPresent(void *ctx, const native_dpu::LayerDesc *layers, uint32_t layerCount,
                    bool fastFlip, uint64_t *outLatchHint)
{
    return pongOpsPresentWithBackground(ctx, layers, layerCount, 0xff000000U, fastFlip, outLatchHint);
}

bool pongOpsBlank(void *ctx, bool blankOn)
{
    if (!blankOn) return true;
    hwLock();
    const bool alreadyBlank = backendBlanked && activePipeMask == 0U && !pending;
    if (alreadyBlank) {
        releaseDisplayDsiLeaseLocked();
        hwUnlock();
        return true;
    }
    hwUnlock();
    const bool ok = pongOpsPresentWithBackground(ctx, nullptr, 0U, 0xff000000U, false, nullptr);
    if (!ok) {
        hwLock();
        releaseDisplayDsiLeaseLocked();
        pending = false;
        backendBlanked = true;
        activePipeMask = 0U;
        hwUnlock();
    }
    return ok;
}

bool pongOpsPollLatched(void *, uint64_t *outConfirmAbs)
{
    hwLock();
    if (!pending) {
        releaseDisplayDsiLeaseLocked();
        hwUnlock();
        return true;
    }
    const uint32_t watch = doneMask | InterfaceUnderflow;
    const uint32_t status = (read(mdp, InterruptStatus) & watch) |
        __atomic_load_n(&completionStatus, __ATOMIC_ACQUIRE);
    const bool idle = commandIdle();
    const bool dsiDone = watchDsi && (read(dsi, DsiInterrupt) & DsiStreamDone);
    const bool underrun = (status & InterfaceUnderflow) || (read(dsi, DsiFifo) & DsiFifoFaults);
    const bool ppDone = (status & doneMask) == doneMask;
    const bool complete = idle && !underrun && ((activePipeMask == 0U && backendBlanked) || (watchDsi ? dsiDone : ppDone));
    logSmmuFaultIfAny("poll");
    if (!complete && (!idle || !underrun) && mach_absolute_time() < deadline) {
        hwUnlock();
        return false;
    }
    write(mdp, InterruptEnable, read(mdp, InterruptEnable) & ~watch);
    write(mdp, InterruptClear, status & watch);
    pending = false;
    releaseDisplayDsiLeaseLocked();
    const bool wake = gBusy.promoteArmedToShown();
    if (complete) {
        ++completedFrames;
        if (completedFrames <= 3 || (activePipeMask > 1U && completedFrames <= 100 && gLoggedMl2Presents <= 4)) {
            static uint32_t sLoggedMl2Done;
            if (completedFrames <= 3 || sLoggedMl2Done++ < 4) {
                displayState(activePipeMask > 1U ? "ML2 completed" : "ML completed", status);
            }
        }
        if (completedFrames == 1) record("Pong DPU PASS: first zero-copy SM8475 4-layer panel transfer completed");
    } else if (gLoggedIncomplete++ < 6) {
        displayState("ML incomplete", status);
        dumpActivePipeRegs("incomplete");
    }
    if (outConfirmAbs) *outConfirmAbs = mach_absolute_time();
    hwUnlock();
    if (wake && native_adreno_scanout_released) native_adreno_scanout_released();
    return true;
}

bool pongOpsScanoutBusy(void *, uint64_t key)
{
    hwLock();
    const bool busy = gBusy.isBusy(key);
    hwUnlock();
    return busy;
}
void pongOpsScanoutReleased(void *)
{
    if (native_adreno_scanout_released) native_adreno_scanout_released();
}
uint32_t pongOpsActiveScanoutKeys(void *, native_dpu::SurfaceKey *outKeys, uint32_t maxKeys)
{
    if (!outKeys || !maxKeys) return 0U;
    hwLock();
    const uint32_t n = gBusy.copyActive(outKeys, maxKeys);
    hwUnlock();
    return n;
}
bool pongOpsSetRefreshRate(void *, uint32_t hz);
uint32_t pongOpsGetRefreshRate(void *);
bool pongOpsScheduleVfpDcs(void *, const uint8_t *, uint32_t, uint32_t) { return false; }
uint32_t pongOpsFrameCounter(void *) { return 0U; } // Command-mode uses real pollLatched() + MDSS IRQ wake.
void pongOpsReserveScanout(void *, const native_dpu::SurfaceKey *keys, uint32_t count)
{
    hwLock();
    gBusy.setPreparing(keys, count);
    hwUnlock();
}

const NativeDpuBackendOps gPongDpuBackendOps = {
    native_dpu::kBackendAbiVersionV2,
    sizeof(NativeDpuBackendOps),
    native_dpu::kCapMultiLayer | native_dpu::kCapDefaultMultiLayer |
        native_dpu::kCapFastFlip | native_dpu::kCapDynamicRefresh,
    "pong-dpu8-sm8475-ml",
    nullptr,
    pongOpsStart,
    pongOpsStop,
    pongOpsCanScanout,
    pongOpsPresent,
    pongOpsBlank,
    pongOpsPollLatched,
    // Match UniXNU-sheng ShengDpu9Backend.cpp:794: delegate per-surface producer fence
    // waits to NativeLegacyDisplay's OPT-E1 native_adreno_surface_fence() path.
    nullptr,
    pongOpsScanoutBusy,
    pongOpsScanoutReleased,
    pongOpsActiveScanoutKeys,
    pongOpsSetRefreshRate,
    pongOpsGetRefreshRate,
    pongOpsScheduleVfpDcs,
    pongOpsPresentWithBackground,
    pongOpsFrameCounter,
    pongOpsReserveScanout,
    native_dpu::kMaxAllowedSlotMask, // 0x0fff: all 12 dedicated CB3 slots
    MaxHwLayers,                     // 4 layers (VIG0..3 -> LM0)
};

} // namespace

extern "C" uint32_t native_ufs_dpu_map(unsigned slot, const uint64_t *pages, unsigned count)
{
    if (!smmuStage1Active || slot >= SlotCount || count > SlotPages || !gSmmuMapLock) return 0U;
    IOLockLock(gSmmuMapLock);
    uint64_t *l3 = gSlotL3[slot].va;
    const uint32_t prev = gSlotMappedPages[slot];
    if (!pages || !count) {
        if (prev) {
            memset(l3, 0, size_t(prev) * sizeof(uint64_t));
            flushRange(l3, size_t(prev) * sizeof(uint64_t));
            if (pong_smmu_lease_lock()) {
                tlbInvalidateAllLocked();
                pong_smmu_lease_unlock();
            }
            gSlotMappedPages[slot] = 0U;
        }
        IOLockUnlock(gSmmuMapLock);
        return 1U;
    }
    constexpr uint64_t kPageNcAttr = (1ULL << 10) /*AF*/ | (2ULL << 8) /*SH=OSH*/ | (1ULL << 6) /*AP=RW*/ | 0x3ULL /*PAGE*/;
    for (unsigned i = 0; i < count; ++i) {
        const uint64_t pa = pages[i];
        if (!pa || (pa & 4095ULL) || pa >= (1ULL << 36)) {
            IOLockUnlock(gSmmuMapLock);
            return 0U;
        }
        l3[i] = (pa & 0x0000000ffffff000ULL) | kPageNcAttr;
    }
    if (prev > count) {
        memset(l3 + count, 0, size_t(prev - count) * sizeof(uint64_t));
    }
    const unsigned flushPages = prev > count ? prev : count;
    flushRange(l3, size_t(flushPages) * sizeof(uint64_t));
    if (pong_smmu_lease_lock()) {
        tlbInvalidateAllLocked();
        pong_smmu_lease_unlock();
    }
    gSlotMappedPages[slot] = count;
    IOLockUnlock(gSmmuMapLock);
    return SlotIovaBase + slot * SlotBytes;
}

extern "C" int pong_macos_dpu_set_refresh_hz(unsigned int hz)
{
    if (hz != 60u && hz != 90u && hz != 120u) return -22;
    if (__atomic_load_n(&panelHz, __ATOMIC_ACQUIRE) == hz) return 0;
    if (!dsi || failed) return -19;
    static const DsiPacket kSwitch120[] = {
        {1, {0x8015002fu}},
        {1, {0x8015005au}},
        {3, {0xc0390006u, 0x52aa55f0u, 0xffff0008u}},
        {2, {0xc0390002u, 0xffffc56fu}},
        {2, {0xc0390002u, 0xffff10bau}},
    };
    static const DsiPacket kSwitch90[] = {
        {1, {0x8015012fu}},
        {1, {0x8015005au}},
        {3, {0xc0390006u, 0x52aa55f0u, 0xffff0008u}},
        {2, {0xc0390002u, 0xffffc56fu}},
        {2, {0xc0390002u, 0xffff00bau}},
    };
    static const DsiPacket kSwitch60[] = {
        {1, {0x8015302fu}},
        {2, {0xc0390003u, 0xff00006du}},
        {1, {0x8015015au}},
        {3, {0xc0390006u, 0x52aa55f0u, 0xffff0008u}},
        {2, {0xc0390002u, 0xffffc56fu}},
        {2, {0xc0390002u, 0xffff00bau}},
    };
    const DsiPacket *seq = hz == 120u ? kSwitch120 : hz == 90u ? kSwitch90 : kSwitch60;
    const unsigned count = hz == 60u ? 6u : 5u;
    if (!pong_dsi_lease_try(PongDsiOwnerTiming)) return -16;
    bool retainLease = false, ok = true;
    for (unsigned i = 0; i < count; ++i) {
        if (!sendTimingPacketLocked(seq[i], retainLease)) { ok = false; break; }
    }
    if (!retainLease) (void)pong_dsi_lease_release(PongDsiOwnerTiming);
    if (!ok) {
        IOLog("Pong DPU: NT37705 refresh switch to %uHz failed (retain=%u)\n", hz, unsigned(retainLease));
        return -5;
    }
    __atomic_store_n(&panelHz, hz, __ATOMIC_RELEASE);
    IOLog("Pong DPU: NT37705 switched refresh rate to %uHz\n", hz);
    return 0;
}

extern "C" unsigned int pong_macos_dpu_refresh_hz(void)
{
    return __atomic_load_n(&panelHz, __ATOMIC_ACQUIRE);
}

namespace {
bool pongOpsSetRefreshRate(void *, uint32_t hz) { return pong_macos_dpu_set_refresh_hz(hz) == 0; }
uint32_t pongOpsGetRefreshRate(void *) { return pong_macos_dpu_refresh_hz(); }
}

extern "C" bool pong_macos_dpu_prepare(const PE_Video *video)
{
    if (!video || video->v_baseAddr != SplashBase || video->v_width != PongMacDisplayMode::Width ||
        video->v_height != PongMacDisplayMode::Height || video->v_rowBytes != PongMacDisplayMode::Pitch ||
        video->v_depth != 32 || video->v_rotate) {
        record("Pong DPU SKIP: GOP framebuffer not in the Cape splash window");
        return false;
    }
    if (!gHwLock) gHwLock = IOLockAlloc();
    if (!gSmmuMapLock) gSmmuMapLock = IOLockAlloc();
    if (!gHwLock || !gSmmuMapLock) return false;

    auto *clocks = map(0x137000, PageBytes);
    const bool powered = clocks && clocks->getVirtualAddress() &&
        (read(reinterpret_cast<volatile uint32_t *>(clocks->getVirtualAddress()), 0x0c) & 0x80000001) == 1;
    if (clocks) clocks->release();
    if (!powered) {
        record("Pong DPU SKIP: inherited display AXI clock not running");
        return false;
    }
    mdpMap = map(0xae00000, 0x84000);
    if (!mdpMap) return false;
    mdp = reinterpret_cast<volatile uint32_t *>(mdpMap->getVirtualAddress());
    for (unsigned int index = 0; mdp && index != CtlCount; ++index) {
        const uint32_t candidate = CtlBase + index * PageBytes;
        uint32_t mask, flush, done;
        uint32_t stages[4] = {};
        if (!matchPipes(*video, candidate, mask, flush, done, stages)) continue;
        if (ctl) {
            record("Pong DPU SKIP: multiple CTLs cover the same splash surface");
            return false;
        }
        ctl = candidate;
        pipeMask = mask;
        flushMask = flush;
        doneMask = done;
        memcpy(scanoutStages, stages, sizeof(scanoutStages));
    }
    if (!ctl) {
        record("Pong DPU SKIP: firmware pipe or command-mode completion not qualified");
        return false;
    }
    dsiMap = map(0xae94000, PageBytes);
    if (dsiMap) dsi = reinterpret_cast<volatile uint32_t *>(dsiMap->getVirtualAddress());
    if (!dsi || (read(dsi, DsiControl) & DsiCommandEnabled) != DsiCommandEnabled) {
        record("Pong DPU SKIP: Cape DSI0 command engine unavailable");
        return false;
    }
    smmuMap = map(0x15000000, 0x100000);
    if (!smmuMap || !pong_smmu_lease_lock()) return false;
    smmu = reinterpret_cast<volatile uint32_t *>(smmuMap->getVirtualAddress());
    const bool ready = smmu && findContext();
    pong_smmu_lease_unlock();
    if (!ready) {
        record("Pong DPU SKIP: inherited Cape display bypass unavailable");
        return false;
    }
    if (read(mdp, MdssInterruptStatus)) {
        record("Pong DPU SKIP: inherited MDSS interrupt active");
        return false;
    }
    uint32_t irqRoute = 0;
    const IOReturn irqStatus = armcpu_spi_attach(MdssInterrupt, false, displayInterrupt, nullptr, &irqRoute, nullptr);
    if (irqStatus != kIOReturnSuccess || (irqRoute & 7) != 3) {
        if (irqStatus == kIOReturnSuccess) (void)armcpu_spi_mask(MdssInterrupt, true);
        record("Pong DPU SKIP: Cape MDSS IRQ unavailable");
        return false;
    }
    interfaceMux = read(mdp, PanelInterface + InterfaceMux) & 0xf000f;
    IOLog("Pong DPU IRQ: intid=%u route=%#x intf1 mux=%#x done=%#x\n",
          MdssInterrupt, irqRoute, interfaceMux, doneMask);
    measureRefresh();

    // Drain UEFI auto-refresh before reprogramming CB3 from bypass to stage-1.
    if (!drainAutoRefreshBlocking(AutoRefreshTimeoutMs)) {
        record("Pong DPU SKIP: could not drain auto-refresh before SMMU stage-1 switch");
        return false;
    }
    if (!setupSmmuStage1()) {
        record("Pong DPU FAIL: CB3 SMMU stage-1 setup failed");
        return false;
    }
    unsigned int keepAwake = 0;
    if (PE_parse_boot_argn("pong_dpu_keepawake", &keepAwake, sizeof(keepAwake)) && keepAwake == 1) {
        auto *root = IOService::getPMRootDomain();
        const auto assertion = root ? root->createPMAssertion(kIOPMDriverAssertionPreventDisplaySleepBit,
            kIOPMDriverAssertionLevelOn, nullptr, "Pong DPU 8.1 multi-layer scanout") : 0;
        IOLog("Pong DPU: display idle assertion %s\n", assertion ? "registered" : "unavailable");
    }
    static IONotifier *gSleepNotifier = nullptr;
    if (!gSleepNotifier) {
        gSleepNotifier = registerSleepWakeInterest(pongSleepWake, nullptr, nullptr);
        IOLog("Pong sleep: PM sleep/wake interest %s\n", gSleepNotifier ? "registered" : "unavailable");
    }
    const int reg = native_dpu_register_backend(&gPongDpuBackendOps);
    IOLog("Pong DPU: NativeDpuBackendOps ABI v2 4-layer registered rc=%d (no single-layer fallback)\n", reg);
    record("Pong DPU RUNNING: SM8475 DPU 8.1 4-layer stage-1 ready");
    return reg == 0;
}

extern "C" void sheng_display_standby_notify(bool off)
{
    if (&pong_backlight_set_dark) pong_backlight_set_dark(off);
}

extern "C" void pong_macos_dpu_set_complete_hook(void (*fn)(void *), void *ctx)
{
    thread_call_t call = __atomic_load_n(&completeCall, __ATOMIC_ACQUIRE);
    if (!call && fn) {
        call = thread_call_allocate(completeCallRun, nullptr);
        __atomic_store_n(&completeCall, call, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&completeHookCtx, ctx, __ATOMIC_RELAXED);
    __atomic_store_n(&completeHook, fn, __ATOMIC_RELEASE);
    if (!fn && call) thread_call_cancel_wait(call);
}

extern "C" bool pong_macos_dpu_multilayer_active(void) { return smmuStage1Active; }
extern "C" bool pong_macos_dpu_viewport(uint32_t *dx, uint32_t *dy, uint32_t *dw, uint32_t *dh)
{
    const ViewportRect v = gViewport;
    if (!v.active || !v.dw || !v.dh) return false;
    if (dx) *dx = v.dx;
    if (dy) *dy = v.dy;
    if (dw) *dw = v.dw;
    if (dh) *dh = v.dh;
    return true;
}
extern "C" const uint32_t *pong_macos_dpu_front_buffer(void) { return nullptr; }
extern "C" void *pong_macos_dpu_back_buffer(void) { return nullptr; }
extern "C" bool pong_macos_dpu_present_buffer(void *) { return false; }
extern "C" int pong_macos_dpu_complete(void) { return -1; }

extern "C" void pong_dpu_boot_sample(void)
{
    const uint32_t cf = mdp ? read(mdp, ctl + CtlFlush) : 0u;
    const uint32_t cs = mdp ? read(mdp, ctl + CtlStart) : 0u;
    const uint32_t is = mdp ? read(mdp, InterruptStatus) : 0u;
    const uint32_t ie = mdp ? read(mdp, InterruptEnable) : 0u;
    const uint32_t di = dsi ? read(dsi, DsiInterrupt) : 0u;
    const uint32_t df = dsi ? read(dsi, DsiFifo) : 0u;
    const uint32_t fsr = context ? read(context, CbFsr) : 0u;
    IOLog("Pong DPU LIVE: st=%u blk=%u pend=%u man=%u pmask=%#x act=%#x done=%u lease=%u rej=%u pfail=%u inc=%u flush=%#x start=%#x is=%#x ie=%#x dsi=%#x fifo=%#x fsr=%#x\n",
          unsigned(backendStarted), unsigned(backendBlanked), unsigned(pending), unsigned(manualMode),
          pipeMask, activePipeMask, completedFrames, unsigned(dsiDisplayLeaseHeld),
          gLoggedRejects, gLoggedPresentFail, gLoggedIncomplete,
          cf, cs, is, ie, di, df, fsr);
}
