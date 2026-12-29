/* SPDX-License-Identifier: GPL-2.0-only
 * Pong eUSB2 board sequence adapted from NothingOSS SM8475
 * drivers/usb/phy/phy-msm-snps-eusb2.c and repeater-i2c-eusb2.c.
 * Copyright (c) 2021-2022, Qualcomm Innovation Center, Inc.
 * Rail names, QUP5, NXP parameters and addresses are Pong REC DT values.
 * Included inside PongUsb after Map; no dependence on a WLAN consumer.
 */
static Map usbDb,usbPhy,usbRepeaterBus,usbPins;
static Map repeaterPmicCore,repeaterPmicConfig,repeaterPmicObserver,repeaterPmicChannel;
static GeniI2c repeater;
static bool boardRepeaterReady;
static constexpr unsigned UsbPowerDomain = 0x49004;
static constexpr unsigned Usb2PhyReset = 0x22000;
static constexpr unsigned UsbClocks[] = {0x49018,0x49020,0x49024,0x49084,0x49088,0x9c00c};
struct Qup5Owner {
 bool locked;
 Qup5Owner():locked(pong_qup5_lock()){}
 ~Qup5Owner(){if(locked)pong_qup5_unlock();}
};
static uint64_t phyNow() {
 uint64_t ns=0;absolutetime_to_nanoseconds(mach_absolute_time(),&ns);return ns/1000000;
}
static bool phyFail(const char *reason) {IOLog("PongUSB: board PHY unavailable: %s\n",reason);return false;}
static bool phyWait(Map &m,unsigned off,uint32_t mask,uint32_t value,unsigned ms) {
 const uint64_t end=phyNow()+ms;
 do{if((m.r(off)&mask)==value)return true;IOSleep(1);}while(phyNow()<end);return false;
}
static bool phyMask(unsigned off,uint32_t mask,uint32_t value) {
 usbPhy.w(off,(usbPhy.r(off)&~mask)|(value&mask));return (usbPhy.r(off)&mask)==(value&mask);
}
static bool repeaterTransfer(bool read,uint8_t reg,uint8_t value=0,uint8_t *out=nullptr) {
 if(read?geni_i2c_start_read(&repeater,reg):geni_i2c_start_write(&repeater,reg,value))return false;
 for(unsigned phase=0;phase<3;phase++) {
  const uint64_t end=phyNow()+20;
  do{int result=geni_i2c_poll(&repeater);
   if(result==GeniDone){if(out)*out=repeater.data;return true;}
   if(result==GeniFailed)return false;IODelay(20);
  }while(phyNow()<end);
  if(geni_i2c_timeout(&repeater)!=GeniPending)break;
 }
 return false;
}
static bool programRepeaterTuning() {
 const uint8_t params[][2]={{6,0x40},{7,0x22},{8,0x64}};
 for(const auto &param:params) {
  uint8_t got=0;
  if(!repeaterTransfer(false,param[0],param[1])||!repeaterTransfer(true,param[0],0,&got)||got!=param[1])
   return false;
 }
 return true;
}
static bool programEusb2Phy() {
 if((gcc.r(Usb2PhyReset)&1u)||(gcc.r(0x7a000)&1u))return phyFail("eUSB2/AHB reset still asserted");
 if(!usbPhy.open(0x88e3000,0x1000))return phyFail("eUSB2 mapping");
 const unsigned program[][3]={
  {0x94,2,2},{0x50,2,2},{0x54,9,9},{0x130,4,4},{0x98,0x40,0},{0xb8,1,1},
  {0x54,0x70,0},{0x5c,0xff,0x90},{0x60,0xf,1},{0x60,0xf0,0},
  {0x58,0xfe,2},{0x68,0xfc,0x20},{0x68,3,1},{0x6c,0x1f,0x10},
  {0x70,7,0},{0x6c,0xc0,0x40},{0x64,0x10,0x10},{0x64,0xc,0xc},
  {0x7c,0x07,0x00},{0x7c,0x60,0x40},{0x7c,0x18,0x08},{0x78,0x38,0x18},{0x78,0xc0,0x00},
  {0x3c,1,1},{0x54,2,2},{0x54,4,0},{0x50,2,0},{0x64,8,0}
 };
 for(const auto &write:program)if(!phyMask(write[0],write[1],write[2]))return phyFail("eUSB2 program did not latch");
 IOSleep(2);
 return true;
}
static bool prepareRepeaterBusLocked() {
 if(!gcc.open(0x100000,0xa0000))return phyFail("GCC mapping");
 gcc.w(0x62008,gcc.r(0x62008)|(1u<<6)|(1u<<7)|(1u<<15));
 const unsigned qupClocks[]={0x27004u,0x27008u,0x27610u};
 for(unsigned off:qupClocks) {
  // BRANCH_HALT_VOTED: HWCG may keep CLK_OFF set while idle. The branch
  // opens on a bus request, as on the working Pong amp QUP owner. Requiring
  // CLK_OFF=0 rejects a valid 0x80000002 AHB clock (seen in REC).
  bool available=false;
  const uint64_t end=phyNow()+100;
  do{unsigned value=gcc.r(off);if(!(value&(1u<<31))||(value&2u)){available=true;break;}IOSleep(1);}while(phyNow()<end);
  if(!available){IOLog("PongUSB: QUP clock off=%x value=%x vote=%x\n",off,gcc.r(off),gcc.r(0x62008));return phyFail("repeater QUP clock did not run");}
 }
 if((gcc.r(0x62008)&((1u<<6)|(1u<<7)|(1u<<15)))!=((1u<<6)|(1u<<7)|(1u<<15)))return phyFail("QUP5 vote did not latch");
 if(!usbRepeaterBus.open(0x994000,0x4000))return phyFail("QUP5 mapping");
 // Wait briefly if the shared QUP5 engine (AW20036/PTN3222) is finishing a transfer.
 if(!phyWait(usbRepeaterBus,0x40,3u,0u,20))return phyFail("QUP5 transaction still active");
 if(((usbRepeaterBus.r(GENI_FW_REVISION)>>8)&255)!=GENI_PROTO_I2C)return phyFail("QUP5 is not running the I2C firmware");
 // Pong DT/cape pinctrl: QUP5 on GPIO206/207, function1, pull-up/2mA.
 if(!usbPins.open(0xf100000,0xd0000))return phyFail("QUP5 pin mapping");
 const unsigned pins[]={206,207};
 for(unsigned pin:pins) {
  unsigned off=pin*0x1000,old=usbPins.r(off),cfg=(old&~0x3ffu)|3u|(1u<<2);
  if(old&(1u<<11))cfg|=1u<<12;
  usbPins.w(off,cfg);if((usbPins.r(off)&0x3ffu)!=(cfg&0x3ffu))return phyFail("QUP5 pad did not latch");
 }
 // Match the real DFS table's XO/19.2MHz level, never guess a perf index.
 unsigned level=0xff;
 for(unsigned i=0;i<8;i++){unsigned cfg=gcc.r(0x27618+0x1c+4*i);if(((cfg>>8)&7)==0&&((cfg>>12)&3)==0&&(cfg&31)<=1){level=i;break;}}
 if(level==0xff)return phyFail("QUP5 has no 19.2MHz DFS level");
 usbRepeaterBus.w(0x28,usbRepeaterBus.r(0x28)|0x7f);usbRepeaterBus.w(0xe30,usbRepeaterBus.r(0xe30)|15);
 usbRepeaterBus.w(0x24,0x7f);usbRepeaterBus.w(0x20,1);usbRepeaterBus.w(0xe18,0);
 usbRepeaterBus.w(0x7c,level);usbRepeaterBus.w(GENI_CLK_CFG,0x21);
 usbRepeaterBus.w(GENI_SCL_COUNTERS,(5u<<20)|(11u<<10)|22);
 GeniIo io={[](void *,uint32_t o){return usbRepeaterBus.r(o);},
            [](void *,uint32_t o,uint32_t v){usbRepeaterBus.w(o,v);},nullptr};
 unsigned configuration=0;
 if(geni_i2c_prepare(&repeater,&io,0x4f,&configuration)) {
  IOLog("PongUSB: QUP5 inherited protocol/timing=%x\n",configuration);return phyFail("repeater I2C firmware/timing unavailable");
 }
 return true;
}

