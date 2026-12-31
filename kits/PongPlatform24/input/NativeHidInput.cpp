// SPDX-License-Identifier: BSD-2-Clause-Patent
// Kernel HID report path adapted from UniXNU/ShengHidInput NativeHidInput.cpp
// 5f3a37cec0c3fc4234b10726b25489a55f0d77ef. Report descriptors and native
// parser lifecycle are retained. Pong supplies Goodix geometry and PMIC keys.
#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <libkern/c++/OSString.h>
#include "PongInput.h"
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
extern "C" void pong_macos_display_uuid(char *text);
#endif
static const unsigned char descriptor[]={
    0x05,0x01,0x09,0x06,0xa1,0x01,0x85,0x01,
    0x05,0x07,0x19,0xe0,0x29,0xe7,0x15,0x00,0x25,0x01,
    0x75,0x01,0x95,0x08,0x81,0x02,
    0x75,0x08,0x95,0x01,0x81,0x03,
    0x19,0x00,0x29,0x65,0x15,0x00,0x25,0x65,
    0x75,0x08,0x95,0x06,0x81,0x00,
    0x85,0x02,0x05,0x0c,0x09,0x40,0x09,0x30,0x09,0xe9,0x09,0xea,0x15,0x00,0x25,0x01,
    0x75,0x01,0x95,0x04,0x81,0x02,
    0x75,0x04,0x95,0x01,0x81,0x03,0xc0
};
// iPhone's physical volume source is a Consumer Control application,
// separate from the keyboard/Power source. Same native report pipeline;
// no app-level volume invocation or fabricated button press.
static const unsigned char volumeDescriptor[]={
    0x05,0x0c,0x09,0x01,0xa1,0x01,0x85,0x04,
    0x09,0xe9,0x09,0xea,0x15,0x00,0x25,0x01,
    0x75,0x01,0x95,0x02,0x81,0x02,
    0x75,0x06,0x95,0x01,0x81,0x03,0xc0
};
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
static const unsigned char keyboardDescriptor[]={
    0x05,0x01,0x09,0x06,0xa1,0x01,
    0x05,0x07,0x19,0xe0,0x29,0xe7,0x15,0x00,0x25,0x01,
    0x75,0x01,0x95,0x08,0x81,0x02,
    0x75,0x08,0x95,0x01,0x81,0x03,
    0x19,0x00,0x29,0x65,0x15,0x00,0x25,0x65,
    0x75,0x08,0x95,0x06,0x81,0x00,0xc0
};
#endif
// Report 3: ten-finger Touch Screen collection (Tip Switch, Touch Valid, Contact Identifier, X, Y per finger, then Contact Count).
// Touch Valid (0x47) is the finger confidence: IOHIDEventDriver turns a finger transducer whose value is 0 into a hand (palm), which
// multi-finger and system edge gestures ignore, so every finger, down or lifting, sends 1.
// Coordinates are normalised to 0..32767 on both axes by the producer.
#define FINGER_DESC \
    0x09,0x22,0xa1,0x02, 0x09,0x42,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x01,0x81,0x02, 0x09,0x47,0x81,0x02, 0x75,0x06,0x95,0x01,0x81,0x03, \
    0x09,0x51,0x75,0x08,0x95,0x01,0x15,0x00,0x26,0xff,0x00,0x81,0x02, \
    0x05,0x01,0x09,0x30,0x15,0x00,0x26,0xff,0x7f,0x75,0x10,0x95,0x01,0x81,0x02, 0x09,0x31,0x81,0x02, 0x05,0x0d, 0xc0,
static const unsigned char touchDescriptor[]={
    0x05,0x0d,0x09,0x04,0xa1,0x01,0x85,0x03,
    FINGER_DESC FINGER_DESC FINGER_DESC FINGER_DESC FINGER_DESC
    FINGER_DESC FINGER_DESC FINGER_DESC FINGER_DESC FINGER_DESC
    0x09,0x54,0x75,0x08,0x95,0x01,0x15,0x00,0x26,0xff,0x00,0x81,0x02,0xc0
};

