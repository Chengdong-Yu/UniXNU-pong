#include <mach/vm_param.h>
/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Real Pong dual microphone capture, downmixed to the mono native endpoint.
 * AudioReach graph encoding and stream lifecycle
 * follow UniXNU-sheng; board ADC/decimator selection is PongWcd938.
 * Only matched completed DMA bytes reach the input ring/native client.
 */
constexpr unsigned CaptureOffset=32768,CaptureFrames=480,CaptureBytes=4096,CaptureSlots=8;
constexpr unsigned CaptureChannels=2,CaptureFrameBytes=CaptureChannels*2,CaptureChannelMask=(1u<<2)|(1u<<3);
static_assert(Slots*PeriodBytes<=CaptureOffset,"capture must not overlap playback periods");
static_assert(CaptureOffset+CaptureSlots*CaptureBytes<=BufferBytes,"capture and playback DMA must be disjoint");
IOBufferMemoryDescriptor *inRing;
int16_t *inputSamples;
bool captureDeviceOpen,captureStreamOpen,captureQualified,capturing,captureFault;
unsigned captureWanted,captureEpoch,captureStartedEpoch,captureInFlight,captureNext;
unsigned captureClientUsers[2];
uint64_t captureReturned,captureSamples,captureNonzero,capturePosition;
uint64_t captureChannelNonzero[2];
unsigned captureChannelPeak[2];
unsigned capturePeak,captureError,captureStage,captureFirstFaultStage,captureFirstFaultError;
unsigned captureLastStatus,captureLastBytes,captureLastOffset;
struct CaptureSlot {bool active;uint32_t token;} captureSlots[CaptureSlots];
#if !PONG_AUDIO_MACOS
extern "C" void pong_audio2_captured(const int16_t *,unsigned,uint64_t);
extern "C" void pong_audio2_capture_fault(void);
#endif
void captureFail(unsigned stage,unsigned error) {
 if(!captureFault){captureFirstFaultStage=stage;captureFirstFaultError=error;}
 captureStage=stage;captureError=error;captureFault=true;captureQualified=false;
 if(ctl)__atomic_and_fetch(&ctl->state,~(ShengAudioInputReady|ShengAudioInputRunning),__ATOMIC_RELEASE);
#if !PONG_AUDIO_MACOS
 pong_audio2_capture_fault();
#endif
 IOLog("Pong capture: FAIL stage=%u error=%u completed=%llu inflight=%u; input unavailable, speaker independent\n",stage,error,captureReturned,captureInFlight);
}
bool captureSubmit(unsigned slot) {
 if(slot>=CaptureSlots||captureSlots[slot].active||!handle)return false;
 uint8_t packet[512];const uint32_t id=++token;
 const auto address=dspAddress+CaptureOffset+slot*CaptureBytes;
 if(dmaCached)cacheRange(reinterpret_cast<const void *>(reinterpret_cast<uintptr_t>(dma.v)+CaptureOffset+slot*CaptureBytes),CaptureBytes,1);
 unsigned n=ar_read(packet,sizeof packet,Port,id,address,handle,CaptureBytes);
 if(!send(packet,n))return false;
 captureSlots[slot]={true,id};++captureInFlight;++captureNext;return true;
}
void completedRead(const ArAnswer &answer) {
 const uint64_t address=answer.address&0xffffffffull;
 if(answer.src_port!=AR_IID_CAP_SHMEM||answer.handle!=handle||
    address<dmaPa+CaptureOffset||address>=dmaPa+CaptureOffset+CaptureSlots*CaptureBytes||
    (address-dmaPa-CaptureOffset)%CaptureBytes)return;
 const unsigned slot=unsigned((address-dmaPa-CaptureOffset)/CaptureBytes);
 if(!captureSlots[slot].active||captureSlots[slot].token!=answer.token)return;
 captureLastStatus=answer.status;captureLastBytes=answer.data_bytes;captureLastOffset=answer.offset;
 captureSlots[slot].active=false;if(captureInFlight)--captureInFlight;
 if(answer.status){if(capturing)captureFail(12,answer.status);return;}
 if(!captureReturned)IOLog("Pong capture: matched first READ_DONE status=%u bytes=%u offset=%u capacity=%u\n",answer.status,answer.data_bytes,answer.offset,CaptureBytes);
 if(answer.metadata_bytes){captureFail(13,EINVAL);return;} // no metadata buffer was offered
 if(answer.offset>CaptureBytes||answer.data_bytes>CaptureBytes-answer.offset||
    (answer.offset%CaptureFrameBytes)||(answer.data_bytes%CaptureFrameBytes)){captureFail(13,EINVAL);return;}
 const unsigned count=answer.data_bytes/CaptureFrameBytes;
 int16_t mono[CaptureBytes/CaptureFrameBytes];
 if(dmaCached)cacheRange(reinterpret_cast<const void *>(reinterpret_cast<uintptr_t>(dma.v)+CaptureOffset+slot*CaptureBytes),CaptureBytes,2);else __asm__ volatile("dsb sy":::"memory");
 const auto *samples=reinterpret_cast<const int16_t *>(reinterpret_cast<uintptr_t>(dma.v)+CaptureOffset+slot*CaptureBytes+answer.offset);
 if(!captureReturned)capturePosition=framesNow()>count?framesNow()-count:0;
 for(unsigned i=0;i<count;i++) {
  // The native endpoint is the primary handset microphone. These are
  // two distinct physical microphones, not stereo programme material;
  // averaging uncalibrated primary/reference phases can cancel speech.
  // Preserve both actual channel measurements, publish only primary PCM.
  for(unsigned channel=0;channel<2;channel++) {
   const int raw=samples[2*i+channel],level=raw<0?-raw:raw;
   captureChannelNonzero[channel]+=raw!=0;
   if(unsigned(level)>captureChannelPeak[channel])captureChannelPeak[channel]=unsigned(level);
  }
  const int sample=samples[2*i],magnitude=sample<0?-sample:sample;
  mono[i]=int16_t(sample);
  inputSamples[(capturePosition+i)%SHENG_AUDIO_RING_FRAMES]=int16_t(sample);
  captureNonzero+=sample!=0;if(unsigned(magnitude)>capturePeak)capturePeak=unsigned(magnitude);
 }
#if !PONG_AUDIO_MACOS
 if(count&&capturing&&captureQualified)pong_audio2_captured(mono,count,mach_absolute_time());
#endif
 capturePosition+=count;captureSamples+=count;++captureReturned;
 __atomic_store_n(&ctl->in_written,capturePosition,__ATOMIC_RELEASE);
 __atomic_store_n(&ctl->in_frames,capturePosition,__ATOMIC_RELEASE);
 if(capturing&&!captureFault&&!captureSubmit(slot))captureFail(14,EIO);
}
bool captureGraph(unsigned opcode) {
 const unsigned start[]={AR_SG_MIC,AR_SG_CAPTURE},stop[]={AR_SG_CAPTURE,AR_SG_MIC};
 const unsigned *ids=opcode==AR_OP_GRAPH_STOP||opcode==AR_OP_GRAPH_CLOSE?stop:start;
 uint8_t packet[512];bool ok=true;int firstErr=0;
 for(unsigned i=0;i<2;i++) {
  if((ids[i]==AR_SG_MIC&&!captureDeviceOpen)||(ids[i]==AR_SG_CAPTURE&&!captureStreamOpen))continue;
  const unsigned n=ar_graph_command(packet,sizeof packet,Port,++token,opcode,ids[i]);
  if(!command(packet,n,opcode)){
   const int err=native_audio_stats[1];
   if(!firstErr)firstErr=err?err:-1;
   IOLog("Pong capture: graph opcode=%x sg=%x failed status=%d\n",opcode,ids[i],err);
   ok=false;
  }
 }
 if(!ok&&firstErr)native_audio_stats[1]=firstErr;
 return ok;
}
bool captureStop() {
 capturing=false;__atomic_and_fetch(&ctl->state,~ShengAudioInputRunning,__ATOMIC_RELEASE);
 bool ok=captureGraph(AR_OP_GRAPH_STOP);const uint64_t deadline=nowMs()+500;
 while(captureInFlight&&up&&nowMs()<deadline) {
  ArAnswer answer={};if(!next(answer,20))continue;
  if(answer.opcode==AR_OP_READ_DONE)completedRead(answer);
  else if(answer.opcode==AR_OP_WRITE_DONE)completedWrite(answer);
 }
 pongWcd.muteMicrophone(true);
 if(captureInFlight){captureFail(15,ETIMEDOUT);return false;}
 return ok;
}
bool captureStart() {
 if(captureFault||captureInFlight||!captureDeviceOpen||!captureStreamOpen)return false;
 uint8_t packet[512];ArFormat format={48000,16,CaptureChannels};
 unsigned n=ar_config_mic_device(packet,sizeof packet,Port,++token,&format,CaptureChannelMask);
 if(!command(packet,n,AR_OP_SET_CFG))return false;
 n=ar_config_capture_stream(packet,sizeof packet,Port,++token,&format);
 if(!command(packet,n,AR_OP_SET_CFG)||!captureGraph(AR_OP_GRAPH_PREPARE)||!captureGraph(AR_OP_GRAPH_START))return false;
 captureReturned=captureSamples=captureNonzero=0;capturePeak=0;captureNext=0;
 for(unsigned channel=0;channel<2;channel++){captureChannelNonzero[channel]=0;captureChannelPeak[channel]=0;}
 ctl->in_anchor_host=ctl->out_anchor_host;capturing=true;
 // Original audio route allows the analog high-pass/DC settling period
 // before unmute. A READ_DONE can contain1ms, not the HAL's10ms period.
 IOSleep(300);pongWcd.muteMicrophone(false);
 for(unsigned slot=0;slot<4;slot++)if(!captureSubmit(slot)){(void)captureStop();return false;}
 __atomic_or_fetch(&ctl->state,ShengAudioInputRunning,__ATOMIC_RELEASE);return true;
}
bool initializeCapture() {
 captureStage=1;
 if(!pongWcd.prepareMicrophone()){captureFail(1,EIO);return false;}
 const auto flags=IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryKernelUserShared);
 inRing=IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task,flags,SHENG_AUDIO_RING_FRAMES*2,PAGE_SIZE);
 if(!inRing){captureFail(2,ENOMEM);return false;}
 inputSamples=static_cast<int16_t *>(inRing->getBytesNoCopy());bzero(inputSamples,SHENG_AUDIO_RING_FRAMES*2);
 uint8_t packet[512];ArFormat format={48000,16,CaptureChannels};unsigned n=ar_open_mic_device(packet,sizeof packet,Port,++token);
 if(!command(packet,n,AR_OP_GRAPH_OPEN)){captureFail(3,native_audio_stats[1]);return false;}captureDeviceOpen=true;
 n=ar_config_mic_device(packet,sizeof packet,Port,++token,&format,CaptureChannelMask);
 if(!command(packet,n,AR_OP_SET_CFG)){captureFail(4,native_audio_stats[1]);(void)captureGraph(AR_OP_GRAPH_CLOSE);return false;}
 n=ar_open_capture_stream(packet,sizeof packet,Port,++token);
 if(!command(packet,n,AR_OP_GRAPH_OPEN)){captureFail(5,native_audio_stats[1]);(void)captureGraph(AR_OP_GRAPH_CLOSE);return false;}captureStreamOpen=true;
 bool completed=false,stopped=false;
 for(unsigned attempt=0;attempt<3;attempt++) {
  if(attempt){IOSleep(50);(void)pongWcd.rearmMicrophone();}
  if(!captureStart()){captureFail(6,native_audio_stats[1]);(void)captureStop();return false;}
  // Bounded real input qualification. Sample contents never leave this
  // owned DMA/ring; only actual completion counts/peak are recorded.
  const uint64_t deadline=nowMs()+4000;
  while((captureReturned<100||captureSamples<48000)&&!captureFault&&up&&nowMs()<deadline) {
   ArAnswer answer={};if(!next(answer,100))continue;
   if(answer.opcode==AR_OP_READ_DONE)completedRead(answer);
   else if(answer.opcode==AR_OP_WRITE_DONE)completedWrite(answer);
  }
  completed=captureReturned>=100&&captureSamples>=48000&&captureNonzero>0&&!captureFault;
  stopped=captureStop();
  if(completed&&stopped)break;
  if(!stopped||captureFault||!up)break;
 }
 if(!completed||!stopped){captureFail(7,captureError?captureError:ETIMEDOUT);return false;}
 captureQualified=true;captureStage=8;ctl->in_channels=1;ctl->in_lead_frames=4*480;
 __atomic_store_n(&ctl->in_written,capturePosition,__ATOMIC_RELEASE);
 __atomic_or_fetch(&ctl->state,ShengAudioInputReady,__ATOMIC_RELEASE);
 IOLog("Pong capture: PASS actual READ_DONE=%llu samples=%llu nonzero=%llu peak=%u rate48000 mono16; native input may publish\n",captureReturned,captureSamples,captureNonzero,capturePeak);
 return true;
}
void reconcileCapture() {
 if(!captureQualified)return;
 if(__atomic_load_n(&captureWanted,__ATOMIC_ACQUIRE)) {
  if(!capturing&&!captureStart()){captureFail(9,native_audio_stats[1]);return;}
  __atomic_store_n(&captureStartedEpoch,__atomic_load_n(&captureEpoch,__ATOMIC_ACQUIRE),__ATOMIC_RELEASE);
 }else if(capturing)(void)captureStop();
}
