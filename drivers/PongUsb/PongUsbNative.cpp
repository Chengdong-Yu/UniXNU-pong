/* SPDX-License-Identifier: BSD-2-Clause-Patent AND GPL-2.0-only
 * Native USB integration follows UniXNU/QcomDwc3's AppleUSBXDCI subclass.
 * The separately licensed PongUsbPhy.h retains the NothingOSS NXP/eUSB2
 * hardware program. No SM8550 PHY, SID, board rail or object offset is used.
 */
#include "OriginalUsbXdciABI.h"
#include "PongUsbNativeLayout.h"
#include "PongUsbHardware.h"
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSString.h>
#include <libkern/OSKextLib.h>
#include <kern/thread.h>
#include <kern/clock.h>
#include <pexpert/pexpert.h>
#include <mach/kmod.h>
#include "../PongPower/GeniI2c.h"
#include "../PongPower/PongLowDma.h"
#include "../PongPower/PongPlatformResources.h"
#include "QcomRpmh.h"
#include "Dwc3Registers.h"
#include <arm/pmap.h>
extern kmod_info_t g_kernel_kmod_info;
extern "C" bool pong_ufs_ready(void);
extern "C" int pong_battery_usb_online(void);
extern "C" IOReturn armcpu_spi_attach(uint32_t,bool,void (*)(void *),void *,uint32_t *,uint64_t *);
extern "C" IOReturn armcpu_spi_mask(uint32_t,bool);
extern "C" void PongUsbNativeStaticInit(void);
extern "C" IOReturn pong_xdci_go_on_bus(AppleUSBXDCI *,bool);
namespace PongUsbNative {
static Map core,gcc,qscratch,smmu;
#include "../NativeUfs/SmmuTakeover.h"
#include "PongUsbPhy.h"
static constexpr uint32_t Irq=133+32;
static uint32_t irqCount;
static bool resourcesReady;
static uint64_t powerOns,powerOffs;
static bool wait(unsigned offset,uint32_t mask,uint32_t value,unsigned ms) {
    const uint64_t end=phyNow()+ms;
    do{if((core.r(offset)&mask)==value)return true;IOSleep(1);}while(phyNow()<end);
    return false;
}
static bool session(bool on) {
    if(!__atomic_load_n(&resourcesReady,__ATOMIC_ACQUIRE))return false;
    // Use only the actual PMIC-derived session. It is not a permanent
    // synthetic cable bit; no host role is requested without its owner.
    const unsigned hs=(1u<<20)|(1u<<28),ss=1u<<24;
    qscratch.w(0x30,on?qscratch.r(0x30)|ss:qscratch.r(0x30)&~ss);
    qscratch.w(0x10,on?qscratch.r(0x10)|hs:qscratch.r(0x10)&~hs);
    return (qscratch.r(0x10)&hs)==(on?hs:0u);
}
}
#include "PongUsbIdentityDma.h"

