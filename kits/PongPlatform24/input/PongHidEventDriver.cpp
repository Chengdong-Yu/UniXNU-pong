/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Sheng's per-contact edge tagging, implemented as a native typed subclass.
 * The compiler signs its owned vtable; no live vtable or user image is patched.
 */
#include <IOKit/IOService.h>
// The selected public service interface only needs the event forward
// declaration. Its SDK-private event-types header is not a source dependency.
#undef KERNEL_PRIVATE
#define KERNEL_PRIVATE 0
#include <IOKit/hid/IOHIDEventDriver.h>
#undef KERNEL_PRIVATE
#define KERNEL_PRIVATE 1
#include "PongHidEventABI.h"
#include <IOKit/IOCatalogue.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>

class PongHidEventDriver : public IOHIDEventDriver {
    OSDeclareDefaultStructors(PongHidEventDriver)
    bool edge[256]={};
    unsigned touchMode=0;
    static constexpr uint32_t Digitizer=11,X=0xb0000,Y=0xb0001,Index=0xb0005,Mask=0xb0007,Touch=0xb0009;
    bool mark(IOHIDEvent *event) {
        if(event->getType()!=Digitizer)return false;
        const unsigned id=unsigned(event->getIntegerValue(Index,0));
        if(id>=256)return false;
        const auto mask=unsigned(event->getIntegerValue(Mask,0));
        const bool down=event->getIntegerValue(Touch,0)!=0;
        if((mask&2)&&down) {
            const auto x=event->getFixedValue(X,0),y=event->getFixedValue(Y,0);
            // Actual Pong1080x2412 panel,48px sides/top,102px home edge.
            edge[id]=x<48*65536/1080||x>1032*65536/1080||
                y<48*65536/2412||y>2310*65536/2412;
        }
        const bool value=edge[id];
        if(value)event->setIntegerValue(Mask,SInt32(mask|0x800u),0);
        if(!down&&(mask&2))edge[id]=false;
        return value;
    }
public:
    using IOHIDEventDriver::setProperty;
    bool start(IOService *provider) override {
        if(!IOHIDEventDriver::start(provider))return false;
        setProperty("PongKernelInput",true);
        IOLog("Pong kernel HID: typed digitizer event driver attached\n");
        return true;
    }
    bool setProperty(const OSSymbol *key,OSObject *value) override {
        const bool accepted=IOHIDEventDriver::setProperty(key,value);
        if(accepted&&key&&key->isEqualTo("TouchDetectionMode")) {
            auto *number=OSDynamicCast(OSNumber,value);
            if(number)__atomic_store_n(&touchMode,number->unsigned32BitValue(),__ATOMIC_RELEASE);
        }
        return accepted;
    }
    IOReturn setProperties(OSObject *value) override {
        const IOReturn result=IOHIDEventDriver::setProperties(value);
        auto *properties=OSDynamicCast(OSDictionary,value);
        auto *number=properties?OSDynamicCast(OSNumber,properties->getObject("TouchDetectionMode")):nullptr;
        if(result==kIOReturnSuccess&&number)__atomic_store_n(&touchMode,number->unsigned32BitValue(),__ATOMIC_RELEASE);
        return result;
    }
protected:
    void dispatchEvent(IOHIDEvent *event,IOOptionBits options) override {
        if(event&&event->getType()==Digitizer) {
            const unsigned mode=__atomic_load_n(&touchMode,__ATOMIC_ACQUIRE)&255;
            if(mode==254||mode==255)return;
            OSArray *children=event->pongChildren();bool fromEdge=false;
            if(children&&OSDynamicCast(OSArray,children)) {
                for(unsigned i=0;i<children->getCount();++i) {
                    auto *child=children->getObject(i);
                    if(child&&child->metaCast("IOHIDEvent"))fromEdge|=mark(static_cast<IOHIDEvent *>(child));
                }
                if(fromEdge)event->setIntegerValue(Mask,event->getIntegerValue(Mask,0)|0x800,0);
            }else (void)mark(event);
        }
        IOHIDEventDriver::dispatchEvent(event,options);
    }
};
OSDefineMetaClassAndStructors(PongHidEventDriver,IOHIDEventDriver)
extern "C" unsigned pong_hid_event_driver_parent_size(void){return sizeof(IOHIDEventDriver);}
extern "C" unsigned pong_hid_event_parent_size(void){return sizeof(IOHIDEvent);}
extern "C" bool pong_hid_register_event_driver(void) {
    auto *drivers=OSArray::withCapacity(3);if(!drivers)return false;
    const char *products[]={"Pong Goodix digitizer","Pong physical buttons","Pong volume buttons"};
    bool ok=true;
    for(const char *name:products) {
        auto *personality=OSDictionary::withCapacity(6);
        auto *properties=OSDictionary::withCapacity(1);
        auto *product=OSString::withCString(name);
        auto *className=OSString::withCString("PongHidEventDriver");
        auto *provider=OSString::withCString("IOHIDInterface");
        auto *bundle=OSString::withCString("com.apple.kernel");
        auto *score=OSNumber::withNumber(100000,32);
        ok=personality&&properties&&product&&className&&provider&&bundle&&score;
        if(ok)ok=properties->setObject("Product",product)&&
            personality->setObject("IOClass",className)&&personality->setObject("IOProviderClass",provider)&&
            personality->setObject("CFBundleIdentifier",bundle)&&personality->setObject("IOProbeScore",score)&&
            personality->setObject("IOPropertyMatch",properties)&&drivers->setObject(personality);
        OSSafeReleaseNULL(score);OSSafeReleaseNULL(bundle);OSSafeReleaseNULL(provider);
        OSSafeReleaseNULL(className);OSSafeReleaseNULL(product);
        OSSafeReleaseNULL(properties);OSSafeReleaseNULL(personality);
        if(!ok)break;
    }
    if(ok)ok=gIOCatalogue->addDrivers(drivers,true);
    drivers->release();return ok;
}
