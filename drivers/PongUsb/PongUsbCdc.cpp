/* SPDX-License-Identifier: BSD-2-Clause-Patent AND GPL-2.0-only
 * Pong's firmware-handoff CDC ACM protocol, migrated from the previously
 * exercised PongUsbDevice transport.
 */
#include <IOKit/IOPlatformExpert.h>
#include <arm/machine_routines.h>
#include <IOKit/IOWorkLoop.h>
#include <arm/pmap_public.h>
#include <kern/thread.h>
#include <kern/clock.h>
#include <pexpert/pexpert.h>
#include "../PongPower/GeniI2c.h"
#include "../PongPower/PongLowDma.h"
#include "../PongPower/PongPlatformResources.h"
#include "QcomRpmh.h"
#include "Dwc3Registers.h"
#include "PongUsbHardware.h"
#include "PongUsbUcsi.h"

extern "C" bool pong_serial_reboot_ready(void);
extern "C" int pong_serial_reboot(unsigned destination);
extern "C" IOReturn pong_macos_serial_key(uint8_t usage,uint8_t modifiers);
extern "C" const uint32_t *pong_macos_dpu_front_buffer(void);
extern "C" void sheng_adsp_probe(void);
extern "C" void sheng_audio_probe(void) __attribute__((weak_import));
extern "C" void pong_slpi_probe(void) __attribute__((weak_import));
extern "C" void pong_video_probe(void) __attribute__((weak_import));
extern "C" bool pong_cellular_macos_start(void) __attribute__((weak_import));
extern "C" void pong_modem_report(void) __attribute__((weak_import));
extern "C" void cellular_macos_report(void) __attribute__((weak_import));
extern "C" void pong_macos_battery_start(void) __attribute__((weak_import));
extern "C" bool pong_usb_host_start(bool vbusSource);
extern "C" bool pong_usb_host_root_awake(void);
extern "C" bool pong_usb_host_stop(void);
extern "C" unsigned long pong_usb_host_power_state(void);
extern "C" uint32_t pong_usb_host_irq_count(void);
extern "C" void pong_usb_host_irq_mask_counts(uint32_t &, uint32_t &);
extern "C" void pong_usb_host_poll_diagnostics(void);
extern "C" IOReturn pong_usb_host_run_action(IOWorkLoop::Action,void *);
extern "C" bool arm_vm_excluded_range(pmap_paddr_t, pmap_paddr_t *, pmap_paddr_t *);
extern "C" bool arm_vm_outside_range(unsigned int, pmap_paddr_t *, pmap_paddr_t *);
extern unsigned long gPhysBase, gPhysSize;

namespace {
constexpr uint32_t LogCapacity = 256 * 1024;
char consoleLog[LogCapacity];
uint64_t logEnd;
bool logBusy;
}

extern "C" void pong_mac_usb_log(const char *text, unsigned count);
extern "C" void pong_mac_usb_log(const char *text, unsigned count)
{
    if (!count || __atomic_exchange_n(&logBusy, true, __ATOMIC_ACQUIRE)) return;
    if (count > 1024) { text += count - 1024; count = 1024; }
    for (unsigned i = 0; i < count; ++i) consoleLog[(logEnd + i) % LogCapacity] = text[i];
    logEnd += count;
    __atomic_store_n(&logBusy, false, __ATOMIC_RELEASE);
}