class PongDwc3Nub : public IOService {
    OSDeclareDefaultStructors(PongDwc3Nub)
    IOInterruptAction action=nullptr;
    OSObject *target=nullptr;
    void *context=nullptr;
    bool enabled=false,attachedLine=false;
    unsigned busy=0;
    static void primary(void *argument) {
        auto *self=static_cast<PongDwc3Nub *>(argument);
        __atomic_add_fetch(&self->busy,1u,__ATOMIC_ACQUIRE);
        if(__atomic_load_n(&self->enabled,__ATOMIC_ACQUIRE)) {
            auto handler=__atomic_load_n(&self->action,__ATOMIC_ACQUIRE);
            if(handler){__atomic_add_fetch(&PongUsbNative::irqCount,1u,__ATOMIC_RELAXED);handler(self->target,self->context,self,0);}
        }
        __atomic_sub_fetch(&self->busy,1u,__ATOMIC_RELEASE);
    }
public:
    IOReturn getInterruptType(int source,int *type) override {
        if(source||!type)return kIOReturnNoInterrupt;
        *type=kIOInterruptTypeLevel;return kIOReturnSuccess;
    }
    IOReturn registerInterrupt(int source,OSObject *owner,IOInterruptAction handler,void *refcon) override {
        if(source||!handler||!owner)return kIOReturnBadArgument;
        if(action)return kIOReturnExclusiveAccess;
        owner->retain();target=owner;context=refcon;__atomic_store_n(&action,handler,__ATOMIC_RELEASE);
        if(!attachedLine) {
            const auto result=armcpu_spi_attach(PongUsbNative::Irq,false,primary,this,nullptr,nullptr);
            if(result){__atomic_store_n(&action,nullptr,__ATOMIC_RELEASE);target=nullptr;owner->release();return result;}
            attachedLine=true;
        }
        return armcpu_spi_mask(PongUsbNative::Irq,true);
    }
    IOReturn unregisterInterrupt(int source) override {
        if(source)return kIOReturnNoInterrupt;
        __atomic_store_n(&enabled,false,__ATOMIC_RELEASE);
        const auto result=attachedLine?armcpu_spi_mask(PongUsbNative::Irq,true):kIOReturnSuccess;
        if(result)return result;
        __atomic_store_n(&action,nullptr,__ATOMIC_RELEASE);
        for(unsigned i=0;__atomic_load_n(&busy,__ATOMIC_ACQUIRE);++i){if(i==50)return kIOReturnBusy;IOSleep(1);}
        OSSafeReleaseNULL(target);context=nullptr;return kIOReturnSuccess;
    }
    IOReturn enableInterrupt(int source) override {
        if(source||!action||!attachedLine)return kIOReturnNoInterrupt;
        __atomic_store_n(&enabled,true,__ATOMIC_RELEASE);
        const auto result=armcpu_spi_mask(PongUsbNative::Irq,false);
        if(result)__atomic_store_n(&enabled,false,__ATOMIC_RELEASE);
        return result;
    }
    IOReturn disableInterrupt(int source) override {
        if(source||!attachedLine)return kIOReturnNoInterrupt;
        __atomic_store_n(&enabled,false,__ATOMIC_RELEASE);
        return armcpu_spi_mask(PongUsbNative::Irq,true);
    }
};
OSDefineMetaClassAndStructors(PongDwc3Nub,IOService)

