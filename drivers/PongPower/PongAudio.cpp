#include <mach/vm_param.h>
/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Pong SM8475 stereo playback. Qualcomm wire codecs and the shared-ring ABI
 * come from UniXNU-sheng; board clocks, SID, TFA9873 and MI2S route are Pong.
 * No tone, calibration, OTP/MTP programming, or unimplemented input endpoint.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOService.h>
#include <kern/thread.h>
#include <kern/clock.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <libkern/c++/OSData.h>
#include "PongLowDma.h"
#include <vm/memory_types.h>
#include "../PongAdreno/ArmSmmu4K/ArmSmmu4KProgram.h"
extern "C" {
boolean_t pmap_valid_page(ppnum_t);
void pmap_set_cache_attributes(ppnum_t, unsigned int);
unsigned int pmap_cache_attributes(ppnum_t);
#include "ShengAdsp.h"
#include "ShengGpr.h"
#include "ShengAudioReach.h"
#include "ShengAudioAbi.h"
#include "GeniI2c.h"
#include "QcomRpmh.h"
#include "PongPlatformResources.h"
void PongAudioServiceStaticInit(void);
bool pong_audio_service_classes_ready(void);
void sheng_audio_service_start(void);
#if !PONG_AUDIO_MACOS
bool pong_audio2_fill(int32_t *,unsigned);
#endif
volatile int32_t native_audio_stats[16];
extern volatile int32_t native_audio_service[8];
}
extern kmod_info_t g_kernel_kmod_info;
namespace {
#include "../NativeUfs/SmmuTakeover.h"
#include "PongAmpProfiles.h"
constexpr unsigned PeriodFrames=480,PeriodBytes=480*2*4,Slots=8,Lead=30*480,Port=0x2001;
constexpr unsigned BufferBytes=PongLowDma::AudioBytes;
static_assert(Slots*PeriodBytes<=BufferBytes,"audio periods must stay in their low DMA partition");
struct Window {
 IOMemoryMap *map=nullptr;volatile uint8_t *v=nullptr;size_t n=0;
 bool open(uint64_t pa,size_t len,IOOptionBits cache=kIOMapInhibitCache){auto d=IODeviceMemory::withRange(pa,len);map=d?d->map(kIOMapAnywhere|cache):nullptr;if(d)d->release();v=map?(volatile uint8_t *)map->getVirtualAddress():nullptr;n=v?len:0;return v;}
 unsigned r(unsigned o){unsigned x=*(volatile uint32_t *)(v+o);__asm__ volatile("dmb oshld":::"memory");return x;}
 void w(unsigned o,unsigned x){*(volatile uint32_t *)(v+o)=x;__asm__ volatile("dsb oshst":::"memory");}
};
Window gcc,pins,se,dma,smmu;GeniI2c bus;
IOBufferMemoryDescriptor *control,*outRing;
ShengAudioControl *ctl;int16_t *out;
uint64_t dmaPa,dspAddress,cbOffset;
bool dmaCached;
void cacheRange(const void *p,size_t len,int op) { // 0 clean, 1 clean+invalidate, 2 invalidate
 uint64_t ctr=0;__asm__ volatile("mrs %0, ctr_el0":"=r"(ctr));
 size_t line=4u<<((ctr>>16)&15);
 uintptr_t a=reinterpret_cast<uintptr_t>(p)&~(line-1),end=reinterpret_cast<uintptr_t>(p)+len;
 for(;a<end;a+=line){
  if(op==0)__asm__ volatile("dc cvac, %0"::"r"(a):"memory");
  else if(op==1)__asm__ volatile("dc civac, %0"::"r"(a):"memory");
  else __asm__ volatile("dc ivac, %0"::"r"(a):"memory");
 }
 __asm__ volatile("dsb sy":::"memory");
}
ShengAdspChannel *channel;IOLock *lock;
struct Packet{unsigned length;uint8_t data[512];} queue[32];unsigned head,count;
volatile unsigned up,wanted,serving;
unsigned requestEpoch=0,startedEpoch=0,requestedOutputRoute=0;
unsigned activeOutputRoute=0,appliedOutputRoute=0;
unsigned token=0x80000000,handle,writeToken,slotToken[Slots];bool running,bitClock;
uint64_t firstPcmAt,stopAskedAt;bool pcmAmpObserved;
constexpr unsigned KeepOutputMs=5000;
unsigned graphStarts;
uint64_t sequence,completed;
int64_t baseLead;
bool active[Slots];unsigned inflight;
uint64_t nowMs(){uint64_t n;absolutetime_to_nanoseconds(mach_absolute_time(),&n);return n/1000000;}
void fail(int step,int error){native_audio_stats[0]=-step;native_audio_stats[1]=error;IOLog("PongAudio: failed stage=%d error=%d; endpoint not usable\n",step,error);}
bool wait(Window &w,unsigned off,unsigned mask,unsigned value,unsigned ms){uint64_t end=nowMs()+ms;do{if((w.r(off)&mask)==value)return true;IOSleep(1);}while(nowMs()<end);return false;}
void state(void *,int value){
 IOLockLock(lock);
 __atomic_store_n(&up,value?1u:0u,__ATOMIC_RELEASE);
 if(!value){
  // A closed GLINK channel invalidates queued replies and OS readiness.
  // The DSP callback must not wait for APM or release possible live DMA.
  head=count=0;__atomic_store_n(&wanted,0,__ATOMIC_RELEASE);
  __atomic_store_n(&serving,0,__ATOMIC_RELEASE);
 }
 IOLockWakeup(lock,&count,false);IOLockUnlock(lock);
}
void receive(void *,const uint8_t *data,uint32_t n){IOLockLock(lock);if(n<=512&&count<32){auto &p=queue[(head+count)%32];p.length=n;memcpy(p.data,data,n);count++;}else native_audio_stats[11]=native_audio_stats[11]+1;IOLockWakeup(lock,&count,false);IOLockUnlock(lock);}
bool next(ArAnswer &answer,unsigned ms){uint64_t end=nowMs()+ms;for(;;){Packet p={};IOLockLock(lock);if(count){p=queue[head];head=(head+1)%32;count--;}else if(nowMs()<end){uint64_t dl;clock_interval_to_deadline(10,kMillisecondScale,&dl);IOLockSleepDeadline(lock,&count,dl,THREAD_UNINT);}IOLockUnlock(lock);if(p.length&&ar_parse(p.data,p.length,&answer)>0)return true;if(nowMs()>=end||!up)return false;}}
bool send(const uint8_t *b,unsigned n){return __atomic_load_n(&up,__ATOMIC_ACQUIRE)&&n&&sheng_adsp_send(channel,b,n)==0;}
void completedWrite(const ArAnswer &a);
void completedRead(const ArAnswer &answer);
#if !PONG_AUDIO_MACOS
void completedRead(const ArAnswer &a);
#endif
bool command(const uint8_t *b,unsigned n,unsigned opcode){
 if(n<GPR_HEADER_BYTES||!send(b,n)){native_audio_stats[1]=-35;return false;}
 unsigned expected=0;memcpy(&expected,b+16,sizeof expected);
 uint64_t end=nowMs()+2000;ArAnswer a={};
 while(nowMs()<end){
  if(!__atomic_load_n(&up,__ATOMIC_ACQUIRE)){native_audio_stats[1]=-6;return false;}
  if(!next(a,200))continue;
  // Buffer completions belong to the stream even while an APM command is
  // pending. Consuming and discarding them leaks the in-flight slots.
  if(a.opcode==AR_OP_WRITE_DONE){completedWrite(a);continue;}
  if(a.opcode==AR_OP_READ_DONE){completedRead(a);continue;}
  if(a.token!=expected)continue;
  if(a.src_port==AR_PRM_IID &&
     ((opcode==AR_OP_PRM_REQUEST && a.opcode==AR_OP_PRM_REQUEST_DONE) ||
      (opcode==AR_OP_PRM_RELEASE && a.opcode==AR_OP_PRM_RELEASE_DONE))) {
   native_audio_stats[1]=a.status;
   if(a.status)IOLog("PongAudio: PRM opcode=%x status=%u\n",opcode,a.status);
   return a.status==0;
  }
  if(a.opcode==AR_OP_MEM_MAP_DONE&&opcode==AR_OP_MEM_MAP){handle=a.handle;return handle!=0;}
  if(a.opcode==GPR_OP_BASIC_RESULT&&a.result_opcode==opcode){
   native_audio_stats[1]=a.status;
   if(a.status){IOLog("PongAudio: APM opcode=%x status=%u\n",opcode,a.status);return false;}
   // A successful map ACK is not its handle. Wait for MEM_MAP_DONE.
   if(opcode!=AR_OP_MEM_MAP)return true;
  }
 }
 native_audio_stats[1]=-60;
 IOLog("PongAudio: APM timeout opcode=%x token=%x\n",opcode,expected);return false;
}
bool framework(){uint8_t b[512];for(unsigned i=0;i<50&&up;i++){GprPacket p={};p.dst_domain=2;p.src_domain=3;p.src_port=Port;p.dst_port=1;p.token=++token;p.opcode=GPR_OP_APM_GET_SPF_STATE;if(send(b,gpr_encode(b,sizeof b,&p,nullptr,0))){ArAnswer a={};uint64_t end=nowMs()+1000;while(nowMs()<end){if(!next(a,100))continue;if(a.token==token&&a.opcode==GPR_OP_APM_SPF_STATE&&a.status==1)return true;}}IOSleep(100);}return false;}
bool transfer(unsigned address,const uint8_t *tx,unsigned n,uint16_t *value){bus.address=address;int r=value?geni_i2c_start_read_bytes(&bus,tx,n,2):geni_i2c_start_write_bytes(&bus,tx,n);if(r)return false;for(unsigned phase=0;phase<3;phase++){for(unsigned i=0;i<1000;i++){r=geni_i2c_poll(&bus);if(r==GeniDone){if(value)*value=(uint16_t(bus.rx&255)<<8)|uint16_t((bus.rx>>8)&255);return true;}if(r==GeniFailed)return false;IODelay(20);}if(geni_i2c_timeout(&bus)!=GeniPending)break;}return false;}
bool regRead(unsigned amp,unsigned reg,uint16_t &v){uint8_t b[]={uint8_t(reg)};return transfer(0x34+amp,b,1,&v);}
bool regWrite(unsigned amp,unsigned reg,unsigned v){uint8_t b[]={uint8_t(reg),uint8_t(v>>8),uint8_t(v)};return transfer(0x34+amp,b,3,nullptr);}
bool field(unsigned amp,unsigned id,unsigned value){uint16_t r;unsigned reg=id>>8,shift=(id>>4)&15,width=(id&15)+1;if(width+shift>16||!regRead(amp,reg,r))return false;unsigned mask=((1u<<width)-1)<<shift;if(reg>=0xf0)return (r&mask)==((value<<shift)&mask);return regWrite(amp,reg,(r&~mask)|((value<<shift)&mask));}
bool checkedField(unsigned amp,unsigned id,unsigned value) {
 if(!field(amp,id,value))return false;
 uint16_t seen=0;const unsigned shift=(id>>4)&15,width=(id&15)+1,mask=((1u<<width)-1)<<shift;
 if(!regRead(amp,id>>8,seen)||((seen&mask)>>shift)!=value) {
  IOLog("PongAudio: TFA%u field=%x requested=%x readback=%x\n",amp,id,value,seen);return false;
 }
 return true;
}
void pin(unsigned n,unsigned config,int high){
 const unsigned reg=n*0x1000,old=pins.r(reg);
 // Match Nothing's msm_pinmux_set_mux: preserve pad/ownership bits and
 // claim APPS control only when this pad advertises EGPIO presence.
 config=(old&~0x3ffu)|(config&0x3ffu);
 if(old&(1u<<11))config|=1u<<12;
 if(high>=0)pins.w(reg+4,high?2:0);
 pins.w(reg,config);
 if(high>=0)pins.w(reg+4,high?2:0);
}
bool setupBus(){if(!gcc.open(0x100000,0xa0000)||!pins.open(0xf100000,0xd0000))return false;gcc.w(0x62008,gcc.r(0x62008)|(15u<<18)|(1u<<27));const unsigned gates[]={0x3314cu,0x33140u,0x28004u,0x28008u,0x28610u};for(unsigned o:gates){uint64_t end=nowMs()+100;while((gcc.r(o)&(1u<<31))&&!(gcc.r(o)&2u)&&nowMs()<end)IOSleep(1);if((gcc.r(o)&(1u<<31))&&!(gcc.r(o)&2u))return false;}
 // Pong's i2c@a94000 pinctrl-0 is qupv3_se13_i2c_active: GPIO48/49,
 // qup13 mux1, pull-up / 2mA. GPIO52/53 mux2 selects QSPI, not this bus.
 const unsigned i2cPins[]={48,49};for(unsigned n:i2cPins)pin(n,3u|(1u<<2),-1);
 // Neither Pong TFA node supplies reset-polarity. Nothing's tfa98xx driver
 // therefore defaults to active HIGH: assert for 10ms, release LOW for 10ms.
 // Leaving these high holds both amps in reset, so their revision read NACKs.
 pin(1,1u|(1u<<9),1);pin(89,1u|(1u<<9),1);IOSleep(10);
 pin(1,1u|(1u<<9),0);pin(89,1u|(1u<<9),0);IOSleep(10);
 if(!se.open(0xa94000,0x4000))return false;unsigned proto=(se.r(GENI_FW_REVISION)>>8)&255;if(proto!=GENI_PROTO_I2C){IOLog("PongAudio: QUP1 SE5 firmware protocol=%u; I2C firmware required\n",proto);return false;}
 unsigned level=0xff;for(unsigned i=0;i<8;i++){unsigned cfg=gcc.r(0x28618+0x1c+4*i);if(((cfg>>8)&7)==0&&((cfg>>12)&3)==0&&(cfg&31)<=1){level=i;break;}}
 if(level==0xff)return false;
 se.w(0x28,se.r(0x28)|0x7f);se.w(0xe30,se.r(0xe30)|15);se.w(0x24,0x7f);se.w(0x20,1);se.w(0xe18,0);se.w(0x7c,level);se.w(GENI_CLK_CFG,0x21);se.w(GENI_SCL_COUNTERS,(5u<<20)|(11u<<10)|22);
 GeniIo io={[](void *,uint32_t o){return se.r(o);},[](void *,uint32_t o,uint32_t v){se.w(o,v);},nullptr};unsigned config=0;return geni_i2c_prepare(&bus,&io,0x34,&config)==0;
}
bool setupAmps(){for(unsigned a=0;a<2;a++){uint16_t rev;if(!regRead(a,3,rev)){IOLog("PongAudio: TFA%u I2C read failed reason=%u irq=%x\n",a,bus.error,bus.error_status);return false;}IOLog("PongAudio: TFA address=%x revision=%x\n",0x34+a,rev);if(rev!=0x0b73&&rev!=0x1a73)return false;
 if(!field(a,0x0000,1)||!field(a,0x0030,0))return false;
 // Match tfa9873_specific/tfa98xx_key2: key1 alone does not unlock the
 // protected volatile optimum settings. This changes key registers only;
 // no MTP copy/program command or calibration write is issued.
 if(!regWrite(a,0x0f,0x5a6b))return false;uint16_t key;
 if(!regRead(a,0xfb,key)||!regWrite(a,0xa0,key^0x5a)||!regWrite(a,0xa1,0x5a))return false;
 if(rev==0x0b73){
 const unsigned values[][2]={{2,0x0628},{0x61,0x0183},{0x63,0x005a},{0x6f,0x0082},{0x70,0xa3eb},{0x73,0x0187},{0x83,0x071c},{0x85,0x0380},{0xd5,0x004d}};for(auto &v:values)if(!regWrite(a,v[0],v[1]))return false;}
 const PongAmpField *v=a?kPongAmp1:kPongAmp0;unsigned n=a?sizeof(kPongAmp1)/sizeof(*v):sizeof(kPongAmp0)/sizeof(*v);for(unsigned i=0;i<n;i++)if(!field(a,v[i].field,v[i].value)){IOLog("PongAudio: TFA%u profile field=%x not applied\n",a,v[i].field);return false;}
 // Nothing's TFA9873-specific init disables FS synchronization. Apply
 // the 32-bit bus format while TDM is stopped, then enable its interface.
 if(!checkedField(a,0x0480,0)||!checkedField(a,0x2000,0)||!checkedField(a,0x20c3,2)||
    !checkedField(a,0x2144,31)||!checkedField(a,0x2224,31)||
    // TDMSPKS selects the slot, TDMSPKE actually connects it to sink 0.
    // The CNT lists the selection but inherits the latter from ALSA setup;
    // our native route must perform that setup too (TFA9873 B0 field map).
    !checkedField(a,0x2300,1)||!checkedField(a,0x2000,1)||
    !checkedField(a,0x0101,0)||!checkedField(a,0x0000,1)||!checkedField(a,0x0030,0)||
    !regWrite(a,0xa1,0))return false;
 }return true;}
bool amps(bool on){bool ok=true;for(unsigned a=0;a<2;a++)if(on && (!activeOutputRoute || a==0))ok=checkedField(a,0x5810,0)&&checkedField(a,0x0120,1)&&checkedField(a,0x0000,0)&&checkedField(a,0x0030,1)&&ok;else ok=checkedField(a,0x0030,0)&&checkedField(a,0x0000,1)&&ok;return ok;}
bool ampsStopped() {
 // TFA9873's manager needs the source clock to complete powerdown. Do not
 // remove MI2S first and leave its warm state machine stranded until wake.
 for(unsigned elapsed=0;elapsed<200;elapsed+=5) {
  bool stopped=true;
  for(unsigned a=0;a<2;++a) {
   uint16_t manager=0,status=0;
   if(!regRead(a,0x14,manager)||!regRead(a,0x11,status))return false;
   if(((manager>>3)&15)>=4 || (status&0x6000))stopped=false;
  }
  if(stopped)return true;
  IOSleep(5);
 }
 IOLog("PongAudio: amplifier powerdown incomplete; retain MI2S clock\n");return false;
}
bool selectFactoryOutputRoute(unsigned route) {
 if(route>1)return false;
 if(appliedOutputRoute==route)return true;
 if(!amps(false)||!ampsStopped())return false;
 for(unsigned amp=0;amp<2; ++amp) {
  if(!regWrite(amp,0x0f,0x5a6b))return false;
  uint16_t key=0;
  if(!regRead(amp,0xfb,key)||!regWrite(amp,0xa0,key^0x5a)||!regWrite(amp,0xa1,0x5a))return false;
  const PongAmpField *fields=route?(amp?kPongReceiverAmp1:kPongReceiverAmp0):(amp?kPongAmp1:kPongAmp0);
  const unsigned count=route?(amp?sizeof(kPongReceiverAmp1)/sizeof(*fields):sizeof(kPongReceiverAmp0)/sizeof(*fields)):
      (amp?sizeof(kPongAmp1)/sizeof(*fields):sizeof(kPongAmp0)/sizeof(*fields));
  for(unsigned i=0;i<count;i++) {
   // Factory volatile receiver/speaker gain, slot and protection fields.
   // Lifecycle and TDM enable stay with this worker; MTP/OTP writes are
   // already refused by field() for factory-only register ranges.
   const unsigned id=fields[i].field;
   if(id==0x0000 || id==0x0030 || id==0x2000 || id==0x0101)continue;
   if(!field(amp,id,fields[i].value)){(void)regWrite(amp,0xa1,0);return false;}
  }
  if(!regWrite(amp,0xa1,0))return false;
 }
 appliedOutputRoute=route;
 IOLog("PongAudio: factory output route=%s programmed; receiver uses real left TFA0x34, right amp stays off\n",route?"receiver":"speaker");
 return true;
}
bool restoreAmpRoute() {
 // Re-establish the volatile digital route at every real graph start,
 // while powered down. No reset, analog gain, protection or MTP writes.
 for(unsigned a=0;a<2;++a)
  if(!checkedField(a,0x0030,0)||!checkedField(a,0x0000,1)||
     !checkedField(a,0x0480,0)||!checkedField(a,0x2000,0)||
     !checkedField(a,0x20c3,2)||!checkedField(a,0x2144,31)||
     !checkedField(a,0x2224,31)||!checkedField(a,0x2300,1)||
     !checkedField(a,0x0101,0)||!checkedField(a,0x2000,1))return false;
 return true;
}
bool playbackClock(bool enable) {
 if(bitClock==enable)return true;
 // Qualcomm audio_prm.h CLOCK_ID_TER_MI2S_IBIT, not a GCC/DT index.
 // Pong's actual route is tertiary MI2S, 48k * two 32-bit slots. As in
 // Sheng/Pandora, PRM owns LPASS clock programming and uses its own port.
 uint8_t b[512];unsigned n=ar_prm_clock(b,sizeof b,AR_PRM_IID,++token,0x104,enable?3072000:0);
 if(!command(b,n,enable?AR_OP_PRM_REQUEST:AR_OP_PRM_RELEASE))return false;
 bitClock=enable;IOLog("PongAudio: tertiary MI2S PRM clock %s 3072000Hz\n",enable?"acquired":"released");return true;
}
void ampState() {
 // Read each real amp once per start, including clock/PLL/TDM/engage state;
 // a successful DSP WRITE_DONE alone does not prove the analog path works.
 for(unsigned a=0;a<2;a++) {
  uint16_t s0=0,s1=0,s3=0,s4=0;
  if(regRead(a,0x10,s0)&&regRead(a,0x11,s1)&&regRead(a,0x13,s3)&&regRead(a,0x14,s4))
   IOLog("PongAudio: TFA%u real status10=%x status11=%x status13=%x status14=%x\n",a,s0,s1,s3,s4);
  uint16_t ctrl=0,input=0,tdm=0,sink=0;
  if(regRead(a,0,ctrl)&&regRead(a,1,input)&&regRead(a,0x20,tdm)&&regRead(a,0x23,sink))
   IOLog("PongAudio: TFA%u control=%x input=%x TDM=%x sink=%x\n",a,ctrl,input,tdm,sink);
  uint16_t attenuation=0,gain=0,pwm=0;
  if(regRead(a,2,attenuation)&&regRead(a,0x52,gain)&&regRead(a,0x58,pwm))
   IOLog("PongAudio: TFA%u INPLEV=%u AMPGAIN=%u hard_mute=%u\n",a,(attenuation>>4)&1,(gain>>5)&255,(pwm>>1)&1);
 }
}
int audioSmmuRead32(void *,size_t off,uint32_t *out) {
 if(!out||(off&3)||off>smmu.n-4)return -1;
 *out=smmu.r(off);return 0;
}
int audioSmmuRead64(void *,size_t off,uint64_t *out) {
 if(!out||(off&7)||off>smmu.n-8)return -1;
 *out=*reinterpret_cast<volatile uint64_t *>(smmu.v+off);
 __asm__ volatile("dmb oshld":::"memory");return 0;
}
int audioSmmuWrite32(void *,size_t off,uint32_t value) {
 if((off&3)||off>smmu.n-4)return -1;
 smmu.w(off,value);return 0;
}
int audioSmmuWrite64(void *,size_t off,uint64_t value) {
 if((off&7)||off>smmu.n-8)return -1;
 *reinterpret_cast<volatile uint64_t *>(smmu.v+off)=value;
 __asm__ volatile("dsb sy":::"memory");return 0;
}
int audioSmmuBarrier(void *) {__asm__ volatile("dsb sy":::"memory");return 0;}
bool setupDma(){
 if(PongLowDma::address(PongLowDma::AudioOffset,BufferBytes,dmaPa)){
  if(!dma.open(dmaPa,BufferBytes,kIOMapWriteCombineCache)||!smmu.open(0x15000000,0x100000))return false;
  struct Lease{bool held;Lease():held(pong_smmu_lease_lock()){}~Lease(){if(held)pong_smmu_lease_unlock();}} leaseGuard;
  if(!leaseGuard.held)return false;
  auto plan=planUfsSmmu(0x1801,dmaPa,BufferBytes,[](unsigned o){return smmu.r(o);},78,120);
  const char *error=plan.error?plan.error:configureUfsSmmu(plan,0x1801,
   [](unsigned o){return smmu.r(o);},[](unsigned o,uint32_t v){smmu.w(o,v);});
  if(error){IOLog("PongAudio: SID1801 low DMA handoff failed: %s\n",error);return false;}
  cbOffset=(plan.pages+plan.bank)*4096;
  dspAddress=dmaPa|(1ull<<32);memset((void *)dma.v,0,BufferBytes);
  __asm__ volatile("dsb sy":::"memory");
  IOLog("PongAudio: low DMA=%llx SID1801 physical pass-through bank=%u\n",dmaPa,plan.bank);
  return true;
 }
#if PONG_AUDIO_MACOS
 // On macOS, DarwinBoot does not populate a <4GiB pong-audio-dma carveout and
 // XNU's free pool resides above 4GiB. Mirror PongWifi's SID1c01 native 4KiB
 // SMMU stage-1 mapping on SID1801 so the DSP uses a low32 IOVA (0x80000000).
 constexpr uint64_t AudioIova=0x80000000ULL;
 constexpr size_t TableBytes=32768;
 constexpr IOOptionBits opts=IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryPhysicallyContiguous);
 OSSharedPtr<IOBufferMemoryDescriptor> owned(
     IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,opts,BufferBytes,PAGE_SIZE),OSNoRetain);
 OSSharedPtr<IOBufferMemoryDescriptor> tables(
     IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,opts,TableBytes,PAGE_SIZE),OSNoRetain);
 if(!owned||!tables){IOLog("PongAudio: SMMU DMA/table alloc failed\n");return false;}
 IOByteCount dmaLen=0,tblLen=0;
 const uint64_t dmaPhys=owned->getPhysicalSegment(0,&dmaLen,kIOMemoryMapperNone);
 const uint64_t tablePa=tables->getPhysicalSegment(0,&tblLen,kIOMemoryMapperNone);
 if(!dmaPhys||(dmaPhys&4095)||dmaLen<BufferBytes||dmaPhys>=(1ull<<36)||BufferBytes>(1ull<<36)-dmaPhys||
    !tablePa||(tablePa&4095)||tblLen<TableBytes||tablePa>=(1ull<<36)||TableBytes>(1ull<<36)-tablePa){
  IOLog("PongAudio: SMMU DMA bad phys=%llx len=%llu tbl=%llx\n",dmaPhys,(unsigned long long)dmaLen,tablePa);return false;
 }
 for(uint64_t off=0;off<BufferBytes;off+=PAGE_SIZE)if(!pmap_valid_page(ppnum_t((dmaPhys+off)>>PAGE_SHIFT))){
  IOLog("PongAudio: SMMU DMA invalid page pa=%llx\n",dmaPhys+off);return false;
 }
 auto *va=static_cast<uint8_t *>(owned->getBytesNoCopy());
 auto *tv=static_cast<uint64_t *>(tables->getBytesNoCopy());
 if(!va||!tv)return false;
 memset(va,0,BufferBytes);memset(tv,0,TableBytes);
 cacheRange(va,BufferBytes,1);
 for(uint64_t off=0;off<BufferBytes;off+=PAGE_SIZE)
  pmap_set_cache_attributes(ppnum_t((dmaPhys+off)>>PAGE_SHIFT),VM_WIMG_WCOMB);
 for(uint64_t off=0;off<BufferBytes;off+=PAGE_SIZE)
  if((pmap_cache_attributes(ppnum_t((dmaPhys+off)>>PAGE_SHIFT))&VM_WIMG_MASK)!=VM_WIMG_WCOMB){
   IOLog("PongAudio: SMMU DMA WC attribute failed pa=%llx\n",dmaPhys+off);return false;
  }
 __asm__ volatile("dsb sy":::"memory");
 if(!smmu.open(0x15000000,0x100000))return false;
 struct Lease{bool held;Lease():held(pong_smmu_lease_lock()){}~Lease(){if(held)pong_smmu_lease_unlock();}} leaseGuard;
 if(!leaseGuard.held)return false;
 auto plan=planUfsSmmu(0x1801,AudioIova,BufferBytes,[](unsigned o){return smmu.r(o);},78,120);
 if(plan.error){IOLog("PongAudio: SID1801 plan failed: %s\n",plan.error);return false;}
 ArmSmmu4KConfig bc={32,36,tablePa,BufferBytes/4096};
 ArmSmmu4KRange range={AudioIova,dmaPhys,BufferBytes,3,0,2};
 ArmSmmu4KResult br={};
 const auto built=ArmSmmu4KBuild(&bc,&range,1,tv,TableBytes/4096,&br);
 if(built!=ArmSmmu4KSuccess){IOLog("PongAudio: SID1801 4K table build failed=%u\n",unsigned(built));return false;}
 ArmSmmu4KContextConfig cc={};cc.lower=&bc;cc.lower_tables=&br;cc.id0=smmu.r(0x20);cc.id2=smmu.r(0x28);
 cc.asid=0x1801;cc.coherent_walk=1;cc.polled_faults=1;cc.ignore_top_byte=1;cc.shared_asid=1;
 cacheRange(tv,br.table_pages*4096,0);
 ArmSmmu4KIo io={nullptr,smmu.n,audioSmmuRead32,audioSmmuRead64,audioSmmuWrite32,audioSmmuWrite64,audioSmmuBarrier,1};
 ArmSmmu4KProgramResult programmed={};
 const auto status=ArmSmmu4KProgramDisabledContext(&io,plan.bank,&cc,20000,&programmed);
 if(status!=ArmSmmu4KSuccess){
  IOLog("PongAudio: SID1801 SMMU program status=%u bank=%u phase=%u FSR=%x\n",
   unsigned(status),plan.bank,programmed.phase,programmed.fault_status);return false;
 }
 cbOffset=programmed.context_offset;
 smmu.w(0xc00+4*plan.slot,plan.bank);
 if(!plan.migrate&&!plan.reuse)smmu.w(0x800+4*plan.slot,0x80001801);
 if(smmu.r(0xc00+4*plan.slot)!=plan.bank||smmu.r(0x800+4*plan.slot)!=0x80001801){
  IOLog("PongAudio: SID1801 routing readback failed\n");return false;
 }
 dma.v=va;dmaPa=AudioIova;dspAddress=dmaPa|(1ull<<32);dmaCached=false;
 owned.detach();tables.detach();
 IOLog("PongAudio: SID1801 stage-1 4K iova=%llx pa=%llx bytes=%u bank=%u slot=%u pages=%lu\n",
  dmaPa,dmaPhys,BufferBytes,plan.bank,plan.slot,(unsigned long)br.table_pages);
 return true;
