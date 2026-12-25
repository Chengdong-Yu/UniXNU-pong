/* SPDX-License-Identifier: MIT */
/* Sheng's native Metal accelerator publication, bound to Pong's 20G81
 * parent ABI. All user clients execute the same real NativeAdreno backend. */
#include "PongIOAcceleratorABI.h"
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
extern "C" IOService *native_adreno_published_service(void) __attribute__((weak));
extern "C" void PongAdrenoAcceleratorStaticInit(void) __asm__("__GLOBAL__sub_I_NativeAdrenoAccelerator.cpp");
#else
extern "C" void PongIOAcceleratorMetaConstruct(void *);
extern "C" void PongAdrenoAcceleratorStaticInit(void);
#endif
#include <mach/kmod.h>
extern "C" kmod_info_t g_kernel_kmod_info;
extern "C" void pong_ramoops_diagnostic_write(const char *,int);
extern IOReturn PongAdrenoNewUserClient(IOService *,task_t,void *,UInt32,OSDictionary *,IOUserClient **);
extern bool PongAdrenoConfigureService(IOService *);

extern "C" IOService *native_adreno_accelerator_allocate(void);
extern "C" unsigned native_adreno_accelerator_instance_size(void);

#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
static uint64_t metalRegistryID;
#endif

IOReturn PongAdrenoPublishMetalAccelerator()
{
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOGraphicsFamily") != kOSReturnSuccess)
        return kIOReturnNotReady;
    const OSSymbol *name=OSSymbol::withCString("IOAccelerator");
#else
    const OSSymbol *name=OSSymbol::withCString("IOAcceleratorES");
#endif
    const OSMetaClass *parent=name?OSMetaClass::getMetaClassWithName(name):nullptr;
    if(name)name->release();
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    if (!parent || parent->getClassSize()!=sizeof(PONG_ACCELERATOR_BASE)) return kIOReturnUnsupported;
    void *handle=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if(!handle)return kIOReturnNoResources;
#else
    /* Pong implements IOSurface in the native kernel. Loading all of Apple's
     * IOGPUFamily dependencies would initialize a second IOSurfaceRoot. Run
     * only the original20G81 empty IOAcceleratorES metaclass constructor;
     * its C2/D2 and vtable also remain the actual original implementations.
     * No Apple IOGPU/AGX hardware provider is started or impersonated. */
    void *handle=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if(!handle)return kIOReturnNoResources;
    if(!parent)PongIOAcceleratorMetaConstruct((void *)&IOAcceleratorES::gMetaClass);
    else if(parent->getClassSize()!=sizeof(IOAcceleratorES)) {
        (void)OSMetaClass::postModLoad(handle);return kIOReturnUnsupported;
    }
#endif
    PongAdrenoAcceleratorStaticInit();
    IOReturn result=OSMetaClass::postModLoad(handle);
    if(result)return result;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    if(native_adreno_accelerator_instance_size()!=sizeof(PONG_ACCELERATOR_BASE))return kIOReturnUnsupported;
#endif
    auto *service=native_adreno_accelerator_allocate();
    if(!service)return kIOReturnNoMemory;
    if(!service->init() || !PongAdrenoConfigureService(service)) {
        service->release();return kIOReturnNotReady;
    }
    service->setName("PongAdreno730Metal");
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    if(!service->setProperty("MetalPluginName","NativeAdrenoMetal") ||
       !service->setProperty("MetalPluginClassName","NativeAdrenoMetalDevice")) {
        service->release();return kIOReturnNoResources;
    }
    service->setProperty("IOGLBundleName","AppleMetalOpenGLRenderer");
    // System Information lists the GPU that is the first child of a service named "sgx"
    // using "model" and "gpu-core-count". Keep device_type unset so vendor stays Qualcomm.
    // Adreno 730v3 (0x07030002) has 4 shader processors (Mesa num_ccu = 4).
    service->setProperty("model","Adreno 730");
    service->setProperty("gpu-core-count",4,32);
    static constexpr uint32_t kQualcommVendorId=0x5143u;
    uint32_t deviceId=0x07030002u;
    if(const auto *chipProp=OSDynamicCast(OSNumber,service->getProperty("PongChipID"))) {
        const uint32_t value=chipProp->unsigned32BitValue();
        if(value)deviceId=value;
    }
    if(OSData *vid=OSData::withBytes(&kQualcommVendorId,sizeof kQualcommVendorId)) {
        service->setProperty("vendor-id",vid);
        vid->release();
    }
    if(OSData *did=OSData::withBytes(&deviceId,sizeof deviceId)) {
        service->setProperty("device-id",did);
        did->release();
    }
    IOService *attachParent=native_adreno_published_service ? native_adreno_published_service() : nullptr;
    if(!attachParent)attachParent=IOService::getPlatform();
    IOService *gpuNode=new IOService;
    bool gpuNodeUp=false;
    if(gpuNode && gpuNode->init()) {
        gpuNode->setName("sgx");
        if(gpuNode->attach(attachParent)) {
            attachParent=gpuNode;
            gpuNodeUp=true;
        }
    }
    if(!service->attach(attachParent)) {
        if(gpuNodeUp)gpuNode->detach(gpuNode->getProvider());
        if(gpuNode)gpuNode->release();
        service->release();
        return kIOReturnNotAttached;
    }
    service->registerService();
    if(gpuNodeUp)attachParent->registerService();
    if(gpuNode)gpuNode->release();
#else
    service->setProperty("MetalPluginName","PongAdrenoMetal");
    service->setProperty("MetalPluginClassName","PongAdrenoMetalDevice");
    if(!service->attach(IOService::getPlatform())) {service->release();return kIOReturnNotAttached;}
    service->registerService();
#endif
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    const auto registryID=service->getRegistryEntryID();
    __atomic_store_n(&metalRegistryID,registryID,__ATOMIC_RELEASE);
    IOLog("PONG METAL: IOAccelerator registered, id=%#llx\n",(unsigned long long)registryID);
#else
    const char message[]="PONG METAL: real IOAcceleratorES provider published for matching guest discovery\n";
    IOLog("%s",message);pong_ramoops_diagnostic_write(message,sizeof(message)-1);
#endif
    return kIOReturnSuccess;
}

#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
extern "C" uint64_t pong_macos_metal_matched_id(void)
{
    const auto registryID=__atomic_load_n(&metalRegistryID,__ATOMIC_ACQUIRE);
    if(!registryID)return 0;
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching("IOAccelerator"),OSNoRetain);
    if(!match || !IOService::registryEntryIDMatching(registryID,match.get()))return 0;
    OSSharedPtr<IOService> service(IOService::copyMatchingService(match.get()),OSNoRetain);
    if(!service)return 0;
    const auto *plugin=OSDynamicCast(OSString,service->getProperty("MetalPluginName"));
    const auto *principal=OSDynamicCast(OSString,service->getProperty("MetalPluginClassName"));
    return plugin && plugin->isEqualTo("NativeAdrenoMetal") &&
        principal && principal->isEqualTo("NativeAdrenoMetalDevice") ? registryID : 0;
}
#endif