static bool prepareBoardPhy(bool retainPhy=false) {
 if(!gcc.open(0x100000,0xa0000)||!usbDb.open(0x80860000,0x20000))return phyFail("GCC/cmd-db mapping");
 auto *copy=(uint8_t *)IOMallocData(0x20000);if(!copy)return phyFail("cmd-db copy");
 for(unsigned off=0;off<0x20000;off+=4){uint32_t word=usbDb.r(off);memcpy(copy+off,&word,4);}
 // Retain actual USB supplies. Shared votes are never lowered on an optional
 // failure. VRM uses mV, enable +4, mode +8, as on Pong's other consumers.
 struct Rail{const char *name;unsigned mv,address;};
 Rail rails[]={{"ldob5",880,0},{"ldoc10",1200,0},{"smpb10",1800,0},{"ldob2",3075,0}};
 bool ok=true;
 for(auto &rail:rails) {
  QcomRpmhResource resource={};
  if(qcom_cmd_db_find(copy,0x20000,rail.name,&resource)||!resource.address){ok=false;break;}
  rail.address=resource.address;
 }
 QcomRpmhResource xo={};
 if(ok)ok=!qcom_cmd_db_find(copy,0x20000,"xo.lvl",&xo)&&xo.address;
 IOFreeData(copy,0x20000);if(!ok)return phyFail("actual USB regulator/XO descriptor missing");
 // Only this optional USB worker waits. A late RPMh completion is retained
 // by the shared owner and retired before a retry; no voltage is assumed,
 // no active request/DMA is overwritten, and acknowledged rails stay on.
 unsigned attempts=0;uint32_t failedAddress=0,failedValue=0;
 const uint64_t deadline=phyNow()+(retainPhy?5000:60000);
 do {
  ok=true;++attempts;
  for(const auto &rail:rails) {
   const uint32_t offsets[]={8,0,4},values[]={7,rail.mv,1};
   for(unsigned step=0;step<3;step++)if(!pong_rpmh_vote(rail.address+offsets[step],values[step])) {
    failedAddress=rail.address+offsets[step];failedValue=values[step];ok=false;break;
   }
   if(!ok)break;
  }
  if(ok&&!pong_rpmh_vote(xo.address,3)){ok=false;failedAddress=xo.address;failedValue=3;}
  if(ok)break;
  if(attempts==1)IOLog("PongUSB: real power vote pending address=%x value=%u; bounded prerequisite retry, controller not touched\n",failedAddress,failedValue);
  IOSleep(100);
 }while(phyNow()<deadline);
 if(!ok){IOLog("PongUSB: power prerequisite timeout attempts=%u address=%x value=%u\n",attempts,failedAddress,failedValue);return phyFail("real USB regulator/XO request not completed");}
 IOLog("PongUSB: actual regulator/XO requests completed attempts=%u; proceeding to PHY\n",attempts);
 IOSleep(2);
 // No DWC3 read before its power domain and every required bus/UTMI clock.
 gcc.w(UsbPowerDomain,gcc.r(UsbPowerDomain)&~1u);
 if(!phyWait(gcc,UsbPowerDomain,1u<<31,1u<<31,100))return phyFail("USB30 GDSC did not power on");
 for(unsigned off:UsbClocks) {
  gcc.w(off,gcc.r(off)|1u);
  if(!phyWait(gcc,off,0x80000001u,1u,100))return phyFail("USB bus/ref clock did not run");
 }
 // QUP0 SE5 is shared on Pong. Reuse its I2C microcode and leave all other
 // engines/pins alone: the Type-C switch is another device on this bus.
 Qup5Owner busOwner;
 if(!busOwner.locked)return phyFail("shared QUP5 owner unavailable");
 if(!prepareRepeaterBusLocked())return false;
 // An actual NXP response proves its inherited PM8350c GPIO7 reset has
 // released. Do not use guessed SPMI writes to force somebody else's GPIO.
 uint8_t revision=0,id[3]={};
 if(!repeaterTransfer(true,0x13,0,&revision)||!repeaterTransfer(true,0x14,0,&id[0])||
    !repeaterTransfer(true,0x15,0,&id[1])||!repeaterTransfer(true,0x16,0,&id[2])||
    ((!id[0]&&!id[1]&&!id[2])||(id[0]==255&&id[1]==255&&id[2]==255)))
  return phyFail("NXP repeater not responding; reset remains unowned");
 if(!programRepeaterTuning())return phyFail("NXP DT parameter rejected");
 boardRepeaterReady=true;
 if(retainPhy)return true;
 if(!programEusb2Phy())return false;
 IOLog("PongUSB: real Pong eUSB2/NXP board power ready revision=%x id=%x:%x:%x\n",revision,id[0],id[1],id[2]);
 return true;
}

