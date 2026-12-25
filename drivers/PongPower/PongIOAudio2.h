/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Native output-only IOAudio2 adapter. Architecture reference: data-a-live's
 * documented PandoraAudio contract; selectors, control dictionaries and
 * status mapping were checked against Pong's 22H374 CoreAudio. No Apple
 * IOAudio2Family is prelinked in this board profile. No capture endpoint.
 */
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSSymbol.h>
#include <kern/thread.h>
#include <kern/clock.h>
#include <IOKit/IOMessage.h>
extern "C" bool pong_audio_start_ready(void);
extern "C" int pong_audio_output_request(bool);
extern "C" bool pong_audio_capture_ready(void);
extern "C" int pong_audio_capture_request(bool);
extern "C" bool pong_audio_capture_started(void);

namespace {
// Native HAL input is signed packed S16. Convert explicitly to the Q31
// physical ring; do not rely on an inferred 24-in-32 client alignment.
constexpr unsigned Audio2Frames=16384,Audio2Rate=48000,Audio2FrameBytes=4;
// A modest digital loudness curve: +6dB at the lowest nonzero step,
// tapering to unchanged unity at full scale. Publish the matching dB map;
// retain true zero mute and the factory analog gain/protection settings.
constexpr unsigned Audio2Gain[]={0,8192,13777,18674,23170,27392,31405,35254,38968,42567,46067,49481,52817,56085,59291,62439,65536};
constexpr int64_t Audio2Db[]={-412316860416LL,-77574839190LL,-58181129392LL,-46836536411LL,-38787419595LL,-32544039547LL,-27442826613LL,-23129812533LL,-19393709797LL,-16098233632LL,-13150329750LL,-10483626314LL,-8049116816LL,-5809585173LL,-3736102736LL,-1805736768LL,0LL};
struct Audio2Status {volatile uint64_t frames,host,seed;volatile uint64_t clientInputEnd,clientOutputEnd;};
struct Audio2Transition {
 IOLock *lock;
 explicit Audio2Transition(IOLock *value):lock(value){IOLockLock(lock);}
 ~Audio2Transition(){IOLockUnlock(lock);}
};
void audio2num(OSDictionary *d,const char *key,uint64_t value,unsigned bits=32) {
 auto n=OSNumber::withNumber(value,bits);if(n){d->setObject(key,n);n->release();}
}
OSDictionary *audio2format(bool range,unsigned channels=2) {
 auto d=OSDictionary::withCapacity(11);if(!d)return nullptr;
 if(range){audio2num(d,"min sample rate",uint64_t(Audio2Rate)<<32,64);audio2num(d,"max sample rate",uint64_t(Audio2Rate)<<32,64);}
 else audio2num(d,"sample rate",uint64_t(Audio2Rate)<<32,64);
 audio2num(d,"format ID",'lpcm');audio2num(d,"format flags",12);
 audio2num(d,"bytes per packet",channels*2);audio2num(d,"frames per packet",1);
 audio2num(d,"bytes per frame",channels*2);audio2num(d,"channels per frame",channels);audio2num(d,"bits per channel",16);return d;
}
}

class IOAudio2Device : public IOService {
 OSDeclareDefaultStructors(IOAudio2Device)
public:
 IOBufferMemoryDescriptor *status=nullptr,*ring=nullptr;
 IOLock *gate=nullptr,*controlGate=nullptr,*ioGate=nullptr;
 bool running=false,clockRunning=false,starting=false,streamEnabled=true,draining=false;unsigned users=0;
 bool input=false,receiver=false,inputPositionValid=false;uint64_t inputPosition=0;
 uint64_t origin=0,seed=1,readAt=0,drainEnd=0,producerBeforeStart=0;
 bool readValid=false,pcmReported=false,awaitingProducer=false;
 unsigned gain=Audio2Gain[13],volume=13,muted=0;
 bool start(IOService *) override;
 void free() override;
 IOReturn setProperties(OSObject *) override;
 IOReturn newUserClient(task_t,void *,UInt32,OSDictionary *,IOUserClient **) override;
 IOReturn startOutput(bool retained=false);IOReturn resumeOutput();void stopOutput();void clockLoop();
 uint64_t framesAt(uint64_t) const;void publishClock(Audio2Status *,uint64_t);
 void controls();IOReturn control(unsigned,unsigned,uint64_t *);
 IOReturn setStreamActive(bool);
 bool fill(int32_t *,unsigned);
 IOReturn startCapture(bool);void stopCapture();void captured(const int16_t *,unsigned,uint64_t);void captureFault();
};
OSDefineMetaClassAndStructors(IOAudio2Device,IOService)
static IOAudio2Device *pongAudio2;
static IOAudio2Device *pongAudio2Input;
static IOAudio2Device *pongAudio2Receiver;
static IOLock *pongOutputSelectGate;

