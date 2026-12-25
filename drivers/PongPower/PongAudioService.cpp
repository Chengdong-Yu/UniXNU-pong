// SPDX-License-Identifier: BSD-2-Clause-Patent
// Native IOAudio2 endpoints are published after the physical graph is ready.
// PongAudio.cpp owns the control/output mappings and consumes start/stop
// requests. Input mapping and commands stay unavailable until real nonzero
// capture and DMA retirement have qualified the physical route.
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOLib.h>
#include <kern/clock.h>
#include "ShengAudioAbi.h"
#include "PongNativeAudioClock.h"

extern "C" IOBufferMemoryDescriptor *sheng_audio_memory(uint32_t type);   // retained; null when absent
extern "C" int pong_audio_capture_request_for(unsigned,bool);
extern "C" bool pong_audio_capture_ready(void);
extern "C" int sheng_audio_request(uint32_t selector);                     // 0 accepted
// [0] service state (1 published; negative: the step that failed), [1] opens, [2] closes, [3] requests, [4] refused requests,
// [5] memory maps
extern "C" {volatile int32_t native_audio_service[8];}
extern "C" void pong_audio_describe_codec(IOService *);
extern "C" vm_offset_t phystokv(uint64_t pa);
extern "C" uint64_t pmap_find_pa(void *pmap, uint64_t va);
// Darwin24 keeps this XNU function in Unsupported.exports; the generated
// kext header omits its declaration. Its task_t -> pmap_t ABI is unchanged.
extern "C" struct pmap *get_task_pmap(task_t task);
extern "C" bool pong_task_shared_region_slide(task_t,uint64_t *);

// CoreAudio18 loads the Apple 24 MHz host frequency from the dyld shared
// cache. Pong's architectural counter is 19.2 MHz. Adapt just that double,
// following Sheng's clock handoff, after resolving it in the caller's pmap.
static IOReturn setHostClock(task_t task,uint64_t address) {
    constexpr uint64_t apple=0x4176e36000000000ULL;
    if(task!=current_task() || (address&7) || address<0x180000000ULL || address>=0x400000000ULL)
        return kIOReturnBadArgument;
    auto memory=IOMemoryDescriptor::withAddressRange(address,8,kIODirectionOut,task);
    if(!memory)return kIOReturnNoMemory;
    IOReturn r=memory->prepare();
    if(r!=kIOReturnSuccess){memory->release();return r;}
    uint64_t seen=0;
    if(copyin(address,&seen,8))r=kIOReturnNotReadable;
    else {
        uint64_t pa=pmap_find_pa(get_task_pmap(task),address);
        r=kIOReturnNoResources;
        if(pa) {
            mach_timebase_info_data_t tb;clock_timebase_info(&tb);
            uint64_t hz=1000000000ULL*tb.denom/tb.numer;
            unsigned top=63-(unsigned)__builtin_clzll(hz);
            if(top<=52) {
                uint64_t bits=(uint64_t)(1023+top)<<52|((hz<<(52-top))&((1ULL<<52)-1));
                auto value=reinterpret_cast<volatile uint64_t *>(phystokv(pa));
                r=kIOReturnUnsupported;
                if(*value==seen && (seen==apple || seen==bits)) {
                    if(seen!=bits){*value=bits;__asm__ volatile("dsb sy":::"memory");
                        IOLog("PongAudio: native CoreAudio host clock handoff=%llu Hz\n",hz);}
                    r=kIOReturnSuccess;
                }
            }
        }
    }
    memory->complete();memory->release();return r;
}
static IOReturn nativeHostClock(task_t task) {
    using namespace PongNativeAudioClock;
    if(!task||task!=current_task())return kIOReturnNotPermitted;
    // This is the selected source kernel's own immutable task metadata,
    // not an original-kernel offset or a userspace supplied code address.
    uint64_t slide=0;if(!pong_task_shared_region_slide(task,&slide))return kIOReturnNotReady;
    uint8_t uuid[16];uint32_t words[3];
    if(copyin(Header+slide+UuidOffset,uuid,sizeof uuid)||memcmp(uuid,Uuid,sizeof uuid)||
       copyin(Getter+slide,words,sizeof words)||memcmp(words,GetterWords,sizeof words))
        return kIOReturnUnsupported;
    return setHostClock(task,Constant+slide);
}

class PongAudio : public IOService {
    OSDeclareDefaultStructors(PongAudio)
public:
    bool startAudio() {
        // iOS's audio server is sandboxed against unknown user clients; the kernel lets these processes open this service.
        setProperty("NativeSandboxGrantProcess", "audiomxd,mediaserverd");
        pong_audio_describe_codec(this);registerService();
        return true;
    }
};
OSDefineMetaClassAndStructors(PongAudio, IOService)

#include "PongIOAudio2.h"

// Called by AudioProbe.cpp once the speaker path is ready and this file's classes are registered.
extern "C" void sheng_audio_service_start(void) {
    PongAudio *audio = OSTypeAlloc(PongAudio);
    if (!audio || !audio->init() || !audio->attach(IOService::getPlatform())) {
        if (audio) audio->release();
        native_audio_service[0] = -1;
        return;
    }
    if (!audio->start(IOService::getPlatform()) || !audio->startAudio()) {
        native_audio_service[0] = -2;
        audio->detach(IOService::getPlatform());
        audio->release();
        return;
    }
    native_audio_service[0] = 1;
    if(pong_audio2_publish(IOService::getPlatform())) {
        auto m=sheng_audio_memory(ShengAudioMemoryControl);
        auto c=m?static_cast<ShengAudioControl *>(m->getBytesNoCopy()):nullptr;
        if(c)__atomic_fetch_or(&c->state,ShengAudioNativeOutput,__ATOMIC_RELEASE);
        OSSafeReleaseNULL(m);
    } else IOLog("PongAudio2: native output allocation failed; physical output remains unavailable\n");
    (void)pong_audio2_publish_input(IOService::getPlatform());
    audio->release();   // the platform's attachment keeps it
}
