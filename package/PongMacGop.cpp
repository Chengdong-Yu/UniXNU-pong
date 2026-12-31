// SPDX-License-Identifier: BSD-2-Clause-Patent
// Publish the real Pong firmware framebuffer through UniXNU's Legacy backend.
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <kern/thread.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSData.h>
#include <mach/kmod.h>
#include <mach/vm_param.h>
#include <arm/pmap_public.h>
#include <pexpert/pexpert.h>
#include <sys/proc.h>
#include "PongMacDisplayMode.h"

extern "C" kmod_info_t g_kernel_kmod_info;
extern "C" IOService *native_legacy_display_allocate(void);
extern "C" void pong_legacy_initialize(void) __asm__("__GLOBAL__sub_I_NativeLegacyDisplay.cpp");
extern "C" void pong_backlight_start(IOService *display) __attribute__((weak_import));
extern "C" void pong_video_boot_sample(void) __attribute__((weak_import));
extern "C" void native_keystore_probe(void) __attribute__((weak_import));
extern "C" volatile uint64_t native_legacy_center_half[2];
extern "C" bool arm_vm_excluded_range(pmap_paddr_t,pmap_paddr_t *,pmap_paddr_t *);
extern "C" bool arm_vm_outside_range(unsigned,pmap_paddr_t *,pmap_paddr_t *);
#if defined(PONG_MACOS_BLUETOOTH)
extern "C" void pong_macos_bluetooth_start(void);
extern "C" void pong_macos_npu_start(void);
#endif
extern unsigned long gPhysBase, gPhysSize;

namespace {
[[maybe_unused]] IOService *activeDisplay;
[[maybe_unused]] IOService *activeProvider;
bool ownsConsole;

bool hasMatchedService(const char *name)
{
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching(name), OSNoRetain);
    OSSharedPtr<IOService> service(match ? IOService::copyMatchingService(match.get()) : nullptr, OSNoRetain);
    return service != nullptr;
}

bool timeSyncTimeReady()
{
    IOService *resources = IOService::getResourceService();
    return resources && resources->getProperty("IOTimeSyncTime");
}

bool realVideo(PE_Video &video)
{
    return PE_current_console(&video) == 0 && video.v_baseAddr && video.v_width && video.v_height &&
        video.v_depth == 32 && video.v_display == 1 && !video.v_rotate &&
        video.v_width <= 16384 && video.v_height <= 16384 &&
        video.v_rowBytes >= video.v_width * 4 &&
        video.v_rowBytes <= (UINT64_MAX - video.v_baseAddr) / video.v_height;
}

