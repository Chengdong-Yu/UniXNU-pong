/* Pong SM8475 PMIC keys. Observer sampling adapted from HackiOS
 * redwood_buttons.c (APSL 2.0) and NothingOSS spmi-pmic-arb.c register layouts.
 * Only Linux-owned key interrupt registers are written. No display/GPU dependency. */
#include "PongInput.h"
#include "PongButtonCodes.h"
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <libkern/libkern.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <sys/systm.h>
extern vm_offset_t ml_io_map(vm_offset_t,vm_size_t);
extern kern_return_t thread_terminate(thread_t);
static vm_offset_t core,cnfg,observer,channels_base,pdc;
static volatile uint32_t irq_events;
static bool irq_mode;
extern int armcpu_spi_attach(uint32_t,bool,void (*)(void *),void *,uint32_t *,uint64_t *);

static bool v7;
static uint32_t channels;
struct peripheral {uint16_t ppid,channel;bool found;};
static struct peripheral pon={.ppid=0x013},pin={.ppid=0x18d};
struct key {bool usable,live,last,down;uint32_t code;};
static struct key keys[3]={{.code=PONG_BUTTON_POWER},{.code=PONG_BUTTON_VOLUME_UP},
    {.code=PONG_BUTTON_VOLUME_DOWN}};
static uint32_t rd(vm_offset_t a) {return *(volatile uint32_t *)a;}
static void wr(vm_offset_t a,uint32_t v) {*(volatile uint32_t *)a=v;__asm__ volatile("dsb sy":::"memory");}

static bool property(DTEntry e,const char *name,void *out,unsigned size)
{
    const void *p=NULL;unsigned n=0;
    if (SecureDTGetProperty(e,name,&p,&n)!=kSuccess || n!=size) return false;
    memcpy(out,p,size);return true;
}

static bool configuration(void)
{
    DTEntry e;uint64_t c=0,n=0,o=0;uint32_t ee=~0u,a=0,b=0;
    if (SecureDTLookupEntry(NULL,"/arm-io/pong-buttons",&e)!=kSuccess ||
        !property(e,"core-base",&c,8) || !property(e,"cnfg-base",&n,8) ||
        !property(e,"observer-base",&o,8) || !property(e,"ee",&ee,4) ||
        !property(e,"pon-ppid",&a,4) || !property(e,"volume-up-ppid",&b,4) ||
        c!=0xc400000 || n!=0xc42d000 || o!=0xc440000 || ee!=0 || a!=pon.ppid || b!=pin.ppid)
        return false;
    core=ml_io_map(c,0x3000);cnfg=ml_io_map(n,0x4000);observer=ml_io_map(o,0x80000);
    return core && cnfg && observer;
}

static void find_channel(struct peripheral *p)
{
    for (uint32_t i=0;i<channels;i++) {
        uint32_t map=rd(core+(v7?0x2000:0x900)+4*i);
        if (!map || ((map>>8)&0xfff)!=p->ppid) continue;
        unsigned owner=rd(cnfg+(v7?0:0x700)+4*i)&7;
        if (!p->found || owner==0) {p->found=true;p->channel=(uint16_t)i;}
    }
}

static bool read_registers(const struct peripheral *p,uint8_t reg,uint8_t *out,unsigned count)
{
    if (!p->found || !count || count>8) return false;
    vm_offset_t ch=observer+(v7?0x20UL:0x80UL)*p->channel;
    uint64_t limit=0;clock_interval_to_deadline(2000,NSEC_PER_USEC,&limit);
    /* Extended-read-long observer command; this never writes a PMIC register. */
    wr(ch,(1u<<27)|((uint32_t)reg<<4)|(count-1));
    uint32_t status;
    do {status=rd(ch+8);} while (!(status&1) && mach_absolute_time()<limit);
    if ((status&0xf)!=1) return false;
    uint32_t data[2]={rd(ch+0x18),count>4?rd(ch+0x1c):0};
    for (unsigned i=0;i<count;i++) out[i]=(uint8_t)(data[i/4]>>(8*(i%4)));
    return true;
}

