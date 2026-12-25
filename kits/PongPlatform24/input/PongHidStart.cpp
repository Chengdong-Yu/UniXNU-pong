/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Sheng-style native family registration, with Pong producer prerequisites.
 * Runs on an independent kernel worker; never gates root or normal boot.
 */
#include "PongInput.h"
#include <IOKit/IOService.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSKext.h>
#include <libkern/c++/OSSymbol.h>
#include <kern/thread.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
extern kmod_info_t g_kernel_kmod_info;
extern "C" void NativeHidInputStaticInit(void);
extern "C" IOService *native_hid_input_allocate(void);
extern "C" IOService *native_hid_touch_allocate(void);
extern "C" IOService *native_hid_volume_allocate(void);
extern "C" unsigned native_hid_parent_size(void);
extern "C" void PongHidEventDriverStaticInit(void);
extern "C" unsigned pong_hid_event_driver_parent_size(void);
extern "C" unsigned pong_hid_event_parent_size(void);
extern "C" bool pong_hid_register_event_driver(void);
extern "C" kern_return_t OSKextLoadKextWithIdentifier(const char *);
static void start(void *,wait_result_t) {
    if(OSKextLoadKextWithIdentifier("com.apple.iokit.IOHIDFamily")) {
        IOLog("Pong kernel HID: original family unavailable\n");return;
    }
    const OSSymbol *name=OSSymbol::withCString("IOHIDDevice");
    const OSMetaClass *meta=name?OSMetaClass::getMetaClassWithName(name):nullptr;
    const bool sizeMatches=meta&&meta->getClassSize()==native_hid_parent_size();
    OSSafeReleaseNULL(name);
    if(!sizeMatches){IOLog("Pong kernel HID: native parent object size differs\n");return;}
    const char *parents[]={"IOHIDEventDriver","IOHIDEvent"};
    const unsigned sizes[]={pong_hid_event_driver_parent_size(),pong_hid_event_parent_size()};
    for(unsigned i=0;i<2;++i) {
        name=OSSymbol::withCString(parents[i]);meta=name?OSMetaClass::getMetaClassWithName(name):nullptr;
        const bool valid=meta&&meta->getClassSize()==sizes[i];OSSafeReleaseNULL(name);
        if(!valid){IOLog("Pong kernel HID: native event object size differs\n");return;}
    }
    void *handle=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if(!handle)return;
    NativeHidInputStaticInit();
    PongHidEventDriverStaticInit();
    if(OSMetaClass::postModLoad(handle))return;
    if(!pong_hid_register_event_driver()){IOLog("Pong kernel HID: native edge personality unavailable\n");return;}
    // These native classes are resident in the selected IOHIDFamily.
    //22G100 has no separately loadable IOHIDEventDriver code bundle.
    // The owned, product-scoped personalities below use those real classes.
    auto matching=IOService::serviceMatching("IOHIDResource");
    auto provider=matching?IOService::waitForMatchingService(matching,30ULL*1000000000ULL):nullptr;
    OSSafeReleaseNULL(matching);
    if(!provider){IOLog("Pong kernel HID: native resource unavailable\n");return;}
    bool published[3]={};
    for(unsigned attempt=0;attempt<300&&(!published[0]||!published[1]||!published[2]);++attempt) {
        for(unsigned kind=0;kind<3;++kind) {
            if(published[kind]||!pong_input_is_ready(kind))continue;
            IOService *device=kind==2?native_hid_volume_allocate():kind==1?native_hid_input_allocate():native_hid_touch_allocate();
            const bool valid=device&&device->init();
            const bool attached=valid&&device->attach(provider);
            if(attached&&device->start(provider)) {
                published[kind]=true;
                IOLog("Pong kernel HID: actual %s producer published through IOHIDDevice\n",kind==2?"PMIC volume":kind==1?"PMIC power":"Goodix frame");
            }else {
                if(attached)device->detach(provider);
                OSSafeReleaseNULL(device);
                IOLog("Pong kernel HID: %s provider failed; no input fabricated\n",kind?"button":"touch");
                provider->release();return;
            }
        }
        if(!published[0]||!published[1]||!published[2])IOSleep(100);
    }
    provider->release();
}
extern "C" void pong_kernel_hid_start(void) {
    unsigned enabled=1;PE_parse_boot_argn("pong_kernel_hid",&enabled,sizeof enabled);
    if(enabled!=1)return;
    static unsigned started;if(__atomic_exchange_n(&started,1,__ATOMIC_ACQ_REL))return;
    thread_t thread=nullptr;
    if(kernel_thread_start(start,nullptr,&thread)==KERN_SUCCESS)thread_deallocate(thread);
}