class NativeHidInput : public IOHIDDevice {
    OSDeclareDefaultStructors(NativeHidInput)
    IOWorkLoop *loop=nullptr;
    IOInterruptEventSource *eventSource=nullptr;
    IOTimerEventSource *retrySource=nullptr;
    IOBufferMemoryDescriptor *reportMemory=nullptr;
    IOLock *queueGate=nullptr;
    static constexpr unsigned PendingFrames=64;
    PongInputFrame pending[PendingFrames];
    unsigned head=0,count=0,drops=0,reportErrors=0;
    bool digitizer=false,volumeOnly=false,registered=false;
    uint32_t lastButtons=0,volumeUpPresses=0,volumeDownPresses=0;
    uint32_t previous=0;
    uint16_t previousX[10]={},previousY[10]={};
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    bool serialKeyboard=false,serialReady=false,releasePending=false;
    unsigned releaseRetries=0;
    IONotifier *driverPublish=nullptr;
    char displayUUID[37]={};
    unsigned acceptedReports=0;
    bool publishDigitizerProperties(IOService *service) const {
        return service->setProperty("kUSBContainerID",displayUUID) &&
            service->setProperty("displayUUID",displayUUID) &&
            service->setProperty("Built-In",true) &&
            service->setProperty("DisplayIntegrated",true) &&
            service->setProperty("DigitizerCollectionDispatch",true);
    }
    static bool driverPublished(void *target,void *,IOService *service,IONotifier *) {
        auto *self=static_cast<NativeHidInput *>(target);
        IOService *interface=service->getProvider();
        if(interface && interface->getProvider()==self) {
            if(self->digitizer) {
                const bool paired=self->publishDigitizerProperties(interface) &&
                    self->publishDigitizerProperties(service) &&
                    service->setProperty("PrimaryUsagePage",0x0d,32) &&
                    service->setProperty("PrimaryUsage",0x04,32);
                IOLog("Pong macOS HID: digitizer display pairing %s\n",paired?"published":"failed");
            }
            if(self->serialKeyboard)__atomic_store_n(&self->serialReady,true,__ATOMIC_RELEASE);
            IOLog("Pong macOS HID: %s attached to %s\n",service->getMetaClass()->getClassName(),
                  self->serialKeyboard?"CDC keyboard":self->digitizer?"Goodix":"PMIC keys");
        }
        return true;
    }
    static IOReturn drainAction(OSObject *owner,void *,void *,void *,void *) {
        drain(owner,nullptr,0);
        return kIOReturnSuccess;
    }
    IOReturn keyboardReport(uint8_t usage,uint8_t modifiers) {
        const uint8_t bytes[8]={modifiers,0,usage};
        if(reportMemory->writeBytes(0,bytes,sizeof bytes)!=sizeof bytes)return kIOReturnUnderrun;
        return handleReportWithTime(mach_absolute_time(),reportMemory,kIOHIDReportTypeInput,0);
    }
    IOReturn releaseKey() {
        const auto result=keyboardReport(0,0);
        releasePending=result!=kIOReturnSuccess;
        if(releasePending && releaseRetries) {
            --releaseRetries;
            retrySource->setTimeoutMS(5);
        }
        return result;
    }
    struct Keystroke { uint8_t usage,modifiers; };
    static IOReturn keyboardAction(OSObject *owner,void *argument,void *,void *,void *) {
        auto *self=static_cast<NativeHidInput *>(owner);
        const auto &key=*static_cast<const Keystroke *>(argument);
        if(self->isInactive() || !__atomic_load_n(&self->serialReady,__ATOMIC_ACQUIRE))return kIOReturnNotReady;
        if(!key.usage)return kIOReturnSuccess;
        if(self->releasePending && self->releaseKey()!=kIOReturnSuccess)return kIOReturnBusy;
        const auto press=self->keyboardReport(key.usage,key.modifiers);
        self->releaseRetries=8;
        const auto release=self->releaseKey();
        return press==kIOReturnSuccess?release:press;
    }
#endif
    static void changed(void *context,const PongInputFrame *frame) {
        auto *self=static_cast<NativeHidInput *>(context);
        IOLockLock(self->queueGate);
        if(self->count<PendingFrames) {
            self->pending[(self->head+self->count)%PendingFrames]=*frame;++self->count;
        }else if(!self->drops++)IOLog("Pong kernel HID: physical frame queue full; no synthetic replay\n");
        IOLockUnlock(self->queueGate);
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        self->loop->runAction(drainAction,self);
#else
        self->eventSource->interruptOccurred(nullptr,nullptr,0);
#endif
    }
    static void drain(OSObject *owner,IOInterruptEventSource *,int) {
        auto *self=OSDynamicCast(NativeHidInput,owner);if(!self)return;
        for(unsigned i=0;i<PendingFrames;i++) {
            PongInputFrame frame;bool available=false;
            IOLockLock(self->queueGate);
            if(self->count){frame=self->pending[self->head];available=true;}
            IOLockUnlock(self->queueGate);if(!available)return;
            const auto result=report(self,&frame,nullptr,nullptr,nullptr);
            if(result!=kIOReturnSuccess) {
                const unsigned errs=++self->reportErrors;
                if(errs==1 || errs==16 || !(errs&255u))
                    IOLog("Pong kernel HID: native report refused=%x count=%u errs=%u\n",result,self->count,errs);
                IOLockLock(self->queueGate);
                const bool dropStale=(self->count>=PendingFrames/2 && (errs%8u)==0u);
                if(dropStale){self->head=(self->head+1)%PendingFrames;--self->count;}
                IOLockUnlock(self->queueGate);
                if(!dropStale){self->retrySource->setTimeoutMS(2);return;}
                continue;
            }
            self->reportErrors=0;
            IOLockLock(self->queueGate);
            self->head=(self->head+1)%PendingFrames;--self->count;
            IOLockUnlock(self->queueGate);
        }
    }
    static void retry(OSObject *owner,IOTimerEventSource *) {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        auto *self=static_cast<NativeHidInput *>(owner);
        if(self->serialKeyboard) {
            if(self->releasePending && !self->isInactive())self->releaseKey();
            return;
        }
#endif
        drain(owner,nullptr,0);
    }
    static IOReturn report(OSObject *owner,void *argument,void *,void *,void *) {
        auto *self=OSDynamicCast(NativeHidInput,owner);
        if(!self||!argument)return kIOReturnBadArgument;
        const auto &frame=*static_cast<const PongInputFrame *>(argument);
        uint8_t bytes[62]={};unsigned length=2;
        if(self->digitizer) {
            bytes[0]=3;length=sizeof bytes;unsigned slot=0;
            // Send a complete active set followed by explicit vanished-ID
            // lifts. Tracking uses sensor IDs, never packed array positions.
            for(unsigned id=0;id<10;++id)if(frame.active&(1u<<id)) {
                auto *finger=bytes+1+6*slot++;const unsigned x=(uint32_t(frame.x[id])*32767u+32767u)/65535u,y=(uint32_t(frame.y[id])*32767u+32767u)/65535u;
                finger[0]=3;finger[1]=uint8_t(id);finger[2]=uint8_t(x);finger[3]=uint8_t(x>>8);
                finger[4]=uint8_t(y);finger[5]=uint8_t(y>>8);
            }
            for(unsigned id=0;id<10&&slot<10;++id)if((self->previous&~frame.active)&(1u<<id)) {
                auto *finger=bytes+1+6*slot++;const unsigned x=(uint32_t(self->previousX[id])*32767u+32767u)/65535u,y=(uint32_t(self->previousY[id])*32767u+32767u)/65535u;
                finger[0]=2;finger[1]=uint8_t(id);finger[2]=uint8_t(x);finger[3]=uint8_t(x>>8);
                finger[4]=uint8_t(y);finger[5]=uint8_t(y>>8);
            }
            if(!slot)return kIOReturnSuccess;
            bytes[61]=uint8_t(slot);
        }else {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
            bytes[0]=2;
            bytes[1]=uint8_t(frame.buttons&0x0e);
            if(bytes[1]==(self->lastButtons&0x0e))return kIOReturnSuccess;
#else
            bytes[0]=self->volumeOnly?4:2;
            bytes[1]=uint8_t(self->volumeOnly?(frame.buttons>>2)&3:frame.buttons&2);
#endif
        }
        if(self->reportMemory->writeBytes(0,bytes,length)!=length)return kIOReturnUnderrun;
        const IOReturn result=self->handleReportWithTime(frame.timestamp,self->reportMemory,kIOHIDReportTypeInput,0);
        if(result==kIOReturnSuccess) {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
            if(self->acceptedReports<4) {
                ++self->acceptedReports;
                IOLog("Pong macOS HID: report %u accepted by IOHIDDevice\n",bytes[0]);
            }
#endif
            if(self->digitizer) {
                self->previous=frame.active;
                memcpy(self->previousX,frame.x,sizeof frame.x);memcpy(self->previousY,frame.y,sizeof frame.y);
            }else {
                if(self->volumeOnly) {
                    self->volumeUpPresses+=bool((frame.buttons&~self->lastButtons)&4);
                    self->volumeDownPresses+=bool((frame.buttons&~self->lastButtons)&8);
                }
                self->lastButtons=frame.buttons;
            }
        }
        return result;
    }
public:
    void setDigitizer(){digitizer=true;}
    void setVolumeOnly(){volumeOnly=true;}
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    void setSerialKeyboard(){serialKeyboard=true;}
    IOReturn serialKey(uint8_t usage,uint8_t modifiers) {
        if(!serialKeyboard)return kIOReturnUnsupported;
        Keystroke key={usage,modifiers};
        return loop->runAction(keyboardAction,this,&key);
    }
#endif
    IOWorkLoop *getWorkLoop() const override {return loop;}
    OSString *newTransportString() const override {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard)return OSString::withCString("Virtual");
#endif
        return OSString::withCString(digitizer?"SPI":"SPMI");
    }
    OSString *newProductString() const override {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard)return OSString::withCString("Pong CDC keyboard");