#else
 IOLog("PongAudio: no UEFI-owned low DMA lease\n");return false;
#endif
}
bool shared(){IOOptionBits flags=IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryKernelUserShared);control=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,flags,PAGE_SIZE,PAGE_SIZE);outRing=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,flags,SHENG_AUDIO_RING_FRAMES*4,PAGE_SIZE);if(!control||!outRing)return false;ctl=(ShengAudioControl *)control->getBytesNoCopy();out=(int16_t *)outRing->getBytesNoCopy();bzero(ctl,PAGE_SIZE);bzero(out,SHENG_AUDIO_RING_FRAMES*4);ctl->magic=SHENG_AUDIO_MAGIC;ctl->version=SHENG_AUDIO_VERSION;ctl->out_gain_q16=65536;ctl->rate=48000;ctl->out_channels=2;ctl->in_channels=0;ctl->period_frames=480;ctl->ring_frames=SHENG_AUDIO_RING_FRAMES;ctl->lead_frames=Lead;ctl->in_lead_frames=4*480;ctl->zero_period_frames=SHENG_AUDIO_RING_FRAMES;ctl->volume_gain_q24=1u<<24;ctl->out_anchor_host=mach_absolute_time();mach_timebase_info_data_t tb;clock_timebase_info(&tb);ctl->ticks_per_frame_q32=((1000000000ull<<32)/48000)*tb.denom/tb.numer;return true;}
bool graph(unsigned opcode){uint8_t b[512];unsigned ids[]={opcode==AR_OP_GRAPH_STOP?AR_SG_PLAY:AR_SG_SPEAKER,opcode==AR_OP_GRAPH_STOP?AR_SG_SPEAKER:AR_SG_PLAY};bool ok=true;for(unsigned id:ids){unsigned n=ar_graph_command(b,sizeof b,Port,++token,opcode,id);ok=command(b,n,opcode)&&ok;}return ok;}
bool configurePlayback() {
 // APM STOP retains the graph objects, not a prepared media-format state.
 // Restore both the converter and shared-memory endpoint before each real
 // PREPARE, as AudioReach's PCM prepare path does. The existing mapped DMA
 // handle remains owned until graph teardown; no live memory is remapped.
 uint8_t b[512];ArFormat f={48000,32,2};
 // The LPASS serial endpoint also loses its prepared state when its PRM
 // clock is released. Restore Pong's real MI2S SD1 configuration too.
 unsigned n=ar_config_speaker_device(b,sizeof b,Port,++token,&f);
 if(!command(b,n,AR_OP_SET_CFG))return false;
 n=ar_config_playback_stream(b,sizeof b,Port,++token,&f);
 if(!command(b,n,AR_OP_SET_CFG))return false;
 n=ar_config_playback_shmem(b,sizeof b,Port,++token,&f);
 return command(b,n,AR_OP_SET_CFG);
}
bool openGraphs(){
 uint8_t b[512];ArFormat hw={48000,32,2},f={48000,32,2};
 bool device=false,stream=false,mapped=false;unsigned n;
 n=ar_open_speaker_device(b,sizeof b,Port,++token);
 if(!command(b,n,AR_OP_GRAPH_OPEN))goto fail;
 device=true;
 n=ar_config_speaker_device(b,sizeof b,Port,++token,&hw);
 if(!command(b,n,AR_OP_SET_CFG))goto fail;
 n=ar_open_playback_stream(b,sizeof b,Port,++token);
 if(!command(b,n,AR_OP_GRAPH_OPEN))goto fail;
 stream=true;
 n=ar_config_playback_stream(b,sizeof b,Port,++token,&f);
 if(!command(b,n,AR_OP_SET_CFG))goto fail;
 n=ar_config_playback_shmem(b,sizeof b,Port,++token,&f);
 if(!command(b,n,AR_OP_SET_CFG))goto fail;
 n=ar_map(b,sizeof b,Port,++token,dspAddress,BufferBytes);
 mapped=command(b,n,AR_OP_MEM_MAP);
 if(mapped)return true;
fail:
 // A rejected endpoint configuration must release previously opened graphs.
 // Keep the original failure, including across the cleanup acknowledgements.
 int error=native_audio_stats[1];
 if(stream){n=ar_graph_command(b,sizeof b,Port,++token,AR_OP_GRAPH_CLOSE,AR_SG_PLAY);(void)command(b,n,AR_OP_GRAPH_CLOSE);}
 if(device){n=ar_graph_command(b,sizeof b,Port,++token,AR_OP_GRAPH_CLOSE,AR_SG_SPEAKER);(void)command(b,n,AR_OP_GRAPH_CLOSE);}
 native_audio_stats[1]=error;return false;
}
uint64_t framesNow(){
 const uint64_t now=mach_absolute_time(),anchor=ctl->out_anchor_host;
 if(now<=anchor)return 0;
 uint64_t ns=0;absolutetime_to_nanoseconds(now-anchor,&ns);
 return (ns/1000000000ull)*48000+(ns%1000000000ull)*48000/1000000000ull;
}
bool submit(unsigned slot){
 auto dst=(int32_t *)((uint8_t *)dma.v+slot*PeriodBytes);
 const uint64_t begin=sequence*PeriodFrames;
#if PONG_AUDIO_MACOS
 const auto requested=__atomic_load_n(&ctl->out_gain_q16,__ATOMIC_ACQUIRE);
 const bool muted=__atomic_load_n(&ctl->out_muted,__ATOMIC_ACQUIRE) ||
     (__atomic_load_n(&ctl->state,__ATOMIC_ACQUIRE)&ShengAudioOutputMuted);
 const int32_t gain=muted ? 0 :
     static_cast<int32_t>(requested>65536u ? 65536u : requested);
#else
 constexpr int32_t gain=65536;
 if(!pong_audio2_fill(dst,PeriodFrames))
#endif
 for(unsigned i=0;i<PeriodFrames;i++)for(unsigned c=0;c<2;c++){
  auto &sample=out[2*((begin+i)%SHENG_AUDIO_RING_FRAMES)+c];
  dst[2*i+c]=(int32_t)sample*gain;sample=0;
 }
 if(!firstPcmAt)for(unsigned i=0;i<PeriodFrames*2;i++)if(dst[i]){firstPcmAt=nowMs();break;}
 if(dmaCached)cacheRange(dst,PeriodBytes,0);else __asm__ volatile("dsb sy":::"memory");
 uint8_t b[512];const unsigned request=0x10000000u|(++writeToken&0x0fffffffu);
 unsigned n=ar_write(b,sizeof b,Port,request,dspAddress+slot*PeriodBytes,handle,PeriodBytes);
 if(!send(b,n))return false;
 slotToken[slot]=request;sequence++;active[slot]=true;inflight++;
 __atomic_store_n(&ctl->out_consumed,begin+PeriodFrames,__ATOMIC_RELEASE);
 ctl->periods_sent=ctl->periods_sent+1;return true;
}
void completedWrite(const ArAnswer &a){
 if(!__atomic_load_n(&up,__ATOMIC_ACQUIRE)||a.handle!=handle)return;
 const uint64_t addr=a.address&0xffffffffull;
 if(addr<dmaPa||addr>=dmaPa+Slots*PeriodBytes||(addr-dmaPa)%PeriodBytes)return;
 const unsigned slot=unsigned((addr-dmaPa)/PeriodBytes);
 if(!active[slot]||slotToken[slot]!=a.token)return;
 active[slot]=false;if(inflight)inflight--;
 if(a.status){fail(11,a.status);__atomic_store_n(&wanted,0,__ATOMIC_RELEASE);return;}
 completed++;ctl->out_frames=completed*PeriodFrames;ctl->periods_done=ctl->periods_done+1;
 if(completed==1)IOLog("PongAudio: first real DSP WRITE_DONE handle=%x token=%x\n",a.handle,a.token);
 if(!running)return;
 // Empty start buffers do not engage a DPSA amp. Observe after actual
 // application PCM, once per start; no synthetic tone or repeated bus poll.
 if(firstPcmAt&&!pcmAmpObserved&&nowMs()-firstPcmAt>=100) {
  pcmAmpObserved=true;IOLog("PongAudio: amp state after real nonzero PCM\n");ampState();
 }
 // AudioReach returns buffers after copying them into its own queue, not
 // necessarily after DAC playback. Keep its steady lead relative to the
 // same host timeline used by CoreAudio (UniXNU's playback sync policy).
 const int64_t now=int64_t(framesNow());
 const int64_t lead=int64_t(sequence*PeriodFrames)-now;
 if(completed==8)baseLead=lead;
 else if(completed>8 && (lead-baseLead>3*int64_t(PeriodFrames)||
                         baseLead-lead>3*int64_t(PeriodFrames))){
  const int64_t next=now+baseLead+PeriodFrames/2;
  sequence=next>0?uint64_t(next)/PeriodFrames:0;
 }
 if(!submit(slot)){fail(12,-5);__atomic_store_n(&wanted,0,__ATOMIC_RELEASE);}
}
void failedStart(int step,int error) {
 running=false;
 const bool ampStopped=amps(false)&&ampsStopped(),graphStopped=graph(AR_OP_GRAPH_STOP);
 if(ampStopped&&graphStopped)(void)playbackClock(false);
 __atomic_store_n(&wanted,0,__ATOMIC_RELEASE);
 if(ampStopped&&graphStopped) {
  // A rejected start is not loss of the physical device. The next explicit
  // CoreAudio start can retry, but no automatic retry loop or false playing.
  memset(active,0,sizeof active);inflight=0;
  __atomic_and_fetch(&ctl->state,~ShengAudioOutputRunning,__ATOMIC_RELEASE);
  __atomic_or_fetch(&ctl->state,ShengAudioOutputStartFailed,__ATOMIC_RELEASE);
 } else {
  // No proven graph retirement: do not reuse buffers or advertise readiness.
  ctl->state=0;__atomic_store_n(&serving,0,__ATOMIC_RELEASE);
 }
 fail(step,error); // Cleanup responses must not overwrite the original error.
}
void start(){
 activeOutputRoute=__atomic_load_n(&requestedOutputRoute,__ATOMIC_ACQUIRE);
 if(!playbackClock(true)||!selectFactoryOutputRoute(activeOutputRoute)||!restoreAmpRoute()||!configurePlayback()||!graph(AR_OP_GRAPH_PREPARE)||!graph(AR_OP_GRAPH_START)||!amps(true)){
  const int error=native_audio_stats[1];failedStart(8,error?error:-6);return;
 }
 IOSleep(10);
 bzero(out,SHENG_AUDIO_RING_FRAMES*4);
 // Do not label PCM playing now with a future anchor: that causes every
 // period to be consumed before HAL writes it. The shared timeline stays
 // stable from device discovery through repeated starts.
 sequence=(framesNow()+PeriodFrames-1)/PeriodFrames;
 completed=0;baseLead=0;inflight=0;firstPcmAt=0;pcmAmpObserved=false;memset(active,0,sizeof active);
 ctl->out_frames=0;running=true;
 for(unsigned i=0;i<4;i++)if(!submit(i)){running=false;break;}
 if(running){__atomic_or_fetch(&ctl->state,ShengAudioOutputRunning,__ATOMIC_RELEASE);
  // The endpoint receives samples only after the initial buffers have been
  // queued. Observe its PLL/AMPS/SWS then, not before its first DMA.
  IOSleep(20);ampState();
  IOLog("PongAudio: stereo PCM output started generation=%u media_format=restored\n",++graphStarts);
 }else{
  failedStart(9,-5);
 }
}
void completedRead(const ArAnswer &answer);
void stop(bool drain=true){
 // WRITE_DONE means accepted by DSP, not emitted by the DAC. Stopping the
 // graph and amp immediately discards short system sounds already queued.
 // Stop submitting first, retire real outstanding writes, then retain only
 // one bounded physical queue interval. Never synthesize more PCM here.
 const unsigned queued=inflight;
 running=false;
 // A new native StartIO must wait for its own graph start, rather than
 // observing the old run bit while this stream is being drained/stopped.
 __atomic_and_fetch(&ctl->state,~ShengAudioOutputRunning,__ATOMIC_RELEASE);
 if(drain&&firstPcmAt&&up) {
  const uint64_t deadline=nowMs()+100;
  while(inflight&&up&&nowMs()<deadline) {
   ArAnswer a={};
   if(next(a,5)) {
    if(a.opcode==AR_OP_WRITE_DONE)completedWrite(a);
    else if(a.opcode==AR_OP_READ_DONE)completedRead(a);
   }
  }
  const unsigned tail=queued<2?20:queued>8?80:queued*10;
  for(unsigned elapsed=0;elapsed<tail&&up;elapsed+=5)IOSleep(5);
 }
 // Match the real codec shutdown order: amp/manager transition while the
 // bus still runs, then APM graph stop, then release the serial bit clock.
 const bool ampOff=amps(false)&&ampsStopped();
 const bool graphOff=graph(AR_OP_GRAPH_STOP);
 if(ampOff&&graphOff)(void)playbackClock(false);
 else IOLog("PongAudio: stop retained clock amp_off=%u graph_off=%u\n",ampOff,graphOff);
 memset(active,0,sizeof active);inflight=0;
 __atomic_and_fetch(&ctl->state,~ShengAudioOutputRunning,__ATOMIC_RELEASE);
}
#include "PongWcd938.h"
#include "PongCapture.h"
void worker(void *,wait_result_t){uint64_t end=nowMs()+90000;while(!up&&nowMs()<end)IOSleep(100);bool fwOk=false;for(unsigned i=0;i<3&&up&&!fwOk;i++){if(i)IOSleep(1000);fwOk=framework();}if(!up||!fwOk){fail(1,-60);return;}IOLog("PongAudio: APM framework ready\n");if(!setupBus()){fail(2,-6);return;}bool ampOk=false;for(unsigned i=0;i<3&&!ampOk;i++){if(i){IOLog("PongAudio: TFA setup retry %u/3\n",i+1);IOSleep(500);}ampOk=setupAmps();}if(!ampOk){fail(3,-6);return;}
 // Tertiary MI2S pins: sck121, data0 122, ws123, data1 124, function1 / 8mA.
 for(unsigned n=121;n<=124;n++)pin(n,(1u<<2)|(3u<<6),-1);
 if(!setupDma()){fail(4,-12);return;}if(!shared()||!openGraphs()){amps(false);fail(5,native_audio_stats[1]);return;}
 // Acquire this board's actual codec prerequisites before publishing an
 // input. A failure leaves the working independent MI2S speaker intact.
 (void)pongWcd.open();
 (void)initializeCapture();
 IOLog("Pong WCD938 snapshot: stage=%u error=%u device=%u version=%x identity=%x capture_stage=%u capture_error=%u qualified=%u peak=%u\n",
  pongWcd.stage,pongWcd.error,pongWcd.device,pongWcd.version,pongWcd.identity,captureStage,captureError,captureQualified,capturePeak);
 __atomic_or_fetch(&ctl->state,ShengAudioOutputReady,__ATOMIC_RELEASE);if(!pong_audio_service_classes_ready()){fail(6,-2);return;}__atomic_store_n(&serving,1,__ATOMIC_RELEASE);sheng_audio_service_start();if(native_audio_service[0]!=1){__atomic_store_n(&serving,0,__ATOMIC_RELEASE);ctl->state=0;amps(false);fail(6,-3);return;}IOLog("PongAudio: TFA9873 stereo output service published\n");native_audio_stats[0]=7;
 for(;;){
  const bool smmuFault=(smmu.r(cbOffset+0x58)&0xc00001feu)!=0;
  if(!up&&!smmuFault){uint64_t grace=nowMs()+500;while(!up&&nowMs()<grace)IOSleep(25);}
  if(!up||smmuFault){
   if(smmuFault)IOLog("PongAudio: SID1801 SMMU fault FSR=%x FAR=%x%08x FSYNR0=%x\n",smmu.r(cbOffset+0x58),smmu.r(cbOffset+0x64),smmu.r(cbOffset+0x60),smmu.r(cbOffset+0x68));
   if(running)stop(false);
   if(captureQualified||capturing)captureFail(16,EIO);
   ctl->state=0;
   __atomic_store_n(&serving,0,__ATOMIC_RELEASE);
   fail(10,-5);
   return;
  }
  unsigned want=__atomic_load_n(&wanted,__ATOMIC_ACQUIRE);
  if(want){
   stopAskedAt=0;
   if(running && activeOutputRoute!=__atomic_load_n(&requestedOutputRoute,__ATOMIC_ACQUIRE))stop(false);
   if(!running)start();
  }
  else if(running){
   // Native StopIO has already stopped reading its HAL ring. Continue real
   // silent DMA for a bounded warm interval, so a lock/unlock or subsequent
   // short sound need not restart the amp manager. Long idle still powers
   // down normally and uses the fully configured restart above.
   if(!stopAskedAt)stopAskedAt=nowMs();
   else if(nowMs()-stopAskedAt>=KeepOutputMs){stopAskedAt=0;stop();}
  }
  // A StartIO arriving while the previous stop drains cannot consume its
  // stale Running bit. Acknowledge only after this worker has reconciled
  // the current request with the actual DSP/clock/amp transition.
  if(running && __atomic_load_n(&wanted,__ATOMIC_ACQUIRE))
   __atomic_store_n(&startedEpoch,__atomic_load_n(&requestEpoch,__ATOMIC_ACQUIRE),__ATOMIC_RELEASE);
  reconcileCapture();
  ArAnswer a={};
  if(next(a,100)) {
   if(a.opcode==AR_OP_WRITE_DONE)completedWrite(a);
   else if(a.opcode==AR_OP_READ_DONE)completedRead(a);
  }
 }
}
}
extern "C" IOBufferMemoryDescriptor *sheng_audio_memory(uint32_t type){
 if(!__atomic_load_n(&serving,__ATOMIC_ACQUIRE))return nullptr;
 auto *descriptor=type==ShengAudioMemoryControl?control:type==ShengAudioMemoryOutput?outRing:nullptr;
 if(type==ShengAudioMemoryInput && ctl && (__atomic_load_n(&ctl->state,__ATOMIC_ACQUIRE)&ShengAudioInputReady))
  descriptor=inRing;
 if(descriptor)descriptor->retain();
 return descriptor;
}
extern "C" void pong_audio_describe_codec(IOService *service) {
 if(!service)return;
 service->setProperty("PongOutputRoute",uint64_t(activeOutputRoute),32);
 service->setProperty("PongOutputRouteRequested",uint64_t(__atomic_load_n(&requestedOutputRoute,__ATOMIC_ACQUIRE)),32);
 service->setProperty("PongReceiverProfileReady",appliedOutputRoute==1?kOSBooleanTrue:kOSBooleanFalse);
 service->setProperty("PongCodecBringupStage",uint64_t(pongWcd.stage),32);
 service->setProperty("PongCodecBringupError",uint64_t(pongWcd.error),32);
 service->setProperty("PongCodecDeviceNumber",uint64_t(pongWcd.device),32);
 service->setProperty("PongCodecHardwareIdentity",pongWcd.hardwareId,64);
 service->setProperty("PongCodecMasterVersion",uint64_t(pongWcd.version),32);
 service->setProperty("PongCodecCaptureQualified",captureQualified?kOSBooleanTrue:kOSBooleanFalse);
 service->setProperty("PongCapturePrimaryNonzero",captureChannelNonzero[0],64);
 service->setProperty("PongCaptureReferenceNonzero",captureChannelNonzero[1],64);
 service->setProperty("PongCapturePrimaryPeak",uint64_t(captureChannelPeak[0]),32);
 service->setProperty("PongCaptureReferencePeak",uint64_t(captureChannelPeak[1]),32);
 service->setProperty("PongCaptureStage",uint64_t(captureStage),32);
 service->setProperty("PongCaptureError",uint64_t(captureError),32);
 service->setProperty("PongCaptureCompleted",captureReturned,64);
 service->setProperty("PongCaptureSamples",captureSamples,64);
 service->setProperty("PongCaptureNonzero",captureNonzero,64);
 service->setProperty("PongCapturePeak",uint64_t(capturePeak),32);
 service->setProperty("PongCaptureFirstFaultStage",uint64_t(captureFirstFaultStage),32);
 service->setProperty("PongCaptureFirstFaultError",uint64_t(captureFirstFaultError),32);
 service->setProperty("PongCaptureLastStatus",uint64_t(captureLastStatus),32);
 service->setProperty("PongCaptureLastBytes",uint64_t(captureLastBytes),32);
 service->setProperty("PongCaptureLastOffset",uint64_t(captureLastOffset),32);

 service->setProperty("PongMicStage",uint64_t(pongWcd.micStage),32);
 service->setProperty("PongMicData1PinBefore",uint64_t(pongWcd.micData1PinBefore),32);
 service->setProperty("PongMicData1PinAfter",uint64_t(pongWcd.micData1PinAfter),32);
 service->setProperty("PongMicBankBefore",uint64_t(pongWcd.micBankBefore),32);
 service->setProperty("PongMicBankAfter",uint64_t(pongWcd.micBankAfter),32);
 service->setProperty("PongMicFrameControl",uint64_t(pongWcd.micFrameControl),32);
 service->setProperty("PongMicRailStep",uint64_t(pongWcd.micRailStep),32);
 service->setProperty("PongMicRailAddress",uint64_t(pongWcd.micRailAddress),32);
 service->setProperty("PongMicCommandDbError",uint64_t(uint32_t(pongWcd.micCommandDbError)),32);
 service->setProperty("PongMicRegister",uint64_t(pongWcd.micRegister),32);
 service->setProperty("PongMicExpected",uint64_t(pongWcd.micExpected),32);
 service->setProperty("PongMicObserved",uint64_t(pongWcd.micObserved),32);
 service->setProperty("PongMicWriteRegister",uint64_t(pongWcd.micWriteRegister),32);
 service->setProperty("PongMicWriteValue",uint64_t(pongWcd.micWriteValue),32);
 service->setProperty("PongMicFifoStatus",uint64_t(pongWcd.micFifoStatus),32);
 service->setProperty("PongMicInterruptStatus",uint64_t(pongWcd.micInterruptStatus),32);
 service->setProperty("PongMicWriteFifoDepth",uint64_t(pongWcd.writeDepth),32);
 IOLog("Pong WCD938 snapshot: stage=%u error=%u device=%u version=%x identity=%x capture_stage=%u capture_error=%u qualified=%u\n",
  pongWcd.stage,pongWcd.error,pongWcd.device,pongWcd.version,pongWcd.identity,captureStage,captureError,captureQualified);
}
extern "C" int pong_audio_capture_request_for(unsigned client,bool start);
extern "C" int sheng_audio_request(uint32_t selector){
 if(!serving)return -6;
 if(selector==ShengAudioStartInput||selector==ShengAudioStopInput)
  return pong_audio_capture_request_for(1,selector==ShengAudioStartInput);
 if(selector>ShengAudioStopOutput)return -45;
 if(selector==ShengAudioStartOutput){__atomic_add_fetch(&requestEpoch,1,__ATOMIC_ACQ_REL);__atomic_and_fetch(&ctl->state,~ShengAudioOutputStartFailed,__ATOMIC_RELEASE);}
 __atomic_store_n(&wanted,selector==ShengAudioStartOutput?1u:0u,__ATOMIC_RELEASE);
 IOLockWakeup(lock,&count,false);return 0;
}
extern "C" int pong_audio_output_request(bool receiver) {
 __atomic_store_n(&requestedOutputRoute,receiver?1u:0u,__ATOMIC_RELEASE);
 return sheng_audio_request(ShengAudioStartOutput);
}
extern "C" bool pong_audio_start_ready(void){return __atomic_load_n(&serving,__ATOMIC_ACQUIRE) && __atomic_load_n(&wanted,__ATOMIC_ACQUIRE) && __atomic_load_n(&startedEpoch,__ATOMIC_ACQUIRE)==__atomic_load_n(&requestEpoch,__ATOMIC_ACQUIRE) && (__atomic_load_n(&ctl->state,__ATOMIC_ACQUIRE)&ShengAudioOutputRunning);}
extern "C" bool pong_audio_capture_ready(void){return __atomic_load_n(&serving,__ATOMIC_ACQUIRE)&&ctl&&
 (__atomic_load_n(&ctl->state,__ATOMIC_ACQUIRE)&ShengAudioInputReady);}