/* Pong live DT: PDC pin 1 -> GIC SPI481; PMK8350 PON bits7/6,
 * PM8350 GPIO6 (PPID18d) bit0. The interrupt wakes the worker only;
 * SPMI commands and HID queueing run in thread context. */
static void key_irq(void *context)
{
    (void)context;
    /* Mask until the owner has read and acknowledged the peripheral. */
    uint32_t cfg=rd(pdc+0x114);
    if(rd(pdc+0x1000)>=0x30200)wr(pdc+0x114,cfg&~8u);
    else wr(pdc+0x10,rd(pdc+0x10)&~2u);
    __atomic_fetch_add(&irq_events,1u,__ATOMIC_RELEASE);
    thread_wakeup((event_t)&irq_events);
}
static bool peripheral_write(const struct peripheral *p,uint8_t reg,uint8_t value)
{
    vm_offset_t ch=channels_base+0x1000UL*p->channel;
    wr(ch+0x10,value);wr(ch,((uint32_t)reg<<4));
    uint64_t limit;clock_interval_to_deadline(2000,NSEC_PER_USEC,&limit);
    uint32_t status;
    do {status=rd(ch+8);}while(!(status&1)&&mach_absolute_time()<limit);
    return (status&0xf)==1;
}
static bool arm_key_irq_once(const struct peripheral *p,uint8_t bits)
{
    uint32_t map=rd(core+0x2000+4*p->channel);
    if(!(map&(1u<<24)) || (rd(cnfg+4*p->channel)&7)!=0)return false;
    uint8_t type,high,low;
    if(!read_registers(p,0x11,&type,1)||!read_registers(p,0x12,&high,1)||
       !read_registers(p,0x13,&low,1))return false;
    if(!peripheral_write(p,0x11,type|bits)||!peripheral_write(p,0x12,high|bits)||
       !peripheral_write(p,0x13,low|bits)||!peripheral_write(p,0x14,bits)||
       !peripheral_write(p,0x15,bits))return false;
    wr(channels_base+0x1000UL*p->channel+0x100,1);return true;
}
static bool arm_key_irq(const struct peripheral *p,uint8_t bits)
{
    /* Match Sheng's bounded whole-sequence retry while the PON settles. */
    for(unsigned attempt=0;attempt<4;attempt++) {
        if(arm_key_irq_once(p,bits))return true;
        if(attempt<3){uint64_t deadline;clock_interval_to_deadline(25,NSEC_PER_MSEC,&deadline);
            assert_wait_deadline((event_t)&irq_events,THREAD_UNINT,deadline);thread_block(THREAD_CONTINUE_NULL);}
    }
    return false;
}
static void acknowledge_key_irq(const struct peripheral *p,uint8_t bits)
{
    if(!p->found)return;
    vm_offset_t ch=channels_base+0x1000UL*p->channel;
    uint32_t status=rd(ch+0x104)&bits;
    if(status){wr(ch+0x108,status);(void)peripheral_write(p,0x14,(uint8_t)status);}
}
static void disable_irqs(void)
{
    if(!irq_mode)return;
    if(rd(pdc+0x1000)>=0x30200)wr(pdc+0x114,rd(pdc+0x114)&~8u);
    else wr(pdc+0x10,rd(pdc+0x10)&~2u);
    (void)peripheral_write(&pon,0x16,0xc0);
    (void)peripheral_write(&pin,0x16,1);
    irq_mode=false;
}
static bool enable_irqs(void)
{
    if(!v7 || !pon.found || !pin.found)return false;
    /* Confirm ownership before touching each channel's write window. */
    for(unsigned i=0;i<2;i++) {
        struct peripheral *p=i?&pin:&pon;
        if(!(rd(core+0x2000+4*p->channel)&(1u<<24)) ||
           (rd(cnfg+4*p->channel)&7)!=0)return false;
    }
    channels_base=ml_io_map(0xc500000,0x400000);
    pdc=ml_io_map(0xb220000,0x2000);
    if(!channels_base||!pdc)return false;
    int result=-1;
    for(unsigned attempt=0;attempt<120 && result;attempt++) {
        result=armcpu_spi_attach(32+481,false,key_irq,NULL,NULL,NULL);
        if(result){uint64_t d;clock_interval_to_deadline(100,NSEC_PER_MSEC,&d);
            assert_wait_deadline((event_t)&irq_events,THREAD_UNINT,d);thread_block(THREAD_CONTINUE_NULL);}
    }
    if(result)return false;
    if(!arm_key_irq(&pon,0xc0)||!arm_key_irq(&pin,1)) {
        (void)peripheral_write(&pon,0x16,0xc0);
        (void)peripheral_write(&pin,0x16,1);return false;
    }
    const uint32_t pdc_version=rd(pdc+0x1000);
    /* PDC before3.2 owns enable in a separate bank. This is a versioned
     * register contract, not a dependency on Sheng's newer PDC version. */
    wr(pdc+0x114,pdc_version>=0x30200?12u:4u);
    if(pdc_version<0x30200)wr(pdc+0x10,rd(pdc+0x10)|2u);
    printf("Pong keys: owned PMIC interrupts on SPI481; coherent consumer transitions\n");
    return true;
}
static void look(struct key *k,bool down)
{
    k->last=down;
    if (!k->usable) return;
    if (!k->live) {if (!down) k->live=true;return;}
    if (k->down==down) return;
    k->down=down;
    static unsigned logged;
    if (logged<12) {
        ++logged;
        printf("Pong keys: physical key %u state=%u\n",k->code,down);
    }
    pong_input_contact(down?PONG_BUTTON_DOWN:PONG_BUTTON_UP,k->code,0,0,mach_absolute_time());
}