extern "C" unsigned pong_mac_usb_snapshot(volatile char *output, unsigned capacity);
extern "C" unsigned pong_mac_usb_snapshot(volatile char *output, unsigned capacity)
{
    if (__atomic_exchange_n(&logBusy, true, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    const uint64_t end = logEnd;
    const unsigned limit = capacity < LogCapacity ? capacity : LogCapacity;
    const unsigned count = end < limit ? static_cast<unsigned>(end) : limit;
    const uint64_t start = end - count;
    for (unsigned index = 0; index < count; ++index) {
        output[index] = consoleLog[(start + index) % LogCapacity];
    }
    __atomic_store_n(&logBusy, false, __ATOMIC_RELEASE);
    return count;
}

#include "../NativeUfs/SmmuTakeover.h"
#include "PongUsbIdentityDma.h"

namespace PongUsbCdc {
using PongUsbNative::Map;
using PongUsbNative::IdentityDma;
static Map core, gcc, smmu, dma, qscratch;
#include "PongUsbPhy.h"
static uint64_t physical, logCursor, txEnd;
static uint64_t sessionDeadline;
static unsigned eventOffset, stage, statusDep, controlBytes, controlDep, packet=64;
static uint8_t epRsc[6];
static bool epStarted[6], deviceRunning;
static bool failed, configured, dtr, txActive, rxActive, portOverride;
static bool serialRebootEnabled, serialKeyboardEnabled, discardCommand;
static bool bootLoginClaimed;
static bool hostEventTraceEnabled;
static uint32_t deviceUserControl, deviceUserControl1, deviceUserControl3, deviceBusCfg0;
static bool hostUserControlInstalled;
static uint32_t pongHostQuirksMask() {
 uint32_t q=0x0eu;
 PE_parse_boot_argn("pong_usb_host_quirks",&q,sizeof(q));
 return q;
}
static char commandLine[32];
static unsigned commandLength, rebootPending;
static bool snapActive, snapTxInFlight;
static unsigned snapX, snapY, snapW, snapH, snapStep, snapCurY, snapCurX, snapStage;
static uint8_t snapRaw[750];
static uint8_t lineCoding[] = {0,0xc2,1,0,0,0,8};
static bool lineCodingPending;
static constexpr unsigned DmaBytes=PongLowDma::UsbBytes,EpTrb=0x1000,EpData=0x2000,TxTrb=0x3000,RxTrb=0x3020,TxData=0x4000,RxData=0x5000;
static IdentityDma identity;
static uint8_t device[]={18,1,0,2,2,0,0,64,0xff,0xff,0x28,0x01,0,1,1,2,3,1};
static uint8_t config[]={9,2,67,0,2,1,0,0xc0,50,
 9,4,0,0,1,2,2,1,0,5,0x24,0,0x10,1,5,0x24,1,0,1,4,0x24,2,2,5,0x24,6,0,1,
 7,5,0x82,3,16,0,16,9,4,1,0,2,10,0,0,0,
 7,5,0x81,2,64,0,0,7,5,0x01,2,64,0,0};
static unsigned configuration(unsigned char *out,bool other=false) {
 memcpy(out,config,sizeof(config));if(other)out[1]=7;
 for(unsigned n=9;n+2<=sizeof(config) && out[n]>=2;n+=out[n])
  if(out[n+1]==5 && out[n]>=7 && (out[n+3]&3)==2) {
   unsigned p=other?(packet==512?64:512):packet;out[n+4]=uint8_t(p);out[n+5]=uint8_t(p>>8);
  }
 return sizeof(config);
}
static void disconnect() {
 configured=dtr=txActive=rxActive=lineCodingPending=false;
 commandLength=0;discardCommand=false;
}
static unsigned char *bytes(unsigned offset){return (unsigned char *)dma.p+offset;}
static void rebootWorker(void *argument,wait_result_t) {
 const unsigned destination=static_cast<unsigned>(reinterpret_cast<uintptr_t>(argument));
 IOSleep(500);
 IOLog("Pong CDC: reboot returned %d\n",pong_serial_reboot(destination));
 __atomic_store_n(&rebootPending,0,__ATOMIC_RELEASE);
 thread_terminate(current_thread());
}
static int hexByte(const char *text) {
 unsigned result=0;
 for(unsigned index=0;index<2;++index) {
  const unsigned char value=text[index];
  if(value>='0' && value<='9')result=(result<<4)|(value-'0');
  else if(value>='a' && value<='f')result=(result<<4)|(value-'a'+10);
  else return -1;
 }
 return static_cast<int>(result);
}
static void dispatchCommand() {
 if(!strcmp(commandLine,"snap") || !strncmp(commandLine,"snap ",5)) {
  unsigned x=0,y=0,w=2412,h=1080,step=4;
  if(commandLine[4]==' ') {
   const char *p=commandLine+5;
   auto parseU=[&](unsigned &out){unsigned v=0;bool any=false;while(*p==' ')++p;while(*p>='0'&&*p<='9'){v=v*10+(*p-'0');++p;any=true;}if(any)out=v;};
   parseU(x);parseU(y);parseU(w);parseU(h);parseU(step);
  }
  if(step<1)step=1;if(step>16)step=16;
  if(x>=2412)x=0;if(y>=1080)y=0;
  if(x+w>2412)w=2412-x;if(y+h>1080)h=1080-y;
  if(!pong_macos_dpu_front_buffer()){IOLog("Pong CDC: snap unavailable\n");return;}
  snapX=x;snapY=y;snapW=w;snapH=h;snapStep=step;snapCurX=0;snapCurY=0;snapStage=0;snapActive=true;
  return;
 }
 if(!strcmp(commandLine,"help")) {
  IOLog("Pong CDC: help, modem%s%s\n",serialRebootEnabled?", reboot rec, reboot fastboot":"",
        serialKeyboardEnabled?", keyboard, login claim, key MMUU (lowercase hex)":"");
  return;
 }
 if(!strcmp(commandLine,"modem") || !strcmp(commandLine,"cell")) {
  if(cellular_macos_report)cellular_macos_report();
  if(pong_modem_report)pong_modem_report();
  else IOLog("Pong CDC: modem report unavailable\n");
  return;
 }
 if(serialKeyboardEnabled && !strcmp(commandLine,"login claim")) {
  if(bootLoginClaimed) {
   IOLog("Pong CDC: login already claimed\n");
  } else if(pong_macos_serial_key(0,0)!=kIOReturnSuccess) {
   IOLog("Pong CDC: login keyboard unavailable\n");
  } else {
   bootLoginClaimed=true;
   IOLog("Pong CDC: login claimed\n");
  }
  return;
 }
 if(serialKeyboardEnabled && !strcmp(commandLine,"keyboard")) {
  const auto result=pong_macos_serial_key(0,0);
  IOLog("Pong CDC: keyboard %s\n",result==kIOReturnSuccess?"ready":"unavailable");
  return;
 }
 if(serialKeyboardEnabled && commandLength==8 && !memcmp(commandLine,"key ",4)) {
  const int modifiers=hexByte(commandLine+4),usage=hexByte(commandLine+6);
  if(modifiers<0 || usage<4 || usage>0x65) {
   IOLog("Pong CDC: keyboard invalid key\n");
   return;
  }
  const auto result=pong_macos_serial_key(static_cast<uint8_t>(usage),static_cast<uint8_t>(modifiers));
  IOLog("Pong CDC: keyboard %s\n",result==kIOReturnSuccess?"accepted":"unavailable");
  return;
 }
 if(!serialRebootEnabled)return;
 const unsigned destination=!strcmp(commandLine,"reboot rec")?1:
     !strcmp(commandLine,"reboot fastboot")?2:0;
 if(!destination)return;
 if(!pong_serial_reboot_ready() || __atomic_exchange_n(&rebootPending,1,__ATOMIC_ACQ_REL)) {
  IOLog("Pong CDC: reboot unavailable\n");
  return;
 }
 thread_t thread=nullptr;
 if(kernel_thread_start(rebootWorker,reinterpret_cast<void *>(uintptr_t(destination)),&thread)!=KERN_SUCCESS) {
  __atomic_store_n(&rebootPending,0,__ATOMIC_RELEASE);
  IOLog("Pong CDC: reboot worker could not start\n");
  return;
 }
 thread_deallocate(thread);
 IOLog("Pong CDC: reboot %s accepted\n",destination==1?"rec":"fastboot");
}
static void readCommands(unsigned length) {
 const auto *data=bytes(RxData);
 for(unsigned index=0;index<length;++index) {
  const unsigned char value=data[index];
  if(value=='\r' || value=='\n') {
   if(!discardCommand && commandLength) {
    commandLine[commandLength]='\0';
    dispatchCommand();
   }
   commandLength=0;discardCommand=false;
  } else if(value<0x20 || value>0x7e || commandLength==sizeof(commandLine)-1) {
   discardCommand=true;
  } else if(!discardCommand)commandLine[commandLength++]=char(value);
 }
}
static bool wait(unsigned reg,uint32_t mask,uint32_t value,unsigned ms) {
 for(unsigned i=0;i<ms;i++){if((core.r(reg)&mask)==value)return true;IOSleep(1);}return false;
}
static bool cmd(unsigned ep,unsigned command,uint32_t p0=0,uint32_t p1=0,uint32_t p2=0) {
 core.w(DWC3_DEPCMDPAR0(ep),p0);core.w(DWC3_DEPCMDPAR1(ep),p1);core.w(DWC3_DEPCMDPAR2(ep),p2);
 core.w(DWC3_DEPCMD(ep),command|DWC3_DEPCMD_CMDACT);
 for(unsigned i=0;i<1000;i++) {
  auto v=core.r(DWC3_DEPCMD(ep));
  if(!(v&DWC3_DEPCMD_CMDACT)){if(!DWC3_DEPCMD_STATUS(v))return true;break;}
  IODelay(1);
 }
 IOLog("PongUSB: endpoint %u command %x failed status=%x\n",ep,command,core.r(DWC3_DEPCMD(ep)));failed=true;return false;
}
static bool transfer(unsigned ep,unsigned trb,unsigned buffer,unsigned size,unsigned type) {
 auto p=(volatile uint32_t *)bytes(trb);uint64_t address=physical+buffer;
 p[0]=uint32_t(address);p[1]=uint32_t(address>>32);p[2]=size;
 __asm__ volatile("dsb sy":::"memory");
 p[3]=type|DWC3_TRB_CTRL_LST|DWC3_TRB_CTRL_IOC|DWC3_TRB_CTRL_HWO;
 __asm__ volatile("dsb sy":::"memory");address=physical+trb;
 if(!cmd(ep,DWC3_DEPCMD_STARTTRANSFER,uint32_t(address>>32),uint32_t(address)))return false;
 if(ep<6){epRsc[ep]=uint8_t((core.r(DWC3_DEPCMD(ep))>>16)&0x7fu);epStarted[ep]=true;}
 return true;
}
static void endEndpoint(unsigned ep) {
 if(ep>=6 || !epStarted[ep])return;
 core.w(DWC3_DEPCMDPAR0(ep),0);core.w(DWC3_DEPCMDPAR1(ep),0);core.w(DWC3_DEPCMDPAR2(ep),0);
 core.w(DWC3_DEPCMD(ep),DWC3_DEPCMD_ENDTRANSFER|DWC3_DEPCMD_CMDIOC|
                        DWC3_DEPCMD_PARAM(epRsc[ep])|DWC3_DEPCMD_CMDACT);
 for(unsigned i=0;i<1000;++i) {
  if(!(core.r(DWC3_DEPCMD(ep))&DWC3_DEPCMD_CMDACT))break;
  IODelay(1);
 }
 epStarted[ep]=false;
}
static bool endpoint(unsigned ep,unsigned type,unsigned maxPacket) {
 unsigned p0=DWC3_DEPCFG_EP_TYPE(type)|DWC3_DEPCFG_MAX_PACKET_SIZE(maxPacket);
 if(ep&1)p0|=DWC3_DEPCFG_FIFO_NUMBER(ep>>1);
 unsigned p1=DWC3_DEPCFG_EP_NUMBER(ep)|DWC3_DEPCFG_XFER_COMPLETE_EN|DWC3_DEPCFG_XFER_NOT_READY_EN;
 return cmd(ep,DWC3_DEPCMD_SETEPCONFIG,p0,p1) && cmd(ep,DWC3_DEPCMD_SETTRANSFRESOURCE,1);
}
static void armSetup() {
 stage=0;transfer(0,EpTrb,EpData,8,DWC3_TRBCTL_CONTROL_SETUP);
}
static void stallControl() {
 // DWC3 stalls the control pipe through physical EP0 regardless of the
 // request direction. Stalling EP1 can leave the next SETUP unanswered.
 cmd(0,DWC3_DEPCMD_SETSTALL);armSetup();
}
static void statusStage(unsigned ep) {
 stage=3;transfer(ep,EpTrb,EpData,0,controlBytes?DWC3_TRBCTL_CONTROL_STATUS3:DWC3_TRBCTL_CONTROL_STATUS2);
}
static void controlData(unsigned ep,unsigned length) {
 controlDep=ep;stage=1;
 transfer(ep,EpTrb,EpData+0x100,ep?length:64,DWC3_TRBCTL_CONTROL_DATA);
}
static void resetEndpoints() {
 const unsigned eps[]={3u,2u,5u};
 for(unsigned e : eps)endEndpoint(e);
 memset(epStarted,0,sizeof(epStarted));
 disconnect();
 core.w(DWC3_DALEPENA,0);
 if(!cmd(0,DWC3_DEPCMD_DEPSTARTCFG) || !endpoint(0,0,64) || !endpoint(1,0,64))return;
 core.w(DWC3_DALEPENA,3);armSetup();
}
static unsigned stringDescriptor(unsigned index,unsigned char *out) {
 if(!index){out[0]=4;out[1]=3;out[2]=9;out[3]=4;return 4;}
 const char *value=index==1?"UniXNU Pong":index==2?"Pong macOS Kernel Console":index==3?"PONG-SM8475":nullptr;
 if(!value)return 0;
 unsigned length=(unsigned)strlen(value);if(length>63)length=63;
 out[0]=uint8_t(2+2*length);out[1]=3;for(unsigned i=0;i<length;i++){out[2+2*i]=uint8_t(value[i]);out[3+2*i]=0;}return out[0];
}
static void setup() {
 auto in=bytes(EpData);unsigned type=in[0],request=in[1],value=unsigned(in[2])|(unsigned(in[3])<<8);
 unsigned index=unsigned(in[4])|(unsigned(in[5])<<8);
 controlBytes=unsigned(in[6])|(unsigned(in[7])<<8);statusDep=(type&0x80)?0:1;unsigned length=0;
 auto out=bytes(EpData+0x100);
 if((type&0x60)==0 && request==6 && (type&0x80)) {
  switch(value>>8){
  case 1:memcpy(out,device,sizeof(device));length=sizeof(device);break;
  case 2:length=configuration(out);break;
  case 7:length=configuration(out,true);break;
  case 3:length=stringDescriptor(value&255,out);if(!length){stallControl();return;}break;
  case 6:{const uint8_t q[]={10,6,0,2,device[4],device[5],device[6],64,1,0};memcpy(out,q,10);length=10;break;}
  default:stallControl();return;
  }
 } else if(type==0 && request==5 && !controlBytes && value<128) {
  core.w(DWC3_DCFG,(core.r(DWC3_DCFG)&~(127u<<3))|(value<<3));statusStage(1);return;
 } else if(type==0x02 && request==1 && !value&&!controlBytes) {
  unsigned ep=((index&15)<<1)|((index>>7)&1);
  if(index>0x8f || (index&0x70) || (ep!=2&&ep!=3&&ep!=5)) {
   stallControl();return;
  }
  cmd(ep,DWC3_DEPCMD_CLEARSTALL);statusStage(1);return;
 } else if(type==0 && request==9 && !controlBytes && value<=1) {
  if(configured&&value==1){statusStage(1);return;}
  configured=value!=0;
  if(configured) {
   if(!endpoint(2,2,packet)||!endpoint(3,2,packet)||!endpoint(5,3,16))return;
   core.w(DWC3_DALEPENA,core.r(DWC3_DALEPENA)|0x2c);
  } else disconnect();
  statusStage(1);return;
 } else if(type==0x80 && request==8){out[0]=configured;length=1;}
 else if((type&0x60)==0 && request==0 && (type&0x80)){out[0]=type==0x80?1:0;out[1]=0;length=2;} // actual battery/self-powered board, no remote wake
 else if(type==0xa1 && request==0x21){memcpy(out,lineCoding,sizeof(lineCoding));length=sizeof(lineCoding);}
 else if(type==0x21 && request==0x20 && controlBytes==7){lineCodingPending=true;controlData(0,7);return;}
 else if(type==0x21 && request==0x22 && !controlBytes){
  dtr=(value&1)!=0;
  if(!dtr){commandLength=0;discardCommand=false;}
  statusStage(1);return;
 }
 else if(type==0x21 && request==0x23 && !controlBytes){statusStage(1);return;}
 else if(type==0x01 && request==11 && !controlBytes && !value){statusStage(1);return;}
 else if(type==0x81 && request==10){out[0]=0;length=1;}
 else {
  static unsigned unsupported;
  if(unsupported++<12)IOLog("PongUSB: unsupported control type=%x request=%x value=%x index=%x length=%u\n",type,request,value,index,controlBytes);
  stallControl();return;
 }
 if(length>controlBytes)length=controlBytes;
 if(controlBytes)controlData(1,length);else statusStage(statusDep);
}
static void epEvent(uint32_t event) {
 const unsigned ep=(event>>1)&31,kind=(event>>6)&15,status=(event>>12)&15;
 if(ep>=2) {
  if(kind==DWC3_DEPEVT_XFERCOMPLETE) {
   if(ep<6)epStarted[ep]=false;
   if(ep==3&&txActive){txActive=false;if(!(status&1)&&!snapTxInFlight)logCursor=txEnd;snapTxInFlight=false;}
   if(ep==2 && rxActive) {
    rxActive=false;
    const unsigned remaining=dma.r(RxTrb+8)&DWC3_TRB_SIZE_MASK;
    if(dtr && !(status&1) && remaining<=packet)readCommands(packet-remaining);
   }
  }
  return;
 }
 if(kind==DWC3_DEPEVT_XFERNOTREADY && stage==2 && status==DEPEVT_STATUS_CONTROL_STATUS){statusStage(ep);return;}
 if(kind!=DWC3_DEPEVT_XFERCOMPLETE)return;
 if(ep<6)epStarted[ep]=false;
 if(stage==0){setup();return;}
 if(stage==1){
  if(lineCodingPending) {
   lineCodingPending=false;
   if(controlDep==0 && !(status&1) && (dma.r(EpTrb+8)&0xffffff)==64-sizeof(lineCoding))
    memcpy(lineCoding,bytes(EpData+0x100),sizeof(lineCoding));
  }
  stage=2;return;
 }
 if(stage==3)armSetup();
}
static void applyPortOverride(bool enabled) {
 constexpr uint32_t hs=(1u<<20)|(1u<<28);
 qscratch.w(0x10,enabled?qscratch.r(0x10)|hs:qscratch.r(0x10)&~hs);
 if(!enabled)qscratch.w(0x30,qscratch.r(0x30)&~(1u<<24));
 portOverride=enabled;
}
static void selectUtmiClock() {
 constexpr uint32_t disablePipe=1u<<8, selectUtmi=1u, softwareClock=1u<<3;
 qscratch.w(0x08,qscratch.r(0x08)|disablePipe);
 IOSleep(1);
 qscratch.w(0x08,qscratch.r(0x08)|selectUtmi|softwareClock);
 IOSleep(1);
 qscratch.w(0x08,qscratch.r(0x08)&~disablePipe);
}
static bool events() {
 unsigned count=core.r(DWC3_GEVNTCOUNT(0))&0xfffc;
 if(count>4096){failed=true;IOLog("PongUSB: event ring overrun\n");return true;}
 for(unsigned done=0;done<count;done+=4) {
  auto event=dma.r(eventOffset);eventOffset=(eventOffset+4)&4095;
  if(!(event&1))epEvent(event);
  else switch((event>>8)&15) {
   case DWC3_DEV_EVENT_DISCONNECT:
    disconnect();
    if(portOverride && !sessionDeadline)applyPortOverride(false);
    break;
   case DWC3_DEV_EVENT_RESET:
    if(sessionDeadline) {
     sessionDeadline=0;
     IOLog("Pong CDC: host bus reset observed\n");
    }
    core.w(DWC3_DCFG,core.r(DWC3_DCFG)&~DWC3_DCFG_DEVADDR_MASK);
    resetEndpoints();
    break;
   case DWC3_DEV_EVENT_CONNECT_DONE:
    packet=DWC3_DSTS_CONNECTSPD(core.r(DWC3_DSTS))==0?512:64;
    IOLog("Pong CDC: link speed=%u\n",DWC3_DSTS_CONNECTSPD(core.r(DWC3_DSTS)));
    break;
   default:break;
  }
 }
 if(count)core.w(DWC3_GEVNTCOUNT(0),count);
 return count!=0;
}
static void console() {
 if(!configured || !dtr)return;
 if(!rxActive)rxActive=transfer(2,RxTrb,RxData,packet,DWC3_TRBCTL_NORMAL);
 if(txActive)return;
 if(snapActive) {
  static const char b64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  unsigned outLen=0;
  if(snapStage==0) {
   const unsigned ow=(snapW+snapStep-1)/snapStep, oh=(snapH+snapStep-1)/snapStep;
   outLen=unsigned(snprintf(reinterpret_cast<char *>(bytes(TxData)),1000,"\nSNAP_BEGIN %u %u\n",ow,oh));
   snapStage=1;
  } else if(snapStage==1) {
   const uint32_t *fb=pong_macos_dpu_front_buffer();
   unsigned rawLen=0;
   const unsigned ow=(snapW+snapStep-1)/snapStep, oh=(snapH+snapStep-1)/snapStep;
   if(!fb){snapStage=2;}
   else {
    while(rawLen+2<=sizeof(snapRaw) && snapCurY<oh) {
     const unsigned dy=snapY+snapCurY*snapStep;
     const unsigned dx=snapX+snapCurX*snapStep;
     // Inverse of rotatePanel (landscape 2412x1080 -> panel 1080x2412: px = 1079-dx? wait: srcY = Width-1-px => px = 1079-dy, py = dx)
     const unsigned px=1079u-dy, py=dx;
     const uint32_t p=fb[py*1080u+px];
     const uint16_t rgb565=uint16_t((((p>>16)&0xf8u)<<8)|(((p>>8)&0xfcu)<<3)|((p&0xf8u)>>3));
     snapRaw[rawLen++]=uint8_t(rgb565&0xffu);
     snapRaw[rawLen++]=uint8_t(rgb565>>8);
     if(++snapCurX>=ow){snapCurX=0;++snapCurY;}
    }
    if(rawLen) {
     uint8_t *dst=bytes(TxData);
     for(unsigned i=0;i<rawLen;i+=3) {
      const unsigned n=rawLen-i;
      const uint32_t v=(uint32_t(snapRaw[i])<<16)|(n>1?uint32_t(snapRaw[i+1])<<8:0)|(n>2?uint32_t(snapRaw[i+2]):0);
      dst[outLen++]=uint8_t(b64[(v>>18)&63]);
      dst[outLen++]=uint8_t(b64[(v>>12)&63]);
      dst[outLen++]=uint8_t(n>1?b64[(v>>6)&63]:'=');
      dst[outLen++]=uint8_t(n>2?b64[v&63]:'=');
     }
     dst[outLen++]='\n';
    } else {snapStage=2;}
   }
  } else {
   outLen=unsigned(snprintf(reinterpret_cast<char *>(bytes(TxData)),1000,"SNAP_END\n"));
   snapActive=false;
  }
  if(outLen) {
   if(outLen>=packet && outLen%packet==0)bytes(TxData)[outLen++]=' ';
   snapTxInFlight=true;
   txActive=transfer(3,TxTrb,TxData,outLen,DWC3_TRBCTL_NORMAL);
  }
  return;
 }
 if(__atomic_exchange_n(&logBusy,true,__ATOMIC_ACQUIRE))return;
 if(logEnd-logCursor>LogCapacity)logCursor=logEnd-LogCapacity;
 const uint64_t available=logEnd-logCursor;
 unsigned length=available>1024?1024:unsigned(available);
 if(length>=packet && length%packet==0)--length;
 for(unsigned i=0;i<length;++i)bytes(TxData)[i]=uint8_t(consoleLog[(logCursor+i)%LogCapacity]);
 txEnd=logCursor+length;
 __atomic_store_n(&logBusy,false,__ATOMIC_RELEASE);
 if(length)txActive=transfer(3,TxTrb,TxData,length,DWC3_TRBCTL_NORMAL);
}
static bool firmwareDataPort() {
 OSSharedPtr<IORegistryEntry> chosen(IORegistryEntry::fromPath("/chosen",gIODTPlane), OSNoRetain);
 auto *status=chosen?OSDynamicCast(OSData,chosen->getProperty("pong-usb-status")):nullptr;
 uint64_t record[2]={};
 if(status && status->getLength()==sizeof(record))memcpy(record,status->getBytesNoCopy(),sizeof(record));
 return record[0]==3 && record[1]==0;
}

static bool stopDevice() {
 applyPortOverride(false);
 const unsigned eps[]={3u,2u,5u,1u,0u};
 for(unsigned ep : eps)endEndpoint(ep);
 IOSleep(2);
 core.w(DWC3_DEVTEN,0);core.w(DWC3_DALEPENA,0);
 core.w(DWC3_DCTL,core.r(DWC3_DCTL)&~DWC3_DCTL_RUN_STOP);
 if(!wait(DWC3_DSTS,DWC3_DSTS_DEVCTRLHLT,DWC3_DSTS_DEVCTRLHLT,250)) {
  IOLog("Pong USB: DEVCTRLHLT timeout DCTL=%#x DSTS=%#x DALEPENA=%#x GCTL=%#x, resetting DCTL\n",
        core.r(DWC3_DCTL),core.r(DWC3_DSTS),core.r(DWC3_DALEPENA),core.r(DWC3_GCTL));
  core.w(DWC3_DCTL,core.r(DWC3_DCTL)|DWC3_DCTL_CSFTRST);
  if(!wait(DWC3_DCTL,DWC3_DCTL_CSFTRST,0,250)) {
   memset(epStarted,0,sizeof(epStarted));
   disconnect();
   deviceRunning=false;
   return false;
  }
 }
 const unsigned rings=(core.r(0xc144)>>15)&63;
 if(!rings || rings>32) {
  memset(epStarted,0,sizeof(epStarted));
  disconnect();
  deviceRunning=false;
  return false;
 }
 for(unsigned i=0;i<rings;++i) {
  core.w(DWC3_GEVNTSIZ(i),1u<<31);
  const auto count=core.r(DWC3_GEVNTCOUNT(i))&0xffffu;
  if(count)core.w(DWC3_GEVNTCOUNT(i),count);
 }
 memset(epStarted,0,sizeof(epStarted));
 disconnect();
 deviceRunning=false;
 return true;
}

static bool startDevice(bool initialSession) {
 sessionDeadline=0;
 failed=false;
 memset(epStarted,0,sizeof(epStarted));
 memset(bytes(0),0,DmaBytes);__asm__ volatile("dsb sy":::"memory");
 core.w(DWC3_DCTL,core.r(DWC3_DCTL)|DWC3_DCTL_CSFTRST);
 if(!wait(DWC3_DCTL,DWC3_DCTL_CSFTRST,0,250)){deviceRunning=false;return false;}
 core.w(DWC3_GUSB2PHYCFG(0),core.r(DWC3_GUSB2PHYCFG(0))&~(DWC3_GUSB2PHYCFG_SUSPHY|DWC3_GUSB2PHYCFG_ENBLSLPM));
 core.w(DWC3_GUSB3PIPECTL(0),core.r(DWC3_GUSB3PIPECTL(0))&~(1u<<17));
 core.w(DWC3_DCFG,(core.r(DWC3_DCFG)&~0x3ffu)|0); // high-speed; address 0
 core.w(DWC3_GEVNTADRLO(0),uint32_t(physical));core.w(DWC3_GEVNTADRHI(0),uint32_t(physical>>32));
 core.w(DWC3_GEVNTSIZ(0),4096u|(1u<<31)); // polling backend owns no GIC IRQ
 core.w(DWC3_GEVNTCOUNT(0),0);eventOffset=0;
 resetEndpoints();if(failed){deviceRunning=false;return false;}
 core.w(DWC3_DEVTEN,0xf);
 core.w(DWC3_GCTL,core.r(DWC3_GCTL)|DWC3_GCTL_DSBLCLKGTNG);
 const bool firmwarePort=initialSession && firmwareDataPort();
 if(initialSession && !firmwarePort)sessionDeadline=phyNow()+2000;
 applyPortOverride(initialSession);
 core.w(DWC3_DCTL,core.r(DWC3_DCTL)|DWC3_DCTL_RUN_STOP);
 deviceRunning=true;
 IOLog("Pong CDC: DWC3 running with SID0 DMA, firmware data port=%u, qscratch=%#x DSTS=%#x\n",
       unsigned(firmwarePort),qscratch.r(0x08),core.r(DWC3_DSTS));
 return true;
}

static bool initialize() {
 bool firmwarePhy=false;
 if(!PongLowDma::usbHandoff(&firmwarePhy) || !PongLowDma::usbAddress(physical)) {
  IOLog("PongUSB: independent UEFI USB DMA/controller handoff absent; no hardware takeover\n");return false;
 }
 if(!firmwarePhy && !prepareBoardPhy())return false;
 if(firmwarePhy && (!gcc.open(0x100000,0xa0000) || !(gcc.r(0x49004)&0x80000000) ||
    (gcc.r(0x49018)&0x80000001)!=1 || (gcc.r(0x49024)&0x80000001)!=1))return false;
 if(!core.open(0xa600000,0xe000)||!qscratch.open(0xa6f8800,0x400))return false;
 const auto id=core.r(DWC3_GSNPSID)&0xffff0000;
 if(id!=0x55330000 && id!=0x55340000 && id!=0x33310000)return false;
 if(DWC3_GCTL_PRTCAP(core.r(DWC3_GCTL))!=DWC3_GCTL_PRTCAP_DEVICE || !stopDevice())return false;
 selectUtmiClock();
 if(!dma.open(physical,DmaBytes,kIOMapWriteCombineCache) || !smmu.open(0x15000000,0x100000))return false;
 if(!pong_smmu_lease_lock())return false;
 auto plan=planUfsSmmu(0,physical,DmaBytes,[](unsigned offset){return smmu.r(offset);},78,120);
 const char *error=plan.error?plan.error:configureUfsSmmu(plan,0,[](unsigned offset){return smmu.r(offset);},
                                                       [](unsigned offset,uint32_t value){smmu.w(offset,value);});
 pong_smmu_lease_unlock();
 if(error){IOLog("PongUSB: SID0 lease failed: %s\n",error);return false;}
 return startDevice(true);
}

static bool prepareHostDma() {
 struct Range {pmap_paddr_t start,end;};
 Range ranges[256];
 unsigned count=0;
 uint64_t total=0;
 bool consoleMapped=false;
 auto append=[&](pmap_paddr_t start,pmap_paddr_t end) {
  if(end<=start || count==sizeof(ranges)/sizeof(ranges[0]))return false;
  if(start<physical+DmaBytes && physical<end) {
   if(start>physical || end<physical+DmaBytes)return false;
   consoleMapped=true;
  }
  ranges[count++]={start,end};
  total+=end-start;
  return true;
 };
 pmap_paddr_t cursor=gPhysBase, limit=gPhysBase+gPhysSize, start, end;
 if(!cursor || limit<=cursor)return false;
 while(cursor<limit && arm_vm_excluded_range(cursor,&start,&end) && start<limit) {
  if(end<=cursor || (start>cursor && !append(cursor,start)))return false;
  cursor=end;
 }
 if(cursor<limit && !append(cursor,limit))return false;
 for(unsigned index=0;arm_vm_outside_range(index,&start,&end);++index)
  if(!append(start,end))return false;
 if(!consoleMapped && !append(physical,physical+DmaBytes))return false;
 if(identity.make(ranges,count,total))return true;
 identity.releaseUnpublished();
 return false;
}

static bool setCoreRole(unsigned role) {
 constexpr uint32_t phyPolicy=DWC3_GUSB2PHYCFG_SUSPHY|DWC3_GUSB2PHYCFG_ENBLSLPM;
 const uint32_t previousPhy=core.r(DWC3_GUSB2PHYCFG(0));
 core.w(DWC3_GUSB2PHYCFG(0),previousPhy&~phyPolicy);
 core.w(DWC3_GUSB3PIPECTL(0),core.r(DWC3_GUSB3PIPECTL(0))&~(DWC3_GUSB3PIPECTL_SUSPENDENABLE|DWC3_GUSB3PIPECTL_UX_EXIT_PX));
 const uint32_t previous=core.r(DWC3_GCTL);
 const uint32_t signature=core.r(DWC3_GSNPSID)&DWC3_GSNPSID_MASK;
 const bool usb31=signature==DWC3_GSNPSID_DWC_USB31 || signature==DWC3_GSNPSID_DWC_USB31_3331;
 const uint32_t revision=usb31?core.r(DWC3_VER_NUMBER):0;
 if(DWC3_GCTL_PRTCAP(previous)!=role && (signature==DWC3_GSNPSID_DWC_USB3 ||
    (usb31 && revision && revision<DWC31_REVISION_190A))) {
  core.w(DWC3_GCTL,previous|DWC3_GCTL_CORESOFTRESET);
  core.w(DWC3_GUSB2PHYCFG(0),core.r(DWC3_GUSB2PHYCFG(0))|DWC3_GUSB2PHYCFG_PHYSOFTRST);
  IOSleep(50);
  core.w(DWC3_GUSB2PHYCFG(0),core.r(DWC3_GUSB2PHYCFG(0))&~DWC3_GUSB2PHYCFG_PHYSOFTRST);
  IOSleep(50);
  core.w(DWC3_GCTL,core.r(DWC3_GCTL)&~DWC3_GCTL_CORESOFTRESET);
 }
 if(role==DWC3_GCTL_PRTCAP_HOST) {
  const uint32_t q=pongHostQuirksMask();
  deviceUserControl=core.r(DWC3_GUCTL);
  deviceUserControl1=core.r(DWC3_GUCTL1);
  deviceUserControl3=core.r(DWC3_GUCTL3);
  deviceBusCfg0=core.r(DWC3_GSBUSCFG0);
  uint32_t hostControl=deviceUserControl;
  uint32_t hostControl1=deviceUserControl1;
  uint32_t hostControl3=deviceUserControl3;
  uint32_t hostGctl=core.r(DWC3_GCTL);
  if(q&(1u<<1))hostGctl|=DWC3_GCTL_DSBLCLKGTNG;
  if(q&(1u<<2)) {
   hostControl1|=DWC3_GUCTL1_HOST_L1_SUSPEND_THRESHOLD|DWC3_GUCTL1_PARKMODE_DISABLE_SS|DWC3_GUCTL1_PARKMODE_DISABLE_HS;
   if(usb31 && revision>=DWC31_REVISION_170A) {
    hostControl1=(hostControl1&~DWC3_GUCTL1_INTER_PACKET_GAP_MASK)|DWC3_GUCTL1_INTER_PACKET_GAP_1;
    hostControl3&=~DWC3_GUCTL3_USB20_RETRY_DISABLE;
   }
  }
  if(q&(1u<<3))hostControl|=DWC3_GUCTL_SPRSCTRLTRANSEN;
  if(q&(1u<<4))hostControl3|=DWC3_GUCTL3_USB20_RETRY_DISABLE;
  if(q&(1u<<6))core.w(DWC3_GFLADJ,(core.r(DWC3_GFLADJ)&~0x3fu)|0x20u|(1u<<7));
  if(q&(1u<<10)) {
   hostGctl|=DWC3_GCTL_U2RSTECN;
   hostControl1|=DWC3_GUCTL1_TX_IPGAP_LINECHECK_DIS|DWC3_GUCTL1_RESUME_OPMODE_HS_HOST;
  }
  if(q&(1u<<11))core.w(DWC3_GSBUSCFG0,deviceBusCfg0&0x0000ffffu);
  if(!(q&(1u<<13)))core.w(DWC3_LLUCTL,core.r(DWC3_LLUCTL)|DWC3_LLUCTL_FORCE_GEN1);
  else core.w(DWC3_LLUCTL,core.r(DWC3_LLUCTL)&~DWC3_LLUCTL_FORCE_GEN1);
  core.w(DWC3_GCTL,hostGctl);
  core.w(DWC3_GUCTL,hostControl);
  core.w(DWC3_GUCTL1,hostControl1);
  core.w(DWC3_GUCTL3,hostControl3);
  if(q&(1u<<12)) {
   core.w(DWC3_GUSB2PHYCFG(0),core.r(DWC3_GUSB2PHYCFG(0))|DWC3_GUSB2PHYCFG_PHYSOFTRST);
   IOSleep(10);
   core.w(DWC3_GUSB2PHYCFG(0),core.r(DWC3_GUSB2PHYCFG(0))&~DWC3_GUSB2PHYCFG_PHYSOFTRST);
  }
  const uint32_t hostPhy=core.r(DWC3_GUSB2PHYCFG(0))&~phyPolicy;
  core.w(DWC3_GUSB2PHYCFG(0),hostPhy);
  hostUserControlInstalled=true;
  IOLog("Pong USB host: Synopsys rev=%#x quirks=%#x PHY=%#x GUCTL=%#x GUCTL1=%#x GUCTL3=%#x GSBUSCFG0=%#x LLUCTL=%#x\n",
        revision,q,core.r(DWC3_GUSB2PHYCFG(0)),core.r(DWC3_GUCTL),core.r(DWC3_GUCTL1),core.r(DWC3_GUCTL3),core.r(DWC3_GSBUSCFG0),core.r(DWC3_LLUCTL));
 } else if(hostUserControlInstalled) {
  core.w(DWC3_GUCTL,deviceUserControl);
  core.w(DWC3_GUCTL1,deviceUserControl1);
  core.w(DWC3_GUCTL3,deviceUserControl3);
  core.w(DWC3_GSBUSCFG0,deviceBusCfg0);
  core.w(DWC3_LLUCTL,core.r(DWC3_LLUCTL)&~DWC3_LLUCTL_FORCE_GEN1);
  hostUserControlInstalled=false;
 }
 const uint32_t current=core.r(DWC3_GCTL);
 core.w(DWC3_GCTL,(current&~DWC3_GCTL_PRTCAPDIR(3)) |
                  DWC3_GCTL_PRTCAPDIR(role)|DWC3_GCTL_DSBLCLKGTNG);
 return DWC3_GCTL_PRTCAP(core.r(DWC3_GCTL))==role;
}

static bool stopHost() {
 if(!pong_usb_host_stop())return false;
 const unsigned capabilities=core.r(0)&0xff;
 if(capabilities<0x20 || (capabilities&3))return false;
 if(!wait(capabilities+4,1u<<11,0,250))return false;
 const auto command=core.r(capabilities);
 if(command&5u)core.w(capabilities,command&~5u);
 return wait(capabilities+4,1u,1u,250);
}

struct HostStatus {
 uint32_t command,status,ports[4],smmuFault,irqCount;
 unsigned long power;
 uint64_t tracedTable,tracedDequeue;
 unsigned tracedEvents;
 uint64_t sampledDescriptor;
 uint64_t resumeEndpoint;
 uint64_t resumeDequeue;
 uint64_t resumeStarted;
 unsigned resumeSlot;
 unsigned resumeAttempts;
 unsigned phyLossReports;
 uint32_t connectedUsb2,connectedUsb3;
 uint8_t repeaterDevice,repeaterLink;
 bool repeaterObserved;
};

static uint64_t hostRegister64(unsigned offset) {
 const uint64_t low=core.r(offset);
 return low | (uint64_t(core.r(offset+4))<<32);
}

static uint64_t hostDma64(uint64_t address) {
 return uint64_t(ml_phys_read_word_64(address)) |
        (uint64_t(ml_phys_read_word_64(address+4))<<32);
}

static void traceHostEvents(HostStatus &status,unsigned interrupter) {
 constexpr unsigned TrbBytes=16, MaxEvents=32;
 if(status.tracedEvents>=MaxEvents || (core.r(interrupter+8)&0xffffu)!=1)return;
 const uint64_t table=hostRegister64(interrupter+0x10)&~63ull;
 const uint64_t dequeue=hostRegister64(interrupter+0x18)&~15ull;
 if(!identity.mapsAddress(table) || !identity.mapsAddress(dequeue) ||
    (table==status.tracedTable && dequeue==status.tracedDequeue))return;
 const uint64_t base=hostDma64(table);
 const unsigned entries=ml_phys_read_word_64(table+8)&0xffffu;
 if(!entries || entries>4096 || (base&63u) || !identity.mapsAddress(base))return;
 const uint64_t end=base+entries*TrbBytes;
 if(dequeue<base || dequeue>=end)return;
 uint64_t cursor=table==status.tracedTable ? status.tracedDequeue : base;
 if(cursor<base || cursor>=end)return;
 while(cursor!=dequeue && status.tracedEvents<MaxEvents) {
  if(!identity.mapsAddress(cursor))break;
  const uint32_t result=ml_phys_read_word_64(cursor+8);
  const uint32_t control=ml_phys_read_word_64(cursor+12);
  const unsigned type=(control>>10)&63u;
  if(type<32)break;
  const uint64_t parameter=hostDma64(cursor);
  IOLog("Pong USB host event: index=%llu type=%u code=%u slot=%u endpoint=%u residue=%u parameter=%#llx flags=%#x\n",
        (cursor-base)/TrbBytes,type,result>>24,control>>24,(control>>16)&31u,result&0xffffffu,
        parameter,control&0x3ff);
  if((type==33 || (type==32 && (control>>16)==0x101 && !(control&4u))) &&
     !(parameter&15u) && identity.mapsAddress(parameter)) {
   const uint32_t trb=ml_phys_read_word_64(parameter+12);
   IOLog("Pong USB host source TRB: type=%u flags=%#x status=%#x dma_mapped=%u\n",
         (trb>>10)&63u,trb&0x3ff,ml_phys_read_word_64(parameter+8),
         unsigned(identity.mapsAddress(hostDma64(parameter))));
  }
  ++status.tracedEvents;
  cursor+=TrbBytes;
  if(cursor==end)cursor=base;
 }
 status.tracedTable=table;
 status.tracedDequeue=dequeue;
}

struct HostControlResume {
 unsigned portRegister;
 unsigned doorbell;
 uint64_t slotEntry;
 uint64_t endpoint;
 uint64_t dequeue;
 bool finish;
};

static IOReturn resumeHostControl(OSObject *,void *context,void *,void *,void *) {
 constexpr uint32_t ConnectedEnabled=3, PortReset=1u<<4, Power=1u<<9;
 constexpr uint32_t LinkMask=15u<<5, U3=3u<<5, Resume=15u<<5, LinkStrobe=1u<<16;
 constexpr uint32_t Preserve=(1u<<0)|(1u<<3)|Power|(15u<<10)|(3u<<14)|(7u<<25)|(1u<<30);
 constexpr uint32_t Check=ConnectedEnabled|PortReset|Power;
 constexpr uint32_t Ready=ConnectedEnabled|Power;
 const auto &request=*static_cast<const HostControlResume *>(context);
 uint32_t port=core.r(request.portRegister);
 const auto speed=(port>>10)&15u;
 if(pong_usb_host_power_state()!=3 || (port&Check)!=Ready || !speed || speed>3)
  return kIOReturnNotReady;
 const unsigned stride=(core.r(0x10)&4u)?64:32;
 const bool pending=request.slotEntry && identity.mapsAddress(request.slotEntry+7) &&
                    (hostDma64(request.slotEntry)&~63ull)+stride==request.endpoint &&
                    identity.mapsAddress(request.endpoint+15) &&
                    (ml_phys_read_word_64(request.endpoint)&7u)==1 &&
                    hostDma64(request.endpoint+8)==request.dequeue;
 if(!request.finish) {
  if(!pending || (port&LinkMask)!=U3)return kIOReturnNotReady;
  core.w(request.portRegister,(port&Preserve)|LinkStrobe|Resume);
  return (core.r(request.portRegister)&LinkMask)==Resume ? kIOReturnSuccess : kIOReturnNotReady;
 }
 if((port&LinkMask)==Resume)core.w(request.portRegister,(port&Preserve)|LinkStrobe);
 if((core.r(request.portRegister)&(Check|LinkMask))!=Ready)return kIOReturnNotReady;
 if(pending && (ml_phys_read_word_64(request.endpoint)&7u)==1 &&
    hostDma64(request.endpoint+8)==request.dequeue) {
  __asm__ volatile("dsb oshst" ::: "memory");
  core.w(request.doorbell,1);
 }
 return kIOReturnSuccess;
}

static bool hostControlTrb(uint64_t &address,unsigned &cycle,unsigned type) {
 for(unsigned link=0;link<4;++link) {
  if(!identity.mapsAddress(address+15))return false;
  const uint32_t flags=ml_phys_read_word_64(address+12);
  if((flags&1u)!=cycle)return false;
  const unsigned kind=(flags>>10)&63u;
  if(kind!=6)return kind==type;
  address=hostDma64(address)&~15ull;
  cycle^=(flags>>1)&1u;
 }
 return false;
}

static bool hostControlSetup(uint64_t dequeue,uint64_t &descriptor) {
 uint64_t setup=dequeue&~15ull;
 unsigned cycle=dequeue&1u;
 if(!hostControlTrb(setup,cycle,2))return false;
 const bool hasData=((ml_phys_read_word_64(setup+12)>>16)&3u)!=0;
 descriptor=hostDma64(setup);
 uint64_t next=setup+16;
 if(hasData) {
  if(!hostControlTrb(next,cycle,3) || !identity.mapsAddress(hostDma64(next)))return false;
  next+=16;
 }
 return hostControlTrb(next,cycle,4);
}

static void sampleHostControl(HostStatus &status,unsigned capabilities,uint64_t deviceContexts) {
 if((status.ports[0]&3u)!=3u) {
  status.sampledDescriptor=status.resumeEndpoint=status.resumeDequeue=status.resumeStarted=0;
  status.resumeAttempts=0;
  return;
 }
 const uint64_t table=deviceContexts&~63ull;
 const unsigned stride=(core.r(0x10)&4u)?64:32;
 const unsigned doorbells=core.r(0x14)&~3u;
 if(doorbells<capabilities || doorbells>=0x8000)return;
 const uint64_t now=phyNow();
 if(status.resumeStarted) {
  if(now-status.resumeStarted<20)return;
  HostControlResume request{capabilities+0x400,doorbells+4*status.resumeSlot,
     table?table+8*status.resumeSlot:0,status.resumeEndpoint,status.resumeDequeue,true};
  const auto result=pong_usb_host_run_action(resumeHostControl,&request);
  if(result==kIOReturnNotReady && now-status.resumeStarted<60)return;
  if(hostEventTraceEnabled)IOLog("Pong USB EP0 resume: slot=%u result=%#x PORTSC=%#x\n",
                                status.resumeSlot,result,core.r(request.portRegister));
  if(result==kIOReturnSuccess)status.resumeAttempts=2;
  status.resumeStarted=0;
  return;
 }
 const unsigned link=(status.ports[0]>>5)&15u;
 if((link!=3u && !hostEventTraceEnabled) || !table)return;
 const unsigned slots=core.r(capabilities+0x38)&255u;
 for(unsigned id=1;id<=slots && doorbells+4*id<0x8000;++id) {
  const uint64_t entry=table+8*id;
  if(!identity.mapsAddress(entry+7))break;
  const uint64_t slot=hostDma64(entry)&~63ull;
  const uint64_t endpoint=slot+stride;
  if(!slot || !identity.mapsAddress(slot) || !identity.mapsAddress(endpoint+15) ||
     ((ml_phys_read_word_64(slot+4)>>16)&0xffu)!=1 || (ml_phys_read_word_64(endpoint)&7u)!=1)continue;
  const uint64_t dequeue=hostDma64(endpoint+8);
  uint64_t descriptor;
  if(!hostControlSetup(dequeue,descriptor))continue;
  if(hostEventTraceEnabled && (descriptor&0xffffu)==0x0680u && status.sampledDescriptor!=descriptor) {
   IOLog("Pong USB EP0 GET_DESCRIPTOR: slot=%u PLS=%u type=%#x index=%u lang=%#x bytes=%u\n",
         id,link,unsigned((descriptor>>24)&255),unsigned((descriptor>>16)&255),
         unsigned((descriptor>>32)&0xffff),unsigned(descriptor>>48));
   status.sampledDescriptor=descriptor;
  }
  if(link!=3u)continue;
  const bool sameTransfer=status.resumeEndpoint==endpoint && status.resumeDequeue==dequeue;
  if(sameTransfer && status.resumeAttempts>=2)continue;
  HostControlResume request{capabilities+0x400,doorbells+4*id,entry,endpoint,dequeue,false};
  if(pong_usb_host_run_action(resumeHostControl,&request)!=kIOReturnSuccess)return;
  status.resumeEndpoint=endpoint;
  status.resumeDequeue=dequeue;
  status.resumeSlot=id;
  status.resumeAttempts=sameTransfer?status.resumeAttempts+1:1;
  status.resumeStarted=now;
  return;
 }
}

static void sampleHost(HostStatus &previous) {
 const unsigned capabilities=core.r(0)&0xff;
 if(capabilities<0x20 || (capabilities&3))return;
 const unsigned ports=core.r(4)>>24;
 const unsigned runtime=core.r(0x18)&~0x1fu;
 const bool hasInterrupter=runtime>=capabilities && runtime<0x8000-0x40;
 HostStatus status=previous;
 status.command=core.r(capabilities);
 if(hostEventTraceEnabled && hasInterrupter && (status.command&1u))traceHostEvents(status,runtime+0x20);
 status.status=core.r(capabilities+4);
 status.power=pong_usb_host_power_state();
 const unsigned context=(identity.pages+identity.bank)*4096;
 status.smmuFault=smmu.r(context+0x58);
 status.irqCount=pong_usb_host_irq_count();
 for(unsigned port=0;port<ports && port<4;++port)
  status.ports[port]=core.r(capabilities+0x400+port*0x10);
 if(status.ports[0]&1u)status.connectedUsb2=status.ports[0];
 if(status.ports[1]&1u)status.connectedUsb3=status.ports[1];
 if((status.command&1u) && ports)
  sampleHostControl(status,capabilities,hostRegister64(capabilities+0x30));
 if(status.command==previous.command && status.status==previous.status && status.power==previous.power &&
    status.smmuFault==previous.smmuFault && (status.irqCount!=0)==(previous.irqCount!=0) &&
    !memcmp(status.ports,previous.ports,sizeof(status.ports))) {
  previous=status;
  return;
 }
 uint32_t enables,disables;
 pong_usb_host_irq_mask_counts(enables,disables);
 IOLog("Pong USB host: PM=%lu USBCMD=%#x USBSTS=%#x irq=%u unmask/mask=%u/%u ports=%u PORTSC=%#x/%#x/%#x/%#x SID0_FSR=%#x\n",
       status.power,status.command,status.status,status.irqCount,enables,disables,ports,status.ports[0],status.ports[1],
       status.ports[2],status.ports[3],status.smmuFault);
 if(hasInterrupter) {
  const unsigned interrupter=runtime+0x20;
  const uint64_t commandRing=hostRegister64(capabilities+0x18),deviceContexts=hostRegister64(capabilities+0x30);
  const uint64_t eventTable=hostRegister64(interrupter+0x10),eventDequeue=hostRegister64(interrupter+0x18);
  IOLog("Pong USB host rings: CRCR=%#llx DCBAAP=%#llx ERSTBA=%#llx ERDP=%#llx IMAN=%#x ERSTSZ=%#x SID0 mapped=%u/%u/%u/%u\n",
        commandRing,deviceContexts,eventTable,eventDequeue,core.r(interrupter),core.r(interrupter+8),
        unsigned(identity.mapsAddress(commandRing&~63ull)),unsigned(identity.mapsAddress(deviceContexts&~63ull)),
        unsigned(identity.mapsAddress(eventTable&~63ull)),unsigned(identity.mapsAddress(eventDequeue&~15ull)));
  if(hostEventTraceEnabled && (status.ports[0]&3u)==3u && ports &&
     identity.mapsAddress((deviceContexts&~63ull)+8)) {
   const uint64_t slotContext=hostDma64((deviceContexts&~63ull)+8)&~63ull;
   const unsigned stride=(core.r(0x10)&4u)?64:32;
   const uint64_t endpoint=slotContext+stride;
   if(slotContext && identity.mapsAddress(slotContext) && identity.mapsAddress(endpoint+16)) {
    const uint64_t dequeue=hostDma64(endpoint+8);
    IOLog("Pong USB host EP0: slot=%#llx stride=%u state=%#x type_maxpkt=%#x dequeue=%#llx mapped=%u PORTPMSC=%#x\n",
          slotContext,stride,ml_phys_read_word_64(endpoint),ml_phys_read_word_64(endpoint+4),
          dequeue,unsigned(identity.mapsAddress(dequeue&~15ull)),core.r(capabilities+0x404));
   }
  }
 }
 if(status.smmuFault&0xc00001feu) {
  const uint64_t low=smmu.r(context+0x60),high=smmu.r(context+0x64);
  IOLog("Pong USB host SID0 fault: FAR=%#llx FSYNR0=%#x\n",low|(high<<32),smmu.r(context+0x68));
 }
 previous=status;
}

static bool returnToDevice(HostStatus &status) {
 const unsigned mode=DWC3_GCTL_PRTCAP(core.r(DWC3_GCTL));
 if(mode==DWC3_GCTL_PRTCAP_HOST) {
  sampleHost(status);
  if(!stopHost())return false;
 } else if(!pong_usb_host_stop())return false;
 if(mode!=DWC3_GCTL_PRTCAP_DEVICE && !setCoreRole(DWC3_GCTL_PRTCAP_DEVICE))return false;
 return stopDevice();
}

static void worker(void *,wait_result_t) {
 unsigned enabled=1;
 PE_parse_boot_argn("pong_usb_reboot",&enabled,sizeof(enabled));
 serialRebootEnabled=enabled==1;
 enabled=0;
 PE_parse_boot_argn("pong_usb_keyboard",&enabled,sizeof(enabled));
 serialKeyboardEnabled=enabled==1;
 enabled=0;
 PE_parse_boot_argn("pong_usb_host_trace",&enabled,sizeof(enabled));
 hostEventTraceEnabled=enabled==1;
 if(initialize()) {
  unsigned hostEnabled=0;
  PE_parse_boot_argn("pong_usb_host",&hostEnabled,sizeof(hostEnabled));
  const bool dualRole=hostEnabled==1 && pong_usb_ucsi_start();
  if(hostEnabled==1 && !dualRole)IOLog("Pong USB: UCSI transport unavailable\n");
  if(dualRole && pong_macos_battery_start)pong_macos_battery_start();
  if(sheng_audio_probe) {
   if(!dualRole)sheng_adsp_probe();
   sheng_audio_probe();
  }
  if(pong_slpi_probe)pong_slpi_probe();
  if(pong_video_probe)pong_video_probe();
  if(pong_cellular_macos_start)(void)pong_cellular_macos_start();
  bool hosting=false;
  unsigned hostAttempts=0;
  unsigned deviceStartFails=0;
  uint64_t cdcActiveUntil=0;
  bool hostDeferred=false;
  bool returningToDevice=false;
  bool reportHostSession=false;
  auto previousRole=PongUsbRole::Unknown;
  HostStatus hostStatus{};
  uint64_t nextHostSample=0,nextRepeaterSample=0,nextRoleRetry=0,nextHostRetry=0,nextDeviceRetry=0,hostStableSince=0;
  PongUsbPowerStatus hostPower{};
  for(;;) {
   const uint64_t now=phyNow();
   if(dualRole)pong_usb_ucsi_set_host_attached(deviceRunning && configured);
   PongUsbPowerStatus power;
   const auto role=dualRole?pong_usb_ucsi_poll(now,&power):PongUsbRole::Unknown;
   const bool newDevice=role==PongUsbRole::Device && previousRole!=role;
   previousRole=role;
   if(role!=PongUsbRole::Host) {
    hostAttempts=0;hostDeferred=false;
    hostStableSince=0;nextHostRetry=0;
   } else if(!hostStableSince || hostPower.source!=power.source || hostPower.operatingMode!=power.operatingMode) {
    hostStableSince=now;
    hostPower=power;
   }
   if(returningToDevice || (hosting && role!=PongUsbRole::Host)) {
    reportHostSession|=hosting;
    if(now<nextRoleRetry) {
     IOSleep(20);
     continue;
    }
    returningToDevice=!returnToDevice(hostStatus);
    if(returningToDevice) {
     IOLog("Pong USB host: leave host failed GCTL=%#x DSTS=%#x\n",
           core.r(DWC3_GCTL),core.r(DWC3_DSTS));
     nextRoleRetry=now+1000;
     IOSleep(20);
     continue;
    }
    hosting=false;
    if(role==PongUsbRole::Device) {
     if(startDevice(false)) {deviceStartFails=0;nextDeviceRetry=0;}
     else {
      const uint32_t delay=deviceStartFails<3?(250u<<deviceStartFails):2000u;
      ++deviceStartFails;nextDeviceRetry=now+delay;
      IOLog("Pong USB: restart device after host failed (retry=%u in %ums)\n",deviceStartFails,delay);
     }
    }
   } else if(dualRole && !hosting && role==PongUsbRole::Detached && deviceRunning) {
    sessionDeadline=0;
    if(!stopDevice()) {
     IOLog("Pong USB: detach stopDevice failed DCTL=%#x DSTS=%#x\n",
           core.r(DWC3_DCTL),core.r(DWC3_DSTS));
    } else {
     IOLog("Pong USB: device stopped on detach\n");
    }
   } else if(!hosting && role==PongUsbRole::Device && !deviceRunning && now>=nextDeviceRetry) {
    if(startDevice(false)) {deviceStartFails=0;nextDeviceRetry=0;}
    else {
     const uint32_t delay=deviceStartFails<3?(250u<<deviceStartFails):2000u;
     ++deviceStartFails;nextDeviceRetry=now+delay;
     if(deviceStartFails<=4||!(deviceStartFails&7u))
      IOLog("Pong USB: start device on attach failed (retry=%u in %ums)\n",deviceStartFails,delay);
    }
   } else if(!hosting && role==PongUsbRole::Host && hostAttempts<5 && now>=nextHostRetry &&
             !__atomic_load_n(&rebootPending,__ATOMIC_ACQUIRE)) {
    if(now-hostStableSince<120) {
     IOSleep(10);
     continue;
    }
    if(!pong_usb_host_root_awake()) {
     if(!hostDeferred)IOLog("Pong USB host: waiting for the root power domain to reach On\n");
     hostDeferred=true;
     IOSleep(20);
     continue;
    }
    ++hostAttempts;
    nextHostRetry=now+1000;
    if(!identity.installed && !prepareHostDma()) {
     IOLog("Pong USB host: XNU DMA range preparation failed\n");
    } else if(deviceRunning && !stopDevice()) {
     IOLog("Pong USB host: device DMA did not halt (DCTL=%#x DSTS=%#x)\n",
           core.r(DWC3_DCTL),core.r(DWC3_DSTS));
    } else if(!identity.installed && !identity.install(smmu)) {
     IOLog("Pong USB host: SID0 identity map activation failed\n");
    } else if(!hostPhyPowered()) {
     IOLog("Pong USB host: board power not ready\n");
    } else if(!reinitializeHostPhy()) {
     IOLog("Pong USB host: eUSB2 host PHY reinitialization failed\n");
    } else if(!resetRepeaterForRoleChange()) {
     IOLog("Pong USB host: repeater initialization failed\n");
    } else if(!setCoreRole(DWC3_GCTL_PRTCAP_HOST)) {
     IOLog("Pong USB host: DWC3 host role did not latch\n");
    } else {
     IOLog("Pong USB host: DWC3 host role latched GCTL=%#x USB2PHY=%#x, UCSI VBUS=%s mode=%u\n",
           core.r(DWC3_GCTL),core.r(DWC3_GUSB2PHYCFG(0)),power.source?"source":"sink",power.operatingMode);
     hostStatus={};
     reportHostSession=false;
     nextHostSample=0;
     nextRepeaterSample=now+2000;
     { const unsigned cap=core.r(0)&0xff;
       if(cap>=0x20 && !(cap&3)) (void)wait(cap+4,1u<<11,0,1000); }
     hosting=pong_usb_host_start(power.source);
     if(hosting) {hostAttempts=0;nextHostRetry=0;}
     else {
      IOLog("Pong USB host: controller start failed, rolling back to device\n");
      returningToDevice=!returnToDevice(hostStatus);
      if(returningToDevice) {
       IOLog("Pong USB host: rollback failed GCTL=%#x DSTS=%#x\n",
             core.r(DWC3_GCTL),core.r(DWC3_DSTS));
      }
     }
    }
   }
   if(hosting) {
    if(now>=nextHostSample) {
     const bool wasConnected=(hostStatus.ports[0]&1u)!=0;
     sampleHost(hostStatus);
     if(hostEventTraceEnabled && wasConnected && !(hostStatus.ports[0]&1u) && hostStatus.phyLossReports<8) {
      ++hostStatus.phyLossReports;
      IOLog("Pong USB host: USB2 link lost, UCSI VBUS=%s mode=%u PHYCFG=%#x\n",
            power.source?"source":"sink",power.operatingMode,core.r(DWC3_GUSB2PHYCFG(0)));
      hostPhyPowered();
     }
     pong_usb_host_poll_diagnostics();
     nextHostSample=now+((hostStatus.ports[0]&3u)==3u ? 5 : 50);
    }
    if(hostEventTraceEnabled && hostStatus.power==3 && now>=nextRepeaterSample) {
     uint8_t deviceStatus=0,linkStatus=0;
     if(readRepeaterStatus(deviceStatus,linkStatus)) {
      if(!hostStatus.repeaterObserved || hostStatus.repeaterDevice!=deviceStatus ||
         hostStatus.repeaterLink!=linkStatus) {
       IOLog("Pong USB host: NXP state=%#x link=%#x PORTSC=%#x/%#x VBUS=%s mode=%u\n",
             deviceStatus,linkStatus,hostStatus.ports[0],hostStatus.ports[1],
             power.source?"source":"sink",power.operatingMode);
      }
      hostStatus.repeaterDevice=deviceStatus;
      hostStatus.repeaterLink=linkStatus;
      hostStatus.repeaterObserved=true;
     }
     nextRepeaterSample=now+2000;
    }
    IOSleep(5);
    continue;
   }
   if(!deviceRunning) {
    IOSleep(10);
    continue;
   }
   if(failed && now>=nextDeviceRetry) {
    IOLog("PongUSB: CDC error, restarting device controller\n");
    stopDevice();
    if(startDevice(false)) {deviceStartFails=0;nextDeviceRetry=0;}
    else {
     const uint32_t delay=deviceStartFails<3?(250u<<deviceStartFails):2000u;
     ++deviceStartFails;nextDeviceRetry=now+delay;
     IOLog("PongUSB: CDC restart failed (retry=%u in %ums)\n",deviceStartFails,delay);
    }
    continue;
   }
   if(newDevice && !configured && !portOverride) {
    sessionDeadline=phyNow()+2000;
    applyPortOverride(true);
   }
   const bool cdcEvBusy=events();
   if(reportHostSession && configured && dtr) {
    IOLog("Pong USB host: last session connected PORTSC=%#x/%#x NXP valid=%u device=%#x link=%#x IRQs=%u\n",
          hostStatus.connectedUsb2,hostStatus.connectedUsb3,unsigned(hostStatus.repeaterObserved),
          hostStatus.repeaterDevice,hostStatus.repeaterLink,hostStatus.irqCount);
    reportHostSession=false;
   }
   if(sessionDeadline && phyNow()>=sessionDeadline) {
    sessionDeadline=0;
    applyPortOverride(false);
    IOLog("Pong CDC: initial session expired without bus reset, DSTS=%#x events=%#x\n",
          core.r(DWC3_DSTS),core.r(DWC3_GEVNTCOUNT(0)));
   }
   console();
   if(cdcEvBusy || txActive || snapActive || sessionDeadline)cdcActiveUntil=now+200;
   IOSleep((configured && now<cdcActiveUntil)?2:(configured?16:20));
  }
  if(DWC3_GCTL_PRTCAP(core.r(DWC3_GCTL))==DWC3_GCTL_PRTCAP_DEVICE)stopDevice();
  IOLog("Pong USB: role worker stopped, DMA retained\n");
 } else IOLog("Pong CDC: prerequisites unavailable, continuing boot\n");
 thread_terminate(current_thread());thread_block(THREAD_CONTINUE_NULL);
}
}
extern "C" bool pong_usb_host_dma_mapped(uint64_t address) {
 return PongUsbCdc::identity.mapsAddress(address);
}
extern "C" void pong_mac_usb_start(void) {
 unsigned enabled=0;
 if(!PE_parse_boot_argn("pong_usb",&enabled,sizeof(enabled)) || enabled!=1)return;
 static uint32_t started;
 if(__atomic_exchange_n(&started,1,__ATOMIC_ACQ_REL))return;
 thread_t thread=nullptr;
 if(kernel_thread_start(PongUsbCdc::worker,nullptr,&thread)==KERN_SUCCESS)thread_deallocate(thread);
}