static bool readRepeaterStatusLocked(uint8_t &deviceStatus,uint8_t &linkStatus)
{
 if(!prepareRepeaterBusLocked())return false;
 return repeaterTransfer(true,0x0f,0,&deviceStatus) &&
        repeaterTransfer(true,0x10,0,&linkStatus);
}

static bool readRepeaterStatus(uint8_t &deviceStatus,uint8_t &linkStatus)
{
 Qup5Owner busOwner;
 return busOwner.locked && readRepeaterStatusLocked(deviceStatus,linkStatus);
}

static bool pulseRepeaterReset(bool &releasedHigh)
{
 releasedHigh=false;
 constexpr unsigned ResetPpid=0x28e, Type=0x04, Subtype=0x05, Mode=0x40, Output=0x44, Enable=0x46;
 if(!repeaterPmicCore.open(0xc400000,0x3000) || !repeaterPmicConfig.open(0xc42d000,0x4000))
  return false;
 const unsigned version=repeaterPmicCore.r(0), count=repeaterPmicCore.r(4)&0x7ff;
 if(version<0x70000000 || version>=0x80000000 || !count || count>1024)return false;
 unsigned apid=0;
 for(;apid<count;++apid)
  if(((repeaterPmicCore.r(0x2000+4*apid)>>8)&0xfff)==ResetPpid &&
     (repeaterPmicConfig.r(4*apid)&7)==0)break;
 if(apid==count || !repeaterPmicObserver.open(0xc440000,0x8000) ||
    !repeaterPmicChannel.open(0xc500000+uint64_t(apid)*4096,4096))return false;
 const unsigned observer=apid*0x20;
 auto read=[&](unsigned reg,uint8_t &value) {
  repeaterPmicObserver.w(observer,(1u<<27)|(reg<<4));
  if(!phyWait(repeaterPmicObserver,observer+8,1,1,20) ||
     (repeaterPmicObserver.r(observer+8)&15)!=1)return false;
  value=repeaterPmicObserver.r(observer+0x18);
  return true;
 };
 uint8_t type=0,subtype=0,mode=0,output=0,enable=0;
 if(!read(Type,type) || !read(Subtype,subtype) || !read(Mode,mode) ||
    !read(Output,output) || !read(Enable,enable))return false;
 if(type!=0x10 || subtype<0x10 || subtype>0x15 || (mode&3)==0 ||
    (mode&3)==3 || !(enable&0x80)) {
  IOLog("Pong USB host: PM8350C GPIO7 reset not inherited type=%#x:%#x mode=%#x out=%#x en=%#x\n",
        type,subtype,mode,output,enable);
  return false;
 }
 auto write=[&](uint8_t value,uint32_t &statusOut,uint8_t &actualOut) {
  statusOut=0xff;actualOut=0xff;
  repeaterPmicChannel.w(0x10,value);
  repeaterPmicChannel.w(0,Output<<4);
  if(!phyWait(repeaterPmicChannel,8,1,1,20))return false;
  statusOut=repeaterPmicChannel.r(8)&15;
  if(statusOut!=1)return false;
  if(!read(Output,actualOut))return false;
  return actualOut==value;
 };
 const uint8_t softwareHigh=(output&~0x8fu)|0x80u;
 uint32_t st=0;uint8_t val=0;
 if(output!=softwareHigh && !write(softwareHigh,st,val))return false;
 uint32_t assertSt=0,releaseSt=0;uint8_t assertVal=0xff,releaseVal=0xff;
 const bool asserted=write(softwareHigh&~0x80u,assertSt,assertVal);
 IOSleep(2);
 // Always retry releasing GPIO7 HIGH so PTN3222 is never left held in reset.
 bool released=false;
 for(unsigned attempt=0;attempt<3;++attempt) {
  released=write(softwareHigh,releaseSt,releaseVal);
  if(released)break;
  IOSleep(5);
 }
 releasedHigh=released;
 IOSleep(15);
 IOLog("Pong USB host: PM8350C GPIO7 reset orig=%#x assert=%d(st=%u,v=%#x) release=%d(st=%u,v=%#x)\n",
       output,asserted,assertSt,assertVal,released,releaseSt,releaseVal);
 return asserted && released;
}

