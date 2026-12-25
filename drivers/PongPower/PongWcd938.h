/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Pong SM8475 WCD938x prerequisites. Hardware inputs are the actual Pong
 * DTS and NothingOSS c402fcdb audio-kernel SWR/LPASS implementations.
 * AudioReach/PRM encoding is shared with UniXNU-sheng. Do not publish a
 * microphone until the physical capture graph actually returns PCM.
 */
struct PongWcd938 {
 Window mux,va,tx,lpi,slew,swr;
 bool macroVote=false,codecVote=false,txClock=false,vaClock=false;
 unsigned stage=0,error=0,device=0,version=0,identity=0,transaction=0;
 uint64_t hardwareId=0;
 bool v17=false;
 bool microphone=false,biasVote=false;
 unsigned micStage=0,micRailStep=0,micRegister=0,micObserved=0,micExpected=0;
 int micCommandDbError=0;uint32_t micRailAddress=0;
 unsigned writeDepth=8,micWriteRegister=0,micWriteValue=0,micFifoStatus=0,micInterruptStatus=0;
 unsigned micBankBefore=0,micBankAfter=0,micFrameControl=0,micData1PinBefore=0,micData1PinAfter=0;
 unsigned fifoStatus=0x5050,readCommand=0x5024,readFifo=0x5040;
 bool prmBlock(unsigned block) {
  uint8_t bytes[512];const unsigned n=ar_prm_vote(bytes,sizeof bytes,AR_PRM_IID,++token,block,1);
  return command(bytes,n,AR_OP_PRM_REQUEST);
 }
 bool prmClock(unsigned id,unsigned rate) {
  uint8_t bytes[512];
  const unsigned rates[]={rate,rate==19200000?9600000u:19200000u},attributes[]={1,0};
  for(unsigned hz:rates)for(unsigned attribute:attributes) {
   const unsigned n=ar_prm_clock_attr(bytes,sizeof bytes,AR_PRM_IID,++token,id,hz,attribute);
   const bool accepted=command(bytes,n,AR_OP_PRM_REQUEST);
   IOLog("Pong WCD938: physical PRM clock=%x Hz=%u attribute=%u ACK=%u error=%d\n",id,hz,attribute,accepted,native_audio_stats[1]);
   if(accepted)return true;
  }
  return false;
 }
 bool rail() {
  Window window;if(!window.open(0x80860000,0x20000))return false;
  auto *db=static_cast<uint8_t *>(IOMallocData(0x20000));if(!db)return false;
  for(unsigned i=0;i<0x20000;i+=4){uint32_t value=window.r(i);memcpy(db+i,&value,4);}
  window.map->release();window.map=nullptr;window.v=nullptr;
  QcomRpmhResource resource{};const bool found=!qcom_cmd_db_find(db,0x20000,"smpb10",&resource);
  IOFreeData(db,0x20000);
  // Actual DT: PM8350 S10B supplies WCD RXTX/buck/IO at1.8V.
  return found&&pong_rpmh_vote(resource.address+8,7)&&pong_rpmh_vote(resource.address,1800)&&pong_rpmh_vote(resource.address+4,1);
 }
 bool fail(unsigned at,unsigned code) {
  stage=at;error=code;
  IOLog("Pong WCD938: prerequisite stage=%u error=%u master_version=%x; capture endpoint remains unpublished\n",stage,error,version);return false;
 }
 bool read(unsigned reg,uint8_t &result) {
  const unsigned id=(++transaction%14)+1;
  const auto fifo=swr.r(fifoStatus);
  if(((fifo>>8)&31)>=writeDepth)return false;
  swr.w(readCommand,(1u<<24)|(device<<20)|(id<<16)|reg);
  const uint64_t until=nowMs()+20;
  while(nowMs()<until) {
   if((swr.r(fifoStatus)>>16)&31) {
    const auto value=swr.r(readFifo);
    if(((value>>8)&15)==id){result=value&255;return true;}
    swr.w(0x308,1);return false;
   }
   IODelay(10);
  }
  return false;
 }
 bool writeDev(unsigned dev,unsigned reg,uint8_t value) {
  if(!swr.v)return false;
  micWriteRegister=reg;micWriteValue=value;
  const uint64_t end=nowMs()+20;
  while(((swr.r(fifoStatus)>>8)&31)>=writeDepth) {
   if(nowMs()>=end){micFifoStatus=swr.r(fifoStatus);micInterruptStatus=swr.r(0x200);return false;}IODelay(10);
  }
  const unsigned id=(++transaction%14)+1;
  swr.w(v17?0x31c:0x5020,(unsigned(value)<<24)|(dev<<20)|(id<<16)|reg);
  IODelay(155);return true;
 }
 bool write(unsigned reg,uint8_t value) {
  if(!device||!swr.v)return false;
  micWriteRegister=reg;micWriteValue=value;
  const uint64_t end=nowMs()+20;
  while(((swr.r(fifoStatus)>>8)&31)>=writeDepth) {
   if(nowMs()>=end){micFifoStatus=swr.r(fifoStatus);micInterruptStatus=swr.r(0x200);return false;}IODelay(10);
  }
  const unsigned id=(++transaction%14)+1;
  // The actual SM8475 CPU1/v1.7 write FIFO is31c, not SM8550's5020.
  swr.w(v17?0x31c:0x5020,(unsigned(value)<<24)|(device<<20)|(id<<16)|reg);
  IODelay(155);return true;
 }
 bool commitMicrophonePorts() {
  if(!v17||!swr.v||!device)return false;
  // Nothing swrm_update_bus_clk sums both active4.8MHz ADC paths:
  // bus9.6MHz, UC0, interval=(9.6*2)/4.8-1=3. The earlier single-mic
  // divide-by2 frame conflicted with the dual-mic codec's9.6MHz clock.
  // 50x16 frame, no source division; SSP=19.2M/(50*16*4k)-1=5.
  micBankBefore=swr.r(0x104c)&1u;const unsigned bank=micBankBefore^1u;
  const unsigned reg=0x101c+0x40*bank;
  micFrameControl=(swr.r(reg)&~0xff07ffu)|0x5000fu;
  swr.w(reg,micFrameControl);
  const uint64_t deadline=nowMs()+100;
  while(((swr.r(fifoStatus)>>8)&31)>=writeDepth) {
   if(nowMs()>=deadline)return false;IODelay(10);
  }
  // Special command id15 and device15 are the real broadcast bank
  // commit. Never set FORCE_BANK_SWITCH_SUCCESS to manufacture completion.
  swr.w(0x208,0x100000u);
  swr.w(0x31c,(0x0fu<<24)|(0xfu<<20)|(0xfu<<16)|(0x60+0x10*bank));
  while(nowMs()<deadline) {
   micBankAfter=swr.r(0x104c)&1u;const unsigned irq=swr.r(0x200);
   if(micBankAfter==bank&&(irq&0x100000u)){swr.w(0x208,0x100000u);return true;}
   if(irq&0x80u){micInterruptStatus=irq;return false;}IODelay(20);
  }
  micInterruptStatus=swr.r(0x200);return false;
 }
 bool portRegister(unsigned reg,uint8_t value) {
  uint8_t actual=0;
  const bool ok=write(reg,value)&&read(reg,actual)&&actual==value;
  if(!ok){micRegister=reg;micExpected=value;micObserved=actual;micFifoStatus=swr.r(fifoStatus);micInterruptStatus=swr.r(0x200);}
  return ok;
 }
 bool update(unsigned reg,uint8_t mask,uint8_t value) {
  uint8_t before=0,after=0;
  micRegister=reg;micExpected=value&mask;
  const bool ok=read(reg,before)&&write(reg,uint8_t((before&~mask)|(value&mask)))&&
      read(reg,after)&&(after&mask)==(value&mask);
  micObserved=after&mask;
  if(!ok)IOLog("Pong WCD938: volatile route register=%x mask=%x expected=%x observed=%x rejected\n",reg,mask,value&mask,after&mask);
  return ok;
 }
 bool microphoneRail() {
  if(biasVote)return true;
  Window window;if(!window.open(0x80860000,0x20000))return false;
  auto *db=static_cast<uint8_t *>(IOMallocData(0x20000));if(!db)return false;
  for(unsigned i=0;i<0x20000;i+=4){uint32_t value=window.r(i);memcpy(db+i,&value,4);}
  window.map->release();window.map=nullptr;window.v=nullptr;
  QcomRpmhResource resource{};micCommandDbError=qcom_cmd_db_find(db,0x20000,"bobc1",&resource);IOFreeData(db,0x20000);
  if(micCommandDbError)return false;micRailAddress=resource.address;
  // Actual Pong DT allows HPM for this PMIC5 BOB. Map the DT's HPM3
  // to the original pmic5-bob PWM7; keep3296000uV. Do not select the
  // generic AUTO mode omitted by this board's supported-mode list.
  const unsigned offsets[]={8,0,4},values[]={7,3296,1};
  const uint64_t deadline=nowMs()+20000;
  for(unsigned step=0;step<3;step++) {
   micRailStep=step+1;
   while(!pong_rpmh_vote(resource.address+offsets[step],values[step])) {
    if(nowMs()>=deadline)return false;IOSleep(100);
   }
  }
  micRailStep=4;biasVote=true;return true;
 }
 bool prepareMicrophone() {
  if(microphone)return true;
  micStage=1;if(stage!=11||!device||!v17)return false;
  micStage=2;if(!microphoneRail())return false;
  micStage=3;
  // Volatile WCD938x io_init sequence, shared with the upstream capture
  // implementation. No fuse, MTP, calibration or headphone-route writes.
  if(!update(0x3103,0x8e,0x8e))return false;IOSleep(1);
  if(!update(0x3103,0x40,0x40))return false;IOSleep(1);
  if(!update(0x312a,0x10,0)||!update(0x3029,0xf0,0x80)||!update(0x3001,0xc0,0xc0))return false;
  IOSleep(10);
  if(!update(0x3001,0x40,0)||!update(0x3132,0xf0,0)||!update(0x3140,0x1f,0x15)||!update(0x3141,0x1f,0x15)||
     !update(0x30dd,0xc0,0x80)||!update(0x345b,2,2)||!update(0x31e1,0xff,0x14)||!update(0x31df,0x1f,8))return false;
  const uint8_t feedback[]={0x55,0x44,0x11,0,0,0x55,0x55,0x55,1};
  for(unsigned i=0;i<9;i++)if(!write(0x34d0+i,feedback[i]))return false;
  const unsigned biasTests[]={0x306b,0x306e,0x3071,0x3074};
  for(unsigned reg:biasTests)if(!update(reg,0xe0,0xe0))return false;
  if(!update(0x308f,1,0))return false;
  // Finish original io_init with this codec's own factory sleep/bias
  // trim. The initial0x0e is a start-up value only. Read the fuse;
  // never write OTP or replace its value with another board's trim.
  uint8_t sleepTrim=0;
  if(!read(0x34ce,sleepTrim)||!update(0x3103,0x0e,uint8_t((sleepTrim&7u)<<1)))return false;
  // Actual factory handset path is AMIC1/ADC1 plus AMIC5/ADC4. Both
  // board micbias1/4 values are2750mV (35*50+1000), ADC_LP and gain6.
  micStage=4;
  if(!update(0x3022,0x3f,35)||!update(0x3026,0x3f,35)||!update(0x3409,0xf0,0xf0)||!update(0x3408,0x10,0x10)||
     !update(0x3417,0x1f,0x1f))return false;
  const unsigned biasEnableTests[]={0x306c,0x306f,0x3072,0x3075};
  for(unsigned reg:biasEnableTests)if(!update(reg,1,1))return false;
  if(!update(0x3022,0xc0,0x40)||!update(0x3026,0xc0,0x40))return false;IOSleep(2);
  micStage=5;
  if(!update(0x3408,0x18,0x18)||!update(0x3457,3,2)||!update(0x300f,0x40,0x40)||
     !update(0x3410,0x0f,5)||!update(0x3409,0x10,0x10)||!update(0x300e,0x1f,6))return false;
  // Nothing wcd938x_enable_req toggles tx_channel_config(ADC1,1)
  // around mode/clock programming, then tx_channel_config(ADC1,0).
  // Complete ADC1 request pulse before programming ADC4.
  if(!update(0x300f,0x40,0))return false;
  // ADC4 MUX=INP5, then the factory ADC4 request/mode/clock pulse.
  if(!update(0x3127,0x20,0)||!update(0x3011,0x20,0x20)||
     !update(0x3411,0xf0,0x50)||!update(0x3409,0x80,0x80)||
     !update(0x3011,0x1f,6)||!update(0x3011,0x20,0))return false;
  // Original wcd938x_codec_enable_adc sums two4.8MHz ADC_LP paths,
  // capped at9.6MHz: encoding0 in both actual codec clock banks.
  if(!update(0x3405,0xff,0))return false;
  // Codec DP1/channel1 -> actual master DP2/channel1. DT UC0 specifies
  // codec DP1 offset0/lane1. Each frame carries one PDM bit per channel.
  micStage=6;
  // Nothing's swrm_apply_port_config broadcasts DIV2=1 to the slave
  // before committing the inactive bank (this board does not set
  // qcom,disable-div2-clk-switch). Program both real slave banks;
  // the master's divider alone does not configure the slave clock.
  if(!writeDev(0x0f,0xe0,1)||!writeDev(0x0f,0xf0,1))return false;
  if(!portRegister(0xe0,1)||!portRegister(0xf0,1))return false;
  for(unsigned port=0;port<2;port++)for(unsigned bank=0;bank<=0x10;bank+=0x10) {
   // This PDM port uses an8-bit sample interval. The actual WCD938x
   // returns CMD_ERROR on the optional high-byte register123; no high
   // interval bits are needed for the dual-mic required value3.
   const unsigned base=0x100*port;
   if(!portRegister(base+0x122+bank,3)||!portRegister(base+0x124+bank,0)||
      !portRegister(base+0x125+bank,0)||!portRegister(base+0x128+bank,port+1))return false;
  }
  // Original swrm_get_port_config marks TX hstart/hstop, word length
  // and block packing/group fields SWR_INVALID_PARAM (0xff): omit their
  // writes rather than interpreting that sentinel as a register value.
  // PDM word length is not configured by the factory TX path.
  for(unsigned port=0;port<2;port++) {
   const unsigned base=0x100*port,channels=1u<<port;
   if(!portRegister(base+0x102,0)||!portRegister(base+0x105,channels))return false;
   for(unsigned bank=0;bank<=0x10;bank+=0x10)if(!portRegister(base+0x120+bank,channels))return false;
  }
  for(unsigned bank=0;bank<2;bank++) {
   swr.w(0x1224+0x40*bank,3|(1u<<24));swr.w(0x1228+0x40*bank,1);swr.w(0x1234+0x40*bank,0xf0);
   swr.w(0x123c+0x40*bank,0); // actual interval high byte, not an inherited value
   // Slave port1/channel2/lane2 maps to SWRM_TX3_CH2 in the factory mixer.
   swr.w(0x1324+0x40*bank,3|(2u<<24));swr.w(0x1328+0x40*bank,2);swr.w(0x1334+0x40*bank,0xf0);
   swr.w(0x133c+0x40*bank,0);
  }
  {volatile uint32_t sink=swr.r(0x10)^swr.r(0x1254)^swr.r(0x1354)^swr.r(0x254)^
    tx.r(0x500)^tx.r(0x504)^tx.r(0x508)^tx.r(0x50c)^tx.r(0x580)^tx.r(0x584)^tx.r(0x588)^tx.r(0x58c);
   (void)sink;}
  IOSleep(2);swr.w(0x10,0x041eu);
  swr.w(0x1254,1);
  swr.w(0x1354,1);
  swr.w(0x254,1);
  swr.w(0x122c,0);
  swr.w(0x132c,0);
  if(!commitMicrophonePorts())return false;
  IOSleep(5);
  // Mirror active port config into previous bank after bank switch (matches ZizhanMicCodec.h:501-517).
  {const unsigned cb=micBankBefore&1u,cbOff=0x10u*cb,mOff=0x40u*cb;
   if(!writeDev(0x0f,0xe0u+cbOff,1))return false;
   for(unsigned port=0;port<2;port++) {
    const unsigned base=0x100u*port,ch=1u<<port;
    if(!portRegister(base+0x120u+cbOff,ch)||!portRegister(base+0x122u+cbOff,3)||
       !portRegister(base+0x124u+cbOff,0)||!portRegister(base+0x125u+cbOff,0)||
       !portRegister(base+0x128u+cbOff,port+1))return false;
   }
   swr.w(0x1224u+mOff,3u|(1u<<24));swr.w(0x123cu+mOff,0);swr.w(0x1228u+mOff,1);swr.w(0x1234u+mOff,0xf0u);
   swr.w(0x1324u+mOff,3u|(2u<<24));swr.w(0x133cu+mOff,0);swr.w(0x1328u+mOff,2);swr.w(0x1334u+mOff,0xf0u);
  }
  // Factory TX_DEC2 -> SWR_MIC4 (enum5), codec DMA TX3 channel mask4.
  micStage=7;tx.w(0x110,(tx.r(0x110)&~0xfu)|5);tx.w(0x114,(tx.r(0x114)&~3u)|1);
  // Factory SMIC mux selects analog PDM: clear the inherited DMIC
  // selector bit7. A bootloader/default DMIC selection otherwise keeps
  // the decimator clocking the wrong input despite real DMA completions.
  tx.w(0x508,0x0bu);tx.w(0x51c,0x3cu);tx.w(0x520,0x20u);
  tx.w(0x504,(tx.r(0x504)&~(0x80u|3u<<5|3u<<1))|(2u<<5)|0x10u);
  tx.w(0x500,0x74u);IOSleep(1);tx.w(0x500,0x34u);
  // Original AMIC POST_PMU HPF initialization (SEC2/6), including its
  // required settling interval, before captureStart releases PGA mute.
  tx.w(0x518,2);tx.w(0x518,3);IOSleep(1);tx.w(0x518,1);IOSleep(6);
  // Keep DEC2 digital gain at +16 dB (0x10) only in Zizhan vol offset 0x504; 0x50c=0.
  tx.w(0x50c,0);
  tx.w(0x118,(tx.r(0x118)&~0xfu)|10);tx.w(0x11c,(tx.r(0x11c)&~3u)|1);
  tx.w(0x588,0x0bu);tx.w(0x59c,0x3cu);tx.w(0x5a0,0x20u);
  tx.w(0x584,(tx.r(0x584)&~(0x80u|3u<<5|3u<<1))|(2u<<5)|0x10u);
  tx.w(0x580,0x74u);IOSleep(1);tx.w(0x580,0x34u);
  tx.w(0x598,2);tx.w(0x598,3);IOSleep(1);tx.w(0x598,1);IOSleep(6);
  tx.w(0x58c,0);
  {uint8_t rb=0;const unsigned regs[]={0x300e,0x300f,0x3011,0x3022,0x3026,0x3405,0x3409,0x3410,0x3411};
   for(unsigned r:regs)(void)read(r,rb);
   volatile uint32_t sink=swr.r(0x10)^swr.r(0x104c)^swr.r(0x1254)^swr.r(0x1354)^swr.r(0x254)^
    tx.r(0x110)^tx.r(0x114)^tx.r(0x500)^tx.r(0x504)^tx.r(0x50c)^tx.r(0x518)^
    tx.r(0x118)^tx.r(0x11c)^tx.r(0x580)^tx.r(0x584)^tx.r(0x58c)^tx.r(0x598);
   (void)sink;__asm__ volatile("dsb sy":::"memory");IOSleep(15);}
  micStage=8;microphone=true;IOLog("Pong microphone: factory AMIC1/ADC1 + AMIC5/ADC4 LP gain6, TXdec2/3; physical PCM still required\n");return true;
 }
 void muteMicrophone(bool mute) {const unsigned outputs[]={0x500,0x580};if(microphone)for(unsigned reg:outputs){tx.w(reg,mute?tx.r(reg)|0x10:tx.r(reg)&~0x10u);(void)tx.r(reg);}if(microphone)IOSleep(1);}
 bool rearmMicrophone() {
  if(!microphone||!v17||!swr.v||!device)return false;
  (void)update(0x300f,0x40,0x40);(void)update(0x300e,0x1f,6);(void)update(0x300f,0x40,0);
  (void)update(0x3011,0x20,0x20);(void)update(0x3011,0x1f,6);(void)update(0x3011,0x20,0);
  swr.w(0x10,0x041eu);swr.w(0x1254,1);swr.w(0x1354,1);swr.w(0x254,1);swr.w(0x122c,0);swr.w(0x132c,0);
  if(!commitMicrophonePorts())return false;
  IOSleep(5);
  {const unsigned cb=micBankBefore&1u,cbOff=0x10u*cb,mOff=0x40u*cb;
   (void)writeDev(0x0f,0xe0u+cbOff,1);
   for(unsigned port=0;port<2;port++){
    const unsigned base=0x100u*port,ch=1u<<port;
    (void)portRegister(base+0x120u+cbOff,ch);(void)portRegister(base+0x122u+cbOff,3);
    (void)portRegister(base+0x124u+cbOff,0);(void)portRegister(base+0x125u+cbOff,0);
    (void)portRegister(base+0x128u+cbOff,port+1);
   }
   swr.w(0x1224u+mOff,3u|(1u<<24));swr.w(0x123cu+mOff,0);swr.w(0x1228u+mOff,1);swr.w(0x1234u+mOff,0xf0u);
   swr.w(0x1324u+mOff,3u|(2u<<24));swr.w(0x133cu+mOff,0);swr.w(0x1328u+mOff,2);swr.w(0x1334u+mOff,0xf0u);
  }
  tx.w(0x500,0x74u);IOSleep(1);tx.w(0x500,0x34u);
  tx.w(0x518,2);tx.w(0x518,3);IOSleep(1);tx.w(0x518,1);IOSleep(6);tx.w(0x50c,0);
  tx.w(0x580,0x74u);IOSleep(1);tx.w(0x580,0x34u);
  tx.w(0x598,2);tx.w(0x598,3);IOSleep(1);tx.w(0x598,1);IOSleep(6);tx.w(0x58c,0);
  uint8_t rb=0;(void)read(0x300e,rb);(void)read(0x300f,rb);(void)read(0x3011,rb);
  volatile uint32_t sink=swr.r(0x104c)^swr.r(0x1254)^swr.r(0x1354)^tx.r(0x500)^tx.r(0x580);
  (void)sink;__asm__ volatile("dsb sy":::"memory");IOSleep(15);
  return true;
 }
 bool open() {
  stage=1;if(!rail())return fail(1,ENODEV);
  // Reset and all analog configuration remain board-specific. No OTP,
  // calibration/MTP, ADC gain or microphone bias programming here.
  pin(43,(1u<<9)|(7u<<6),0);IOSleep(20);pin(43,(1u<<9)|(7u<<6),1);IOSleep(20);
  stage=2;if(!(macroVote=prmBlock(AR_HW_MACRO)))return fail(2,native_audio_stats[1]);
  if(!(codecVote=prmBlock(AR_HW_DCODEC)))return fail(3,native_audio_stats[1]);
  // SM8475 PRM must acknowledge both actual macro requests before any
  // LPASS macro/SoundWire access. A rejection skips dependent MMIO.
  // Actual Pong va_macro qcom,default-clk-id=0 selects TX_CORE_CLK,
  // as Nothing's lpass_cdc_va_macro_swr_clk uses TX_MCLK for this mode.
  // Do not require the independent VA-clock branch that the board does
  // not select. It returned a real DSP refusal in294. The shared physical
  // TX clock must ACK before touching either dependent macro or bus.
  if(!(txClock=prmClock(AR_CLK_TX_CORE_MCLK,19200000)))return fail(4,native_audio_stats[1]);
  vaClock=txClock;
  stage=6;
  if(!mux.open(0x03420000,0x1000)||!va.open(0x033f0000,0x1000)||!tx.open(0x03220000,0x1000)||!lpi.open(0x03440000,0x17000)||!slew.open(0x034da000,0x1000))return fail(6,ENOMEM);
  // Pong LPI pinctrl active state: TX clock0, data1/2/14, function1,
  // data bus-hold, slew1; original qcom,lpi-slew-offset-tbl.
  unsigned slewValue=slew.r(0);const unsigned pins[]={0,1,2,14},shifts[]={0,2,4,6};
  for(unsigned i=0;i<4;i++) {
   const unsigned old=lpi.r(pins[i]*0x1000);if(pins[i]==2)micData1PinBefore=old;
   // Original pinctrl-lpi active2mA/function1: clear inherited GPIO
   // output enable and drive-strength fields as well as mux/pull. The
   // SoundWire peripheral owns direction; a prior GPIO output must not
   // keep driving the RX data lane while commands on data0 still work.
   lpi.w(pins[i]*0x1000,(old&~0x3ffu)|(1u<<2)|(i?2u:0u));
   lpi.w(pins[i]*0x1000+4,0);
   if(pins[i]==2)micData1PinAfter=lpi.r(pins[i]*0x1000);
   slewValue=(slewValue&~(3u<<shifts[i]))|(1u<<shifts[i]);
  }
  slew.w(0,slewValue);
  // Original SM8475 fs-gen sequence and VA/TX clock gates. The VA
  // register offset0x3000 is a logical regmap index; this map is its DT PA.
  IOSleep(2);mux.w(0,mux.r(0)&~2u);IOSleep(1);
  va.w(0,va.r(0)|1);va.w(4,va.r(4)|3);va.w(4,(va.r(4)&~2u)|1);va.w(0x80,va.r(0x80)|2);
  va.w(0x94,0x80u);va.w(0xa4,0x0cu);va.w(0xc0,0x02u);va.w(0xc4,0x0fu);va.w(0xc8,0x50u);va.w(0xcc,0x40u);
  for(unsigned r=0xd0;r<=0xd8;r+=4)va.w(r,(va.r(r)&~0xeeu)|0xccu);
  va.w(8,va.r(8)|2);va.w(8,va.r(8)|1);va.w(8,va.r(8)&~2u);
  va.w(0xdc,(va.r(0xdc)&~0x0fu)|0x06u);
  tx.w(0,tx.r(0)|1);tx.w(4,tx.r(4)|1);
  tx.w(0x88,0x60u);tx.w(0xa4,0x0cu);
  for(unsigned r=0xc0;r<=0xd4;r+=4)tx.w(r,0x0eu);
  tx.w(0x42c,(tx.r(0x42c)&~0x3fu)|0x0au);
  if(!swr.open(0x033b0000,0x10000))return fail(7,ENOMEM);
  version=swr.r(0);v17=version==0x01070000u;
  const unsigned depth=(swr.r(0x100)>>10)&31;
  if(!depth)return fail(7,ENODEV);writeDepth=depth;
  if(!v17&&(version>>24)!=2)return fail(7,EPROTONOSUPPORT);
  if(v17){fifoStatus=0x328;readCommand=0x320;readFifo=0x334;}
  stage=8;
  swr.w(8,1);IOSleep(1);swr.w(0x101c,(1u<<3)|7u);swr.w(0x500,1);
  swr.w(0x1048,(swr.r(0x1048)&~(0x1fu<<17))|(0x1fu<<17));
  swr.w(0x18,1);
  if(v17) {
   // Nothing SM8475 CONFIG_SWRM_VER_1P7: CPU1 command FIFO/interrupt
   // offsets differ from the SM8550 v2 layout. CPU execution env1.
   swr.w(0x314,7);swr.w(0x1044,4);swr.w(4,2);
   swr.w(0x208,0xffffffffu);swr.w(0x210,0x1dfdfdu);swr.w(0x220,4);swr.w(4,3);
   for(unsigned i=0;i<200;i++){if(swr.r(0x14)&1u)break;IOSleep(1);}
   swr.w(0x314,swr.r(0x314)|0x80000000u);
  }else {
   swr.w(0x5060,1);swr.w(0x314,7u|(1u<<31));swr.w(4,1);swr.w(4,2);
   swr.w(0x5008,0xffffffffu);swr.w(0x5004,0x1ffffu);swr.w(4,3);
   if(!wait(swr,0x5064,1,1,500))return fail(8,ETIMEDOUT);
  }
  stage=9;unsigned status=0;
  for(unsigned i=0;i<200;i++) {
   status=swr.r(0x1090);
   for(unsigned n=1;n<12;n++)if((status>>(2*n))&3) {
    const uint64_t id=uint64_t(swr.r(0x530+8*n))|(uint64_t(swr.r(0x534+8*n))<<32);
    // Actual DTS reg=<0x0d 0x01170223>. Do not configure another slave.
    if((id&0xffffffffffffull)==0x000d01170223ull){device=n;hardwareId=id;break;}
   }
   if(device)break;IOSleep(5);
  }
  if(!device)return fail(9,ENODEV);
  uint8_t first=0,second=0;if(!read(0x50,first)||!read(0x51,second))return fail(10,EIO);
  identity=first|(unsigned(second)<<8);stage=11;
  IOLog("Pong WCD938: actual codec enumerated TXmaster=%x version=%x device=%u identity=%x; analog/capture route not yet published\n",0x033b0000,version,device,identity);
  return true;
 }
} pongWcd;