#endif
        return OSString::withCString(digitizer?"Pong Goodix digitizer":volumeOnly?"Pong volume buttons":"Pong physical buttons");
    }
    IOReturn newReportDescriptor(IOMemoryDescriptor **out) const override {
        if(!out)return kIOReturnBadArgument;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard) {
            *out=IOBufferMemoryDescriptor::withBytes(keyboardDescriptor,sizeof keyboardDescriptor,kIODirectionNone);
            return *out?kIOReturnSuccess:kIOReturnNoMemory;
        }
#endif
        *out=IOBufferMemoryDescriptor::withBytes(digitizer?touchDescriptor:volumeOnly?volumeDescriptor:descriptor,
            digitizer?sizeof touchDescriptor:volumeOnly?sizeof volumeDescriptor:sizeof descriptor,kIODirectionNone);
        return *out?kIOReturnSuccess:kIOReturnNoMemory;
    }
    bool start(IOService *provider) override {
        loop=IOWorkLoop::workLoop();queueGate=IOLockAlloc();
        uint8_t blank[62]={};
        unsigned reportBytes=digitizer?sizeof blank:2;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard)reportBytes=8;
#endif
        reportMemory=IOBufferMemoryDescriptor::withBytes(blank,reportBytes,kIODirectionNone);
        retrySource=IOTimerEventSource::timerEventSource(this,retry);
        if(!loop||!queueGate||!reportMemory||!retrySource)return false;
        if(loop->addEventSource(retrySource)!=kIOReturnSuccess)return false;
