/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* SM8475 Pong CPU/L3 DVFS using upstream UniXNU-sheng CpuFreqProbe.cpp governor and
 * ThermalPolicy.h domain-aware TSENS protection over Pong's real hardware EPSS LUTs
 * (0x17d91000..3000, L3 0x17d90000, 4+3+1 topology). Zero hardcoded frequency caps.
 *
 * pong_cpu_policy=0 disables EPSS votes; 1 (default) runs the upstream sheng governor.
 */
#pragma once
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <stdint.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>

extern "C" uint64_t pong_cpu_idle_mach(unsigned int);
extern "C" uint32_t pong_touch_activity_count(void) __attribute__((weak_import));
extern "C" uint32_t pong_gpu_submission_count(void) __attribute__((weak_import));
extern "C" volatile uint32_t sheng_system_sleeping __attribute__((weak_import));
extern "C" volatile uint32_t native_legacy_panel_off __attribute__((weak_import));

static volatile int32_t gPongSocHottestMc = INT32_MIN;
extern "C" int32_t pong_soc_hottest_mc_get(void) {
    return __atomic_load_n(&gPongSocHottestMc, __ATOMIC_RELAXED);
}

namespace PongCpuPolicy {
constexpr unsigned kLutEntries = 40u;
constexpr uint32_t kXoKHz = 19200u;
constexpr uint32_t kGpllHalfKHz = 300000u;
constexpr uint32_t kRegEnable = 0x0u;
constexpr uint32_t kRegL3Vote = 0x90u;
constexpr uint32_t kRegDcvsCtrl = 0xb0u;
constexpr uint32_t kRegFreqLut = 0x100u;
constexpr uint32_t kRegPerfState = 0x320u;
constexpr uint64_t kDownHoldNs = 64000000ull;        // sheng CpuFreqProbe.cpp: 64 ms
constexpr uint64_t kD2FrameDownHoldNs = 160000000ull; // sheng CpuFreqProbe.cpp: 160 ms on prime during framing
constexpr uint64_t kQuietFloorNs = 200000000ull;      // hold P domains >= 50% outside boost until 200 ms quiet
constexpr uint64_t kSubmitGapNs = 64000000ull;        // sheng framing submit gap

struct TsensCtrl {
    uint64_t tm_base, srot_base;
    IOMemoryMap *tm_map = nullptr, *srot_map = nullptr;
    volatile uint32_t *tm = nullptr, *srot = nullptr;
    uint32_t ctrl = 0;
    bool live = false;
};
// Live SM8475 recovery DT bases: thermal-sensor@c263000 (SROT c222000) & @c265000 (SROT c223000).
static TsensCtrl tsens[2] = {{0x0c263000ull, 0x0c222000ull}, {0x0c265000ull, 0x0c223000ull}};

static void prepareTsens() {
    unsigned mapped = 0;
    for (unsigned i = 0; i < 2; ++i) {
        auto mTm = IODeviceMemory::withRange(tsens[i].tm_base, 0x1000);
        auto mSr = IODeviceMemory::withRange(tsens[i].srot_base, 0x1000);
        if (mTm) { tsens[i].tm_map = mTm->map(kIOMapAnywhere | kIOMapInhibitCache); mTm->release(); }
        if (mSr) { tsens[i].srot_map = mSr->map(kIOMapAnywhere | kIOMapInhibitCache); mSr->release(); }
        tsens[i].tm = tsens[i].tm_map ? reinterpret_cast<volatile uint32_t *>(tsens[i].tm_map->getVirtualAddress()) : nullptr;
        tsens[i].srot = tsens[i].srot_map ? reinterpret_cast<volatile uint32_t *>(tsens[i].srot_map->getVirtualAddress()) : nullptr;
        if (tsens[i].tm && tsens[i].srot) {
            const uint32_t ctrl = tsens[i].srot[0x4 / 4];
            if (ctrl & 1u) {
                tsens[i].ctrl = ctrl;
                tsens[i].live = true;
                ++mapped;
            }
        }
    }
    IOLog("Pong TSENS: mapped=%u/2 controllers (read-only SM8475)\n", mapped);
}

static inline int32_t tsensDecodeMc(uint32_t status) {
    const uint32_t field = status & 0xfffu;
    const int32_t tenths = (field & 0x800u) ? (int32_t)field - 0x1000 : (int32_t)field;
    return tenths * 100;
}

static int32_t sampleTsensHottestMc(unsigned *outCtrl = nullptr, unsigned *outSensor = nullptr) {
    int32_t hottest = INT32_MIN;
    unsigned hotC = 0, hotS = 0;
    for (unsigned c = 0; c < 2; ++c) {
        if (!tsens[c].live) continue;
        for (unsigned s = 0; s < 16; ++s) {
            if (!(tsens[c].ctrl & (1u << (3u + s)))) continue;
            uint32_t st[3] = {};
            unsigned n = 0;
            do { st[n] = tsens[c].tm[(0xa0u + 4u * s) / 4u]; }
            while (!(st[n++] & (1u << 21)) && n < 3u);
            int32_t mc = INT32_MIN;
            bool ok = false;
            for (unsigned k = 0; k < n; ++k) {
                if (st[k] & (1u << 21)) { mc = tsensDecodeMc(st[k]); ok = true; break; }
            }
            if (!ok) {
                for (unsigned k = 1; k < n; ++k) {
                    if ((st[k] & 0xfffu) == (st[k - 1] & 0xfffu)) { mc = tsensDecodeMc(st[k]); ok = true; break; }
                }
            }
            if (ok && mc >= -20000 && mc <= 130000 && mc > hottest) {
                hottest = mc;
                hotC = c;
                hotS = s;
            }
        }
    }
    if (outCtrl) *outCtrl = hotC;
    if (outSensor) *outSensor = hotS;
    return hottest;
}

// Upstream UniXNU-sheng ThermalPolicy.h domain-aware cap (% of non-turbo max):
// E-cluster (d0) sheds gently first to preserve package power budget for Gold (d1) & Prime (d2).
static unsigned thermalDomainCapPct(unsigned di, int32_t mc) {
    if (mc == INT32_MIN) return 100u;
    if (di == 0u) {
        if (mc >= 101000) return 73u;
        if (mc >= 97000) return 83u;
        if (mc >= 94000) return 89u;
        return 100u;
    }
    if (di == 1u) {
        if (mc < 98000) return 100u;
        if (mc >= 105000) return 65u;
        return 100u - unsigned((mc - 98000) * 35 / 7000);
    }
    if (mc < 99000) return 100u;
    if (mc >= 106000) return 65u;
    return 100u - unsigned((mc - 99000) * 35 / 7000);
}

static inline uint32_t lutKHz(uint32_t row) {
    return (row >> 30) ? kXoKHz * (row & 0xffu) : kGpllHalfKHz;
}

struct Domain {
    unsigned first, count;
    IOMemoryMap *map = nullptr;
    volatile uint32_t *regs = nullptr, *pdmem = nullptr;
    uint8_t idx[kLutEntries]{};   // ascending non-turbo hardware LUT indices
    uint32_t khz[kLutEntries]{};
    unsigned levels = 0;          // non-turbo row count
    bool hasBoost = false;
    uint8_t boostIdx = 0;
    uint32_t boostKHz = 0;
    unsigned cur = 0;             // 0..levels-1, or levels == boost
    uint64_t downNs = 0, quietNs = 0;
    bool live = false;
};
// Pong SM8475 real cluster topology: 4x A510 (0-3), 3x A710 (4-6), 1x X2 (7).
static Domain domains[] = {{0, 4}, {4, 3}, {7, 1}};
static IOMemoryMap *pdmem_map;
static unsigned mode = 1, started;
static IOMemoryMap *l3_map;
static volatile uint32_t *l3_regs;
static uint8_t l3_idx[kLutEntries];
static uint32_t l3_khz[kLutEntries];
static unsigned l3_count, l3_cur = UINT32_MAX;
static uint64_t l3_downNs;

static inline uint32_t domainKHz(const Domain &d, unsigned pos) {
    return (pos == d.levels && d.hasBoost) ? d.boostKHz : d.khz[pos];
}
static inline uint8_t domainHwIdx(const Domain &d, unsigned pos) {
    return (pos == d.levels && d.hasBoost) ? d.boostIdx : d.idx[pos];
}

static void setL3(unsigned pos) {
    if (!l3_regs || !(l3_regs[kRegEnable / 4] & 1u) || pos >= l3_count) return;
    const uint32_t hw = l3_idx[pos];
    if (l3_regs[kRegL3Vote / 4] != hw || l3_cur != pos) {
        l3_regs[kRegL3Vote / 4] = hw;
        __asm__ volatile("dsb oshst" ::: "memory");
        l3_cur = pos;
    }
}

static void prepareL3() {
    auto mem = IODeviceMemory::withRange(0x17d90000ull, 4096);
    if (!mem) return;
    l3_map = mem->map(kIOMapAnywhere | kIOMapInhibitCache);
    mem->release();
    if (!l3_map) return;
    auto regs = reinterpret_cast<volatile uint32_t *>(l3_map->getVirtualAddress());
    if (!(regs[kRegEnable / 4] & 1u)) return;
    uint32_t prev = 0;
    l3_count = 0;
    for (unsigned i = 0; i < kLutEntries; ++i) {
        const uint32_t khz = lutKHz(regs[(kRegFreqLut + 4u * i) / 4]);
        if (i > 0 && khz == prev) break;
        if (khz < kGpllHalfKHz || khz > 3200000u) return;
        prev = khz;
        unsigned at = l3_count;
        while (at > 0 && l3_khz[at - 1] > khz) {
            l3_khz[at] = l3_khz[at - 1];
            l3_idx[at] = l3_idx[at - 1];
            --at;
        }
        l3_khz[at] = khz;
        l3_idx[at] = uint8_t(i);
        ++l3_count;
    }
    if (l3_count < 2) { l3_count = 0; return; }
    l3_regs = regs;
    l3_cur = UINT32_MAX;
    setL3(l3_count - 1u);
    IOLog("Pong CPU: native L3 LUT=%u %u..%u MHz\n", l3_count, l3_khz[0] / 1000u, l3_khz[l3_count - 1] / 1000u);
}

static void stop() __attribute__((noreturn));
static void stop() { thread_terminate(current_thread()); thread_block(THREAD_CONTINUE_NULL); __builtin_unreachable(); }

static void insertSorted(uint8_t *idxs, uint32_t *khzs, unsigned &n, uint8_t hwIdx, uint32_t khz) {
    unsigned at = n;
    while (at > 0 && khzs[at - 1] > khz) {
        khzs[at] = khzs[at - 1];
        idxs[at] = idxs[at - 1];
        --at;
    }
    khzs[at] = khz;
    idxs[at] = hwIdx;
    ++n;
}

static bool prepareDomain(Domain &d, unsigned di) {
    auto mem = IODeviceMemory::withRange(0x17d91000ull + di * 4096ull, 4096);
    if (!mem) return false;
    d.map = mem->map(kIOMapAnywhere | kIOMapInhibitCache);
    mem->release();
    if (!d.map) return false;
    d.regs = reinterpret_cast<volatile uint32_t *>(d.map->getVirtualAddress());
    if (!(d.regs[kRegEnable / 4] & 1u)) return false;

    uint32_t prev = 0, rawRows = 0;
    uint8_t allIdx[kLutEntries]{};
    uint32_t allKHz[kLutEntries]{};
    unsigned allN = 0;
    d.levels = 0;
    d.hasBoost = false;
    d.boostKHz = 0;
    for (unsigned i = 0; i < kLutEntries; ++i) {
        const uint32_t row = d.regs[(kRegFreqLut + 4u * i) / 4];
        const uint32_t khz = lutKHz(row);
        if (i > 0 && khz == prev) break;
        if (khz < kGpllHalfKHz || khz > 4000000u || (i > 0 && khz < prev)) return false;
        prev = khz;
        ++rawRows;
        insertSorted(allIdx, allKHz, allN, uint8_t(i), khz);
        if (((row >> 16) & 7u) == 1u) {
            if (khz >= d.boostKHz) { d.hasBoost = true; d.boostIdx = uint8_t(i); d.boostKHz = khz; }
        } else {
            insertSorted(d.idx, d.khz, d.levels, uint8_t(i), khz);
        }
    }
    // Single-core cluster (d2) may mark every row as core-count 1: treat all rows as non-turbo.
    if (d.levels == 0u && allN >= 2u) {
        for (unsigned i = 0; i < allN; ++i) { d.idx[i] = allIdx[i]; d.khz[i] = allKHz[i]; }
        d.levels = allN;
        d.hasBoost = false;
        d.boostKHz = 0;
    } else if (d.hasBoost && d.levels > 0u && d.boostKHz <= d.khz[d.levels - 1]) {
        d.hasBoost = false;
    }
    if (d.levels < 2u || rawRows < 2u) return false;
    d.pdmem = reinterpret_cast<volatile uint32_t *>(pdmem_map->getVirtualAddress() + 0x804 + 4u * di);
    d.cur = d.levels - 1u;
    d.live = true;
    IOLog("Pong CPU: EPSS d%u CPU%u-%u LUT=%u/%u %u..%u MHz turbo=%u MHz per-core=%u\n",
          di, d.first, d.first + d.count - 1u, d.levels, rawRows,
          d.khz[0] / 1000u, d.khz[d.levels - 1] / 1000u,
          d.hasBoost ? d.boostKHz / 1000u : 0u, unsigned(d.regs[kRegDcvsCtrl / 4] & 1u));
    return true;
}

static void request(Domain &d, unsigned pos) {
    const uint32_t hw = domainHwIdx(d, pos);
    const unsigned cnt = (d.regs[kRegDcvsCtrl / 4] & 1u) ? d.count : 1u;
    bool changed = (*d.pdmem != hw);
    for (unsigned c = 0; c < cnt; ++c) changed |= (d.regs[kRegPerfState / 4 + c] != hw);
    if (!changed) return;
    *d.pdmem = hw;
    for (unsigned c = 0; c < cnt; ++c) d.regs[kRegPerfState / 4 + c] = hw;
    __asm__ volatile("dsb oshst" ::: "memory");
}

static void worker(void *, wait_result_t) {
    IOSleep(50);
    auto mem = IODeviceMemory::withRange(0x17d09000ull, 4096);
    if (mem) { pdmem_map = mem->map(kIOMapAnywhere | kIOMapInhibitCache); mem->release(); }
    if (!pdmem_map) { IOLog("Pong CPU: EPSS skipped: PDMEM unavailable\n"); stop(); }

    unsigned live = 0;
    for (unsigned di = 0; di < 3; ++di) if (prepareDomain(domains[di], di)) ++live;
    if (!live) { IOLog("Pong CPU: EPSS skipped: no valid native LUT\n"); stop(); }
    prepareL3();
    prepareTsens();

    uint64_t lastIdle[8];
    for (unsigned c = 0; c < 8; ++c) lastIdle[c] = pong_cpu_idle_mach(c);
    uint64_t lastT = mach_absolute_time();
    uint64_t boostAbs = 0, frameAbs = 0, thermStep = 0;
    nanoseconds_to_absolutetime(1000000000ull, &boostAbs); // sheng cpufreq-boost-ms=1000
    nanoseconds_to_absolutetime(300000000ull, &frameAbs);  // sheng cpufreq-frame-ms=300
    nanoseconds_to_absolutetime(250000000ull, &thermStep);
    uint64_t boostEnd = 0, frameEnd = 0, lastSubmitNs = 0, nextTherm = 0;
    bool haveSubmit = false, wasSleeping = false, active = true, thermWarn = false, thermLoggedInit = false;
    int32_t socMc = INT32_MIN;
    uint32_t touches = pong_touch_activity_count ? pong_touch_activity_count() : 0;
    uint32_t submits = pong_gpu_submission_count ? pong_gpu_submission_count() : 0;

    for (auto &d : domains) if (d.live) request(d, d.cur);
    IOLog("Pong CPU: upstream sheng governor ready (8/16ms boost=1000ms d0-hid=75%% frame=300ms/60%% quiet=50%%)\n");

    for (;;) {
        IOSleep(active ? 8 : 16);
        if (&sheng_system_sleeping && __atomic_load_n(&sheng_system_sleeping, __ATOMIC_ACQUIRE)) {
            wasSleeping = true;
            continue;
        }
        const uint64_t t = mach_absolute_time();
        if (wasSleeping) {
            wasSleeping = false;
            lastT = t;
            haveSubmit = false;
            for (unsigned c = 0; c < 8; ++c) lastIdle[c] = pong_cpu_idle_mach(c);
            continue;
        }
        const uint64_t dt = t - lastT;
        lastT = t;
        if (!dt) continue;
        uint64_t ns = 0;
        absolutetime_to_nanoseconds(dt, &ns);
        if (!ns) continue;

        const bool panelOff = (&native_legacy_panel_off && __atomic_load_n(&native_legacy_panel_off, __ATOMIC_ACQUIRE) != 0);
        if (!panelOff && t >= nextTherm) {
            nextTherm = t + thermStep;
            unsigned hotC = 0, hotS = 0;
            socMc = sampleTsensHottestMc(&hotC, &hotS);
            __atomic_store_n(&gPongSocHottestMc, socMc, __ATOMIC_RELAXED);
            if (!thermLoggedInit && socMc != INT32_MIN) {
                thermLoggedInit = true;
                const int32_t absMc = socMc < 0 ? -socMc : socMc;
                IOLog("Pong TSENS: initial hottest=%d.%dC (c=%u s=%u)\n", socMc / 1000, (absMc % 1000) / 100, hotC, hotS);
            }
            if (socMc >= 98000 && !thermWarn) {
                thermWarn = true;
                IOLog("Pong TSENS: thermal throttle ON hottest=%d.%dC (c=%u s=%u)\n", socMc / 1000, (socMc % 1000) / 100, hotC, hotS);
            } else if (socMc != INT32_MIN && socMc < 91000 && thermWarn) {
                thermWarn = false;
                IOLog("Pong TSENS: thermal throttle OFF hottest=%d.%dC (c=%u s=%u)\n", socMc / 1000, (socMc % 1000) / 100, hotC, hotS);
            }
        }
        if (!panelOff && pong_touch_activity_count) {
            const uint32_t nowTouch = pong_touch_activity_count();
            if (nowTouch != touches) { touches = nowTouch; boostEnd = t + boostAbs; }
        }
        if (!panelOff && pong_gpu_submission_count) {
            const uint32_t nowSub = pong_gpu_submission_count();
            if (nowSub != submits) {
                uint64_t nowNs = 0;
                absolutetime_to_nanoseconds(t, &nowNs);
                submits = nowSub;
                if (haveSubmit && nowNs >= lastSubmitNs && (nowNs - lastSubmitNs) <= kSubmitGapNs) {
                    frameEnd = t + frameAbs;
                }
                lastSubmitNs = nowNs;
                haveSubmit = true;
            }
        }
        if (panelOff) { boostEnd = 0; frameEnd = 0; }
        const bool boost = !panelOff && (t < boostEnd);
        const bool framing = !panelOff && (t < frameEnd);

        unsigned busy[8]{};
        bool valid[8]{};
        for (unsigned c = 0; c < 8; ++c) {
            const uint64_t v = pong_cpu_idle_mach(c);
            if (v != UINT64_MAX && lastIdle[c] != UINT64_MAX && v >= lastIdle[c]) {
                const uint64_t d = v - lastIdle[c];
                busy[c] = d >= dt ? 0u : unsigned(1000ull - (d * 1000ull / dt));
                valid[c] = true;
            }
            lastIdle[c] = v;
        }

        unsigned maxBusy = 0;
        for (unsigned di = 0; di < 3; ++di) {
            Domain &d = domains[di];
            if (!d.live) continue;
            if (!(d.regs[kRegEnable / 4] & 1u)) { d.live = false; continue; }
            unsigned load = 0;
            bool sampled = false;
            for (unsigned c = d.first; c < d.first + d.count; ++c) {
                if (valid[c]) { sampled = true; if (busy[c] > load) load = busy[c]; }
            }
            if (!sampled) continue;
            if (load > maxBusy) maxBusy = load;

            const unsigned nonTurboMax = d.levels - 1u;
            const uint32_t curKHz = domainKHz(d, d.cur);
            unsigned want = nonTurboMax;
            if (panelOff) {
                want = 0u;
            } else {
                // Exact sheng CpuFreqProbe.cpp schedutil curve: 1.50x margin, hispeed jump at >= 70% busy.
                if (load < 700u) {
                    const uint64_t need = uint64_t(curKHz) * load * 150ull / 100000ull;
                    want = 0u;
                    while (want < nonTurboMax && d.khz[want] < need) ++want;
                    if (di == 0u && framing && load >= 500u) {
                        while (want < nonTurboMax && d.khz[want] < 1017600u) ++want;
                    }
                }
                if (framing && di > 0u) {
                    while (want < nonTurboMax && uint64_t(d.khz[want]) * 100ull < uint64_t(d.khz[nonTurboMax]) * 60ull) ++want;
                }
                if (di > 0u) {
                    d.quietNs = (load < 100u) ? (d.quietNs + ns) : 0ull;
                    if (boost) {
                        want = nonTurboMax;
                    } else if (framing || load >= 100u || d.quietNs < kQuietFloorNs) {
                        while (want < nonTurboMax && d.khz[want] * 2u < d.khz[nonTurboMax]) ++want;
                    }
                } else {
                    // Keep A510 (d0) above 300 MHz while display is on; lift to 75% on HID boost so XPC daemons fly.
                    while (want < nonTurboMax && d.khz[want] < 768000u) ++want;
                    if (boost) {
                        while (want < nonTurboMax && uint64_t(d.khz[want]) * 100ull < uint64_t(d.khz[nonTurboMax]) * 75ull) ++want;
                    }
                }
                // Allow single-core turbo row (d2) on HID boost or high load when below 98 C.
                if (d.hasBoost && (boost || load >= 750u) && (socMc == INT32_MIN || socMc < 98000)) {
                    want = d.levels;
                }
            }

            // Upstream ThermalPolicy.h domain-aware cap (applied after boost).
            bool thermalUrgent = false;
            const unsigned tPct = thermalDomainCapPct(di, socMc);
            if (!panelOff && tPct < 100u) {
                const uint32_t capKHz = uint32_t(uint64_t(d.khz[nonTurboMax]) * tPct / 100ull);
                if (want > nonTurboMax) want = nonTurboMax;
                while (want > 0u && d.khz[want] > capKHz) --want;
                if (di == 0u) {
                    while (want < nonTurboMax && d.khz[want] < 768000u) ++want;
                }
                thermalUrgent = (d.cur > want && domainKHz(d, d.cur) > capKHz);
            }

            if (want > d.cur) {
                d.cur = want; d.downNs = 0; request(d, want);
            } else if (want < d.cur) {
                d.downNs += ns;
                const uint64_t hold = (framing && di == 2u) ? kD2FrameDownHoldNs : kDownHoldNs;
                if (panelOff || thermalUrgent || (d.cur == d.levels && !d.hasBoost) || d.downNs >= hold) {
                    d.cur = want; d.downNs = 0; request(d, want);
                }
            } else {
                d.downNs = 0;
            }
        }
        active = !panelOff && (boost || framing || maxBusy >= 100u);

        if (l3_regs && l3_count && (l3_regs[kRegEnable / 4] & 1u)) {
            const unsigned l3Max = (socMc != INT32_MIN && socMc >= 102000) ? (l3_count / 2u) : (l3_count - 1u);
            const unsigned wantL3 = panelOff ? 0u :
                (boost || framing || maxBusy >= 180u) ? l3Max :
                (maxBusy >= 60u) ? (l3_count / 2u) : 0u;
            if (wantL3 > l3_cur) {
                l3_downNs = 0; setL3(wantL3);
            } else if (wantL3 < l3_cur) {
                l3_downNs += ns;
                if (panelOff || l3_cur > l3Max || l3_downNs >= kDownHoldNs) { l3_downNs = 0; setL3(wantL3); }
            } else {
                l3_downNs = 0;
            }
        }
    }
}

static void start() {
    if (__atomic_exchange_n(&started, 1, __ATOMIC_ACQ_REL)) return;
    PE_parse_boot_argn("pong_cpu_policy", &mode, sizeof mode);
    if (!mode) return;
    thread_t thread = THREAD_NULL;
    if (kernel_thread_start(worker, nullptr, &thread) != KERN_SUCCESS) {
        IOLog("Pong CPU: EPSS skipped: thread start failed\n");
        return;
    }
    thread_deallocate(thread);
}
}
