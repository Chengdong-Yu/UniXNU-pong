/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * SM8475 Adreno 730 DCVS runner using upstream UniXNU-sheng GpuDcvsPolicy.h over
 * Pong's real captured DT OPP table (PongAdrenoPowerProfile.h, 220..900 MHz).
 * Every accepted vote requires a matching GMU HFI ACK.
 */
#pragma once
#include <IOKit/IOLib.h>
#include <stdint.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include "GpuDcvsPolicy.h"
#include "PongAdrenoCp.h"
#include "PongAdrenoGmu.h"
#include "PongAdrenoPower.h"

extern "C" volatile uint32_t sheng_system_sleeping __attribute__((weak_import));
extern "C" volatile uint32_t native_legacy_panel_off __attribute__((weak_import));
extern "C" int32_t pong_soc_hottest_mc_get(void) __attribute__((weak_import));
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
extern "C" uint32_t pong_touch_activity_count(void);
#else
extern "C" uint32_t pong_touch_activity_count(void) __attribute__((weak_import));
#endif

namespace PongGpuDcvs {
static uint32_t touchActivity() {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    return pong_touch_activity_count();
#else
    return pong_touch_activity_count ? pong_touch_activity_count() : 0;
#endif
}
struct Level { uint32_t mhz, gpu, bus; };
static Level levels[PongAdrenoPowerLevelCount];
static uint32_t mhzTable[PongAdrenoPowerLevelCount];
static unsigned count;
static PongGpuGmuDevice *device;

static bool read(uint32_t word, uint32_t &value) {
    const size_t offset = size_t(word) * 4 - 0x68000;
    return word * 4 >= 0x68000 && offset <= 0x37000 - 4 &&
        !device->io.read32(device->io.cookie, PongGpuGmu, offset, &value);
}
static bool write(uint32_t word, uint32_t value) {
    const size_t offset = size_t(word) * 4 - 0x68000;
    return word * 4 >= 0x68000 && offset <= 0x37000 - 4 &&
        !device->io.write32(device->io.cookie, PongGpuGmu, offset, value);
}
static bool busyTicks(uint64_t &value) {
    uint32_t hi = 0, lo = 0, next = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (!read(0x23b11, hi) || !read(0x23b10, lo) || !read(0x23b11, next)) return false;
        if (hi == next) { value = (uint64_t(hi) << 32) | lo; return true; }
    }
    return false;
}
static void stop() __attribute__((noreturn));
static void stop() { thread_terminate(current_thread()); thread_block(THREAD_CONTINUE_NULL); __builtin_unreachable(); }