void startDisplay(void *, wait_result_t)
{
    PE_Video video{};
    if (!realVideo(video)) {
        IOLog("Pong GOP: no usable firmware framebuffer; skipping display\n");
        return;
    }
    if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOSurface") != kOSReturnSuccess ||
        OSKextLoadKextWithIdentifier("com.apple.iokit.IOMobileGraphicsFamily") != kOSReturnSuccess) {
        IOLog("Pong GOP: original display families unavailable\n");
        return;
    }
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching("IOSurfaceRoot"), OSNoRetain);
    OSSharedPtr<IOService> surface(match ? IOService::waitForMatchingService(match.get(), 5000000000ULL) : nullptr,
                                  OSNoRetain);
    OSSharedPtr<const OSSymbol> legacyName(OSSymbol::withCStringNoCopy("IOMobileFramebufferLegacy"), OSNoRetain);
    const OSMetaClass *legacy = legacyName ? OSMetaClass::getMetaClassWithName(legacyName.get()) : nullptr;
    if (!surface || !legacy || legacy->getClassSize() != PONG_LEGACY_PARENT_SIZE) {
        IOLog("Pong GOP: original framebuffer or IOSurface provider unavailable\n");
        return;
    }
    void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!registration) return;
    pong_legacy_initialize();
    if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess) {
        IOLog("Pong GOP: framebuffer subclass registration failed\n");
        return;
    }

    IOService *resources = IOService::getResourceService();
    OSSharedPtr<IORegistryEntry> armIO(IORegistryEntry::fromPath("/arm-io", gIODTPlane), OSNoRetain);
    OSSharedPtr<IOService> provider(OSTypeAlloc(IOService), OSNoRetain);
    OSSharedPtr<IOService> display(native_legacy_display_allocate(), OSNoRetain);
    OSSharedPtr<IODeviceMemory> memory(IODeviceMemory::withRange(video.v_baseAddr, video.v_rowBytes * video.v_height),
                                      OSNoRetain);
    OSSharedPtr<OSArray> ranges(OSArray::withCapacity(1), OSNoRetain);
    const char type[] = "display-subsystem";
    const uint32_t dotPitch = PongMacDisplayMode::PanelDpi;
    OSSharedPtr<OSData> entryType(OSData::withBytes(type, sizeof(type)), OSNoRetain);
    OSSharedPtr<OSData> panelPitch(OSData::withBytes(&dotPitch, sizeof(dotPitch)), OSNoRetain);
    if (!resources || !armIO || !provider || !display || !memory || !ranges || !entryType ||
        !panelPitch || !provider->init() || !display->init() || !ranges->setObject(memory.get()) ||
        !provider->setProperty("device_type", entryType.get()) ||
        !provider->setProperty("dot-pitch", panelPitch.get())) return;
    provider->setDeviceMemory(ranges.get());
    provider->setName("NativeGOPFramebuffer");
    provider->setName("gop-display", gIODTPlane);
    if (!provider->attach(resources)) return;
    const bool providerStarted = provider->start(resources);
    const bool inDeviceTree = providerStarted && provider->attachToParent(armIO.get(), gIODTPlane);
    SInt32 score = 0;
    const bool attached = inDeviceTree && display->probe(provider.get(), &score) == display.get() &&
        display->attach(provider.get());
    if (attached && display->start(provider.get())) {
        activeDisplay = display.detach();
        activeProvider = provider.detach();
        IOLog("Pong GOP: published %lux%lu framebuffer (%lu bytes per row)\n",
              video.v_width, video.v_height, video.v_rowBytes);
        if (&pong_backlight_start) pong_backlight_start(activeDisplay);
        return;
    }
    if (attached) display->detach(provider.get());
    if (inDeviceTree) provider->detachFromParent(armIO.get(), gIODTPlane);
    if (providerStarted) provider->stop(resources);
    provider->detach(resources);
    IOLog("Pong GOP: original framebuffer initialization failed\n");
}
}

extern "C" void pong_macos_display_start(void)
{
#if defined(PONG_MACOS_BLUETOOTH)
    pong_macos_bluetooth_start();
    pong_macos_npu_start();
#endif
    if (&native_keystore_probe) native_keystore_probe();
    unsigned enabled = 1;
    PE_parse_boot_argn("pong_display", &enabled, sizeof(enabled));
    if (enabled != 1) return;
    thread_t worker = nullptr;
    if (kernel_thread_start(startDisplay, nullptr, &worker) == KERN_SUCCESS) thread_deallocate(worker);
}

static bool publishOrMatchChosenWord(IORegistryEntry *chosen, const char *name, uint32_t value)
{
    if (!chosen) return false;
    if (OSData *existing = OSDynamicCast(OSData, chosen->getProperty(name))) {
        uint32_t current = 0;
        if (existing->getLength() == sizeof(current)) {
            memcpy(&current, existing->getBytesNoCopy(), sizeof(current));
            if (current == value) return true;
        }
    }
    OSSharedPtr<OSData> word(OSData::withBytes(&value, sizeof(value)), OSNoRetain);
    return word && chosen->setProperty(name, word.get());
}

