/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Real frame offer/map/complete, adapted to Pong's existing Mini framebuffer.
 * A separate render-server connection waits for frames, never holding the BO
 * or submission scanout_gate. Only a real completed GPU copy retires a frame.
 */
#include "PongAdrenoScanout.h"
#define NATIVE_GPU_TRACE_OPTIONAL
#include "submit/NativeGpuTrace.h"
#include <IOKit/IOLib.h>
#include <IOKit/IOSubMemoryDescriptor.h>
#include <kern/clock.h>
#include <kern/task.h>
#include <pexpert/pexpert.h>
#include "PongAdrenoLog.h"
namespace {
IOLock *scanout_gate;
IOMemoryDescriptor *scanout;
task_t client;
PongScanoutModeInfo mode{};
bool waiting=false,workerReady=false,poisoned=false,idleNotify=false,copyTimedOut=false;
uint64_t sequence=0,completed=0,sourceUse=0;
uint32_t nextSource=1;
struct Source {IOMemoryDescriptor *owner=nullptr,*memory=nullptr;IOMemoryMap *map=nullptr;
    size_t offset=0,bytes=0;uint32_t generation=0;uint64_t used=0;} sources[3];
bool releaseSource(Source &source) {
    if(!source.memory)return true;
    if(source.map){source.map->release();source.map=nullptr;}
    const IOReturn status=source.memory->complete();
    if(status){poisoned=true;return false;} // retain ownership on a real VM error
    source.memory->release();source.owner->release();source={};return true;
}
void releaseSources() {for(auto &source:sources)if(!releaseSource(source))break;}
struct Pending {bool offered=false,delivered=false,done=false;uint64_t id=0;
    uint32_t status=0;IOMemoryDescriptor *memory=nullptr;IOMemoryMap *map=nullptr;
    uint32_t stride=0;Source *source=nullptr;uint32_t format=PongScanoutBgra;
    uint32_t width=0,height=0;} pending;
void note(const char *phase,uint64_t id,unsigned status)
{
    char text[180];int n=snprintf(text,sizeof(text),"PONG SCANOUT: %s sequence=%llu status=0x%x\n",phase,id,status);
    if(n>0)pong_adreno_log(text,n<(int)sizeof(text)?n:(int)sizeof(text)-1);
}
uint64_t deadline(unsigned ms){uint64_t d;clock_interval_to_deadline(ms,kMillisecondScale,&d);return d;}
}
extern "C" void pong_scanout_initialize(uint64_t address,size_t bytes,uint32_t stride,uint32_t width,uint32_t height)
{
    unsigned enabled=0;
    if(scanout_gate || !PE_parse_boot_argn("pong_gpu_scanout",&enabled,sizeof(enabled)) || enabled!=1)return;
    if(!address || (address&4095) || !width || !height || stride<uint64_t(width)*4 ||
       bytes!=uint64_t(stride)*height || bytes>SIZE_MAX-4095)return;
    const size_t rounded=(bytes+4095)&~size_t(4095);
    if(address>UINT64_MAX-rounded)return;
    /* Sheng's GOP presenter hands out its device-memory descriptor, not a
     * pageable descriptor over the console's I/O VA. Pong's console is mapped
     * by ml_io_map_unmappable(), so prepare() cannot wire that VA. Use the
     * actual firmware physical range retained by PE_current_console(). Bit 0
     * is PE_create_console's physical-address marker; v_offset is the same
     * offset initialize_screen() adds to the console VA. */
    PE_Video video{};
    if(PE_current_console(&video) || !video.v_baseAddr || (video.v_baseAddr>>63) ||
       video.v_width!=width || video.v_height!=height || video.v_rowBytes!=stride ||
       video.v_depth!=32 || video.v_rotate ||
       (video.v_length && (video.v_offset>video.v_length || rounded>video.v_length-video.v_offset)))return;
    const uint64_t base=video.v_baseAddr&~UINT64_C(3);
    if(video.v_offset>UINT64_MAX-base)return;
    const uint64_t physical=base+video.v_offset;
    if(!physical || (physical&4095) || physical>UINT64_MAX-rounded)return;
    scanout=IOMemoryDescriptor::withPhysicalAddress(physical,rounded,kIODirectionInOut);
    if(!scanout)return;
    scanout_gate=IOLockAlloc();if(!scanout_gate){scanout->release();scanout=nullptr;return;}
    mode={PongScanoutVersion,PongScanoutBgra,width,height,stride,rounded};
    note("actual framebuffer handoff available",0,0);
}
extern "C" IOReturn pong_scanout_connect(task_t owner)
{
    if(!scanout_gate || !owner)return kIOReturnNotReady;
    IOLockLock(scanout_gate);IOReturn result=kIOReturnBusy;
    if(!client && !poisoned){task_reference(owner);client=owner;result=kIOReturnSuccess;}
    IOLockUnlock(scanout_gate);return result;
}
extern "C" void pong_scanout_disconnect(task_t owner)
{
    if(!scanout_gate)return;
    IOLockLock(scanout_gate);
    if(client==owner) {
        waiting=false;workerReady=false;
        if(pending.offered && pending.delivered && !pending.done) {
            poisoned=true; // unknown DMA lifetime: retain source/mapping.
            note("client closed with outstanding GPU copy; retain pages",pending.id,kIOReturnAborted);
        } else if(pending.offered && !pending.delivered) {
            pending.done=true;pending.status=kIOReturnAborted;
        }
        client=nullptr;task_deallocate(owner);
        if(!poisoned && !pending.offered)releaseSources();
        IOLockWakeup(scanout_gate,&pending,false);
    }
    IOLockUnlock(scanout_gate);
}
extern "C" IOMemoryDescriptor *pong_scanout_memory(task_t owner)
{
    if(!scanout_gate)return nullptr;
    IOLockLock(scanout_gate);auto *memory=client==owner && !poisoned?scanout:nullptr;
    if(memory)memory->retain();IOLockUnlock(scanout_gate);return memory;
}
extern "C" bool pong_scanout_quarantined(void)
{
    if(!scanout_gate)return false;
    IOLockLock(scanout_gate);bool blocked=poisoned || (copyTimedOut && pending.offered && !pending.done);IOLockUnlock(scanout_gate);return blocked;
}
// The immutable firmware allocation is retained for the whole boot. A
// privileged observer may read it without replacing the real presenter,
// dropping source mappings, changing DMA ownership or claiming a fence.
extern "C" IOMemoryDescriptor *pong_scanout_diagnostic_memory(void)
{
    if(!scanout_gate)return nullptr;
    IOLockLock(scanout_gate);
    auto *memory=scanout;
    if(memory)memory->retain();
    IOLockUnlock(scanout_gate);return memory;
}
extern "C" IOReturn pong_scanout_diagnostic_mode(PongScanoutModeInfo *out)
{
    if(!out)return kIOReturnBadArgument;
    if(!scanout_gate)return kIOReturnNotReady;
    IOLockLock(scanout_gate);*out=mode;IOLockUnlock(scanout_gate);
    return kIOReturnSuccess;
}
extern "C" void pong_scanout_idle(void)
{
    if(!scanout_gate)return;
    IOLockLock(scanout_gate);
    if(client && !poisoned && !pending.offered) {
        workerReady=false;idleNotify=true;
        IOLockWakeup(scanout_gate,&pending,false);
    }
    IOLockUnlock(scanout_gate);
}
extern "C" IOReturn pong_scanout_call(task_t owner,unsigned op,const void *in,size_t inBytes,void *out,size_t outBytes)
{
    if(!scanout_gate)return kIOReturnNotReady;
    IOLockLock(scanout_gate);
    if(client!=owner || poisoned){IOLockUnlock(scanout_gate);return kIOReturnNotReady;}
    if(op==PongScanoutResetSources && !inBytes && !outBytes) {
        // The matching presenter has already dropped its imports and drained
        // their autorelease pool. Stop new offers before checking retirement.
        workerReady=false;
        if(pending.offered){IOLockUnlock(scanout_gate);return kIOReturnBusy;}
        releaseSources();bool ok=!poisoned;
        IOLockUnlock(scanout_gate);return ok?kIOReturnSuccess:kIOReturnNotReady;
    }
    if(op==PongScanoutMode && !inBytes && out && outBytes==sizeof(mode)) {
        memcpy(out,&mode,sizeof(mode));IOLockUnlock(scanout_gate);return kIOReturnSuccess;
    }
    if(op==PongScanoutComplete && in && inBytes==sizeof(PongScanoutDone) && !outBytes) {
        const auto &q=*static_cast<const PongScanoutDone *>(in);
        if(q.reserved || !pending.offered || !pending.delivered || pending.done || q.sequence!=pending.id) {
            IOLockUnlock(scanout_gate);return kIOReturnBadArgument;
        }
        gpuTraceEvent(GpuTraceDisplayFence,0,q.sequence,q.status?2:1,q.sequence,q.sequence,q.status?0:q.sequence,0,0,0,q.status);
        pending.status=q.status;pending.done=true;
        if(q.status==PongScanoutNotSubmitted)workerReady=false;
        if(q.status && q.status!=PongScanoutNotSubmitted)poisoned=true;
        if(copyTimedOut && !poisoned) {
            // A scheduling deadline is not a failed fence. Only this real
            // matching completion (or explicit never-submitted reply) ends
            // quarantine. No source or scanout mapping was released meanwhile.
            note(q.status?"delayed offer not submitted; resume CPU eligibility":
                "delayed GPU fence actually completed; resume presentation",pending.id,q.status);
            if(!q.status)completed++;
            pending={};copyTimedOut=false;workerReady=false;
        }
        IOLockWakeup(scanout_gate,&pending,false);IOLockUnlock(scanout_gate);return kIOReturnSuccess;
    }
    if(op!=PongScanoutWait || !in || inBytes!=sizeof(PongScanoutWaitInfo) || !out || outBytes!=sizeof(PongScanoutFrame)) {
        IOLockUnlock(scanout_gate);return kIOReturnBadArgument;
    }
    if(waiting){IOLockUnlock(scanout_gate);return kIOReturnBusy;}
    uint64_t ms=static_cast<const PongScanoutWaitInfo *>(in)->timeout_ms;
    const uint64_t until=deadline(unsigned(ms>1000?1000:ms));waiting=true;workerReady=true;
    while(client==owner && !poisoned && !idleNotify && (!pending.offered || pending.delivered)) {
        if(IOLockSleepDeadline(scanout_gate,&pending,until,THREAD_ABORTSAFE)!=THREAD_AWAKENED) {
            waiting=false;IOLockUnlock(scanout_gate);return kIOReturnTimeout;
        }
    }
    waiting=false;
    if(client!=owner || poisoned){IOLockUnlock(scanout_gate);return kIOReturnNotReady;}
    if(idleNotify){idleNotify=false;workerReady=false;IOLockUnlock(scanout_gate);return kIOReturnAborted;}
    Source *source=pending.source;
    if(!source || !source->memory){IOLockUnlock(scanout_gate);return kIOReturnNotReady;}
    if(!source->map)source->map=source->memory->createMappingInTask(owner,0,kIOMapAnywhere);
    IOMemoryMap *map=source->map;
    if(!map || !map->getVirtualAddress()) {
        if(map){map->release();source->map=nullptr;}
        workerReady=false;pending.done=true;pending.status=kIOReturnNoMemory;
        IOLockWakeup(scanout_gate,&pending,false);IOLockUnlock(scanout_gate);return kIOReturnNoMemory;
    }
    pending.map=map;pending.delivered=true;
    *static_cast<PongScanoutFrame *>(out)={pending.id,map->getVirtualAddress(),map->getLength(),pending.stride,
        pending.width,pending.height,pending.format,source->generation};
    IOLockUnlock(scanout_gate);return kIOReturnSuccess;
}
//0: caller keeps CPU path.1: completed real copy.2: DMA uncertain: keep the
// previous screen and pinned pages, never race CPU scanout against the GPU.
extern "C" int pong_scanout_frame_format(IOMemoryDescriptor *source,size_t offset,uint32_t stride,uint32_t width,uint32_t height,uint32_t format)
{
    const unsigned element=format==PongScanoutBgra?4:(format==PongScanoutHalfLinear||format==PongScanoutHalfEncoded)?8:0;
    if(!element || !scanout_gate || !source || !width || !height || width>16384 || height>16384 ||
       stride<uint64_t(width)*element || (offset&4095))return 0;
    IOLockLock(scanout_gate);
    if(poisoned){IOLockUnlock(scanout_gate);return 2;}
    if(pending.offered) {
        // Even an undelivered offer can be taken by the presenter after
        // this call returns. Keep CPU writes out until it is resolved.
        IOLockUnlock(scanout_gate);return 2;
    }
    if(!client || !workerReady){IOLockUnlock(scanout_gate);return 0;}
    size_t bytes=(size_t(stride)*height+4095)&~size_t(4095);
    if(offset>source->getLength() || bytes>source->getLength()-offset){IOLockUnlock(scanout_gate);return 0;}
    // Retain the compositor's bounded surface pool across frames. Mapping a
    // fresh subrange every frame made the presenter import and allocate again
    // on every swap, eventually hitting device memory pressure after wake.
    Source *slot=nullptr;
    for(auto &entry:sources) {
        if(entry.owner==source && entry.offset==offset && entry.bytes==bytes){slot=&entry;break;}
        if(!slot || !entry.owner || (slot->owner && entry.used<slot->used))slot=&entry;
    }
    if(slot->owner!=source || slot->offset!=offset || slot->bytes!=bytes) {
        if(!nextSource || !releaseSource(*slot)){IOLockUnlock(scanout_gate);return poisoned?2:0;}
        auto *memory=IOSubMemoryDescriptor::withSubRange(source,offset,bytes,kIODirectionInOut);
        if(!memory){IOLockUnlock(scanout_gate);return 0;}
        if(memory->prepare()!=kIOReturnSuccess){memory->release();IOLockUnlock(scanout_gate);return 0;}
        source->retain();*slot={source,memory,nullptr,offset,bytes,nextSource++,++sourceUse};
    }else slot->used=++sourceUse;
    pending={true,false,false,++sequence,0,slot->memory,slot->map,stride,slot,format,width,height};
    gpuTraceEvent(GpuTraceDisplay,0,pending.id,7,uint64_t(uintptr_t(source)),0,0,slot->generation,0,0,1);
    gpuTraceEvent(GpuTraceDisplaySurface,0,pending.id,0,width,height,stride,format,bytes,slot->memory->getLength());
    IOLockWakeup(scanout_gate,&pending,false);const uint64_t until=deadline(2000);
    while(!pending.done && !poisoned)
        if(IOLockSleepDeadline(scanout_gate,&pending,until,THREAD_UNINT)!=THREAD_AWAKENED)break;
    if(pending.delivered && !pending.done) {
        copyTimedOut=true;workerReady=false;
        note("GPU scheduling deadline; retain pages pending real completion",pending.id,kIOReturnTimeout);
        IOLockUnlock(scanout_gate);return 2;
    }
    if(pending.delivered && pending.status && pending.status!=PongScanoutNotSubmitted) {
        poisoned=true;note("GPU copy failed; retain DMA ownership",pending.id,pending.status);
        IOLockUnlock(scanout_gate);return 2;
    }
    if(!pending.delivered)workerReady=false; // a vanished waiter cannot stall every subsequent CPU frame
    bool ok=pending.done && !pending.status;
    gpuTraceEvent(GpuTraceDisplayLatch,0,pending.id,pending.status,0,ok?slot->generation:0,0);
    if(ok) {
        const uint64_t doneCount=++completed;
        if(doneCount<=3 || doneCount==10 || doneCount==30 || doneCount==60 || doneCount==120 || doneCount==300)
            note("GPU frame completed",pending.id,0);
    }
    // v2 cache owns the preparation and mapping until eviction/disconnect;
    // only a confirmed copy (or never submitted frame) reaches this point.
    pending={};
    if(!client)releaseSources();
    IOLockUnlock(scanout_gate);return ok?1:0;
}

// Existing native BGRA producers keep their ABI; new format-bearing swaps
// retain the same source mapping, actual completion and DMA quarantine.
extern "C" int pong_scanout_frame(IOMemoryDescriptor *source,size_t offset,uint32_t stride,uint32_t width,uint32_t height) {
    return pong_scanout_frame_format(source,offset,stride,width,height,PongScanoutBgra);
}