#if !defined(XNU_TARGET_OS_OSX) || !XNU_TARGET_OS_OSX
        eventSource=IOInterruptEventSource::interruptEventSource(this,drain);
        if(!eventSource||loop->addEventSource(eventSource)!=kIOReturnSuccess)return false;
        eventSource->enable();
#endif
        if(!setProperty("HIDDefaultBehavior",true) || !setProperty("Built-In",true))return false;
        if(digitizer) {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
            pong_macos_display_uuid(displayUUID);
            if(!publishDigitizerProperties(this))return false;
#else
            setProperty("DisplayIntegrated",true);setProperty("DigitizerCollectionDispatch",true);
#endif
        }
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard && !setProperty("PongSerialKeyboard",true))return false;
        OSSharedPtr<OSDictionary> match(IOService::serviceMatching("IOHIDEventDriver"),OSNoRetain);
        if(!match)return false;
        driverPublish=IOService::addMatchingNotification(gIOFirstPublishNotification,match.get(),driverPublished,this,nullptr,100);
        if(!driverPublish)return false;
#endif
        if(!IOHIDDevice::start(provider))return false;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(serialKeyboard)return true;
#endif
        if(pong_input_set_sink(digitizer?0:volumeOnly?2:1,changed,this)){IOHIDDevice::stop(provider);return false;}
        registered=true;setProperty("PongKernelInput",true);return true;
    }
    void stop(IOService *provider) override {
        if(registered){pong_input_set_sink(digitizer?0:volumeOnly?2:1,nullptr,nullptr);registered=false;}
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(driverPublish){driverPublish->remove();driverPublish=nullptr;}
        if(serialKeyboard)__atomic_store_n(&serialReady,false,__ATOMIC_RELEASE);
#endif
        if(eventSource)eventSource->disable();
        if(retrySource)retrySource->cancelTimeout();
        IOHIDDevice::stop(provider);
    }
    void free() override {
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
        if(driverPublish)driverPublish->remove();
#endif
        if(loop&&eventSource)loop->removeEventSource(eventSource);
        if(loop&&retrySource)loop->removeEventSource(retrySource);
        OSSafeReleaseNULL(eventSource);OSSafeReleaseNULL(retrySource);OSSafeReleaseNULL(reportMemory);
        if(queueGate)IOLockFree(queueGate);
        OSSafeReleaseNULL(loop);IOHIDDevice::free();
    }
};
OSDefineMetaClassAndStructors(NativeHidInput,IOHIDDevice)
extern "C" IOService *native_hid_input_allocate(void){return new NativeHidInput;}
extern "C" IOService *native_hid_touch_allocate(void){auto *value=new NativeHidInput;if(value)value->setDigitizer();return value;}

extern "C" unsigned native_hid_parent_size(void){return sizeof(IOHIDDevice);}

extern "C" IOService *native_hid_volume_allocate(void){auto *value=new NativeHidInput;if(value)value->setVolumeOnly();return value;}

#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
extern "C" IOService *native_hid_serial_allocate(void)
{
    auto *device=new NativeHidInput;
    if(device)device->setSerialKeyboard();
    return device;
}

extern "C" IOReturn pong_macos_serial_key(uint8_t usage,uint8_t modifiers)
{
    OSSharedPtr<OSDictionary> match(IOService::serviceMatching("NativeHidInput"),OSNoRetain);
    OSSharedPtr<OSDictionary> properties(OSDictionary::withCapacity(1),OSNoRetain);
    if(!match || !properties || !properties->setObject("PongSerialKeyboard",kOSBooleanTrue) ||
       !match->setObject(gIOPropertyMatchKey,properties.get()))return kIOReturnNoMemory;
    OSSharedPtr<IOService> device(IOService::copyMatchingService(match.get()),OSNoRetain);
    auto *keyboard=OSDynamicCast(NativeHidInput,device.get());
    return keyboard?keyboard->serialKey(usage,modifiers):kIOReturnNotReady;
}
#endif