extern "C" bool native_legacy_gop_mapping_observed(IOService *, IOMemoryMap *mapping, uint32_t width, uint32_t height)
{
    PE_Video video{};
    if (!mapping || !realVideo(video) || mapping->getPhysicalAddress() != video.v_baseAddr ||
        mapping->getLength() != video.v_rowBytes * video.v_height || width != video.v_width || height != video.v_height)
        return false;
    unsigned scale = 0;
    if (PE_parse_boot_argn("offline-legacy-unit-scale", &scale, sizeof(scale)) && scale >= 1 && scale <= 3) {
        OSSharedPtr<IORegistryEntry> chosen(IORegistryEntry::fromPath("/chosen", gIODTPlane), OSNoRetain);
        const bool ok = publishOrMatchChosenWord(chosen.get(), "display-scale", scale) &&
            publishOrMatchChosenWord(chosen.get(), "display-rotation", video.v_rotate);
        IOLog("Pong GOP: /chosen display-scale=%u display-rotation=%u (%s)\n",
              scale, unsigned(video.v_rotate), ok ? "ok" : "failed");
    }
    return true;
}

extern "C" bool native_legacy_prepare_scanout(void)
{
    if (!ownsConsole) {
        if (PE_initialize_console(nullptr, kPEDisableScreen) != 0) return false;
        ownsConsole = true;
    }
    return true;
}

extern "C" void native_legacy_backend_guard(unsigned slot, void *, void *)
{
    panic("Pong GOP: unsupported legacy framebuffer slot %u", slot);
}