class IOAudio2DeviceUserClient : public IOUserClient {
 OSDeclareDefaultStructors(IOAudio2DeviceUserClient)
 IOAudio2Device *audio=nullptr;bool active=false;IOLock *requestGate=nullptr;unsigned clientId=0;
public:
 bool start(IOService *p) override {
  auto d=OSDynamicCast(IOAudio2Device,p);if(!d||!IOUserClient::start(p))return false;
  requestGate=IOLockAlloc();if(!requestGate)return false;
  static unsigned nextId=0;clientId=__atomic_add_fetch(&nextId,1,__ATOMIC_RELAXED);
  d->retain();audio=d;return true;
 }
 void stopClient() {
  if(!requestGate)return;
  Audio2Transition transition(requestGate);
  if(__atomic_exchange_n(&active,false,__ATOMIC_ACQ_REL)){audio->stopOutput();IOLog("PongAudio2: client=%u close/stop ownership released\n",clientId);}
 }
 void free() override {if(audio){stopClient();audio->release();audio=nullptr;}if(requestGate)IOLockFree(requestGate);IOUserClient::free();}
 IOReturn clientClose() override {stopClient();terminate();return kIOReturnSuccess;}
 IOReturn setProperties(OSObject *p) override {return audio?audio->setProperties(p):kIOReturnNotReady;}
 IOReturn clientMemoryForType(UInt32 type,IOOptionBits *options,IOMemoryDescriptor **memory) override {
  if(!audio||!options||!memory)return kIOReturnBadArgument;
  auto m=type==0?audio->status:(type==1||type==0x10000001||(audio->input&&type==0x20000001))?audio->ring:nullptr;
  if(!m)return kIOReturnUnsupported;
  // 22H374 HALS_IOA2Engine2::_FirstIOThreadStarted writes the
  // client position/host at status+0x18/+0x20. This is a shared
  // bidirectional ABI, not a read-only zero-timestamp page. The
  // dedicated allocation contains no kernel pointers or adjacent data.
  m->retain();*options=0;*memory=m;return kIOReturnSuccess;
 }
 // IOAudio2 uses IOService interest messages for registry changes. Built-in
 // output has no asynchronous block-control buffer or DoIO command queue.
 IOReturn registerNotificationPort(mach_port_t,UInt32 type,io_user_reference_t) override {
  return type==0?kIOReturnSuccess:kIOReturnUnsupported;
 }
 IOReturn externalMethod(uint32_t s,IOExternalMethodArguments *a,IOExternalMethodDispatch *,OSObject *,void *) override;
 IOExternalTrap *getTargetAndTrapForIndex(IOService **target,UInt32 index) override {
  static IOExternalTrap trap={nullptr,static_cast<IOTrap>(&IOAudio2DeviceUserClient::doIO)};
  if(index||!target)return nullptr;*target=this;return &trap;
 }
 IOReturn doIO(void *,void *,void *,void *,void *,void *) {
  // Native built-in-style output exchanges samples through its mapped ring,
  // with no asynchronous block-control command. Publish CPU stores before
  // the physical worker reads them; never claim a completed DSP buffer here.
  __asm__ volatile("dmb ish":::"memory");return __atomic_load_n(&active,__ATOMIC_ACQUIRE)?kIOReturnSuccess:kIOReturnNotReady;
 }
};
OSDefineMetaClassAndStructors(IOAudio2DeviceUserClient,IOUserClient)