// Each path owns a refcounted request bit. A HAL close must not
// stop a native IOAudio2 recording (or vice versa). The worker alone
// reconciles graph transitions and owns the physical DMA completion queue.
extern "C" int pong_audio_capture_request_for(unsigned client,bool start){
 if(client!=1&&client!=2)return EINVAL;
 if(!lock||(start&&!pong_audio_capture_ready()))return ENODEV;
 IOLockLock(lock);unsigned &users=captureClientUsers[client-1];
 if(start) {
  if(users==~0u){IOLockUnlock(lock);return EBUSY;}
  if(!users++)__atomic_add_fetch(&captureEpoch,1u,__ATOMIC_ACQ_REL);
 }else if(users)--users;
 const unsigned wanted=(captureClientUsers[0]?1u:0u)|(captureClientUsers[1]?2u:0u);
 __atomic_store_n(&captureWanted,wanted,__ATOMIC_RELEASE);
 IOLockWakeup(lock,&count,false);IOLockUnlock(lock);return 0;
}
extern "C" int pong_audio_capture_request(bool start){return pong_audio_capture_request_for(1,start);}

extern "C" bool pong_audio_capture_started(void){return pong_audio_capture_ready()&&
 (__atomic_load_n(&ctl->state,__ATOMIC_ACQUIRE)&ShengAudioInputRunning)&&
 __atomic_load_n(&captureStartedEpoch,__ATOMIC_ACQUIRE)==__atomic_load_n(&captureEpoch,__ATOMIC_ACQUIRE);}
extern "C" void sheng_audio_probe(void){unsigned mode=0;PE_parse_boot_argn("pong_audio",&mode,sizeof mode);if(!mode||lock)return;lock=IOLockAlloc();if(!lock)return;const ShengAdspClient client={state,receive};channel=sheng_adsp_channel("adsp_apps",512,20,1,&client,nullptr);thread_t t=nullptr;if(!channel||kernel_thread_start(worker,nullptr,&t)!=KERN_SUCCESS){fail(1,-12);return;}thread_deallocate(t);}