// Passive board observations. The original family still owns client admission,
// swap retirement and power; these callbacks never change their results.
extern "C" {
uint32_t pong_gop_observed[11];
uint64_t pong_gop_copy_ticks, pong_gop_copy_bytes;
uint64_t pong_gop_stage_ticks[4]; /* 0=map 1=flush 2=rot 3=dpu */
static uint32_t pong_gop_client_calls, pong_gop_validated, pong_gop_copied;
static uint32_t pong_gop_method_count, pong_gop_async_count;
static uint32_t pong_gop_method_results[256];
static uint32_t pong_gop_rejected_surfaces;

void pong_macos_display_user_method(IOUserClient *client, const IOExternalMethodArguments *arguments,
                                    bool async, uint32_t bytes, IOReturn status)
{
    const uint32_t selector = arguments->selector;
    if (selector >= 256 || !client || !client->metaCast("IOMobileFramebufferUserClient")) return;
    char process[17] = {};
    proc_selfname(process, sizeof(process));
    if (strcmp(process, "WindowServer")) return;
    __atomic_fetch_add(async ? &pong_gop_async_count : &pong_gop_method_count, 1, __ATOMIC_RELAXED);
    const uint32_t bit = 1u << (unsigned(async) * 2 + unsigned(status != kIOReturnSuccess));
    if (!(__atomic_fetch_or(&pong_gop_method_results[selector], bit, __ATOMIC_RELAXED) & bit)) {
        IOLog("Pong display method: WindowServer selector=%u async=%u scalars=%u bytes=%u status=%#x\n",
              selector, unsigned(async), arguments->scalarInputCount, bytes, unsigned(status));
        if (selector == 25 && status == kIOReturnSuccess && arguments->scalarOutputCount == 1) {
            IOLog("Pong display connection: WindowServer digital_out=%#llx\n",
                  (unsigned long long)arguments->scalarOutput[0]);
        }
        if (selector == 23 && arguments->scalarInputCount == 2) {
            IOLog("Pong display mode: WindowServer color=%#llx timing=%#llx status=%#x\n",
                  (unsigned long long)arguments->scalarInput[0],
                  (unsigned long long)arguments->scalarInput[1], unsigned(status));
        }
    }
}

void native_legacy_client_enter(task_t, uint32_t type)
{
    __atomic_fetch_add(&pong_gop_client_calls, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&pong_gop_observed[0], type, __ATOMIC_RELAXED);
}
void native_legacy_client_observed(IOReturn result, IOUserClient *) { __atomic_store_n(&pong_gop_observed[1], uint32_t(result), __ATOMIC_RELAXED); }
void native_legacy_registration_observed(IOService *) { __atomic_fetch_add(&pong_gop_observed[2], 1, __ATOMIC_RELAXED); }
void native_legacy_swap_stage(unsigned stage) { __atomic_store_n(&pong_gop_observed[3], stage, __ATOMIC_RELAXED); }
void native_legacy_swap_validation_observed(bool ok, unsigned reason, const void *, const void *)
{
    if (ok) __atomic_fetch_add(&pong_gop_validated, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&pong_gop_observed[4], ok ? 0 : reason, __ATOMIC_RELAXED);
}
void native_legacy_transfer_observed(IOReturn result, const void *, uint64_t bytes)
{
    if (result == kIOReturnSuccess && bytes) __atomic_fetch_add(&pong_gop_copied, 1, __ATOMIC_RELAXED);
    __atomic_store_n(&pong_gop_observed[5], uint32_t(result), __ATOMIC_RELAXED);
}
void native_legacy_retirement_observed(IOService *) { __atomic_fetch_add(&pong_gop_observed[6], 1, __ATOMIC_RELAXED); }
void native_legacy_vsync_observed(unsigned event, unsigned) { __atomic_store_n(&pong_gop_observed[7], event, __ATOMIC_RELAXED); }
void native_legacy_pm_observed(unsigned, IOReturn result, unsigned long)
{
    __atomic_store_n(&pong_gop_observed[8], uint32_t(result), __ATOMIC_RELAXED);
}
extern "C" void pong_macos_gop_stage_timing(unsigned stage, uint64_t ticks)
{
    if (stage < 4) __atomic_fetch_add(&pong_gop_stage_ticks[stage], ticks, __ATOMIC_RELAXED);
}
void native_legacy_copy_timing_observed(uint64_t ticks, uint64_t bytes)
{
    __atomic_fetch_add(&pong_gop_copy_ticks, ticks, __ATOMIC_RELAXED);
    __atomic_fetch_add(&pong_gop_copy_bytes, bytes, __ATOMIC_RELAXED);
}
void native_legacy_frame_colors_observed(const uint32_t *, const uint64_t *, uint64_t) {}
void native_legacy_frame_observed(unsigned kind, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)
{
    __atomic_store_n(&pong_gop_observed[9], kind, __ATOMIC_RELAXED);
}
void native_legacy_surface_rejected(uint64_t width, uint64_t height, uint32_t format, uint32_t planes,
                                    uint64_t stride, uint64_t allocation, uint64_t descriptorLength)
{
    __atomic_store_n(&pong_gop_observed[10], format, __ATOMIC_RELAXED);
    const uint32_t prior = __atomic_fetch_add(&pong_gop_rejected_surfaces, 1, __ATOMIC_RELAXED);
    if (prior < 8) {
        IOLog("Pong display surface rejected: %llux%llu format=%#x planes=%u stride=%llu allocation=%llu descriptor=%llu\n",
              (unsigned long long)width, (unsigned long long)height, format, planes, (unsigned long long)stride,
              (unsigned long long)allocation, (unsigned long long)descriptorLength);
    }
}
// There is no separate userland GOP presenter on Pong macOS.
bool native_legacy_gpu_offer(void *, IOMemoryDescriptor *, uint64_t, uint32_t, uint32_t, uint32_t) { return false; }
void native_legacy_gpu_fallback_observed(int) {}
void pong_macos_gop_boot_sample(void)
{
    static bool memoryRecorded;
    if (!__atomic_exchange_n(&memoryRecorded, true, __ATOMIC_RELAXED)) {
        IOLog("Pong VM: managed=%llu actual=%llu window_base=%#lx window_bytes=%#lx\n",
              (unsigned long long)max_mem, (unsigned long long)mem_actual, gPhysBase,gPhysSize);
        pmap_paddr_t base=0,end=0;
        for(unsigned index=0;index<16 && arm_vm_outside_range(index,&base,&end);++index)
            IOLog("Pong VM: outside range %u %#llx..%#llx\n",index,(unsigned long long)base,(unsigned long long)end);
        const pmap_paddr_t limit=gPhysBase+gPhysSize;
        for(pmap_paddr_t cursor=gPhysBase;cursor<limit && arm_vm_excluded_range(cursor,&base,&end) &&
            base<limit && end>cursor;cursor=end)
            IOLog("Pong VM: excluded %#llx..%#llx\n",(unsigned long long)base,(unsigned long long)end);
    }
    IOLog("Pong GOP sample: registered=%u opens=%u open_status=%#x swaps=%u validation_reason=%u copies=%u copy_status=%#x retirements=%u\n",
          __atomic_load_n(&pong_gop_observed[2], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_client_calls, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[1], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_validated, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[4], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_copied, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[5], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[6], __ATOMIC_RELAXED));
    const uint64_t copyTicks = __atomic_load_n(&pong_gop_copy_ticks, __ATOMIC_RELAXED);
    const uint64_t copyBytes = __atomic_load_n(&pong_gop_copy_bytes, __ATOMIC_RELAXED);
    const uint32_t copyCount = __atomic_load_n(&pong_gop_copied, __ATOMIC_RELAXED);
    const uint64_t copyUsAvg = copyCount ? (copyTicks / 24ULL) / copyCount : 0ULL;
    const uint64_t copyKiBAvg = copyCount ? (copyBytes / 1024ULL) / copyCount : 0ULL;
    IOLog("Pong GOP copy timing: copies=%u avg_us=%llu avg_kib=%llu total_ticks=%llu\n",
          copyCount, (unsigned long long)copyUsAvg, (unsigned long long)copyKiBAvg,
          (unsigned long long)copyTicks);
    if (copyCount) {
        const uint64_t t0 = __atomic_load_n(&pong_gop_stage_ticks[0], __ATOMIC_RELAXED);
        const uint64_t t1 = __atomic_load_n(&pong_gop_stage_ticks[1], __ATOMIC_RELAXED);
        const uint64_t t2 = __atomic_load_n(&pong_gop_stage_ticks[2], __ATOMIC_RELAXED);
        const uint64_t t3 = __atomic_load_n(&pong_gop_stage_ticks[3], __ATOMIC_RELAXED);
        IOLog("Pong GOP split avg_us: map=%llu flush=%llu rot=%llu dpu=%llu\n",
              (unsigned long long)((t0 / 24ULL) / copyCount),
              (unsigned long long)((t1 / 24ULL) / copyCount),
              (unsigned long long)((t2 / 24ULL) / copyCount),
              (unsigned long long)((t3 / 24ULL) / copyCount));
    }
    const uint64_t halfSamples = native_legacy_center_half[1];
    if (halfSamples) {
        const uint64_t rgba = native_legacy_center_half[0];
        IOLog("Pong GOP 64-bit source center: count=%llu words=%04x/%04x/%04x/%04x\n",
              (unsigned long long)halfSamples, unsigned(rgba & 0xffff), unsigned((rgba >> 16) & 0xffff),
              unsigned((rgba >> 32) & 0xffff), unsigned(rgba >> 48));
    }
    IOLog("Pong display methods: sync=%u async=%u pm_status=%#x vsync_event=%u rejected_surfaces=%u last_format=%#x\n",
          __atomic_load_n(&pong_gop_method_count, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_async_count, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[8], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[7], __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_rejected_surfaces, __ATOMIC_RELAXED),
          __atomic_load_n(&pong_gop_observed[10], __ATOMIC_RELAXED));
    IOService *root = IOService::getServiceRoot();
    if (&pong_video_boot_sample) pong_video_boot_sample();
    IOLog("Pong display dependencies: IOKit busy=%u clock_source=%u clock_root=%u clock_manager=%u clock_daemon=%u network_stack=%u ethernet=%u wifi=%u\n",
          root ? root->getBusyState() : 0, unsigned(timeSyncTimeReady()),
          unsigned(hasMatchedService("IOTimeSyncRootService")), unsigned(hasMatchedService("IOTimeSyncClockManager")),
          unsigned(hasMatchedService("IOTimeSyncDaemonService")), unsigned(hasMatchedService("IONetworkStack")),
          unsigned(hasMatchedService("IOEthernetInterface")), unsigned(hasMatchedService("IO80211Interface")));
}
}