static void worker(void *, wait_result_t) {
    uint32_t select = 0, enabled = 0;
    if (!read(0x1f841, select) || !read(0x1f840, enabled) ||
        !write(0x23b0e, 0xff000000) || !write(0x1f841, (select & ~0xffu) | (1u << 5)) ||
        !write(0x1f840, enabled | 1) || device->io.barrier(device->io.cookie)) {
        IOLog("Pong GPU DCVS: SKIP real busy counter unavailable\n");
        stop();
    }
    uint64_t lastBusy = 0;
    if (!busyTicks(lastBusy)) { IOLog("Pong GPU DCVS: SKIP counter read failed\n"); stop(); }

    const unsigned top = count - 1u;
    const unsigned floorIdx = sheng_gpu_level_for(mhzTable, top, 364u);
    const unsigned activeIdx = sheng_gpu_level_for(mhzTable, top, 710u);
    const ShengGpuDcvsConfig baseCfg = sheng_gpu_dcvs_make_config(
        mhzTable, top, floorIdx, activeIdx, /*idle_ms=*/400u, /*max_c=*/102u, /*hyst_c=*/6u);
    ShengGpuDcvsState state{};
    unsigned current = top, hold = 0, votes = 0;
    uint64_t lastTime = mach_absolute_time(), idleSince = lastTime, runNs = 0, touchEnd = 0, wakeEnd = 0;
    uint64_t boostSpan = 0, wakeSpan = 0;
    nanoseconds_to_absolutetime(600000000ull, &boostSpan);
    nanoseconds_to_absolutetime(300000000ull, &wakeSpan);
    uint32_t touches = touchActivity();
    bool rested = false, wasSleeping = false, wasActive = true, wasPanelOff = false;

    IOLog("Pong GPU DCVS: upstream GpuDcvsPolicy ready OPPs=%u floor=%uMHz active=%uMHz top=%uMHz idle=400ms therm=96..102C\n",
          count, mhzTable[floorIdx], mhzTable[activeIdx], mhzTable[top]);

    for (;;) {
        IOSleep(wasPanelOff ? 200 : (wasActive ? 8 : (rested ? 40 : 16)));
        uint64_t ticks = 0;
        if (&sheng_system_sleeping && __atomic_load_n(&sheng_system_sleeping, __ATOMIC_ACQUIRE)) {
            wasSleeping = true;
            continue;
        }
        if (device->poisoned || device->hfi.poisoned || !device->power_started || !busyTicks(ticks) || ticks < lastBusy) {
            IOLog("Pong GPU DCVS: stopped on firmware/counter change\n");
            stop();
        }
        const uint64_t now = mach_absolute_time();
        uint64_t ns = 0;
        if (wasSleeping) {
            wasSleeping = false;
            lastTime = now;
            lastBusy = ticks;
            idleSince = now;
            continue;
        }
        if (now < lastTime) { IOLog("Pong GPU DCVS: invalid monotonic sample\n"); stop(); }
        absolutetime_to_nanoseconds(now - lastTime, &ns);
        lastTime = now;
        const uint64_t delta = ticks - lastBusy;
        lastBusy = ticks;
        if (!ns) continue;

        uint64_t busyNs = delta > UINT64_MAX / 625 ? ns : delta * 625 / 12;
        if (busyNs > ns) busyNs = ns;
        const bool pending = PongAdrenoCpHasWork();
        const bool busyActive = (busyNs * 100ull >= ns) || pending;
        if (busyActive) idleSince = now;
        if (rested && busyActive) { rested = false; wakeEnd = now + wakeSpan; }
        uint64_t quietNs = 0;
        absolutetime_to_nanoseconds(now - idleSince, &quietNs);
        runNs = (busyNs * 100ull >= ns * 95ull) ? (runNs + ns) : 0ull;

        const uint32_t value = touchActivity();
        if (value != touches) touchEnd = now + boostSpan;
        touches = value;

        const bool panelOff = (&native_legacy_panel_off && __atomic_load_n(&native_legacy_panel_off, __ATOMIC_ACQUIRE) != 0);
        const int32_t socMc = &pong_soc_hottest_mc_get ? pong_soc_hottest_mc_get() : SHENG_GPU_THERMAL_NONE;
        const uint64_t needMhz = (busyNs * 2ull * uint64_t(mhzTable[current])) / ns;

        unsigned wanted = baseCfg.floor;
        if (panelOff) {
            touchEnd = 0;
            wakeEnd = 0;
            rested = true;
            state.down = 0;
        } else {
            const ShengGpuDcvsInput in{
                current, hold, busyActive ? 1u : 0u, busyActive, busyActive,
                busyNs, ns, needMhz, needMhz, runNs, quietNs,
                now < touchEnd, now < wakeEnd, socMc
            };
            const ShengGpuDcvsDecision dec = sheng_gpu_dcvs_decide(&baseCfg, &in, &state);
            wanted = dec.want;
            if (dec.rested) rested = true;
        }
        wasPanelOff = panelOff;
        wasActive = !panelOff && (busyActive || now < touchEnd || now < wakeEnd);
        if (wanted != current) {
            PongGpuPowerResult result{};
            const auto status = PongAdrenoGmuVotePower(device, levels[wanted].gpu, levels[wanted].bus, &result);
            if (status || result.acknowledged != 1 || result.firmware_error) {
                IOLog("Pong GPU DCVS: vote failed status=%u fw=%u\n", unsigned(status), result.firmware_error);
                stop();
            }
            if (votes < 8) {
                ++votes;
                IOLog("Pong GPU DCVS: %u->%u MHz DDR=%u busy=%llu%% pending=%u\n",
                      mhzTable[current], mhzTable[wanted], levels[wanted].bus,
                      busyNs * 100ull / ns, unsigned(pending));
            }
            hold = wanted > current;
            current = wanted;
            state.down = 0;
        }
    }
}

static void start(PongGpuGmuDevice *gmu, const PongPowerInputs &inputs, unsigned initialLevel) {
    if (!gmu || !gmu->power_started || !gmu->gpu_held || gmu->poisoned || initialLevel != 0) {
        IOLog("Pong GPU DCVS: SKIP startup prerequisites or fixed boot OPP\n");
        return;
    }
    count = 0;
    for (unsigned p = PongAdrenoPowerLevelCount; p-- > 0;) {
        PongPowerTables tables{};
        if (PongAdrenoBuildPowerTables(&inputs, p, &tables) != PongPowerSuccess) continue;
        const uint32_t mhz = (p == 0 && PongAdrenoOcMHz) ? PongAdrenoOcMHz : PongAdrenoPowerLevels[p].hz / 1000000u;
        if (!mhz || (count && mhz <= mhzTable[count - 1])) {
            IOLog("Pong GPU DCVS: SKIP nonascending native OPPs\n");
            return;
        }
        mhzTable[count] = mhz;
        levels[count++] = {mhz, tables.gpu_index, tables.bus_index};
    }
    if (count < 2) { IOLog("Pong GPU DCVS: SKIP native OPP table incomplete\n"); return; }
    device = gmu;
    thread_t thread = THREAD_NULL;
    if (kernel_thread_start(worker, nullptr, &thread) != KERN_SUCCESS) {
        IOLog("Pong GPU DCVS: SKIP thread start failed\n");
        return;
    }
    thread_deallocate(thread);
}
}