static bool waitRepeaterAutoLocked(unsigned timeoutMs)
{
 constexpr uint8_t LinkControl=0x02, Revision=0x13;
 const uint64_t deadline=phyNow()+timeoutMs;
 do {
  if(phyWait(usbRepeaterBus,0x40,3u,0u,10)) {
   uint8_t revision=0,mode=0xff;
   if(repeaterTransfer(true,Revision,0,&revision) && revision && revision!=0xff &&
      repeaterTransfer(true,LinkControl,0,&mode)) {
    if(mode!=0) {
     (void)repeaterTransfer(false,LinkControl,0);
     IOSleep(2);
     mode=0xff;
     (void)repeaterTransfer(true,LinkControl,0,&mode);
    }
    if(!mode) {
     return programRepeaterTuning() || phyFail("NXP tuning did not restore after reset");
    }
   }
  }
  IOSleep(5);
 }while(phyNow()<deadline);
 IOLog("Pong USB host: NXP wait timeout error=%u irq=%#x bus=%#x\n",
       repeater.error,repeater.error_status,usbRepeaterBus.r(0x40));
 return false;
}

static bool resetRepeaterForRoleChangeLocked()
{
 constexpr uint8_t ResetControl=0x01;
 if(!boardRepeaterReady)return phyFail("NXP role-change reset unavailable");
 if(!prepareRepeaterBusLocked())return false;

 // Fast path: if PTN3222 is already responding and not stuck in Device role (1),
 // keep automatic dual-role operation without a disruptive reset pulse.
 uint8_t devSt=0,linkSt=0,rev=0,mode=0xff;
 if(repeaterTransfer(true,0x13,0,&rev) && rev && rev!=0xff &&
    repeaterTransfer(true,0x0f,0,&devSt) &&
    repeaterTransfer(true,0x10,0,&linkSt) &&
    repeaterTransfer(true,0x02,0,&mode)) {
  if((devSt&3u)!=1u && !mode) {
   return programRepeaterTuning() || phyFail("NXP tuning failed");
  }
  if(mode!=0) {
   (void)repeaterTransfer(false,0x02,0);
   IOSleep(2);
  }
 }

 // Try hardware reset pulse first; only fall back to I2C soft reset if hardware
 // reset did not recover the repeater cleanly.
 bool releasedHigh=false;
 const bool hwReset=pulseRepeaterReset(releasedHigh);
 if(hwReset || releasedHigh) {
  if(prepareRepeaterBusLocked() && waitRepeaterAutoLocked(200))return true;
 }
 if(prepareRepeaterBusLocked()) {
  const bool acknowledged=repeaterTransfer(false,ResetControl,1);
  IOLog("Pong USB host: NXP soft reset ack=%d GENI error=%u irq=%#x\n",
        acknowledged,repeater.error,acknowledged?0:repeater.error_status);
  IOSleep(10);
  if(prepareRepeaterBusLocked() && waitRepeaterAutoLocked(200))return true;
 }
 return phyFail("NXP did not return to automatic mode");
}