#include <kern/locks.h>
#include <kern/clock.h>
#include <machine/machine_routines.h>
#include "PongMacDisplayMode.h"

namespace {
constexpr uint32_t kBandCols = 16; // 16 contiguous dst px = 64B WC burst; 16 src rows ~= 76 4K pages
constexpr uint32_t kBlockRows = 16; // 16 src px = 128B (2 cache lines) per row; 1 KiB L1 tile
constexpr unsigned kRotWorkers = 7; // + caller = 8 threads with dynamic band claiming
struct RotJob {
    bool is64 = false;
    bool encoded = false;
    const uint8_t *table = nullptr;
    uint32_t *out = nullptr;
    const uint8_t *src = nullptr;
    uint64_t stride = 0;
    uint32_t gen = 0;
    uint32_t done = 0;
    uint32_t nextBand = 0;
    uint32_t totalBands = 0;
    bool started = false;
    lck_grp_t *grp = nullptr;
    lck_mtx_t *mtx = nullptr;
};
RotJob gRot;
static uint8_t gEncHalfTable[32768];


static inline uint32_t pongEncHalfChFast(uint16_t h) {
    if (__builtin_expect(h >= 0x3c00u, 0)) return h <= 0x7c00u ? 255u : 0u;
    if (__builtin_expect(h < 0x1800u, 0)) return 0u;
    const uint32_t sh = 25u - (h >> 10);
    const uint32_t q = (((1024u + (h & 0x3ffu)) * 255u) + (1u << (sh - 1u))) >> sh;
    return q > 255u ? 255u : q;
}
__attribute__((unused)) static inline uint32_t pongEncHalfPx(uint64_t p) {
    return 0xff000000u |
           (pongEncHalfChFast(uint16_t(p)) << 16) |
           (pongEncHalfChFast(uint16_t(p >> 16)) << 8) |
           pongEncHalfChFast(uint16_t(p >> 32));
}
static inline void store64Wc(uint32_t *dst, const uint32_t b[16]) {
    const uint64_t w0 = uint64_t(b[0])  | (uint64_t(b[1])  << 32);
    const uint64_t w1 = uint64_t(b[2])  | (uint64_t(b[3])  << 32);
    const uint64_t w2 = uint64_t(b[4])  | (uint64_t(b[5])  << 32);
    const uint64_t w3 = uint64_t(b[6])  | (uint64_t(b[7])  << 32);
    const uint64_t w4 = uint64_t(b[8])  | (uint64_t(b[9])  << 32);
    const uint64_t w5 = uint64_t(b[10]) | (uint64_t(b[11]) << 32);
    const uint64_t w6 = uint64_t(b[12]) | (uint64_t(b[13]) << 32);
    const uint64_t w7 = uint64_t(b[14]) | (uint64_t(b[15]) << 32);
    __asm__ volatile(
        "stnp %0, %1, [%8]\n\t"
        "stnp %2, %3, [%8, #16]\n\t"
        "stnp %4, %5, [%8, #32]\n\t"
        "stnp %6, %7, [%8, #48]"
        :
        : "r"(w0), "r"(w1), "r"(w2), "r"(w3), "r"(w4), "r"(w5), "r"(w6), "r"(w7), "r"(dst)
        : "memory");
}
static inline uint32_t pongTblHalfPx(uint64_t p, const uint8_t *t) {
    const uint16_t r = uint16_t(p), g = uint16_t(p >> 16), b = uint16_t(p >> 32);
    const uint32_t rv = (r & 0x8000u) ? 0u : t[r];
    const uint32_t gv = (g & 0x8000u) ? 0u : t[g];
    const uint32_t bv = (b & 0x8000u) ? 0u : t[b];
    return 0xff000000u | (rv << 16) | (gv << 8) | bv;
}

template <typename Pixel, typename Convert>
static void rotateBand(uint32_t *out, const uint8_t *src, uint64_t stride,
                       uint32_t startX, uint32_t cols, Convert conv) {
    using namespace PongMacDisplayMode;
    const Pixel *srcRows[kBandCols];
    for (uint32_t c = 0; c < cols; ++c) {
        srcRows[c] = reinterpret_cast<const Pixel *>(src + stride * (Width - 1u - startX - c));
    }
    if (__builtin_expect(cols == kBandCols, 1)) {
        uint32_t blk[kBlockRows][kBandCols];
        for (uint32_t y0 = 0; y0 < Height; y0 += kBlockRows) {
            const uint32_t rows = (Height - y0 < kBlockRows) ? (Height - y0) : kBlockRows;
            for (uint32_t c = 0; c < kBandCols; ++c) {
                const Pixel *p = srcRows[c] + y0;
                if (y0 + 32u < Height) {
                    __builtin_prefetch(p + 16u, 0, 1);
                    __builtin_prefetch(p + 24u, 0, 1);
                }
                for (uint32_t dy = 0; dy < rows; ++dy) {
                    blk[dy][c] = conv(p[dy]);
                }
            }
            for (uint32_t dy = 0; dy < rows; ++dy) {
                store64Wc(out + size_t(y0 + dy) * Width + startX, blk[dy]);
            }
        }
    } else {
        for (uint32_t y = 0; y < Height; ++y) {
            uint32_t *dst = out + size_t(y) * Width + startX;
            for (uint32_t c = 0; c < cols; ++c) dst[c] = conv(srcRows[c][y]);
        }
    }
}

static void rotateBandBgra32Fast(uint32_t *out, const uint8_t *src, uint64_t stride,
                                 uint32_t startX, uint32_t cols) {
    using namespace PongMacDisplayMode;
    const uint32_t *srcRows[kBandCols];
    for (uint32_t c = 0; c < cols; ++c) {
        srcRows[c] = reinterpret_cast<const uint32_t *>(src + stride * (Width - 1u - startX - c));
    }
    if (__builtin_expect(cols == kBandCols && ((((uintptr_t)src | stride) & 7u) == 0u), 1)) {
        uint32_t blk[kBlockRows][kBandCols];
        constexpr uint64_t kOpaque = 0xff000000ff000000ULL;
        for (uint32_t y0 = 0; y0 < Height; y0 += kBlockRows) {
            const uint32_t rows = (Height - y0 < kBlockRows) ? (Height - y0) : kBlockRows;
            for (uint32_t c = 0; c < kBandCols; ++c) {
                const uint32_t *p = srcRows[c] + y0;
                if (y0 + 32u < Height) {
                    __builtin_prefetch(p + 16u, 0, 1);
                }
                const uint64_t *p64 = reinterpret_cast<const uint64_t *>(p);
                for (uint32_t dy = 0; dy < rows; dy += 2u) {
                    const uint64_t pair = p64[dy >> 1] | kOpaque;
                    blk[dy][c] = uint32_t(pair);
                    blk[dy + 1u][c] = uint32_t(pair >> 32);
                }
            }
            for (uint32_t dy = 0; dy < rows; ++dy) {
                store64Wc(out + size_t(y0 + dy) * Width + startX, blk[dy]);
            }
        }
    } else {
        rotateBand<uint32_t>(out, src, stride, startX, cols,
                             [](uint32_t p) { return p | 0xff000000u; });
    }
}

static void drainBands() {
    using namespace PongMacDisplayMode;
    for (;;) {
        const uint32_t b = __atomic_fetch_add(&gRot.nextBand, 1u, __ATOMIC_RELAXED);
        if (b >= gRot.totalBands) break;
        const uint32_t startX = b * kBandCols;
        const uint32_t cols = (Width - startX < kBandCols) ? (Width - startX) : kBandCols;
        if (gRot.is64) {
            const uint8_t *tbl = gRot.encoded ? gEncHalfTable : gRot.table;
            rotateBand<uint64_t>(gRot.out, gRot.src, gRot.stride, startX, cols,
                                 [tbl](uint64_t p) { return pongTblHalfPx(p, tbl); });
        } else {
            rotateBandBgra32Fast(gRot.out, gRot.src, gRot.stride, startX, cols);
        }
    }
}

static unsigned gRotActiveWorkers = 0;

static void rotWorker(void *, wait_result_t) {
    uint32_t seen = 0;
    for (;;) {
        lck_mtx_lock(gRot.mtx);
        while (gRot.gen == seen) {
            assert_wait(event_t(&gRot.gen), THREAD_UNINT);
            lck_mtx_unlock(gRot.mtx);
            thread_block(THREAD_CONTINUE_NULL);
            lck_mtx_lock(gRot.mtx);
        }
        seen = gRot.gen;
        lck_mtx_unlock(gRot.mtx);
        drainBands();
        if (__atomic_add_fetch(&gRot.done, 1u, __ATOMIC_ACQ_REL) == gRotActiveWorkers) {
            lck_mtx_lock(gRot.mtx);
            thread_wakeup(event_t(&gRot.done));
            lck_mtx_unlock(gRot.mtx);
        }
    }
}

static bool ensureRotInit() {
    if (__atomic_load_n(&gRot.started, __ATOMIC_ACQUIRE)) return true;
    static int initOnce;
    if (__atomic_exchange_n(&initOnce, 1, __ATOMIC_ACQ_REL)) return false;
    for (unsigned h = 0; h < 32768u; ++h) gEncHalfTable[h] = uint8_t(pongEncHalfChFast(uint16_t(h)));
    unsigned threads = kRotWorkers + 1;
    PE_parse_boot_argn("gop-rot-threads", &threads, sizeof(threads));
    if (threads > kRotWorkers + 1) threads = kRotWorkers + 1;
    if (threads > 1) {
        gRot.grp = lck_grp_alloc_init("pong-gop-rot", LCK_GRP_ATTR_NULL);
        gRot.mtx = gRot.grp ? lck_mtx_alloc_init(gRot.grp, LCK_ATTR_NULL) : nullptr;
        if (gRot.mtx) {
            unsigned started = 0;
            for (unsigned i = 1; i < threads; ++i) {
                thread_t th = nullptr;
                if (kernel_thread_start(rotWorker, nullptr, &th) == KERN_SUCCESS) {
                    thread_deallocate(th);
                    ++started;
                } else {
                    break;
                }
            }
            gRotActiveWorkers = started;
            if (!started) gRot.mtx = nullptr;
        }
    }
    __atomic_store_n(&gRot.started, true, __ATOMIC_RELEASE);
    return true;
}
} // namespace