void IOAudio2Device::controls() {
 if(input){auto list=OSArray::withCapacity(1);if(list){setProperty("controls",list);list->release();}return;}
 auto list=OSArray::withCapacity(2);if(!list)return;
 for(unsigned id=1;id<=2;id++) {
  auto d=OSDictionary::withCapacity(10);if(!d)continue;
  audio2num(d,"control ID",id);audio2num(d,"class",id==1?'vlme':'mute');
  audio2num(d,"base class",id==1?'levl':'togl');audio2num(d,"scope",'outp');
  audio2num(d,"element",0);audio2num(d,"value",id==1?volume:muted);
  d->setObject("read only",kOSBooleanFalse);
  if(id==1) {
   auto ranges=OSArray::withCapacity(16);
   if(ranges) {
    for(unsigned i=0;i<16;i++) {
     auto range=OSDictionary::withCapacity(4);if(!range)continue;
     audio2num(range,"start int value",i);audio2num(range,"start db value",uint64_t(Audio2Db[i]),64);
     audio2num(range,"integer steps",1);audio2num(range,"db per step",uint64_t(Audio2Db[i+1]-Audio2Db[i]),64);
     ranges->setObject(range);range->release();
    }
    d->setObject("range map",ranges);audio2num(d,"transfer function",0);ranges->release();
   }
  }
  list->setObject(d);d->release();
 }
 setProperty("controls",list);list->release();
}
bool IOAudio2Device::start(IOService *p) {
 if(!IOService::start(p))return false;
 gate=IOLockAlloc();controlGate=IOLockAlloc();ioGate=IOLockAlloc();
 const auto opts=IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryKernelUserShared);
 status=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,opts,PAGE_SIZE,PAGE_SIZE);
 ring=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,opts,Audio2Frames*(input?2:Audio2FrameBytes),PAGE_SIZE);
 auto stream=OSDictionary::withCapacity(6);auto current=audio2format(false,input?1:2);auto available=audio2format(true,input?1:2);
 auto formats=OSArray::withCapacity(1);auto outputs=OSArray::withCapacity(1);auto inputs=OSArray::withCapacity(1);
 bool ok=gate&&controlGate&&ioGate&&status&&ring&&stream&&current&&available&&formats&&outputs&&inputs;
 if(ok){
  bzero(status->getBytesNoCopy(),PAGE_SIZE);bzero(ring->getBytesNoCopy(),Audio2Frames*(input?2:Audio2FrameBytes));
  // The device and physical DSP use a continuous host timeline. A short
  // system sound stopping is not a clock discontinuity for the next sound.
  origin=mach_absolute_time();publishClock(static_cast<Audio2Status *>(status->getBytesNoCopy()),origin);
  audio2num(stream,"stream ID",1);audio2num(stream,"starting channel",1);audio2num(stream,"terminal type",input?'micr':receiver?'rspk':'spkr');
  formats->setObject(available);stream->setObject("current format",current);stream->setObject("available formats",formats);(input?inputs:outputs)->setObject(stream);
  setProperty("device UID",input?"Microphone":receiver?"Receiver":"Speaker");setProperty("device name",input?"Microphone":receiver?"Receiver":"Speaker");setProperty("device manufacturer","Nothing");
  // The endpoint is physically built into Pong, not a Thunderbolt device.
  // 22H374's transducer lookup needs the native Speaker UID. Keep output
  // only: publishing an unimplemented Hawking microphone is not a route fix.
  setProperty("transport type",uint64_t('bltn'),32);setProperty("sample rate",uint64_t(Audio2Rate)<<32,64);
  setProperty("io buffer frame size",uint64_t(Audio2Frames),32);setProperty("clock domain",uint64_t('pong'),32);
  setProperty("output latency",uint64_t(480),32);setProperty("output safety offset",uint64_t(960),32);
  setProperty("input latency",uint64_t(input?480:0),32);setProperty("input safety offset",uint64_t(input?960:0),32);
  setProperty("output streams",outputs);setProperty("input streams",inputs);
  setProperty("NativeSandboxGrantProcess","audiomxd,mediaserverd");controls();
 }
 OSSafeReleaseNULL(stream);OSSafeReleaseNULL(current);OSSafeReleaseNULL(available);
 OSSafeReleaseNULL(formats);OSSafeReleaseNULL(outputs);OSSafeReleaseNULL(inputs);return ok;
}
void IOAudio2Device::free() {
 OSSafeReleaseNULL(status);OSSafeReleaseNULL(ring);if(gate)IOLockFree(gate);if(controlGate)IOLockFree(controlGate);if(ioGate)IOLockFree(ioGate);IOService::free();
}
IOReturn IOAudio2Device::setProperties(OSObject *p) {
 // CoreAudio takes hog mode before activating the device. Do not allow a
 // user client to replace format, mappings, streams or arbitrary properties.
 auto d=OSDynamicCast(OSDictionary,p);if(!d)return kIOReturnBadArgument;
 auto owner=OSDynamicCast(OSNumber,d->getObject("exclusive access owner"));
 if(!owner||d->getCount()!=1)return kIOReturnUnsupported;
 setProperty("exclusive access owner",owner);return kIOReturnSuccess;
}
IOReturn IOAudio2Device::newUserClient(task_t t,void *s,UInt32 type,OSDictionary *props,IOUserClient **out) {
 if(type||!out)return kIOReturnBadArgument;
 *out=nullptr;
 const IOReturn clock=nativeHostClock(t);
 if(clock!=kIOReturnSuccess){IOLog("PongAudio2: selected native host clock unavailable=%x; no false clock publication\n",clock);return clock;}
 auto c=OSTypeAlloc(IOAudio2DeviceUserClient);if(!c)return kIOReturnNoMemory;
 if(!c->initWithTask(t,s,type,props)||!c->attach(this)||!c->start(this)){c->detach(this);c->release();return kIOReturnError;}
 *out=c;IOLog("PongAudio2: native CoreAudio client opened\n");return kIOReturnSuccess;
}
static void audio2clock(void *p,wait_result_t) {
 static_cast<IOAudio2Device *>(p)->clockLoop();thread_terminate(current_thread());thread_block(THREAD_CONTINUE_NULL);
}
IOReturn IOAudio2Device::startOutput(bool retained) {
 if(input)return startCapture(retained);
 // Serialize start/stop requests without blocking PCM or volume controls.
 // A rapid stop/start (lock/wake or ringtone preview) must wait for the old
 // clock to retire, rather than leave CoreAudio with a transient Busy error.
 Audio2Transition outputSelection(pongOutputSelectGate);
 Audio2Transition transition(ioGate);
 IOAudio2Device *other=receiver?pongAudio2:pongAudio2Receiver;
 if(other && (other->running || other->starting))return kIOReturnBusy;
 IOLockLock(gate);
 if(running){
  // A fresh HAL client can join the engine retained by another client
  // after display sleep. It must activate the shared output stream too.
  if(!streamEnabled){streamEnabled=true;readValid=false;pcmReported=false;}
  if(!retained)users++;IOLockUnlock(gate);return kIOReturnSuccess;
 }
 uint64_t until=0;clock_interval_to_deadline(100,kMillisecondScale,&until);
 while(clockRunning) {
  if(IOLockSleepDeadline(gate,&clockRunning,until,THREAD_UNINT)!=THREAD_AWAKENED && clockRunning) {
   IOLockUnlock(gate);return kIOReturnTimeout;
  }
 }
 if(starting){IOLockUnlock(gate);return kIOReturnBusy;}
 // Snapshot producer ownership before the potentially slow DSP start.
 // A short native preview may commit while the hardware transition runs;
 // taking this baseline afterward discards that sound as an old epoch.
 auto st=static_cast<Audio2Status *>(status->getBytesNoCopy());
 const uint64_t producerAtRequest=__atomic_load_n(&st->clientOutputEnd,__ATOMIC_ACQUIRE);
 starting=true;IOLockUnlock(gate);
 // Starting the physical DSP graph may take seconds. Neither PCM fill nor
 // a system volume/mute request may wait behind that hardware transition.
 if(pong_audio_output_request(receiver)){IOLockLock(gate);starting=false;IOLockUnlock(gate);return kIOReturnNotReady;}
 auto shared=sheng_audio_memory(0);auto c=shared?static_cast<ShengAudioControl *>(shared->getBytesNoCopy()):nullptr;
 // The hardware worker owns APM and amp transitions. Start the native clock
 // only after that real transition, not immediately on a queued request.
 for(unsigned i=0;c&&i<500&&!pong_audio_start_ready()&&!(c->state&ShengAudioOutputStartFailed)&&(c->state&ShengAudioOutputReady);i++)IOSleep(10);
 bool ready=c&&pong_audio_start_ready();OSSafeReleaseNULL(shared);
 if(!ready){sheng_audio_request(1);IOLockLock(gate);starting=false;IOLockUnlock(gate);return kIOReturnNotReady;}
 IOLockLock(gate);starting=false;
 // The ring was zeroed before first publication. Once mapped by HAL it is
 // producer-owned: clearing it here destroys samples already committed
 // during this genuine DSP start, especially brief ringtone previews.
 const uint64_t now=mach_absolute_time();
 publishClock(st,now);readAt=framesAt(now);readValid=true;pcmReported=false;streamEnabled=true;
 // The producer owns +0x18/+0x20. Clearing those positions, and resetting
 // the device clock to zero after a lock sound, races the HAL's retained
 // stream epoch. Wait for a genuinely new commit instead of replaying its
 // previous tail or overwriting its position fields.
 producerBeforeStart=producerAtRequest;awaitingProducer=true;
 running=clockRunning=true;users=1;retain();thread_t t=nullptr;
 auto r=kernel_thread_start(audio2clock,this,&t);
 if(r!=KERN_SUCCESS){running=clockRunning=false;users=0;release();sheng_audio_request(1);}
 else thread_deallocate(t);
 IOLockUnlock(gate);IOLog("PongAudio2: native output start result=%x clock_seed=%llu sample_epoch=%llu previous_producer=%llu\n",r,seed,readAt,producerBeforeStart);return r==KERN_SUCCESS?kIOReturnSuccess:kIOReturnNoResources;
}
void IOAudio2Device::stopOutput() {
 if(input){stopCapture();return;}
 Audio2Transition outputSelection(pongOutputSelectGate);
 Audio2Transition transition(ioGate);
 IOLockLock(gate);
 if(!users || --users){const unsigned remaining=users;IOLockUnlock(gate);IOLog("PongAudio2: native StopIO remaining_users=%u\n",remaining);return;}
 auto st=static_cast<Audio2Status *>(status->getBytesNoCopy());
 drainEnd=__atomic_load_n(&st->clientOutputEnd,__ATOMIC_ACQUIRE);
 draining=running && readValid && drainEnd>readAt;
 const uint64_t pending=draining?(drainEnd-readAt<Audio2Frames?drainEnd-readAt:Audio2Frames):0;
 IOLockUnlock(gate);
 // A short lock sound can stop while its last HAL period is still ahead of
 // the physical reader. The old code stopped that reader immediately; the
 // later DSP drain could only drain silence. Hold ownership of the mapped
 // ring and consume only the frozen committed tail before StopIO returns.
 // No PCM gate is held while the real DSP worker progresses; a new start is
 // ordered by ioGate. At most one 341ms ring plus a bounded scheduling margin.
 if(pending){
  uint64_t deadline=0;clock_interval_to_deadline(400,kMillisecondScale,&deadline);
  while(mach_absolute_time()<deadline){
   IOLockLock(gate);const bool done=!running || readAt>=drainEnd;IOLockUnlock(gate);
   if(done)break;IOSleep(5);
  }
 }
 IOLockLock(gate);const uint64_t left=draining && drainEnd>readAt?drainEnd-readAt:0;
 draining=false;running=false;awaitingProducer=false;sheng_audio_request(1);IOLockUnlock(gate);
 IOLog("PongAudio2: native StopIO remaining_users=0 committed_tail=%llu unconsumed=%llu\n",pending,left);
}
IOReturn IOAudio2Device::resumeOutput() {
 // Lock-sound StopIO and a retained client's wake StartIO must use the same
 // transition lock. Checking running outside it can report success just
 // before another client stops the last physical engine. A retained client
 // reactivates its stream without adding another ownership reference.
 return startOutput(true);
}
uint64_t IOAudio2Device::framesAt(uint64_t tick) const {
 uint64_t ns=0;absolutetime_to_nanoseconds(tick>=origin?tick-origin:0,&ns);
 return ns/1000000000*Audio2Rate+(ns%1000000000)*Audio2Rate/1000000000;
}
void IOAudio2Device::publishClock(Audio2Status *st,uint64_t tick) {
 const uint64_t frames=framesAt(tick)/Audio2Frames*Audio2Frames;uint64_t ticks=0;
 nanoseconds_to_absolutetime(frames*62500/3,&ticks);
 st->frames=frames;st->host=origin+ticks;__atomic_store_n(&st->seed,seed,__ATOMIC_RELEASE);
}
void IOAudio2Device::clockLoop() {
 for(;;){IOSleep(10);IOLockLock(gate);if(!running){clockRunning=false;IOLockWakeup(gate,&clockRunning,false);IOLockUnlock(gate);break;}
  publishClock(static_cast<Audio2Status *>(status->getBytesNoCopy()),mach_absolute_time());IOLockUnlock(gate);
 }release();
}
IOReturn IOAudio2Device::control(unsigned id,unsigned value,uint64_t *result) {
 if(input)return kIOReturnUnsupported;
 if((id==1&&value>16)||(id==2&&value>1)||(id!=1&&id!=2))return kIOReturnBadArgument;
 // Registry publication has its own serialization. Do not hold the PCM
 // gate across allocations, IOKit property updates or client notifications.
 IOLockLock(controlGate);
 IOLockLock(gate);if(id==1){volume=value;gain=Audio2Gain[value];}else muted=value;
 if(result)*result=value;IOLockUnlock(gate);
 controls();IOLockUnlock(controlGate);
 IOLog("PongAudio2: native control id=%u value=%u\n",id,value);
 messageClients(kIOMessageServicePropertyChange);return kIOReturnSuccess;
}
bool IOAudio2Device::fill(int32_t *dst,unsigned frames) {
 if(!gate||frames>Audio2Frames||!IOLockTryLock(gate))return false;
 if(!running){IOLockUnlock(gate);return false;}
 const uint64_t now=framesAt(mach_absolute_time());
 auto st=static_cast<Audio2Status *>(status->getBytesNoCopy());
 // 22H374 write_data_to_stream publishes the exclusive committed output
 // sample position at +0x20 after copying. Never replay a previous wrap or
 // read unwritten future samples, and never fall through to another owner.
 const uint64_t end=draining?drainEnd:__atomic_load_n(&st->clientOutputEnd,__ATOMIC_ACQUIRE);
 bzero(dst,frames*2*sizeof(*dst));
 if(!streamEnabled&&!draining){IOLockUnlock(gate);return true;}
 if(!end){IOLockUnlock(gate);return true;}
 if(awaitingProducer && !draining) {
  if(end==producerBeforeStart){IOLockUnlock(gate);return true;}
  awaitingProducer=false;readValid=false;
 }
 // The producer can retain its sample epoch across display sleep while a
 // new native engine clock starts at zero. Consume only committed samples;
 // never reject every future buffer because its epoch differs from ours.
 if(!readValid || end<readAt){
  // HAL normally commits several milliseconds ahead. Picking end-960
  // drops the beginning of every new short sound after a stream resume.
  // Follow the live native timeline when epochs agree; on an actual
  // producer rewind, use its earliest still-resident committed position.
  const uint64_t floor=end>Audio2Frames?end-Audio2Frames:0;
  readAt=end>=now && end-now<=Audio2Frames?(now>floor?now:floor):floor;readValid=true;
  IOLog("PongAudio2: committed producer epoch end=%llu native_now=%llu read=%llu seed=%llu\n",end,now,readAt,seed);
 }
 if(end>Audio2Frames && readAt<end-Audio2Frames)readAt=end-Audio2Frames;
 const unsigned count=readAt<end?unsigned((end-readAt)<frames?(end-readAt):frames):0;
 auto src=static_cast<int16_t *>(ring->getBytesNoCopy());bool audible=false;uint64_t peak=0;
 for(unsigned i=0;i<count;i++)for(unsigned ch=0;ch<2;ch++) {
  const int32_t sample=src[2*((readAt+i)%Audio2Frames)+ch];
  // S16 -> Q31 followed by the declared software gain; multiplication
  // avoids undefined left shifts of negative signed samples.
  dst[2*i+ch]=muted?0:int32_t(int64_t(sample)*gain);
  const int64_t scaled=dst[2*i+ch];const uint64_t magnitude=scaled<0?uint64_t(-scaled):uint64_t(scaled);
  if(magnitude>peak)peak=magnitude;
  audible=audible || dst[2*i+ch]!=0;
 }
 if(audible && !pcmReported){pcmReported=true;IOLog("PongAudio2: committed S16 native PCM converted to Q31 end=%llu read=%llu peak=%llu gain_q16=%u muted=%u\n",end,readAt,peak,gain,muted);}
 readAt+=count;
 IOLockUnlock(gate);return true;
}
IOReturn IOAudio2Device::setStreamActive(bool enabled) {
 if(input){IOLockLock(gate);streamEnabled=enabled;IOLockUnlock(gate);return kIOReturnSuccess;}
 IOLockLock(gate);const bool changed=streamEnabled!=enabled;
 streamEnabled=enabled;
 if(changed && enabled) {
  readValid=false;awaitingProducer=true;
  producerBeforeStart=__atomic_load_n(&static_cast<Audio2Status *>(status->getBytesNoCopy())->clientOutputEnd,__ATOMIC_ACQUIRE);
 }
 // Disable precedes StopIO for short system sounds. Preserve the committed
 // reader position so StopIO can drain that real tail, even while disabled.
 IOLockUnlock(gate);
 if(changed)IOLog("PongAudio2: native output stream active=%u\n",enabled);
 return kIOReturnSuccess;
}
IOReturn IOAudio2DeviceUserClient::externalMethod(uint32_t s,IOExternalMethodArguments *a,IOExternalMethodDispatch *,OSObject *,void *) {
 if(!audio||!a)return kIOReturnBadArgument;
 if(a->structureInputDescriptor||a->structureOutputDescriptor)return kIOReturnUnsupported;
 if(s==0||s==10){if(a->scalarInputCount!=(s==0?0u:1u)||a->structureInputSize||a->structureOutputSize)return kIOReturnBadArgument;
  Audio2Transition transition(requestGate);
  auto r=__atomic_load_n(&active,__ATOMIC_ACQUIRE)?audio->resumeOutput():audio->startOutput();if(!r)__atomic_store_n(&active,true,__ATOMIC_RELEASE);
  IOLog("PongAudio2: client=%u selector=%u StartIO result=%x active=%u\n",clientId,s,r,__atomic_load_n(&active,__ATOMIC_ACQUIRE));
  if(a->scalarOutputCount)a->scalarOutput[0]=0;return r;}
 if(s==1||s==11){if(a->scalarInputCount!=(s==1?0u:1u)||a->structureInputSize||a->structureOutputSize)return kIOReturnBadArgument;
  stopClient();if(a->scalarOutputCount)a->scalarOutput[0]=0;return kIOReturnSuccess;}
 if(s==2){if(a->scalarInputCount!=2||a->structureInputSize||a->structureOutputSize||a->scalarOutputCount!=1)return kIOReturnBadArgument;
  return audio->control(unsigned(a->scalarInput[0]),unsigned(a->scalarInput[1]),a->scalarOutput);}
 if(s==6){if(a->scalarInputCount!=2||a->scalarInput[0]!=1||a->scalarInput[1]>1||a->structureInputSize||a->scalarOutputCount||a->structureOutputSize)return kIOReturnBadArgument;return audio->setStreamActive(a->scalarInput[1]!=0);}
 if(s==5){if(a->scalarInputCount!=1||a->scalarInput[0]!=1||a->structureInputSize!=40||!a->structureInput)return kIOReturnBadArgument;
  const uint64_t rate=0x40e7700000000000ULL;const unsigned channels=audio->input?1:2;
  const uint32_t format[]={uint32_t('lpcm'),12,channels*2,1,channels*2,channels,16,0};
  return !memcmp(a->structureInput,&rate,8)&&!memcmp(static_cast<const uint8_t *>(a->structureInput)+8,format,32)?kIOReturnSuccess:kIOReturnUnsupported;}
 return kIOReturnUnsupported;
}
static bool pong_audio2_publish(IOService *provider) {
 if(!pongOutputSelectGate)pongOutputSelectGate=IOLockAlloc();
 if(!pongOutputSelectGate)return false;
 auto speaker=OSTypeAlloc(IOAudio2Device);if(!speaker)return false;
 if(!speaker->init()||!speaker->attach(provider)||!speaker->start(provider)){speaker->detach(provider);speaker->release();return false;}
 pongAudio2=speaker;speaker->registerService();
 auto receiver=OSTypeAlloc(IOAudio2Device);
 if(receiver) {
  receiver->receiver=true;
  if(receiver->init()&&receiver->attach(provider)&&receiver->start(provider)) {
   pongAudio2Receiver=receiver;receiver->registerService();
   IOLog("PongAudio2: physical TFA9873 Receiver output published; native StartIO selects actual factory route\n");
  } else {receiver->detach(provider);receiver->release();}
 }
 IOLog("PongAudio2: physical TFA9873 Speaker output published; microphone qualification separate\n");return true;
}
extern "C" bool pong_audio2_fill(int32_t *dst,unsigned frames) {
 if(pongAudio2Receiver && pongAudio2Receiver->fill(dst,frames)) {
  for(unsigned i=0;i<frames;i++) {
   const int32_t mono=int32_t((int64_t(dst[2*i])+int64_t(dst[2*i+1]))/2);
   dst[2*i]=dst[2*i+1]=mono;
  }
  return true;
 }
 return pongAudio2&&pongAudio2->fill(dst,frames);
}
extern "C" void pong_audio2_captured(const int16_t *samples,unsigned frames,uint64_t host) {if(pongAudio2Input)pongAudio2Input->captured(samples,frames,host);}
extern "C" void pong_audio2_capture_fault(void) {if(pongAudio2Input)pongAudio2Input->captureFault();}