class PongUsbXdci : public AppleUSBXDCI {
    OSDeclareDefaultStructors(PongUsbXdci)
    bool descriptionReady=false;
    uint32_t read(unsigned offset) const {
        const auto *base=*reinterpret_cast<volatile uint32_t * const *>(reinterpret_cast<const uint8_t *>(this)+PongUsbLayout::RegisterPointer);
        const uint32_t value=base[offset/4];__asm__ volatile("dmb oshld":::"memory");return value;
    }
    void write(unsigned offset,uint32_t value) {
        auto *base=*reinterpret_cast<volatile uint32_t **>(reinterpret_cast<uint8_t *>(this)+PongUsbLayout::RegisterPointer);
        base[offset/4]=value;__asm__ volatile("dsb oshst":::"memory");
    }
public:
    IOReturn setProperties(OSObject *properties) override {
        auto *dictionary=OSDynamicCast(OSDictionary,properties);
        auto *command=dictionary?OSDynamicCast(OSString,dictionary->getObject("USBDeviceCommand")):nullptr;
        const bool description=command&&command->isEqualTo("SetDeviceDescription");
        const IOReturn result=AppleUSBXDCI::setProperties(properties);
        // Selected22G100 gated_setProperties validates and applies this
        // native command. Do not start endpoints with an empty descriptor
        // before configd has supplied the original device description.
        if(description&&result==kIOReturnSuccess) {
            __atomic_store_n(&descriptionReady,true,__ATOMIC_RELEASE);
            IOLog("Pong native USB: original SetDeviceDescription accepted; native configuration owns descriptors\n");
        }
        return result;
    }
    bool start(IOService *provider) override {
        IOMemoryMap *mapping=provider->mapDeviceMemoryWithIndex(0,kIOMapInhibitCache);
        if(!mapping)return false;
        auto *self=reinterpret_cast<uint8_t *>(this);
        *reinterpret_cast<IOMemoryMap **>(self+PongUsbLayout::RegisterMap)=mapping;
        *reinterpret_cast<uint64_t *>(self+PongUsbLayout::RegisterPointer)=mapping->getVirtualAddress();
        // Native free owns this mapped reference, matching its verified
        // release of RegisterMap. No second owner can unmap live registers.
        const bool started=AppleUSBXDCI::start(provider);
        if(started){setProperty("PongNativeUsb",true);setProperty("PongUsbSpeedLimit",uint64_t(480),32);}
        return started;
    }
    bool XDCI_KEEP_CONFIGURATIONS() override {return false;}
    bool XDCI_TRANSPORT_ACTIVE() override {return __atomic_load_n(&PongUsbNative::resourcesReady,__ATOMIC_ACQUIRE);}
    IOReturn XDCI_POWER_ON() override {
        const int online=pong_battery_usb_online();
        if(online<0||!PongUsbNative::session(online==1))return kIOReturnNotReady;
        __atomic_add_fetch(&PongUsbNative::powerOns,1ull,__ATOMIC_RELAXED);return kIOReturnSuccess;
    }
    IOReturn XDCI_POWER_OFF() override {
        if(!PongUsbNative::session(false))return kIOReturnNotReady;
        __atomic_add_fetch(&PongUsbNative::powerOffs,1ull,__ATOMIC_RELAXED);return kIOReturnSuccess;
    }
    void XDCI_PARAMETERS() override {
        auto *fields=reinterpret_cast<uint32_t *>(reinterpret_cast<uint8_t *>(this)+PongUsbLayout::Parameters);
        for(unsigned i=0;i<4;i++)fields[i]=PongUsbLayout::InitialParameters[i];
    }
    IOReturn XDCI_CONTROLLER_RESET() override {
        const auto result=AppleUSBXDCI::XDCI_CONTROLLER_RESET();
        if(result!=kIOReturnSuccess)return result;
        auto *fields=reinterpret_cast<uint32_t *>(reinterpret_cast<uint8_t *>(this)+PongUsbLayout::Parameters);
        const unsigned gctl=read(0x110);fields[1]=gctl>>19;
        write(0x110,((gctl&~(3u<<12))|(2u<<12))|1u); // Device role, DT disable-clk-gating.
        const unsigned hw0=read(0x140),hw6=read(0x158),hw7=read(0x15c);
        const unsigned width=((hw0>>8)&255)|((hw6>>8)&3)<<8;
        const uint64_t bytes=uint64_t(hw7>>16)*width/8;
        unsigned packets=bytes>40?unsigned((bytes-40)/1024):1;
        fields[2]=packets>16?16:packets?packets:1;
        write(0x200,read(0x200)&~((1u<<6)|(1u<<8)));
        write(0x2c0,read(0x2c0)&~(1u<<17));
        write(0x700,read(0x700)&~7u); // Actual supported USB2 High-Speed.
        return kIOReturnSuccess;
    }
    uint32_t XDCI_PERIODIC_USAGE() override {return AppleUSBXDCI::XDCI_PERIODIC_COUNT();}
    void XDCI_PERIODIC_SET(uint32_t) override {} // Fixed board USB bus votes remain held, as Sheng.
    static IOReturn changeBus(OSObject *owner,void *argument,void *,void *,void *) {
        auto *self=OSDynamicCast(PongUsbXdci,owner);if(!self)return kIOReturnBadArgument;
        const bool connected=uintptr_t(argument)!=0;
        if(!__atomic_load_n(&self->descriptionReady,__ATOMIC_ACQUIRE)) {
            // The native configurator calls createUSBDevice directly. Its
            // completion path owns the first real goOnBus transition.
            const auto *bytes=reinterpret_cast<const uint8_t *>(self);
            if(bytes[PongUsbLayout::OnBusState]) {
                // Retain completion even when the first physical cable
                // sample is off and this action retires the native bus.
                __atomic_store_n(&self->descriptionReady,true,__ATOMIC_RELEASE);
                IOLog("Pong native USB: native configurator bus lifecycle observed; original descriptor ownership retained\n");
            }else if(connected)return kIOReturnNotReady;
        }
        return pong_xdci_go_on_bus(self,connected);
    }
    IOReturn cable(bool connected){
        if(!PongUsbNative::session(connected))return kIOReturnNotReady;
        auto *loop=getWorkLoop();if(!loop)return kIOReturnNotReady;
        // Darwin24's native USB controller owns a gated goOnBus(bool)
        // lifecycle. It does not register an IOService classic PM driver.
        return loop->runAction(changeBus,this,reinterpret_cast<void *>(uintptr_t(connected)));
    }
};
OSDefineMetaClassAndStructors(PongUsbXdci,AppleUSBXDCI)

