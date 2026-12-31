/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Sheng's16ms GX/BW policy over Pong's real Gen7 HFI/OPP table. Counter
 * registers and selector5 are also specified by Nothing's adreno_gen7.c.
 * Every accepted vote has a real matching ACK. Thermal control stays in
 * firmware; an uncertain request stops this optional controller.
 */
#pragma once
#include <IOKit/IOLib.h>
#include <stdint.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <pexpert/pexpert.h>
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
    return pong_touch_activity_count?pong_touch_activity_count():0;
#endif
}
struct Level {uint32_t mhz,gpu,bus;};
static Level levels[13];static unsigned count;
static PongGpuGmuDevice *device;
static bool read(uint32_t word,uint32_t &value) {
    const size_t offset=size_t(word)*4-0x68000;
    return word*4>=0x68000 && offset<=0x37000-4 &&
        !device->io.read32(device->io.cookie,PongGpuGmu,offset,&value);
}
static bool write(uint32_t word,uint32_t value) {
    const size_t offset=size_t(word)*4-0x68000;
    return word*4>=0x68000 && offset<=0x37000-4 &&
        !device->io.write32(device->io.cookie,PongGpuGmu,offset,value);
}
static bool busyTicks(uint64_t &value) {
    uint32_t hi=0,lo=0,next=0;
    if(!read(0x1f845,hi) || !read(0x1f844,lo) || !read(0x1f845,next))return false;
    if(next!=hi && !read(0x1f844,lo))return false;
    value=uint64_t(next)<<32|lo;return true;
}
static unsigned levelFor(uint64_t mhz) {
    unsigned at=0;while(at+1<count && levels[at].mhz<mhz)++at;return at;
}
static void stop() __attribute__((noreturn));
static void stop() {thread_terminate(current_thread());thread_block(THREAD_CONTINUE_NULL);__builtin_unreachable();}
static void worker(void *,wait_result_t) {
    uint32_t select=0,enabled=0;
    if(!read(0x1f841,select) || !read(0x1f840,enabled) ||
       !write(0x23b0e,0xff000000) || !write(0x1f841,(select&~0xffu)|(1u<<5)) ||
       !write(0x1f840,enabled|1) || device->io.barrier(device->io.cookie)) {
        IOLog("Pong GPU DCVS: SKIP real busy counter unavailable\n");stop();
    }
    uint64_t lastBusy=0;
    if(!busyTicks(lastBusy)){IOLog("Pong GPU DCVS: SKIP counter read failed\n");stop();}
    unsigned span=1,boostMs=400,floorPct=40,activePct=75,idleMs=1000;
    PE_parse_boot_argn("pong_gpu_dcvs_span",&span,sizeof span);
    PE_parse_boot_argn("pong_gpu_boost_ms",&boostMs,sizeof boostMs);
    PE_parse_boot_argn("pong_gpu_floor_pct",&floorPct,sizeof floorPct);
    PE_parse_boot_argn("pong_gpu_active_pct",&activePct,sizeof activePct);
    PE_parse_boot_argn("pong_gpu_idle_ms",&idleMs,sizeof idleMs);
    if(span<1)span=1;if(span>8)span=8;if(boostMs>10000)boostMs=10000;
    if(floorPct>100)floorPct=100;if(activePct<floorPct)activePct=floorPct;if(activePct>100)activePct=100;
    if(idleMs<80)idleMs=80;if(idleMs>5000)idleMs=5000;
    const unsigned top=count-1,floor=levelFor(uint64_t(levels[top].mhz)*floorPct/100);
    const unsigned activeFloor=levelFor(uint64_t(levels[top].mhz)*activePct/100),keep=span>1?16:1;
    const uint64_t idleNs=uint64_t(idleMs)*1000000ull;
    unsigned current=top,down=0,hold=0,spanAt=0,keptAt=0,activeMask=0;
    uint64_t spanBusy[8]{},spanNs[8]{},spanWork[8]{},kept[16]{};
    uint64_t lastTime=mach_absolute_time(),idleSince=lastTime,runNs=0,touchEnd=0,wakeEnd=0,boostSpan=0,wakeSpan=0;
    nanoseconds_to_absolutetime(uint64_t(boostMs)*1000000,&boostSpan);
    nanoseconds_to_absolutetime(300000000,&wakeSpan);
    uint32_t touches=touchActivity(), votes=0;
    bool rested=false;
    bool wasSleeping=false,wasActive=true,wasPanelOff=false;
    IOLog("Pong GPU DCVS: adaptive 8/16/40/200ms policy ready OPPs=%u floor=%uMHz active=%uMHz top=%uMHz idle=%ums span=%u; real HFI ACKs required\n",
          count,levels[floor].mhz,levels[activeFloor].mhz,levels[top].mhz,idleMs,span);
    for(;;) {
        IOSleep(wasPanelOff?200:(wasActive?8:(rested?40:16)));uint64_t ticks=0;
        if(&sheng_system_sleeping && __atomic_load_n(&sheng_system_sleeping,__ATOMIC_ACQUIRE)) {
            wasSleeping=true;continue;
        }
        if(device->poisoned || device->hfi.poisoned || !device->power_started || !busyTicks(ticks) || ticks<lastBusy) {
            IOLog("Pong GPU DCVS: stopped on real firmware/counter state change; resources retained\n");stop();
        }
        const uint64_t now=mach_absolute_time();uint64_t ns=0;
        if(wasSleeping) {
            wasSleeping=false;lastTime=now;lastBusy=ticks;idleSince=now;continue;
        }
        if(now<lastTime){IOLog("Pong GPU DCVS: invalid monotonic sample\n");stop();}
        absolutetime_to_nanoseconds(now-lastTime,&ns);lastTime=now;
        const uint64_t delta=ticks-lastBusy;lastBusy=ticks;if(!ns)continue;
        uint64_t busyNs=delta>UINT64_MAX/625?ns:delta*625/12;if(busyNs>ns)busyNs=ns;
        const bool pending=PongAdrenoCpHasWork();
        const bool active=busyNs*100>=ns || pending;
        spanBusy[spanAt]=busyNs;spanNs[spanAt]=ns;spanWork[spanAt]=busyNs*levels[current].mhz;
        spanAt=(spanAt+1)%span;activeMask=((activeMask<<1)|unsigned(active))&((1u<<span)-1);
        uint64_t sumBusy=0,sumNs=0,sumWork=0;
        for(unsigned i=0;i<span;++i){sumBusy+=spanBusy[i];sumNs+=spanNs[i];sumWork+=spanWork[i];}
        const uint64_t need=sumWork*2/sumNs;kept[keptAt]=need;keptAt=(keptAt+1)%keep;
        uint64_t peak=0;for(unsigned i=0;i<keep;++i)if(kept[i]>peak)peak=kept[i];
        runNs=busyNs*100>=ns*95?runNs+ns:0;
        unsigned wanted=current;
        if(sumBusy*100>sumNs*40 || runNs>=25000000)wanted=top;
        else if(levelFor(need*13/10)>current)wanted=levelFor(need*13/10);
        else if(activeMask || pending) {
            if(current<activeFloor)wanted=activeFloor;
            else if(!pending && current>activeFloor && peak*10<=uint64_t(levels[current-1].mhz)*8) {
                if(++down>=6+hold)wanted=current-1;
            }else down=0;
        }else {
            uint64_t quiet=0;absolutetime_to_nanoseconds(now-idleSince,&quiet);
            if(quiet>=idleNs){wanted=floor;rested=true;}
        }
        if(active)idleSince=now;
        if(rested && active){rested=false;wakeEnd=now+wakeSpan;}
        const uint32_t value=touchActivity();
        if(value!=touches && boostSpan)touchEnd=now+boostSpan;
        touches=value;
        if(now<touchEnd)wanted=top;
        else if(now<wakeEnd) {
            const uint64_t minimum=uint64_t(levels[top].mhz)*85/100,doubled=uint64_t(levels[current].mhz)*2;
            const unsigned wake=levelFor(doubled>minimum?doubled:minimum);if(wanted<wake)wanted=wake;
        }
        const bool panelOff=(&native_legacy_panel_off && __atomic_load_n(&native_legacy_panel_off,__ATOMIC_ACQUIRE)!=0);
        const int32_t socMc=&pong_soc_hottest_mc_get?pong_soc_hottest_mc_get():INT32_MIN;
        const unsigned thermCap=(socMc!=INT32_MIN && socMc>=105000)?floor:
            (socMc!=INT32_MIN && socMc>=101000)?levelFor(uint64_t(levels[top].mhz)*65/100):
            (socMc!=INT32_MIN && socMc>=96000)?levelFor(uint64_t(levels[top].mhz)*82/100):top;
        if(panelOff){touchEnd=0;wakeEnd=0;wanted=floor;}
        else {
            const unsigned effFloor=(activeMask || pending)?(activeFloor<=thermCap?activeFloor:thermCap):floor;
            if(wanted<effFloor)wanted=effFloor;
            if(wanted>thermCap)wanted=thermCap;
        }
        wasPanelOff=panelOff;
        wasActive=!panelOff && (activeMask!=0 || pending || now<touchEnd || now<wakeEnd);
        if(wanted!=current) {
            PongGpuPowerResult result{};
            const auto status=PongAdrenoGmuVotePower(device,levels[wanted].gpu,levels[wanted].bus,&result);
            if(status || result.acknowledged!=1 || result.firmware_error) {
                IOLog("Pong GPU DCVS: real vote failed status=%u firmware=%u pending=%u; controller stopped, resources retained\n",
                      unsigned(status),result.firmware_error,device->hfi.pending_header);stop();
            }
            if (votes < 8) {
                ++votes;
                IOLog("Pong GPU DCVS: %u->%u MHz DDR=%u busy=%llu%% pending=%u\n",
                      levels[current].mhz, levels[wanted].mhz, levels[wanted].bus,
                      sumBusy * 100 / sumNs, unsigned(pending));
            }
            hold=wanted>current;current=wanted;down=0;
        }
    }
}
static void start(PongGpuGmuDevice *gmu,const PongPowerInputs &inputs,unsigned initialLevel) {
    if(!gmu || !gmu->power_started || !gmu->gpu_held || gmu->poisoned || initialLevel!=0) {
        IOLog("Pong GPU DCVS: SKIP startup prerequisites or explicit fixed boot OPP\n");return;
    }
    for(unsigned p=PongAdrenoPowerLevelCount;p-->0;) {
        PongPowerTables tables{};
        if(PongAdrenoBuildPowerTables(&inputs,p,&tables)!=PongPowerSuccess)continue;
        const uint32_t mhz=(p==0 && PongAdrenoOcMHz)?PongAdrenoOcMHz:PongAdrenoPowerLevels[p].hz/1000000;
        if(!mhz || (count && mhz<=levels[count-1].mhz)){IOLog("Pong GPU DCVS: SKIP nonascending native OPPs\n");return;}
        levels[count++]={mhz,tables.gpu_index,tables.bus_index};
    }
    if(count<2){IOLog("Pong GPU DCVS: SKIP native OPP table incomplete\n");return;}
    device=gmu;thread_t thread=THREAD_NULL;
    const auto status=kernel_thread_start(worker,nullptr,&thread);
    if(status==KERN_SUCCESS)thread_deallocate(thread);
    else IOLog("Pong GPU DCVS: SKIP optional worker unavailable status=%d\n",status);
}
}