IOReturn IOAudio2Device::startCapture(bool retained) {
 Audio2Transition transition(ioGate);IOLockLock(gate);
 if(running){if(!retained)++users;IOLockUnlock(gate);return kIOReturnSuccess;}
 if(!pong_audio_capture_ready()||starting){IOLockUnlock(gate);return kIOReturnNotReady;}
 starting=true;IOLockUnlock(gate);
 if(pong_audio_capture_request(true)){IOLockLock(gate);starting=false;IOLockUnlock(gate);return kIOReturnNotReady;}
 for(unsigned n=0;n<500&&pong_audio_capture_ready()&&!pong_audio_capture_started();n++)IOSleep(10);
 if(!pong_audio_capture_started()){(void)pong_audio_capture_request(false);IOLockLock(gate);starting=false;IOLockUnlock(gate);return kIOReturnNotReady;}
 IOLockLock(gate);starting=false;inputPositionValid=false;running=true;clockRunning=true;users=retained&&users?users:1;
 retain();thread_t thread=nullptr;auto result=kernel_thread_start(audio2clock,this,&thread);
 if(result!=KERN_SUCCESS){running=clockRunning=false;users=0;release();(void)pong_audio_capture_request(false);}else thread_deallocate(thread);
 IOLockUnlock(gate);IOLog("PongAudio2: real native microphone StartIO=%x; mono48k S16\n",result);
 return result==KERN_SUCCESS?kIOReturnSuccess:kIOReturnNoResources;
}
void IOAudio2Device::stopCapture() {
 Audio2Transition transition(ioGate);IOLockLock(gate);
 if(!users||--users){IOLockUnlock(gate);return;}
 running=false;inputPositionValid=false;IOLockUnlock(gate);(void)pong_audio_capture_request(false);
 IOLockLock(gate);while(clockRunning)IOLockSleep(gate,&clockRunning,THREAD_UNINT);IOLockUnlock(gate);
 IOLog("PongAudio2: native microphone StopIO; DSP retirement remains with capture worker\n");
}
void IOAudio2Device::captured(const int16_t *samples,unsigned count,uint64_t host) {
 if(!samples||!count||count>Audio2Frames)return;IOLockLock(gate);
 if(!running||!streamEnabled){IOLockUnlock(gate);return;}
 if(!inputPositionValid){const uint64_t now=framesAt(host);inputPosition=now>count?now-count:0;inputPositionValid=true;}
 auto *target=static_cast<int16_t *>(ring->getBytesNoCopy());
 for(unsigned i=0;i<count;i++)target[(inputPosition+i)%Audio2Frames]=samples[i];
 inputPosition+=count;__asm__ volatile("dmb ishst":::"memory");
 __atomic_store_n(&static_cast<Audio2Status *>(status->getBytesNoCopy())->clientInputEnd,inputPosition,__ATOMIC_RELEASE);
 IOLockUnlock(gate);
}
void IOAudio2Device::captureFault() {
 IOLockLock(gate);running=false;inputPositionValid=false;bzero(ring->getBytesNoCopy(),Audio2Frames*2);IOLockUnlock(gate);
 setProperty("device is alive",kOSBooleanFalse);messageClients(kIOMessageServicePropertyChange);
}
static bool pong_audio2_publish_input(IOService *provider) {
 if(!pong_audio_capture_ready())return false;
 auto *device=OSTypeAlloc(IOAudio2Device);if(!device)return false;device->input=true;
 if(!device->init()||!device->attach(provider)||!device->start(provider)){device->detach(provider);device->release();return false;}
 pongAudio2Input=device;device->registerService();IOLog("PongAudio2: qualified physical WCD938x microphone published\n");return true;
}