static void keys_thread(__unused void *arg,__unused wait_result_t result)
{
    if (!configuration()) {printf("Pong keys: missing/incompatible DT; SKIP\n");goto out;}
    uint32_t arbiter_version=rd(core);
    if (arbiter_version<0x50000000 || arbiter_version>=0x80000000) {
        printf("Pong keys: unsupported arbiter version %x; SKIP\n",arbiter_version);goto out;
    }
    v7=arbiter_version>=0x70000000;channels=rd(core+4)&0x7ff;
    if (!channels || channels>(v7?1024u:512u)) {
        printf("Pong keys: invalid channel count %u; SKIP\n",channels);goto out;
    }
    find_channel(&pon);find_channel(&pin);
    uint8_t id[2],state=0,c[8];
    if (read_registers(&pon,4,id,2) && id[0]==1 && id[1]==9 &&
        read_registers(&pon,0x10,&state,1)) {
        keys[0].usable=keys[2].usable=true;
        keys[0].last=(state&0x80)!=0;keys[2].last=(state&0x40)!=0;
    }
    if (read_registers(&pin,4,id,2) && id[0]==0x10 && id[1]>=0x10 && id[1]<=0x13 &&
        read_registers(&pin,0x40,c,8) && (c[0]&3)==0 && (c[2]&7)<4 && (c[6]&0x80) &&
        read_registers(&pin,0x10,&state,1)) {
        keys[1].usable=true;keys[1].last=(state&1)==0;
    }
    if (!(keys[0].usable || keys[1].usable)) {
        printf("Pong keys: no verified input peripheral; SKIP\n");goto out;
    }
    pong_input_source_ready(1);
    for (unsigned i=0;i<3;i++) keys[i].live=keys[i].usable && !keys[i].last;
    printf("Pong keys: arbiter v%u channels=%u PON=%u GPIO6=%u; power=%u up=%u down=%u\n",
        v7?7:5,channels,pon.channel,pin.channel,keys[0].usable,keys[1].usable,keys[2].usable);
    irq_mode=enable_irqs();
    printf("Pong keys: real peripheral IRQ mode=%u PDC=%x; bounded2ms read fallback when unavailable\n",irq_mode,pdc?rd(pdc+0x1000):0);
    unsigned readFailures[2]={0,0},irq_burst=0;uint64_t irq_window=mach_absolute_time();
    uint32_t irq_counted=__atomic_load_n(&irq_events,__ATOMIC_ACQUIRE);
    for (;;) {
        /* Capture before ACK/read: an IRQ during either operation must
         * prevent the following sleep, not become the new baseline. */
        uint32_t seen=__atomic_load_n(&irq_events,__ATOMIC_ACQUIRE);
        bool ponGood=false,pinGood=false;
        if(irq_mode) {
            uint64_t elapsed=0;absolutetime_to_nanoseconds(mach_absolute_time()-irq_window,&elapsed);
            if(elapsed>=NSEC_PER_SEC){irq_burst=0;irq_window=mach_absolute_time();}
            /* Count actual IRQ arrivals, not safety-poll iterations. */
            const uint32_t arrivals=seen-irq_counted;irq_counted=seen;
            if(arrivals>128 || irq_burst>128-arrivals) {disable_irqs();
                printf("Pong keys: shared interrupt remained pending; use bounded read fallback\n");}
            else irq_burst+=arrivals;
        }
        if(irq_mode) {
            acknowledge_key_irq(&pon,0xc0);acknowledge_key_irq(&pin,1);
        }
        if (keys[0].usable) {
            if (read_registers(&pon,0x10,&state,1)) {
                ponGood=true;look(&keys[0],(state&0x80)!=0);look(&keys[2],(state&0x40)!=0);
            }
        }
        if (keys[1].usable) {
            if (read_registers(&pin,0x10,&state,1)) {pinGood=true;look(&keys[1],(state&1)==0);}
        }
        const bool observed[2]={ponGood,pinGood};
        const bool required[2]={keys[0].usable,keys[1].usable};
        for(unsigned peripheral=0;peripheral<2;peripheral++) {
            if(!required[peripheral] || observed[peripheral])readFailures[peripheral]=0;
            else if(readFailures[peripheral]!=~0u)++readFailures[peripheral];
            if(readFailures[peripheral]!=8)continue;
            /* A GPIO6 read loss must not cancel valid PON Power/Resin
             * reports. Each physical peripheral owns its own validity. */
            disable_irqs();
            for(unsigned i=0;i<3;i++)if((peripheral==0 && i!=1) || (peripheral==1 && i==1)) {
                if(keys[i].down)pong_input_contact(PONG_BUTTON_UP,keys[i].code,0,0,mach_absolute_time());
                keys[i].down=false;keys[i].live=false;
            }
            printf("Pong keys: peripheral%u observation lost; cancel only its held reports, retain physical recovery\n",peripheral);
        }
        if(!ponGood && !pinGood) {
            uint64_t retry;clock_interval_to_deadline(20,NSEC_PER_MSEC,&retry);
            assert_wait_deadline((event_t)keys,THREAD_UNINT,retry);thread_block(THREAD_CONTINUE_NULL);
            continue;
        }
        /* PMIC hardware owns debounce. As Sheng does, report each real
         * sampled transition without a second software confirmation. */
        if(irq_mode) {
            /* Keep IRQ wake as primary. A missed/coalesced edge must not
             * hide an entire ordinary short press between64ms samples. */
            assert_wait_timeout((event_t)&irq_events,THREAD_UNINT,8,NSEC_PER_MSEC);
            if(rd(pdc+0x1000)>=0x30200)wr(pdc+0x114,rd(pdc+0x114)|8u);
            else wr(pdc+0x10,rd(pdc+0x10)|2u);
            if(seen!=__atomic_load_n(&irq_events,__ATOMIC_ACQUIRE))clear_wait(current_thread(),THREAD_AWAKENED);
            else thread_block(THREAD_CONTINUE_NULL);
        } else {
            uint64_t deadline;clock_interval_to_deadline(2,NSEC_PER_MSEC,&deadline);
            assert_wait_deadline((event_t)keys,THREAD_UNINT,deadline);thread_block(THREAD_CONTINUE_NULL);
        }
    }
out:
    disable_irqs();
    thread_terminate(current_thread());
}

void pong_macos_buttons_start(void)
{
    uint32_t enabled=1;thread_t t;
    PE_parse_boot_argn("pong_buttons",&enabled,sizeof(enabled));
    if (enabled!=1) return;
    if (kernel_thread_start(keys_thread,NULL,&t)==KERN_SUCCESS) thread_deallocate(t);
}
