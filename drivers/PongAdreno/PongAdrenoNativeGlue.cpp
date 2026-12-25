/* SPDX-License-Identifier: MIT */
/* A730 board -> complete upstream NativeAdreno publication/runtime. */
#include "PongAdrenoCp.h"
#include "PongAdrenoScanout.h"
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <pexpert/pexpert.h>
#include <kern/task.h>
extern "C" IOReturn native_adreno_publish(NativeAdrenoVm *,NativeAdrenoSubmit *,NativeAdrenoRing *,
    const NativeAdrenoRingClock *,const NativeAdrenoTimer *,const NativeAdrenoAbiDeviceInfo *,uint32_t,uint32_t);
extern "C" IOService *native_adreno_published_service(void);
#include "PongAdrenoLog.h"
extern IOReturn PongAdrenoPublishMetalAccelerator();
static PongCpBackend *backend;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
namespace {
enum MetalPrerequisite : unsigned { HardwareReady=1, BundleReady=2 };
unsigned metalPrerequisites;

void publishMetalWhenReady(MetalPrerequisite ready)
{
    constexpr unsigned required=HardwareReady|BundleReady;
    const unsigned previous=__atomic_fetch_or(&metalPrerequisites,ready,__ATOMIC_ACQ_REL);
    if((previous|ready)!=required || previous==required)return;
    const IOReturn status=PongAdrenoPublishMetalAccelerator();
    IOLog("PONG METAL: native accelerator publication status=%#x\n",unsigned(status));
}
}

extern "C" void pong_macos_metal_bundle_ready(void)
{
    publishMetalWhenReady(BundleReady);
}
#endif
extern "C" bool pong_adreno_native_healthy(void)
{return backend && backend->healthy();}
extern "C" const NativeAdrenoStatus *pong_adreno_native_status(void)
{return backend?backend->status:nullptr;}
extern "C" IOReturn native_gop_handoff_call(uint32_t op,task_t task,const void *in,size_t inSize,void *out,size_t outSize)
{return pong_scanout_call(task,op+PongScanoutMode,in,inSize,out,outSize);}
extern "C" IOMemoryDescriptor *native_gop_handoff_memory(void)
{return pong_scanout_memory(current_task());}
bool PongAdrenoConfigureService(IOService *service)
{
    if(!service || !pong_adreno_native_healthy())return false;
    service->setProperty("PongAdrenoCPReady",true);
    service->setProperty("PongChipID",backend->info.chip_id,32);
    service->setProperty("PongNativePageBytes",4096,32);
    unsigned metal=0;
    const bool enabled=PE_parse_boot_argn("pong_metal",&metal,sizeof(metal)) && metal==1;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    service->setProperty("PongMetal26C5035rEnabled",enabled);
#else
    #if PONG_GUEST_DARWIN24 || PONG_GUEST_22H374 || PONG_GUEST_22G100
    #if PONG_GUEST_22G100
    service->setProperty("PongMetal22G100Enabled",enabled);
    #else
    service->setProperty("PongMetal22H374Enabled",enabled);
    #endif
    unsigned global=0;
    if(enabled && PE_parse_boot_argn("pong_metal_global",&global,sizeof(global)) && global==1)
        service->setProperty("PongNativeMetalGlobal",kOSBooleanTrue);
#else
    service->setProperty("PongMetal20G81Enabled",enabled);
#endif
    if(enabled)service->setProperty("NativeSandboxGrantProcess",
        "backboardd,iconservicesagent,SpringBoard,CollectionsPoster,WidgetRenderer_Default,PosterBoard,Weather,WeatherPoster,GradientPosterExtension"
#if PONG_GUEST_DARWIN24 || PONG_GUEST_22H374 || PONG_GUEST_22G100
        ",Preferences,LegacyPoster,MercuryPosterExtension,Unity2025Poster,PridePosterExtension"
#endif
    );
#endif
    return true;
}
bool PongAdrenoPublishClient(PongCpBackend *device)
{
    if(backend || !device || !device->healthy())return false;
    backend=device;
    const IOReturn result=native_adreno_publish(device->vm,device->submit,device->ring,
        &device->clock,device->timer,&device->info,32,device->output_bits);
    if(result)return false;
    if(!PongAdrenoConfigureService(native_adreno_published_service()))return false;
    unsigned metal=0;
    if(PE_parse_boot_argn("pong_metal",&metal,sizeof(metal)) && metal==1) {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        publishMetalWhenReady(HardwareReady);
#else
        const IOReturn status=PongAdrenoPublishMetalAccelerator();
        char line[160];const int n=snprintf(line,sizeof(line),
            "PONG METAL: NativeAdreno complete runtime publication status=0x%x\n",status);
        if(n>0)pong_adreno_log(line,n<(int)sizeof(line)?n:(int)sizeof(line)-1);
        if(status)return false;
#endif
    }
    return true;
}