namespace PongUsbNative {
static IdentityDma identity;
static PongDwc3Nub *nub;
static PongUsbXdci *controller;
static constexpr char configurationType[] = "standardBringup";

static bool prepare() {
    bool retained=false;
    if(!PongLowDma::usbHandoff(&retained))return false;
    if(!retained&&!prepareBoardPhy())return false;
    if(retained&&(!gcc.open(0x100000,0xa0000)||!(gcc.r(0x49004)&0x80000000u)||
        (gcc.r(0x49018)&0x80000001u)!=1||(gcc.r(0x49024)&0x80000001u)!=1))return false;
    if(!core.open(0xa600000,0xe000)||!qscratch.open(0xa6f8800,0x400))return false;
    const unsigned id=core.r(DWC3_GSNPSID)&0xffff0000u;
    if(id!=0x55330000u&&id!=0x55340000u&&id!=0x33310000u)return false;
    if(((core.r(DWC3_GCTL)>>12)&3)!=2)return false;
    core.w(DWC3_DCTL,core.r(DWC3_DCTL)&~DWC3_DCTL_RUN_STOP);
    if(!wait(DWC3_DSTS,DWC3_DSTS_DEVCTRLHLT,DWC3_DSTS_DEVCTRLHLT,250))return false;
    core.w(DWC3_DEVTEN,0);core.w(DWC3_DALEPENA,0);
    // Stop the inherited event-buffer DMA before changing SID0. Apple
    // creates its own actual event ring after this hardware handoff.
    const unsigned events=(core.r(0xc144)>>15)&63;
    if(!events||events>32)return false;
    for(unsigned i=0;i<events;i++) {
        core.w(DWC3_GEVNTSIZ(i),1u<<31);
        const unsigned bytes=core.r(DWC3_GEVNTCOUNT(i))&0xffffu;
        if(bytes)core.w(DWC3_GEVNTCOUNT(i),bytes);
    }
    if(pong_ram_range_count>PONG_RAM_RANGE_MAX ||
       !identity.make(pong_ram_ranges,pong_ram_range_count,pong_ram_bytes)||!identity.install(smmu))return false;
    __atomic_store_n(&resourcesReady,true,__ATOMIC_RELEASE);return true;
}
static bool publish() {
    const auto loaded=OSKextLoadKextWithIdentifier("com.apple.driver.AppleUSBXDCI");
    if(loaded&&loaded!=kOSKextReturnStartStopError){IOLog("Pong native USB: native XDCI load=%x\n",loaded);return false;}
    const auto *symbol=OSSymbol::withCString("AppleUSBXDCI");
    const auto *meta=symbol?OSMetaClass::getMetaClassWithName(symbol):nullptr;
    const bool size=meta&&meta->getClassSize()==sizeof(AppleUSBXDCI);OSSafeReleaseNULL(symbol);
    if(!size)return false;
    void *handle=OSMetaClass::preModLoad(g_kernel_kmod_info.name);if(!handle)return false;
    PongUsbNativeStaticInit();if(OSMetaClass::postModLoad(handle))return false;
    nub=OSTypeAlloc(PongDwc3Nub);
    auto *range=IODeviceMemory::withRange(0xa60c000,0x1000);
    const OSObject *objects[]={range};
    auto *ranges=range?OSArray::withObjects(objects,1):nullptr;
    const uint8_t zero=0;auto *number=OSData::withBytes(&zero,1);
    if(!nub||!nub->init()||!ranges||!number){OSSafeReleaseNULL(number);OSSafeReleaseNULL(ranges);OSSafeReleaseNULL(range);return false;}
    nub->setDeviceMemory(ranges);nub->setName("usb-drd0");nub->setProperty("bus-number",number);
    const bool configured = nub->setProperty("configuration-string",
        const_cast<char *>(configurationType), sizeof(configurationType));
    nub->setProperty("u1-init-disable",true);nub->setProperty("u2-init-disable",true);
    OSSafeReleaseNULL(number);OSSafeReleaseNULL(ranges);OSSafeReleaseNULL(range);
    if (!configured) return false;
    if(!nub->attach(IOService::getPlatform()))return false;nub->registerService();
    controller=OSTypeAlloc(PongUsbXdci);
    if (!controller || !controller->init() ||
        !controller->setProperty("ConfigurationType", configurationType) ||
        !controller->attach(nub)) return false;
    if(!controller->start(nub))return false;
    IOLog("Pong native USB: AppleUSBXDCI controller started; native USB configuration/Mux remain required\n");return true;
}
static void worker(void *,wait_result_t) {
    for(unsigned i=0;i<180&&!pong_ufs_ready();i++)IOSleep(500);
    if(!pong_ufs_ready()||!prepare()) {
        IOLog("Pong native USB: hardware prerequisite failed; no native transport published\n");
        return;
    }
    // Internal controller power and cable connection are different states.
    // Wait for the first real PMIC value; never assume a host is attached.
    for(unsigned i=0;i<600&&pong_battery_usb_online()<0;i++)IOSleep(100);
    if(pong_battery_usb_online()<0||!publish()) {
        IOLog("Pong native USB: prerequisite/start failed; no transport or DMA success fabricated\n");
        return;
    }
    int applied=-1,resourceCable=-1,notedCable=-1;
    IOReturn notedResult=kIOReturnInvalid;
    unsigned failedRequests=0;
    bool waitingForPrerequisite=false;
    for(;;) {
        const int current=pong_battery_usb_online();
        // Publish the actual cable edge through IOKit's resource matcher so
        // an already waiting native LaunchEvent can observe the transition.
        if(current>=0&&current!=resourceCable) {
            if(current) {
                auto *cable=OSString::withCString("USBHost");
                if(cable) {
                    IOService::publishResource("AppleUSBCableType",cable);
                    cable->release();
                    resourceCable=current;
                }
            }else {
                IOService::getResourceService()->removeProperty("AppleUSBCableType");
                resourceCable=current;
            }
        }
        if(current>=0&&current!=applied) {
            if(notedCable!=current)failedRequests=0;
            const auto result=controller->cable(current!=0);
            waitingForPrerequisite=result==kIOReturnNotReady;
            if(result==kIOReturnSuccess){applied=current;failedRequests=0;}
            else if(waitingForPrerequisite)failedRequests=0;
            else ++failedRequests;
            if(notedCable!=current||notedResult!=result) {
                IOLog("Pong native USB: actual PMIC cable=%d native bus request=%x DCTL=%x DSTS=%x\n",
                    current,result,core.r(DWC3_DCTL),core.r(DWC3_DSTS));
                notedCable=current;notedResult=result;
            }
            if(failedRequests>=32) {
                IOLog("Pong native USB: native bus requests remain refused; actual error=%x, no success fabricated\n",result);
                return;
            }
        }else if(current>=0){waitingForPrerequisite=false;failedRequests=0;}
        controller->setProperty("PongNativeUsbIRQs",uint64_t(__atomic_load_n(&irqCount,__ATOMIC_RELAXED)),64);
        controller->setProperty("PongNativeUsbPowerOns",__atomic_load_n(&powerOns,__ATOMIC_RELAXED),64);controller->setProperty("PongNativeUsbPowerOffs",__atomic_load_n(&powerOffs,__ATOMIC_RELAXED),64);
        const unsigned cb=(identity.pages+identity.bank)*4096;
        const unsigned fault=smmu.r(cb+0x58)&0xc00001feu;
        if(fault){(void)controller->cable(false);IOLog("Pong native USB: real SMMU fault=%x; page tables retained\n",fault);return;}
        // Native configuration can arrive after a long first-boot migration.
        // Keep observing the cable at the retry cadence until it is ready.
        IOSleep(failedRequests||waitingForPrerequisite?1000:250);
    }
}
}
extern "C" void pong_usb_native_start(void) {
    unsigned enabled=0;PE_parse_boot_argn("pong_usb",&enabled,sizeof enabled);if(enabled!=1)return;
    static unsigned started;if(__atomic_exchange_n(&started,1,__ATOMIC_ACQ_REL))return;
    thread_t thread=nullptr;
    if(kernel_thread_start(PongUsbNative::worker,nullptr,&thread)==KERN_SUCCESS)thread_deallocate(thread);
}