static bool resetRepeaterForRoleChange()
{
 Qup5Owner busOwner;
 if(!busOwner.locked)return phyFail("shared QUP5 owner unavailable");
 return resetRepeaterForRoleChangeLocked();
}

static bool hostPhyPowered()
{
 if(!boardRepeaterReady && !prepareBoardPhy(true))return false;
 if(!(gcc.r(UsbPowerDomain)&(1u<<31)))return phyFail("USB30 GDSC off at Host handoff");
 for(unsigned clock:UsbClocks)
  if(!phyWait(gcc,clock,0x80000001u,1u,100))return phyFail("USB clock off at Host handoff");
 uint8_t deviceStatus=0,linkStatus=0;
 bool ok=false;
 {
  Qup5Owner busOwner;
  if(!busOwner.locked)return phyFail("shared QUP5 owner unavailable");
  ok=readRepeaterStatusLocked(deviceStatus,linkStatus);
  if(!ok) {
   IOLog("Pong USB host: NXP status read failed error=%u irq=%#x; attempting recovery\n",
         repeater.error,repeater.error_status);
   if(resetRepeaterForRoleChangeLocked()) {
    ok=readRepeaterStatusLocked(deviceStatus,linkStatus);
   }
  }
 }
 if(!ok)return phyFail("NXP repeater status unavailable");
 IOLog("Pong USB host: board power ready, NXP device=%#x link=%#x\n",deviceStatus,linkStatus);
 return true;
}

static bool reinitializeHostPhy()
{
 const uint32_t initial=gcc.r(Usb2PhyReset);
 if(initial&1u)return phyFail("eUSB2 reset already owned");
 gcc.w(Usb2PhyReset,initial|1u);
 IODelay(125);
 gcc.w(Usb2PhyReset,initial);
 return programEusb2Phy();
}
