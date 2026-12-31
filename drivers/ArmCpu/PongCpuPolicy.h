/* SPDX-License-Identifier: MIT AND BSD-2-Clause-Patent
 * Pong EPSS requests, native LUTs and 4+3+1 topology. Register facts:
 * NothingOSS SM8475 cpufreq-hw; per-core DCVS follows upstream EPSS.
 * pong_cpu_policy=0 disables votes, 1 (default) follows Sheng's 8ms/16ms
 * aggressive dynamic touch/frame-aware policy, 2 holds the highest allowed request.
 * EPSS/LMh still controls actual voltage, frequency and thermal mitigation.
 * Adaptive policy follows UniXNU-sheng CpuFreqProbe.cpp (BSD-2-Clause-Patent),
 * retaining Pong's original MIT board mapping and 4+3+1 resource ownership.
 */
#pragma once
#include <IOKit/IOLib.h>
#include <stdint.h>
#include <IOKit/IODeviceMemory.h>
#include <kern/thread.h>
#include <kern/clock.h>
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
    IOLog("Pong TSENS: mapped=%u/2 controllers (read-only SM8475 thermal protection)\n", mapped);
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
// High-perf thermal guard: full speed below 97 C; gentle trim 97..102 C; firm clamp 102..106 C to avoid 900E.
static unsigned thermalCapPct(unsigned di, int32_t mc) {
    if (mc == INT32_MIN || mc < 97000) return 100u;
    if (di == 0u) {
        if (mc >= 106000) return 42u;
        if (mc >= 102000) return 68u - unsigned((mc - 102000) * 26 / 4000);
        return 100u - unsigned((mc - 97000) * 32 / 5000);
    }
    if (mc >= 106000) return 48u;
    if (mc >= 102000) return 72u - unsigned((mc - 102000) * 24 / 4000);
    return 100u - unsigned((mc - 97000) * 28 / 5000);
}
struct Domain {
    unsigned first,count,cap_khz;
    IOMemoryMap *map=nullptr;
    volatile uint32_t *regs=nullptr,*pdmem=nullptr;
    unsigned khz[40]{},levels=0,down=0,quiet=0;
    bool live=false;
};
static Domain domains[]={{0,4,1804800},{4,3,2496000},{7,1,2995200}};
static unsigned allowBoost=1;
static IOMemoryMap *pdmem_map;
static unsigned mode=1,started;
static IOMemoryMap *l3_map;
static volatile uint32_t *l3_regs;
static unsigned l3_khz[40],l3_levels,l3_level,l3_mid,l3_cur;
static void setL3(unsigned level)
{
    if(!l3_regs || !(l3_regs[0]&1) || level>=l3_levels)return;
    if(l3_regs[0x90/4]!=level || l3_cur!=level) {
        l3_regs[0x90/4]=level;
        __asm__ volatile("dsb oshst":::"memory");
        l3_cur=level;
    }
}
static void prepareL3()
{
    auto memory=IODeviceMemory::withRange(0x17d90000,4096);
    if(!memory)return;
    l3_map=memory->map(kIOMapAnywhere|kIOMapInhibitCache);memory->release();
    if(!l3_map)return;
    auto regs=reinterpret_cast<volatile uint32_t *>(l3_map->getVirtualAddress());
    if(!(regs[0]&1))return;
    unsigned previous=0,level=0,khz=0,count=0;
    for(unsigned i=0;i<40;++i) {
        const uint32_t row=regs[(0x100+4*i)/4];
        const unsigned value=(row>>30)?(row&255)*19200u:300000u;
        if(i && value==previous)break;
        if(value<300000 || value>3200000 || (i && value<previous))return;
        l3_khz[i]=value;previous=value;level=i;khz=value;count=i+1;
    }
    if(!level || !khz)return;
    l3_regs=regs;l3_levels=count;l3_level=level;l3_mid=level/2;l3_cur=UINT32_MAX;
    setL3(l3_level);
    IOLog("Pong CPU: native L3 dynamic table=%u max=%u kHz mid=%u kHz; firmware limits retained\n",
          l3_levels,khz,l3_khz[l3_mid]);
}
static void stop() __attribute__((noreturn));
static void stop()
{thread_terminate(current_thread());thread_block(THREAD_CONTINUE_NULL);__builtin_unreachable();}
static bool prepare(Domain &d,unsigned index)
{
    auto memory=IODeviceMemory::withRange(0x17d91000ull+index*4096,4096);
    if(!memory)return false;
    d.map=memory->map(kIOMapAnywhere|kIOMapInhibitCache);memory->release();
    if(!d.map)return false;
    d.regs=reinterpret_cast<volatile uint32_t *>(d.map->getVirtualAddress());
    if(!(d.regs[0]&1))return false;
    unsigned previous=0;
    for(unsigned i=0;i<40;++i) {
        const uint32_t row=d.regs[(0x100+4*i)/4];
        const unsigned src=row>>30,cores=(row>>16)&15;
        const unsigned khz=src?(row&255)*19200u:300000u;
        if(i && khz==previous)break;
        if(khz<300000 || khz>3600000 || (i && khz<previous))return false;
        previous=khz;
        const bool boostRow = (allowBoost && index == 2u && cores == 1u);
        if((cores==4 && khz<=d.cap_khz) || boostRow)d.khz[i]=khz;
        d.levels=i+1;
    }
    const unsigned current=d.regs[0x320/4];
    if(d.levels<2 || current>=d.levels)return false;
    bool usable=false;for(unsigned i=0;i<d.levels;++i)usable|=d.khz[i]!=0;
    if(!usable)return false;
    d.pdmem=reinterpret_cast<volatile uint32_t *>(pdmem_map->getVirtualAddress()+0x804+4*index);
    d.live=true;
    IOLog("Pong CPU: EPSS domain%u CPU%u-%u LUT=%u cap=%u kHz per-core=%u\n",
        index,d.first,d.first+d.count-1,d.levels,d.cap_khz,unsigned(d.regs[0xb0/4]&1));
    return true;
}
static void request(Domain &d,unsigned selected)
{
    const unsigned count=(d.regs[0xb0/4]&1)?d.count:1;
    bool changed=*d.pdmem!=selected;
    for(unsigned c=0;c<count;++c)changed|=d.regs[0x320/4+c]!=selected;
    if(!changed)return;
    *d.pdmem=selected;
    for(unsigned c=0;c<count;++c)d.regs[0x320/4+c]=selected;
    __asm__ volatile("dsb oshst":::"memory");
}
static unsigned highest(const Domain &d)
{
    unsigned selected=40;
    for(unsigned i=0;i<d.levels;++i)if(d.khz[i])selected=i;
    return selected;
}
static unsigned lowest(const Domain &d)
{
    for(unsigned i=0;i<d.levels;++i)if(d.khz[i])return i;
    return 40;
}
static void worker(void *,wait_result_t)
{
    IOSleep(50);
    auto memory=IODeviceMemory::withRange(0x17d09000,4096);
    if(memory){pdmem_map=memory->map(kIOMapAnywhere|kIOMapInhibitCache);memory->release();}
    if(!pdmem_map){IOLog("Pong CPU: EPSS skipped: PDMEM unavailable\n");stop();}
    unsigned live=0;
    for(unsigned i=0;i<3;++i) {
        Domain &d=domains[i];
        if(prepare(d,i))++live;
        else if(d.map){d.map->release();d.map=nullptr;d.regs=nullptr;}
    }
    if(!live){IOLog("Pong CPU: EPSS skipped: no valid native LUT\n");stop();}
    prepareL3();
    prepareTsens();
    if(!l3_regs)IOLog("Pong CPU: SKIP L3 request: native mapping, enable bit or LUT unavailable\n");
    if(mode==2) {
        setL3(l3_level);
        for(auto &d:domains)if(d.live) {
            const unsigned selected=highest(d);
            request(d,selected);
        }
        for(auto &d:domains)if(d.live) {
            const unsigned selected=highest(d);
            IOLog("Pong CPU: MAX LOCK CPU%u-%u fixed request %u kHz (LUT%u) L3=%u kHz, hardware limits retained\n",
                d.first,d.first+d.count-1,d.khz[selected],selected,l3_regs?l3_khz[l3_level]:0);
        }
        for(;;) {
            IOSleep(500);
            if(&sheng_system_sleeping && __atomic_load_n(&sheng_system_sleeping,__ATOMIC_ACQUIRE))continue;
            const bool panelOff=(&native_legacy_panel_off && __atomic_load_n(&native_legacy_panel_off,__ATOMIC_ACQUIRE)!=0);
            live=0;
            setL3(panelOff?0u:l3_level);
            for(auto &d:domains)if(d.live) {
                if(!(d.regs[0]&1)){d.live=false;continue;}
                request(d,panelOff?lowest(d):highest(d));++live;
            }
            if(!live)stop();
        }
    }
    uint64_t idle[8];for(unsigned c=0;c<8;++c)idle[c]=pong_cpu_idle_mach(c);
    uint64_t stamp=mach_absolute_time();
    uint64_t boostSpan=0,frameSpan=0,boostEnd=0,frameEnd=0;
    const bool benchMode=(mode==3);
    unsigned boostMs=benchMode?400u:2000u,frameMs=benchMode?250u:600u,framePct=benchMode?60u:95u,hispeedPm=benchMode?200u:350u;
    unsigned d1CapKhz=0;PE_parse_boot_argn("pong_d1_cap_khz",&d1CapKhz,sizeof d1CapKhz);
    PE_parse_boot_argn("pong_cpu_boost_ms",&boostMs,sizeof boostMs);
    PE_parse_boot_argn("pong_cpu_frame_ms",&frameMs,sizeof frameMs);
    PE_parse_boot_argn("pong_cpu_frame_pct",&framePct,sizeof framePct);
    PE_parse_boot_argn("pong_cpu_hispeed_pm",&hispeedPm,sizeof hispeedPm);
    if(boostMs>10000)boostMs=10000;if(frameMs>10000)frameMs=10000;if(framePct>100)framePct=100;
    if(hispeedPm<200)hispeedPm=200;if(hispeedPm>950)hispeedPm=950;
    nanoseconds_to_absolutetime(uint64_t(boostMs)*1000000,&boostSpan);
    nanoseconds_to_absolutetime(uint64_t(frameMs)*1000000,&frameSpan);
    uint32_t touches=pong_touch_activity_count?pong_touch_activity_count():0;
    uint32_t submits=pong_gpu_submission_count?pong_gpu_submission_count():0,recent=0;
    unsigned logs=0;
    bool wasSleeping=false,wasActive=true,thermWarn=false,thermLoggedInit=false,lmhLogged=false;
    int32_t socMc=INT32_MIN;
    uint64_t nextTherm=0,thermStep=0;
    nanoseconds_to_absolutetime(250000000ull,&thermStep);
    IOLog("Pong CPU: mode=%u dynamic 4/8ms touch=%ums frame=%ums/%u%% hispeed=%u/1000 d1cap=%u; topology 4+3+1 native LUTs\n",
          mode,boostMs,frameMs,framePct,hispeedPm,d1CapKhz);
    for(auto &d:domains)if(d.live)request(d,benchMode?lowest(d):highest(d));
    for(;;) {
        IOSleep(wasActive?4:8);
        if(&sheng_system_sleeping && __atomic_load_n(&sheng_system_sleeping,__ATOMIC_ACQUIRE)) {
            wasSleeping=true;continue;
        }
        const uint64_t now=mach_absolute_time();
        if(wasSleeping) {
            wasSleeping=false;stamp=now;
            for(unsigned c=0;c<8;++c)idle[c]=pong_cpu_idle_mach(c);
            continue;
        }
        const uint64_t elapsed=now-stamp;stamp=now;
        if(!elapsed)continue;
        const bool panelOff=(&native_legacy_panel_off && __atomic_load_n(&native_legacy_panel_off,__ATOMIC_ACQUIRE)!=0);
        if(!panelOff && now>=nextTherm) {
            nextTherm=now+thermStep;
            unsigned hotC=0,hotS=0;
            socMc=sampleTsensHottestMc(&hotC,&hotS);
            __atomic_store_n(&gPongSocHottestMc,socMc,__ATOMIC_RELAXED);
            if(!thermLoggedInit && socMc!=INT32_MIN) {
                thermLoggedInit=true;
                const int32_t absMc=socMc<0?-socMc:socMc;
                IOLog("Pong TSENS: initial hottest=%d.%dC (c=%u s=%u)\n",socMc/1000,(absMc%1000)/100,hotC,hotS);
            }
            if(socMc>=97000 && !thermWarn) {
                thermWarn=true;
                IOLog("Pong TSENS: thermal throttle ON hottest=%d.%dC (c=%u s=%u)\n",socMc/1000,(socMc%1000)/100,hotC,hotS);
            } else if(socMc!=INT32_MIN && socMc<90000 && thermWarn) {
                thermWarn=false;
                IOLog("Pong TSENS: thermal throttle OFF hottest=%d.%dC (c=%u s=%u)\n",socMc/1000,(socMc%1000)/100,hotC,hotS);
            }
        }
        if(!panelOff && pong_touch_activity_count) {
            const uint32_t value=pong_touch_activity_count();
            if(value!=touches && boostSpan)boostEnd=now+boostSpan;
            touches=value;
        }
        if(!panelOff && pong_gpu_submission_count) {
            const uint32_t value=pong_gpu_submission_count();
            recent=((recent<<1)|(value!=submits))&15;submits=value;
            if(frameSpan && __builtin_popcount(recent)>=2)frameEnd=now+frameSpan;
        }
        if(panelOff){boostEnd=0;frameEnd=0;}
        unsigned busy[8]{};bool valid[8]{};
        for(unsigned c=0;c<8;++c) {
            const uint64_t value=pong_cpu_idle_mach(c);
            if(value!=UINT64_MAX && idle[c]!=UINT64_MAX && value>=idle[c]) {
                const uint64_t delta=value-idle[c];
                busy[c]=delta>=elapsed?0u:unsigned(1000-(delta*1000/elapsed));valid[c]=true;
            }
            idle[c]=value;
        }
        unsigned maxLoad=0;
        const bool inBoost=!panelOff && now<boostEnd;
        const bool inFrame=!panelOff && now<frameEnd;
        for(unsigned di=0;di<3;++di) {
            Domain &d=domains[di];if(!d.live)continue;
            unsigned load=0;bool sampled=false;
            for(unsigned c=d.first;c<d.first+d.count;++c)if(valid[c]) {
                sampled=true;if(busy[c]>load)load=busy[c];
            }
            if(!sampled)continue;
            if(load>maxLoad)maxLoad=load;
            const unsigned current=d.regs[0x320/4];
            if(current>=d.levels){d.live=false;continue;}
            unsigned freq=d.khz[current];if(!freq)freq=d.cap_khz;
            const unsigned top=highest(d);if(top>=40)continue;
            uint64_t requested=0;
            if(benchMode) {
                const unsigned hi=(di==0?180u:(di==1?200u:100u));
                const unsigned lo=(di==0?80u:(di==1?100u:50u));
                if(load>=hi) {
                    requested=d.khz[top];d.quiet=0;
                } else if(load<lo) {
                    d.quiet=d.quiet<8?d.quiet+1:8;
                    requested=(di==2 && inBoost)?d.khz[top]:0;
                } else {
                    d.quiet=0;
                    requested=uint64_t(d.khz[top])*load/hi;
                }
                if(di==1 && d1CapKhz && requested>d1CapKhz)requested=d1CapKhz;
            } else {
                requested=load>=hispeedPm?d.khz[top]:uint64_t(freq)*load*160/100000;
                if(inFrame) {
                    const uint64_t floor=uint64_t(d.khz[top])*framePct/100;
                    if(requested<floor)requested=floor;
                }
                if(d.first && !panelOff) {
                    d.quiet=load<80?(d.quiet<8?d.quiet+1:8):0;
                    const uint64_t floor=inBoost?d.khz[top]:d.quiet<8?d.khz[top]*3/4:0;
                    if(requested<floor)requested=floor;
                }
            }
            unsigned cap=d.cap_khz;
            if(benchMode && di==1 && d1CapKhz && d1CapKhz<cap)cap=d1CapKhz;
            // Do NOT copy reg_domain_state (0x20, current running freq) into cap: 0x30c is undocumented
            // and feeding current freq back as cap ratchets all cores down to minimum clock permanently.
            // Silicon LMh limits actual frequency in hardware; software throttling uses real TSENS v2 °C.
            if(!lmhLogged && (d.regs[0x30c/4]&4)) {
                lmhLogged=true;
                IOLog("Pong CPU: saw EPSS 0x30c=%#x 0x20=%#x hottest=%d.%dC on d%u (no ratchet)\n",
                      d.regs[0x30c/4],d.regs[0x20/4],socMc==INT32_MIN?-999:socMc/1000,socMc==INT32_MIN?0:(socMc%1000)/100,di);
            }
            const unsigned tPct=thermalCapPct(di,socMc);
            if(tPct<100u) {
                const unsigned tCap=d.cap_khz*tPct/100u;
                if(tCap<cap)cap=tCap;
            }
            unsigned selected=40,last=40;
            for(unsigned i=0;i<d.levels;++i)if(d.khz[i] && d.khz[i]<=cap) {
                last=i;if(d.khz[i]>=requested){selected=i;break;}
            }
            if(selected==40)selected=last;
            if(panelOff)selected=lowest(d);
            if(selected==40){d.down=0;continue;}
            if(selected==current){d.down=0;request(d,selected);continue;}
            const unsigned downWait=benchMode?(di==2?12u:8u):(inBoost?10u:6u);
            if(d.khz[selected]<freq && ++d.down<downWait)continue;
            d.down=0;
            if(logs<10) {
                ++logs;
                IOLog("Pong CPU: d%u %u->%u kHz load=%u boost=%u frame=%u\n",
                      di,freq,d.khz[selected],load,unsigned(inBoost),unsigned(inFrame));
            }
            request(d,selected);
        }
        wasActive=inBoost || inFrame || maxLoad>=100;
        if(l3_regs && (l3_regs[0]&1)) {
            const unsigned wantL3=(panelOff)?0u:
                (socMc>=102000)?l3_mid:
                (benchMode?((inBoost || inFrame || maxLoad>=100)?l3_level:(maxLoad>=40?l3_mid:0u)):
                ((inBoost || inFrame || maxLoad>=180)?l3_level:(maxLoad>=60)?l3_mid:0u));
            setL3(wantL3);
        }
    }
}
static void start()
{
    if(__atomic_exchange_n(&started,1,__ATOMIC_ACQ_REL))return;
    PE_parse_boot_argn("pong_cpu_policy",&mode,sizeof mode);
    PE_parse_boot_argn("pong_cpu_boost",&allowBoost,sizeof allowBoost);
    if(!mode)return;
    if(mode>3){IOLog("Pong CPU: invalid pong_cpu_policy=%u; EPSS votes skipped\n",mode);return;}
    thread_t thread=THREAD_NULL;
    kern_return_t result=kernel_thread_start(worker,nullptr,&thread);
    if(result==KERN_SUCCESS)thread_deallocate(thread);
    else IOLog("Pong CPU: optional EPSS worker unavailable %d\n",result);
}
}