extern "C" bool pong_rotate_panel(uint32_t *out, const void *src, uint64_t len, uint64_t stride,
                                  bool is64, bool encoded, const uint8_t *table) {
    using namespace PongMacDisplayMode;
    const uint64_t elem = is64 ? 8u : 4u;
    if (!out || !src || (stride & (elem - 1u)) || stride < uint64_t(Height) * elem || stride > len / Width)
        return false;
    if (is64 && !encoded && !table) return false;
    if (!ensureRotInit()) return false;
    gRot.is64 = is64;
    gRot.encoded = encoded;
    gRot.table = table;
    gRot.out = out;
    gRot.src = static_cast<const uint8_t *>(src);
    gRot.stride = stride;
    gRot.totalBands = (Width + kBandCols - 1u) / kBandCols;
    __atomic_store_n(&gRot.nextBand, 0u, __ATOMIC_RELEASE);
    if (!gRot.mtx || !gRotActiveWorkers || ml_at_interrupt_context()) {
        drainBands();
        return true;
    }
    lck_mtx_lock(gRot.mtx);
    __atomic_store_n(&gRot.done, 0u, __ATOMIC_RELAXED);
    ++gRot.gen;
    thread_wakeup(event_t(&gRot.gen));
    lck_mtx_unlock(gRot.mtx);
    drainBands();
    lck_mtx_lock(gRot.mtx);
    while (__atomic_load_n(&gRot.done, __ATOMIC_ACQUIRE) < gRotActiveWorkers) {
        assert_wait(event_t(&gRot.done), THREAD_UNINT);
        lck_mtx_unlock(gRot.mtx);
        thread_block(THREAD_CONTINUE_NULL);
        lck_mtx_lock(gRot.mtx);
    }
    lck_mtx_unlock(gRot.mtx);
    return true;
}
