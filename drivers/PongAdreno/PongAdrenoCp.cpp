/* SPDX-License-Identifier: MIT */
#include "PongAdrenoCp.h"
#include "../PongPower/PongPlatformResources.h"
#include "PongAdrenoCpProfile.h"
#include "PongAdrenoZap.h"
#include "submit/NativeAdrenoSmmuContext.h"
#include "submit/NativeAdrenoCpInit.h"
#include "submit/NativeAdrenoIrq.h"
#include "submit/NativeAdrenoPwrup.h"
#include "submit/AdrenoPM4.h"
#include "submit/PongProcessVm.h"
#include "submit/NativeAdrenoClientLimits.h"
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/c++/OSSharedPtr.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>

extern "C" const uint8_t PongAdrenoSqeFirmware[],PongAdrenoZapMdt[],PongAdrenoZapCode[],PongAdrenoZapSignature[];
extern "C" const size_t PongAdrenoSqeFirmwareBytes,PongAdrenoZapMdtBytes,PongAdrenoZapCodeBytes,PongAdrenoZapSignatureBytes;
extern "C" volatile uint32_t native_adreno_wc_enabled;
extern "C" volatile uint32_t native_adreno_io_coherent;
extern "C" volatile uint32_t native_adreno_owned_coherent;
extern "C" volatile uint32_t native_adreno_walk_coherent[3];
extern "C" vm_offset_t ml_io_map_unmappable(vm_offset_t phys_addr, vm_size_t size, unsigned int flags);
extern "C" void ml_io_unmap(vm_offset_t addr, vm_size_t size);
extern "C" task_t kernel_task;
extern "C" volatile uint32_t native_adreno_coherence[8],native_adreno_wc_audit[6];
extern "C" uint64_t (*native_adreno_vm_now_us)(void);
extern "C" {uint64_t (*native_adreno_gpu_ticks)(void)=nullptr;}
extern "C" unsigned int pong_adreno_zap_reserved;
extern "C" IOReturn armcpu_spi_attach(uint32_t,bool,void (*)(void *),void *,uint32_t *,uint64_t *);
extern "C" int get_preemption_level(void);
extern "C" void native_adreno_prepare_retire();
extern "C" void native_adreno_schedule_retire();
namespace {
constexpr uint64_t iovas[]={0x100000,0x200000,0x300000,0x301000,0x302000};
constexpr size_t sizes[]={0x13000,0x8000,0x1000,0x1000,0x1000};
/* Pong DT gfx3d_user: SID0/mask0x400; gfx3d_lpac: SID1/mask0x400.
 * SQE boots LPAC before consuming the first PM4 packet. Both engines use
 * this driver's single address space; every BO and table update is then
 * visible to both. SID2/0x402 belongs to gfx3d_secure and is not leased.
 */
constexpr uint16_t gpu_sids[]={0,0x400,1,0x401};
constexpr unsigned gpu_stream_count=sizeof(gpu_sids)/sizeof(*gpu_sids);
/* Same fault bits as Sheng's ArmSmmu4KProgram. FSR[10:9] is FORMAT;
 * 0x400 denotes the long-descriptor format, not an active fault. */
constexpr uint32_t SmmuContextFaultMask=0xc00001feu;
struct Device {
    PongCpOps ops{};
    NativeAdrenoTablePages tables;
    NativeAdrenoMemory buffers[5],metadata;
    NativeAdrenoSmmuContext context;
    NativeAdrenoVm vm;
    NativeAdrenoRing ring;
    NativeAdrenoCpInit init;
    NativeAdrenoSubmit submit;
    NativeAdrenoTimer timer;
    NativeAdrenoStatus status;
    NativeAdrenoIrq irq;
    uint32_t irq_fatal=0,irq_count=0,irq_cp_status=0,irq_protect_status=0;
    uint32_t tableDrainFence=0;
    uint64_t tableDrainBegan=0;
    bool tableDrainPending=false;
    PongCpBackend backend{};
    OSSharedPtr<IOMemoryMap> zap_map;
    PongZapState zap{};
    unsigned output_bits=0;
    uint32_t alias_scratch[262144]{};
    bool prepared=false,started=false,poisoned=false,irq_attached=false;
};
Device *gpu;
static uint64_t now(void *) {uint64_t ns=0;absolutetime_to_nanoseconds(mach_absolute_time(),&ns);return ns/1000;}
static uint64_t vm_now() {return now(nullptr);}
/* Sheng's IRQ-driven wait avoids a 1ms sleep on every GPU completion. */
static int idle(void *)
{
    if(gpu->irq_attached && ml_get_interrupts_enabled() && !ml_at_interrupt_context() && !get_preemption_level()) {
        /* The fence IRQ wakes this immediately. A 100 us timeout generated
         * thousands of scheduler wakeups while a wallpaper pass ran; retain
         * a bounded 1 ms fallback for a missed/early interrupt. */
        const uint32_t before=__atomic_load_n(&gpu->irq_count,__ATOMIC_ACQUIRE);
        assert_wait_timeout(event_t(&gpu->irq_count),THREAD_UNINT,1,NSEC_PER_MSEC);
        // Close the IRQ-before-sleep window: a completion that arrived while
        // establishing the wait must not pay the whole fallback millisecond.
        if(__atomic_load_n(&gpu->irq_count,__ATOMIC_ACQUIRE)!=before)
            thread_wakeup(event_t(&gpu->irq_count));
        thread_block(THREAD_CONTINUE_NULL);
    } else IODelay(20);
    return 0;
}
static void note(const char *phase,unsigned result,uint64_t a=0,uint64_t b=0)
{gpu->ops.record(phase,result,a,b);}
static uint32_t rd(uint32_t reg) {uint32_t v=0;if(gpu->ops.registers.read32(gpu->ops.registers.cookie,reg,&v))gpu->poisoned=true;return v;}
static bool wr(uint32_t reg,uint32_t value) {return !gpu->ops.registers.write32(gpu->ops.registers.cookie,reg,value);}
static bool wr64(uint32_t reg,uint64_t value) {return wr(reg,uint32_t(value)) && wr(reg+1,uint32_t(value>>32));}
static uint32_t sr(size_t at) {uint32_t v=0;if(gpu->ops.smmu.read32(gpu->ops.smmu.cookie,at,&v))gpu->poisoned=true;return v;}
static bool sw(size_t at,uint32_t v) {return !gpu->ops.smmu.write32(gpu->ops.smmu.cookie,at,v);}
void dumpFaultContext(uint64_t installed,uint64_t ib1_base,uint32_t ib1_rem,uint64_t ib2_base,uint32_t ib2_rem);
static bool faulted()
{
    if(!gpu || gpu->poisoned)return true;
    const auto *p=gpu->context.programResult();
    uint32_t fsr=sr(p->context_offset+0x58),global=sr(0x48),irq=rd(GEN7_RBBM_INT_0_STATUS),cp=rd(GEN7_CP_HW_FAULT);
    /* Use the same CP substatus decoder as the IRQ owner. PM4 completion and
     * CP_HW_ERROR without an error cause must not destroy a working device. */
    const uint32_t cp_status=(irq&(1u<<9))?rd(GEN7_CP_INTERRUPT_STATUS):0;
    const uint32_t flags=NativeAdrenoIrq::classify(irq,cp_status);
    const uint32_t captured=__atomic_load_n(&gpu->irq_fatal,__ATOMIC_ACQUIRE);
    if((fsr&SmmuContextFaultMask) || global || (flags&NativeAdrenoIrqFatal) || cp || captured) {
        gpu->poisoned=true;gpu->status.noteFault();
        note("CP/SMMU fault; retain BOs",1,(uint64_t(fsr)<<32)|global,(uint64_t(irq|captured)<<32)|cp);
        const uint32_t cause=cp_status|__atomic_load_n(&gpu->irq_cp_status,__ATOMIC_ACQUIRE);
        const uint32_t protect=__atomic_load_n(&gpu->irq_protect_status,__ATOMIC_ACQUIRE)|
            ((cause&(1u<<4))?rd(GEN7_CP_PROTECT_STATUS):0);
        note("CP cause/protection",cause,(uint64_t(protect)<<32)|rd(GEN7_CP_BV_PROTECT_STATUS),
            (uint64_t(rd(GEN7_CP_RB_RPTR))<<32)|rd(GEN7_CP_RB_WPTR));
        if(cause&1u) {
            // Bounded records already collected before submission. Report
            // them only on a real fault, including WC handoff evidence.
            note("IB cache/DRAM",native_adreno_coherence[0],
                (uint64_t(native_adreno_coherence[1])<<32)|native_adreno_coherence[2],
                (uint64_t(native_adreno_coherence[3])<<32)|native_adreno_wc_audit[5]);
            note("IB cache audit",native_adreno_wc_audit[0],
                (uint64_t(native_adreno_wc_audit[2])<<32)|native_adreno_wc_audit[3],native_adreno_wc_audit[4]);
            const auto &ring=gpu->buffers[1];
            const auto *words=static_cast<const volatile uint32_t *>(ring.mapping());
            const uint32_t count=uint32_t(ring.bytes()/4),rptr=rd(GEN7_CP_RB_RPTR);
            if(words && count>=8 && !(count&(count-1)) && rptr<count) {
                for(unsigned line=0;line<2;++line) {
                    const uint32_t at=(rptr+count-4+line*4)&(count-1);
                    note("CP ring words at opcode fault",at,
                        (uint64_t(words[at])<<32)|words[(at+1)&(count-1)],
                        (uint64_t(words[(at+2)&(count-1)])<<32)|words[(at+3)&(count-1)]);
                }
            }
        }
        /* Nothing gen7's opcode-error callback selects SQE_STAT index1.
         * Capture once after poisoning, never on healthy submissions. */
        if(cause&(1u<<13)) {
            if(wr(GEN7_CP_BV_SQE_STAT_ADDR,1))note("BV opcode at fatal error",cause,rd(GEN7_CP_BV_SQE_STAT_DATA));
        }
        if(cause&1u) {
            if(wr(GEN7_CP_SQE_STAT_ADDR,1))note("BR opcode at fatal error",cause,rd(GEN7_CP_SQE_STAT_DATA));
        }
        if(fsr&SmmuContextFaultMask)
            note("GPU fault FAR/syndrome",fsr,(uint64_t(sr(p->context_offset+0x64))<<32)|sr(p->context_offset+0x60),
                (uint64_t(sr(p->context_offset+0x68))<<32)|sr(p->context_offset+0x6c));
        uint64_t installed=0;
        if(!gpu->ops.smmu.read64(gpu->ops.smmu.cookie,p->context_offset+0x20,&installed))
            note("GPU fault installed TTBR",unsigned(installed>>48),installed,gpu->tableDrainFence);
        // Gen7 A730 register definitions, captured only after a real fault.
        // Distinguish a bad nested IB from an unmapped shader data pointer.
        const uint32_t ib1_rem=rd(0x092a),ib2_rem=rd(0x092d);
        const uint64_t ib1_base=(uint64_t(rd(0x0929))<<32)|rd(0x0928);
        const uint64_t ib2_base=(uint64_t(rd(0x092c))<<32)|rd(0x092b);
        note("GPU fault IB1",ib1_rem,ib1_base);
        note("GPU fault IB2",ib2_rem,ib2_base);
        dumpFaultContext(installed,ib1_base,ib1_rem,ib2_base,ib2_rem);
    }
    return gpu->poisoned;
}
static bool client_healthy() {return gpu && gpu->started && !faulted();}
/* No logging, allocation or ring mutation in interrupt context. The GIC
 * owner masks this SPI around the callback; only this decoder clears RBBM
 * status. Retain fatal status for the submitting thread before acknowledging. */
static void interrupt(void *)
{
    NativeAdrenoIrqResult result={};
    const IOReturn status=gpu->irq.handle(&result);
    __atomic_fetch_add(&gpu->irq_count,1,__ATOMIC_RELAXED);
    thread_wakeup(event_t(&gpu->irq_count));
    if(!status && (result.flags&NativeAdrenoIrqFence) && !(result.flags&NativeAdrenoIrqFatal))
        native_adreno_schedule_retire();
    if(status || (result.flags&NativeAdrenoIrqFatal)) {
        __atomic_fetch_or(&gpu->irq_cp_status,result.cp_status,__ATOMIC_RELAXED);
        __atomic_fetch_or(&gpu->irq_protect_status,result.protect_status,__ATOMIC_RELAXED);
        __atomic_fetch_or(&gpu->irq_fatal,result.status?result.status:0x80000000u,__ATOMIC_RELEASE);
        gpu->ops.registers.write32(gpu->ops.registers.cookie,GEN7_RBBM_INT_0_MASK,0);
        gpu->ops.registers.barrier(gpu->ops.registers.cookie);
    }
}
static int publish_ring(void *,const volatile uint32_t *words,size_t bytes)
{
    const auto &m=gpu->buffers[1];auto base=reinterpret_cast<uintptr_t>(m.mapping()),at=reinterpret_cast<uintptr_t>(words);
    if(at<base || at-base>m.bytes() || bytes>m.bytes()-(at-base))return 1;
    const auto result=gpu->buffers[1].publishForDevice(at-base,bytes,false);
    asm volatile("dsb sy":::"memory");return result!=kIOReturnSuccess;
}
static int acquire_fence(void *,volatile uint32_t *words,size_t bytes)
{
    const auto &m=gpu->buffers[2];auto base=reinterpret_cast<uintptr_t>(m.mapping()),at=reinterpret_cast<uintptr_t>(words);
    if(at<base || at-base>m.bytes() || bytes>m.bytes()-(at-base))return 1;
    const auto result=gpu->buffers[2].acquireDeviceWrites(at-base,bytes);
    asm volatile("dsb sy":::"memory");return result!=kIOReturnSuccess;
}
static bool wait_fence(uint32_t fence)
{
    const NativeAdrenoRingClock clock{nullptr,now,idle};uint32_t observed=0;
    auto result=gpu->ring.wait(fence,&clock,500000,&observed);
    note("CP fence",result,fence,observed);
    if(result!=NativeAdrenoRingFenceComplete) {
        note("CP fence failure state",rd(GEN7_RBBM_INT_0_STATUS),
            (uint64_t(rd(GEN7_CP_RB_RPTR))<<32)|rd(GEN7_CP_RB_WPTR),
            (uint64_t(rd(GEN7_RBBM_STATUS))<<32)|rd(GEN7_CP_HW_FAULT));
        const auto *p=gpu->context.programResult();
        note("CP timeout SMMU/status",sr(p->context_offset+0x58),
            (uint64_t(sr(0x48))<<32)|rd(GEN7_CP_STATUS_1),
            (uint64_t(rd(GEN7_CP_SQE_CNTL))<<32)|rd(GEN7_RBBM_CLOCK_CNTL));
    }
    /* A timeout must still observe and latch the real fault, retaining BOs.
     * The previous short-circuit skipped SMMU fault handling on every timeout. */
    const bool failed=faulted();
    return result==NativeAdrenoRingFenceComplete && !failed;
}
static bool wait_bootstrap(uint32_t wptr,const char *phase)
{
    /* Matching Nothing gen7_send_cp_init / gen7_rb_start: drain packets
     * without normal-memory timestamps until ZAP's nonsecure transition.
     * RBBM_STATUS.GPU_BUSY_IGN_AHB is bit23; do not apply that mask to the
     * different GMU AO busy register. Neither condition alone is completion.
     */
    const uint64_t begin=now(nullptr);
    while(now(nullptr)-begin<2000000) {
        if(faulted())return false;
        if(rd(GEN7_CP_RB_RPTR)==wptr && !(rd(GEN7_RBBM_STATUS)&(1u<<23))) {
            note(phase,0,wptr,rd(GEN7_RBBM_STATUS));return true;
        }
        IOSleep(1);
    }
    note(phase,1,(uint64_t(rd(GEN7_CP_RB_RPTR))<<32)|rd(GEN7_CP_RB_WPTR),
        (uint64_t(rd(GEN7_RBBM_STATUS))<<32)|rd(GEN7_CP_HW_FAULT));
    /* One bounded fault snapshot, using Pong gen7 offsets: index0 is SQE
     * PC, index1 the current packet. It distinguishes init from a fetch
     * stall without recurring probes or a synthetic command workload. */
    if(wr(GEN7_CP_SQE_STAT_ADDR,0)) {
        const uint32_t pc=rd(GEN7_CP_SQE_STAT_DATA),packet=rd(GEN7_CP_SQE_STAT_DATA);
        note("bootstrap SQE PC/packet",rd(GEN7_CP_STATUS_1),pc,packet);
    }
    if(wr(GEN7_CP_BV_SQE_STAT_ADDR,0)) {
        const uint32_t pc=rd(GEN7_CP_BV_SQE_STAT_DATA),packet=rd(GEN7_CP_BV_SQE_STAT_DATA);
        note("bootstrap BV PC/packet",rd(GEN7_CP_BV_HW_FAULT),pc,packet);
    }
    note("bootstrap LPAC state",rd(GEN7_CP_LPAC_RB_RPTR),
        (uint64_t(rd(GEN7_CP_LPAC_IB1_BASE))<<32)|rd(GEN7_CP_LPAC_IB1_REM_SIZE),
        rd(GEN7_LPAC_RBBM_STATUS));
    note("bootstrap bus/translation",sr(gpu->context.programResult()->context_offset+0x58),
        (uint64_t(rd(GEN7_GBIF_HALT_ACK))<<32)|rd(GEN7_RBBM_STATUS3),
        (uint64_t(rd(GEN7_GMU_AHB_FENCE_STATUS))<<32)|rd(GEN7_CP_PROTECT_STATUS));
    (void)faulted();return false;
}
/* Same SMCCC64 SIP convention and QCOM A6 resume as Nothing's qcom_scm-smc.c.
 * A WAITQ response requires an IRQ owner we do not have: report it, never ACK it.
 */
static int scm(void *,uint32_t fn,uint32_t info,const uint64_t args[3],int32_t *transport,int64_t *result)
{
    if(!pong_scm_call_lock())return 1;
    struct ScmSession {~ScmSession(){pong_scm_call_unlock();}} session;
    uint64_t first=fn,a6=0,begin=now(nullptr);unsigned busy=0;
    for(unsigned resumes=0;resumes<10000 && now(nullptr)-begin<1000000;) {
        register uint64_t x0 asm("x0")=first,x1 asm("x1")=info,x2 asm("x2")=args[0],x3 asm("x3")=args[1];
        register uint64_t x4 asm("x4")=args[2],x5 asm("x5")=0,x6 asm("x6")=a6,x7 asm("x7")=0;
        asm volatile("smc #0":"+r"(x0),"+r"(x1),"+r"(x2),"+r"(x3),"+r"(x4),"+r"(x5),"+r"(x6),"+r"(x7)
            ::"x8","x9","x10","x11","x12","x13","x14","x15","x16","x17","memory");
        if(x0==1){first=1;a6=x6;++resumes;continue;}
        if(int64_t(x0)==-12 && busy++<20){first=fn;a6=0;IOSleep(30);continue;}
        *transport=int32_t(x0);*result=int64_t(x1);return 0;
    }
    return 1;
}
static int zap_ready(void *) {return gpu->ring.outstanding() || faulted();}
static int zap_publish(void *,const PongZapMemory *,size_t) {asm volatile("dsb sy":::"memory");return 0;}
static bool authorize()
{
    if(!pong_adreno_zap_reserved){note("SKIP ZAP reservation overlaps boot payload",1);return false;}
    if(gpu->metadata.allocate(4096,gpu->output_bits,true,4096) || gpu->metadata.makeWriteCombined())return false;
    OSSharedPtr<IOMemoryDescriptor> memory(IOMemoryDescriptor::withPhysicalAddress(PongZapReservedPhysical,PongZapReservedBytes,kIODirectionInOut),OSNoRetain);
    if(memory)gpu->zap_map=OSSharedPtr<IOMemoryMap>(memory->map(kIOMapAnywhere|kIOMapWriteCombineCache),OSNoRetain);
    if(!gpu->zap_map)return false;
    PongZapConfig c={PongAdrenoZapMdt,PongAdrenoZapMdtBytes,PongAdrenoZapSignature,PongAdrenoZapSignatureBytes,2,
        PongAdrenoZapCode,PongAdrenoZapCodeBytes,1,
        {static_cast<volatile uint8_t *>(gpu->metadata.mapping()),gpu->metadata.spans()[0].physical,4096},
        {reinterpret_cast<volatile uint8_t *>(gpu->zap_map->getVirtualAddress()),PongZapReservedPhysical,PongZapReservedBytes}};
    PongZapOps ops={nullptr,64,zap_ready,zap_publish,scm};PongZapResult r={};
    auto status=PongAdrenoStartZap(&ops,&c,&gpu->zap,&r);
    note("PAS13 ZAP auth",status,(uint64_t(r.phase)<<32)|uint32_t(r.transport),uint64_t(r.secure_result));
    return status==PongZapSuccess;
}
static bool hardware_init()
{
    /* GDSC/reset does not necessarily clear the firmware's GBIF halt.
     * Sheng and Nothing's gen7 GMU path explicitly release it before fetch. */
    if(!wr(GEN7_GBIF_HALT,0) || !wr(GEN7_RBBM_GBIF_HALT,0))return false;
    /* ACK is a halt-completion indication, not a release prerequisite.
     * Sheng/vendor clear HALT and flush the posted writes; do the same. */
    const uint32_t cx=rd(GEN7_GBIF_HALT),gx=rd(GEN7_RBBM_GBIF_HALT);
    note("GBIF traffic released",0,(uint64_t(cx)<<32)|gx,
        (uint64_t(rd(GEN7_GBIF_HALT_ACK))<<32)|rd(GEN7_RBBM_GBIF_HALT_ACK));
    /* No protected workloads: same empty trusted range as Sheng. ZAP/PAS13
     * still authenticates the actual A730 firmware before nonsecure use. */
    if(!wr(GEN7_RBBM_SECVID_TSB_CNTL,0) || !wr64(GEN7_RBBM_SECVID_TSB_TRUSTED_BASE_LO,0) ||
       !wr(GEN7_RBBM_SECVID_TSB_TRUSTED_SIZE,0))return false;
    for(const auto &p:PongCpGbif)if(!wr(p[0],p[1]))return false;
    if(!wr(GEN7_RBBM_INT_0_MASK,0) || !wr(GEN7_UCHE_GBIF_GX_CONFIG,0x10240e0) ||
       !wr(GEN7_RBBM_PERFCTR_GPU_BUSY_MASKED,0xffffffff) ||
       !wr64(GEN7_UCHE_TRAP_BASE_LO,0x1fffffffff000ULL) ||
       !wr64(GEN7_UCHE_WRITE_THRU_BASE_LO,0x1fffffffff000ULL) ||
       !wr(GEN7_UCHE_CACHE_WAYS,0x800000) || !wr(GEN7_UCHE_CMDQ_CONFIG,0x6690e) ||
       !wr(GEN7_CP_AHB_CNTL,1) || !wr(GEN7_RBBM_PERFCTR_CNTL,1))return false;
    /* gen7_4_0 has uche_gmem_alignment=0: unlike Sheng/A740, do not
     * invent/program a 16MiB UCHE GMEM window. GMEM base advertised as0. */
    const uint32_t bank=(PongAdrenoHighestBankBit-13)&3;
    if(!wr(GEN7_RB_NC_MODE_CNTL,(1u<<11)|(1u<<4)|(bank<<1)) ||
       !wr(GEN7_TPL1_NC_MODE_CNTL,bank<<1) || !wr(GEN7_SP_NC_MODE_CNTL,(2u<<4)|(bank<<1)) ||
       !wr(GEN7_UCHE_MODE_CNTL,bank<<21) ||
       !wr(GEN7_RBBM_INTERFACE_HANG_INT_CNTL,(1u<<30)|0xcfffff) || !wr(GEN7_UCHE_CLIENT_PF,0x81) ||
       !wr(GEN7_RB_CMP_DBG_ECO_CNTL,rd(GEN7_RB_CMP_DBG_ECO_CNTL)|(1u<<11)) ||
       !wr(GEN7_CP_PROTECT_CNTL,11))return false;
    /* GRAS is per BR/BV pipe on A7xx, while the bank bit comes from Pong. */
    for(uint32_t pipe=1;pipe<=2;pipe++)
        if(!wr(GEN7_CP_APERTURE_CNTL_HOST,pipe<<12) || !wr(GEN7_GRAS_NC_MODE_CNTL,bank<<5))return false;
    if(!wr(GEN7_CP_APERTURE_CNTL_HOST,0) || !wr(GEN7_RBBM_NC_MODE_CNTL,1))return false;
    for(const auto &p:PongCpProtect)if(!wr(p[0],p[1]))return false;
    if(!wr(GEN7_CP_APRIV_CNTL,0x6f) || !wr(GEN7_CP_BV_APRIV_CNTL,0xf) || !wr(GEN7_CP_LPAC_APRIV_CNTL,0xf) ||
       !wr(GEN7_CP_CHICKEN_DBG,1) || !wr(GEN7_CP_BV_CHICKEN_DBG,1) || !wr(GEN7_CP_LPAC_CHICKEN_DBG,1) ||
       !wr(GEN7_GPU_GMU_AO_GMU_CGC_MODE_CNTL,0x20000) || !wr(GEN7_GPU_GMU_AO_GMU_CGC_DELAY_CNTL,0x10111) ||
       !wr(GEN7_GPU_GMU_AO_GMU_CGC_HYST_CNTL,0x5555))return false;
    unsigned hwcg=1;PE_parse_boot_argn("pong_gpu_hwcg",&hwcg,sizeof hwcg);
    if(hwcg) {
        for(const auto &p:PongCpHwcg)if(!wr(p[0],p[1]))return false;
        /* gen7_hwcg_set finishes with the top-level enable after ALL leaf
         * programming, even when the table itself contains an earlier copy. */
        if(!wr(GEN7_RBBM_CLOCK_CNTL,0x8aa8aa82) || rd(GEN7_RBBM_CLOCK_CNTL)!=0x8aa8aa82)return false;
    } else {
        if(!wr(GEN7_RBBM_CLOCK_CNTL,0) || rd(GEN7_RBBM_CLOCK_CNTL)!=0)return false;
    }
    /* IFPC/preemption/dynamic counters disabled. cpu_gpu_lock=16bytes,
     * followed by actual gen7 static register/value pairs. */
    constexpr unsigned count=sizeof(PongCpRestore)/sizeof(*PongCpRestore);
    uint32_t values[count]={};for(unsigned i=0;i<count;i++)values[i]=rd(PongCpRestore[i]);
    /* gen7_patch_pwrup_reglist always terminates the dynamic triplets with
     * PIPE_NONE/RBBM_PERFCTR_CNTL=1, even without dynamic counters. */
    const uint32_t dynamic[]={0,GEN7_RBBM_PERFCTR_CNTL,1};
    size_t written=0;const NativeAdrenoPwrupCounts counts={0,count,1};
    if(NativeAdrenoPwrupList::pack(counts,nullptr,nullptr,PongCpRestore,values,dynamic,
        static_cast<uint8_t *>(gpu->buffers[3].mapping()),sizes[3],&written))return false;
    asm volatile("dsb sy":::"memory");
    return !gpu->poisoned && !gpu->buffers[3].publishForDevice(0,sizes[3],false);
}
}


static bool dramPage(uint64_t pa, uint32_t *out)
{
    const uint64_t pageMask = uint64_t(PAGE_SIZE) - 1u;
    const vm_offset_t page = ml_io_map_unmappable(vm_offset_t(pa & ~pageMask), PAGE_SIZE, 0x7 /* VM_WIMG_IO */);
    if (!page) return false;
    const volatile uint32_t *src = reinterpret_cast<const volatile uint32_t *>(page + vm_offset_t(pa & pageMask));
    for (unsigned i = 0; i < 1024; ++i) out[i] = src[i];
    ml_io_unmap(page, PAGE_SIZE);
    return true;
}
static bool gpuCopyPage(uint64_t src, uint64_t dst)
{
    uint32_t words[8] = {};
    if (AdrenoPM4Type7(0x75, 5, &words[0]) != AdrenoPM4Success ||
        AdrenoPM4Type7(0x12, 0, &words[6]) != AdrenoPM4Success) return false;
    words[1] = 1024;
    words[2] = uint32_t(src);
    words[3] = uint32_t(src >> 32);
    words[4] = uint32_t(dst);
    words[5] = uint32_t(dst >> 32);
    uint32_t fence = 0;
    if (gpu->ring.submit(words, 7, &fence)) return false;
    return wait_fence(fence);
}
static bool walkCoherenceProbe(NativeAdrenoVm *vm)
{
    if (!vm) return false;
    constexpr uint64_t kBase = 0x19000000;
    constexpr size_t kBytes = 2 * 4096;
    const size_t kAllocBytes = (kBytes + PAGE_SIZE - 1u) & ~(size_t(PAGE_SIZE) - 1u);
    uint8_t *buf = static_cast<uint8_t *>(IOMallocAligned(kAllocBytes, PAGE_SIZE));
    if (!buf) return false;
    NativeAdrenoMemory mem;
    IOReturn st = mem.importTask(kernel_task, uint64_t(uintptr_t(buf)), kBytes, gpu->output_bits, kBytes);
    uint64_t phys[2] = {};
    for (size_t j = 0; !st && j < mem.spanCount(); ++j)
        for (size_t at = 0; at < mem.spans()[j].bytes; at += 4096)
            if ((mem.spans()[j].offset + at) / 4096 < 2)
                phys[(mem.spans()[j].offset + at) / 4096] = mem.spans()[j].physical + at;
    static uint32_t words[1024];
    unsigned dirtyAt = 0, copied = 0;
    uint32_t fault[4] = {};
    for (unsigned attempt = 0; !st && phys[0] && phys[1] && attempt < 4 && !dirtyAt; ++attempt) {
        volatile uint32_t *S = reinterpret_cast<volatile uint32_t *>(buf), *D = S + 1024;
        for (unsigned i = 0; i < 1024; ++i) { S[i] = 0x66660000u | i; D[i] = 0; }
        st = NativeAdrenoMaintainOwnedPages(buf, kBytes, NativeAdrenoCleanInvalidate);
        if (st) break;
        native_adreno_walk_coherent[0] = 1;
        uint64_t handle = 0;
        const uint64_t iova = kBase + attempt * 0x200000ull;
        st = vm->map(&mem, 0, iova, 3, 1, 3, &handle);
        native_adreno_walk_coherent[0] = 0;
        if (st) break;
        uint64_t pte = 0;
        if (vm->leafPhysical(phys[0], &pte) && dramPage(pte, words)) {
            const uint64_t inDram = uint64_t(words[(pte & 0xfff) / 4]) |
                                    (uint64_t(words[(pte & 0xfff) / 4 + 1]) << 32);
            if ((inDram & 0x0000fffffffff000ull) != phys[0]) {
                dirtyAt = attempt + 1;
                if (gpuCopyPage(iova, iova + 4096) && dramPage(phys[1], words))
                    for (unsigned i = 0; i < 1024; ++i) copied += words[i] == (0x66660000u | i);
                (void)vm->faultState(fault);
            }
        }
        (void)vm->unmap(handle);
    }
    if (fault[0] & SmmuContextFaultMask) {
        const auto *p = gpu->context.programResult();
        if (p) (void)sw(p->context_offset + 0x58, fault[0]);
    }
    const bool pass = !st && dirtyAt && copied == 1024 && !(fault[0] & SmmuContextFaultMask);
    (void)NativeAdrenoMaintainOwnedPages(buf, kBytes, NativeAdrenoCleanInvalidate);
    (void)mem.release();
    IOFreeAligned(buf, kAllocBytes);
    note("GPU SMMU walk coherence", pass ? 0 : 1, (uint64_t(dirtyAt) << 32) | copied, (uint64_t(fault[0]) << 32) | uint32_t(st));
    return pass;
}
static void coherenceProbe(NativeAdrenoVm *vm)
{
    unsigned wanted = 1;
    PE_parse_boot_argn("gpu-coherent", &wanted, sizeof wanted);
    if (!wanted || !vm) {
        note("GPU IO coherence skipped", wanted, 0, 0);
        return;
    }
    constexpr uint64_t kIova = 0x18000000;
    constexpr size_t kBytes = 4 * 4096;
    const size_t kAllocBytes = (kBytes + PAGE_SIZE - 1u) & ~(size_t(PAGE_SIZE) - 1u);
    uint8_t *buf = static_cast<uint8_t *>(IOMallocAligned(kAllocBytes, PAGE_SIZE));
    NativeAdrenoMemory mem;
    uint64_t handle = 0;
    IOReturn st = buf ? mem.importTask(kernel_task, uint64_t(uintptr_t(buf)), kBytes, gpu->output_bits, kBytes) : kIOReturnNoMemory;
    uint32_t k[8] = {};
    k[0] = 1;
    if (!st) { k[0] = 2; st = vm->map(&mem, 0, kIova, 3, 1, 3, &handle); }
    uint64_t phys[4] = {};
    for (size_t j = 0; !st && j < mem.spanCount(); ++j)
        for (size_t at = 0; at < mem.spans()[j].bytes; at += 4096)
            if ((mem.spans()[j].offset + at) / 4096 < 4)
                phys[(mem.spans()[j].offset + at) / 4096] = mem.spans()[j].physical + at;
    static uint32_t words[1024];
    bool pass = false;
    unsigned attempts = 0;
    if (!st && phys[0] && phys[1] && phys[2] && phys[3]) {
        k[0] = 3;
        volatile uint32_t *S = reinterpret_cast<volatile uint32_t *>(buf), *D = S + 1024, *R = S + 2048, *T = S + 3072;
        bool dirty = false;
        for (unsigned attempt = 0; attempt < 8 && !st && !dirty; ++attempt) {
            attempts = attempt + 1;
            for (unsigned i = 0; i < 1024; ++i) {
                S[i] = 0x11110000u | i;
                D[i] = 0;
                R[i] = 0x33330000u | i;
                T[i] = 0x44440000u | i;
            }
            st = NativeAdrenoMaintainOwnedPages(buf, kBytes, NativeAdrenoCleanInvalidate);
            for (unsigned i = 0; i < 1024; ++i) S[i] = 0x22220000u | i;
            __asm__ volatile("dsb sy" ::: "memory");
            k[1] = 0;
            if (!st && dramPage(phys[0], words))
                for (unsigned i = 0; i < 1024; i += 16) k[1] += words[i] == (0x11110000u | i);
            dirty = k[1] >= 48;
        }
        if (!st && dirty) {
            k[0] = 4;
            if (gpuCopyPage(kIova, kIova + 4096) && dramPage(phys[1], words)) {
                k[0] = 5;
                for (unsigned i = 0; i < 1024; ++i) {
                    k[2] += words[i] == (0x22220000u | i);
                    k[3] += words[i] == (0x11110000u | i);
                }
            }
        }
        if (!st && k[0] == 5)
            st = NativeAdrenoMaintainOwnedPages(const_cast<uint32_t *>(T), 4096, NativeAdrenoClean);
        uint32_t touch = 0;
        for (unsigned i = 0; i < 1024; ++i) touch += T[i];
        __asm__ volatile("dsb sy" ::: "memory");
        if (!st && k[0] == 5 && gpuCopyPage(kIova + 8192, kIova + 12288)) {
            k[0] = 6;
            for (unsigned i = 0; i < 1024; ++i) k[4] += T[i] == (0x33330000u | i);
            if (dramPage(phys[3], words))
                for (unsigned i = 0; i < 1024; ++i) k[5] += words[i] == (0x33330000u | i);
        }
        (void)touch;
        pass = k[0] == 6 && k[1] >= 48 && k[2] == 1024 && k[4] == 1024 && k[5] == 1024;
    }
    k[6] = uint32_t(st);
    if (handle) (void)vm->unmap(handle);
    if (buf) (void)NativeAdrenoMaintainOwnedPages(buf, kBytes, NativeAdrenoCleanInvalidate);
    (void)mem.release();
    if (buf) IOFreeAligned(buf, kAllocBytes);
    native_adreno_io_coherent = pass ? 1 : 0;
    unsigned walk = 1;
    PE_parse_boot_argn("gpu-walk", &walk, sizeof walk);
    native_adreno_walk_coherent[0] = pass && walk && walkCoherenceProbe(vm) ? 1 : 0;
    unsigned owned = 0;
    PE_parse_boot_argn("gpu-owned-coherent", &owned, sizeof owned);
    native_adreno_owned_coherent = (pass && owned) ? 1 : 0;
    note("GPU IO coherence", pass ? 0 : 1,
         (uint64_t(k[1]) << 48) | (uint64_t(attempts) << 32) | (uint64_t(k[2]) << 16) | k[3],
         (uint64_t(k[4]) << 48) | (uint64_t(k[5]) << 32) | (uint64_t(native_adreno_walk_coherent[0]) << 16) | native_adreno_owned_coherent);
}

IOReturn PongAdrenoCpPrepare(const PongCpOps *ops)
{
    if(gpu || !ops || !ops->record)return kIOReturnBadArgument;
    gpu=new Device;if(!gpu)return kIOReturnNoMemory;gpu->ops=*ops;native_adreno_vm_now_us=vm_now;
    const uint32_t id0=sr(0x20),id1=sr(0x24),id2=sr(0x28);
    const unsigned count=(id0&255)>PongAdrenoStreamSlots?PongAdrenoStreamSlots:(id0&255);
    const unsigned pages=1u<<(((id1>>28)&7)+1);const bool ex=(id0>>8)&1;
    const uint8_t bits[]={32,36,40,42,44,48};unsigned code=(id2>>4)&15;
    if((id1>>31) || count<gpu_stream_count || (id1&255)<2 || code>=6)return kIOReturnUnsupported;
    gpu->output_bits=bits[code]>40?40:bits[code];
    unsigned slots[gpu_stream_count]={~0u,~0u,~0u,~0u},found=0;
    for(unsigned i=0;i<count;i++) {
        uint32_t smr=sr(0x800+4*i),sc=sr(0xc00+4*i);bool valid=ex?!!(sc&1024):!!(smr&0x80000000);
        if(!valid)continue;
        uint32_t mask=(smr>>16)&(ex?65535:32767),sid=smr&65535;
        bool matches=false;
        for(uint16_t wanted:gpu_sids)matches|=!((sid^wanted)&~mask&65535);
        if(matches) {
            if((mask!=0 && mask!=0x400) || (sid&~0x401u) || found==gpu_stream_count)return kIOReturnBusy;
            slots[found++]=i;
            if(!sw(0xc00+4*i,0x20000|(ex?1024:0)))return kIOReturnIOError;
        } else if(!(sc&0x30000) && !(sc&255))return kIOReturnBusy;
    }
    for(unsigned i=0;i<count && found<gpu_stream_count;i++) {
        bool valid=ex?!!(sr(0xc00+4*i)&1024):!!(sr(0x800+4*i)&0x80000000);
        bool leased=false;for(unsigned j=0;j<found;j++)leased|=slots[j]==i;
        if(!valid && !leased)slots[found++]=i;
    }
    if(found!=gpu_stream_count)return kIOReturnNoResources;
    const size_t bank=pages*4096;
    if(!sw(bank,0) || sr(bank))return kIOReturnIOError;
    /* Actual Pong is qcom,qsmmu-v500, with ACTLR 0x32b in its DT.
     * Sheng's ARM MMU-500 CPRE erratum workaround is not a V500 policy. */
    constexpr uint32_t actlr=0x32b;
    if(!sw(bank+4,actlr) || sr(bank+4)!=actlr || (sr(bank+0x58)&SmmuContextFaultMask))return kIOReturnIOError;
    for(unsigned i=0;i<gpu_stream_count;i++) {
        if(!sw(0xc00+slots[i]*4,0x20000) || !sw(0x800+slots[i]*4,(ex?0:0x80000000u)|gpu_sids[i]) ||
           !sw(0xc00+slots[i]*4,0x20000|(ex?1024:0)))return kIOReturnIOError;
    }
    // Keep the previously working 32-bit IOVA aperture while recovering
    // boot. The wider context was rejected by the software TBI policy;
    // that failure did not establish a hardware address-width limitation.
    IOReturn status=gpu->context.prepare(&gpu->tables,0,0,UINT64_C(0x100000000),1048576,0,2,4096,gpu->output_bits,32);
    if(!status)gpu->context.setAliasScratch(gpu->alias_scratch,262144);
    if(!status)status=gpu->context.program(&ops->smmu);
    ArmSmmu4KStream streams[gpu_stream_count]={};
    for(unsigned i=0;i<gpu_stream_count;i++)streams[i]={slots[i],gpu_sids[i]};
    if(!status)status=gpu->context.attach(streams,gpu_stream_count);
    NativeAdrenoVmRegion lower={&gpu->tables,gpu->context.arenaHandle(),gpu->context.stateHandle()};
    if(!status)status=gpu->vm.attach(&ops->smmu,gpu->context.configHandle(),gpu->context.streamsHandle(),&lower,nullptr,131072,262144);
    /* Use Sheng's WC submission path. NativeAdrenoSubmit reasserts each
     * object's actual pmap cache attributes before GPU execution and falls
     * back to explicit maintenance if the coherence check finds a mismatch. */
    /* Match Sheng's NC GPU PTEs with write-combined CPU views for the SQE,
     * ring, memptrs and restore/scratch pages. Page tables remain cached. */
    for(unsigned i=0;i<5 && !status;i++) {
        status=gpu->buffers[i].allocate(sizes[i],gpu->output_bits,true,sizes[i]);uint64_t handle=0;
        if(!status)status=gpu->buffers[i].makeWriteCombined();
        if(!status)status=gpu->vm.map(&gpu->buffers[i],0,iovas[i],i?3:5,0,2,&handle);
    }
    if(!status && (PongAdrenoSqeFirmwareBytes<8 || PongAdrenoSqeFirmwareBytes-4>sizes[0]))status=kIOReturnBadArgument;
    if(!status) {
        memcpy(gpu->buffers[0].mapping(),PongAdrenoSqeFirmware+4,PongAdrenoSqeFirmwareBytes-4);
        status=gpu->buffers[0].publishForDevice(0,sizes[0],false);
        asm volatile("dsb sy":::"memory");
    }
    note("GPU native4K/SQE prepared",status,slots[0],slots[1]);
    if(!status)note("LPAC native4K shared context",0,slots[2],slots[3]);
#if 0 /* Upstream ABI2 replaced NativeAdrenoMemory::reservePool with NativeAdrenoPool; Pong default pool=0. */
    if(!status) {
        /* Kernel page tables and firmware come first. An unused 512 MiB
         * reservation previously consumed most of Darwin24's 620 MiB data
         * VA range before dyld could allocate its 4 KiB signature cache.
         * The pool is an optimization; BOs can use wired scattered pages. */
        unsigned pool=0;PE_parse_boot_argn("pong_gpu_pool_mib",&pool,sizeof(pool));
        if(pool>128)pool=128;
        for(unsigned mib=pool;mib>=16;mib>>=1)
            if(!NativeAdrenoMemory::reservePool(gpu->output_bits,size_t(mib)<<20))break;
        if(NativeAdrenoMemory::poolBytes()) {
            const auto cached=NativeAdrenoMemory::writeCombinePool();
            note("native BO pool",cached,NativeAdrenoMemory::poolBytes());
            if(cached)return cached;
        }
    }
#endif
    gpu->prepared=!status;return status;
}

IOReturn PongAdrenoCpStart(PongGpuGmuDevice *gmu)
{
    if(!gpu || !gpu->prepared || gpu->started || !gmu)return kIOReturnNotReady;
    PongGpuPowerResult power={};auto held=PongAdrenoGmuHoldGpu(gmu,&power);
    note("GX OOB/START",held,power.phase,power.firmware_error);
    if(held)return kIOReturnNotReady;
    const uint64_t began=now(nullptr);
    while((rd(GEN7_GMU_GFX_PWR_CLK_STATUS)&3) && now(nullptr)-began<100000)IODelay(10);
    if(gpu->poisoned || (rd(GEN7_GMU_GFX_PWR_CLK_STATUS)&3)) {
        note("GX power/clock not on; no GX MMIO",1);return kIOReturnNotReady;
    }
    if(!hardware_init()){note("CP hardware initialization failed",1);return kIOReturnIOError;}
    NativeAdrenoRingCache cache={nullptr,publish_ring,acquire_fence};
    auto status=gpu->ring.attach(&gpu->ops.registers,&cache,gpu->buffers[1].mapping(),sizes[1],iovas[1],gpu->buffers[2].mapping(),sizes[2],iovas[2]);
    if(!status && (!wr64(GEN7_CP_BV_RB_RPTR_ADDR_LO,iovas[2]+8) || !wr64(GEN7_CP_SQE_INSTR_BASE_LO,iovas[0]) || !wr(GEN7_CP_SQE_CNTL,1)))status=kIOReturnIOError;
    NativeAdrenoCpInitConfig config={iovas[0],iovas[3],1,0};uint32_t wptr=0,fence=0;
    if(!status)status=gpu->init.run(&gpu->ops.registers,&gpu->ring,&config,&wptr);
    note("Pong CP_ME_INIT bootstrap submitted",status,wptr,
        (uint64_t(rd(GEN7_CP_RB_RPTR))<<32)|rd(GEN7_CP_RB_WPTR));
    if(status || !wait_bootstrap(wptr,"CP ME_INIT drained"))return kIOReturnIOError;
    if(!authorize())return kIOReturnNotPermitted;
    uint32_t words[2]={};
    if(AdrenoPM4Type7(0x66,1,words)!=AdrenoPM4Success || gpu->ring.submitBootstrap(words,2,&wptr) ||
       !wait_bootstrap(wptr,"CP nonsecure switch drained"))return kIOReturnIOError;
    /* Require actual CP-written memory AND its timestamp after the board's
     * authenticated switch; never replace the first real fence with idle. */
    auto *scratch=static_cast<volatile uint32_t *>(gpu->buffers[4].mapping());
    scratch[0]=0;asm volatile("dsb sy":::"memory");
    uint32_t write[4]={0,uint32_t(iovas[4]),uint32_t(iovas[4]>>32),0x7300302};
    if(AdrenoPM4Type7(0x3d,3,write)!=AdrenoPM4Success || gpu->ring.submit(write,4,&fence) ||
       !wait_fence(fence))return kIOReturnIOError;
    asm volatile("dsb sy":::"memory");
    if(scratch[0]!=write[3]){note("CP nonsecure write incomplete",1,scratch[0]);return kIOReturnIOError;}
    status=gpu->irq.attach(&gpu->ops.registers);
    uint32_t route=0;uint64_t affinity=0;
    /* Pong DT: SPI 0x12c, level high; GIC architectural INTID is 300+32. */
    if(!status)native_adreno_prepare_retire();
    if(!status)status=armcpu_spi_attach(332,false,interrupt,nullptr,&route,&affinity);
    if(!status)status=gpu->irq.programMask(nullptr);
    note("GPU IRQ332 owner",status,route,affinity);
    if(status){wr(GEN7_RBBM_INT_0_MASK,0);return status;}
    gpu->irq_attached=true;
    status=gpu->submit.attach(&gpu->vm,&gpu->ring);
    NativeAdrenoTimeIo timer={gpu->ops.registers.cookie,gpu->ops.registers.read32};
    if(!status)status=gpu->timer.attach(&timer,NativeAdrenoTimeCp);
    uint64_t ticks=0;if(!status)status=gpu->timer.read(&ticks);
    if(status || !ticks)return status?status:kIOReturnNotReady;
    unsigned timeline=1;PE_parse_boot_argn("pong_gpu_timeline",&timeline,sizeof timeline);
    gpu->ring.setTimeline(timeline!=0);
    unsigned spin_us=0;PE_parse_boot_argn("pong_gpu_spin_us",&spin_us,sizeof spin_us);
    gpu->ring.setSpinUs(spin_us);
    native_adreno_gpu_ticks=[]()->uint64_t{uint64_t value=0;if(gpu && !gpu->poisoned)(void)gpu->timer.read(&value);return value;};
    gpu->started=true;native_adreno_wc_enabled=1;
    coherenceProbe(&gpu->vm);
    gpu->backend={&gpu->vm,&gpu->submit,&gpu->ring,&gpu->timer,&gpu->status,{nullptr,now,idle},
        {PongAdrenoChipId,PongAdrenoGmemBytes,0,0x1fffffffff000ULL,0x20000000,0xA0000000,
         PongAdrenoHighestBankBit,6,1,4,NativeAdrenoDeviceClientIova,0},gpu->output_bits,client_healthy};
    note("CP ready; authenticated nonsecure fence",0,fence,ticks);
    return PongAdrenoPublishClient(&gpu->backend)?kIOReturnSuccess:kIOReturnNoResources;
}

struct PongProcessVm {
    NativeAdrenoTablePages tables;
    ArmSmmu4KLiveArena arena{};
    ArmSmmu4KLiveState state{};
    ArmSmmu4KLiveVisibility visibility{};
    ArmSmmu4KContextConfig config{};
    NativeAdrenoVm vm;
    uint64_t handles[5]{};
    unsigned asid=0;
    bool attached=false;
};
namespace {
PongProcessVm *processSpaces[NativeAdrenoMaxClients]{};
static uint64_t processRoot(const PongProcessVm *p) {
    return p?p->state.tables.root_physical|(uint64_t(p->asid)<<48):
        gpu->context.stateHandle()->tables.root_physical|(uint64_t(gpu->context.configHandle()->asid)<<48);
}
static bool ownedProcessRoot(uint64_t root) {
    if(!gpu || !gpu->started)return false;
    if(root==processRoot(nullptr))return true;
    for(auto *space:processSpaces)if(space && space->state.prepared && !space->state.poisoned && space->tables.pageCount() && root==processRoot(space))return true;
    return false;
}
static int admitProcessRoot(uint64_t expected,uint64_t observed,uint64_t unused_ttbr1) {
    return ownedProcessRoot(expected) && ownedProcessRoot(observed) &&
        unused_ttbr1==(uint64_t(gpu->context.configHandle()->asid)<<48);
}
void dumpFaultContext(uint64_t installed,uint64_t ib1_base,uint32_t ib1_rem,uint64_t ib2_base,uint32_t ib2_rem)
{
    static bool dumped=false;
    if(dumped || !gpu)return;
    dumped=true;
    uint32_t br_stat[4]{},bv_stat[4]{};
    for(unsigned i=0;i<4;++i) {
        if(wr(GEN7_CP_SQE_STAT_ADDR,i))br_stat[i]=rd(GEN7_CP_SQE_STAT_DATA);
        if(wr(GEN7_CP_BV_SQE_STAT_ADDR,i))bv_stat[i]=rd(GEN7_CP_BV_SQE_STAT_DATA);
    }
    IOLog("PONG FAULT HW: rbbm=%#x rbbm3=%#x cp1=%#x cp_hw=%#x bv_hw=%#x uche_pf=%#x\n",
        rd(GEN7_RBBM_STATUS),rd(GEN7_RBBM_STATUS3),rd(GEN7_CP_STATUS_1),
        rd(GEN7_CP_HW_FAULT),rd(GEN7_CP_BV_HW_FAULT),rd(GEN7_UCHE_CLIENT_PF));
    IOLog("PONG FAULT SQE: br=[%#x,%#x,%#x,%#x] bv=[%#x,%#x,%#x,%#x]\n",
        br_stat[0],br_stat[1],br_stat[2],br_stat[3],
        bv_stat[0],bv_stat[1],bv_stat[2],bv_stat[3]);
    IOLog("PONG FAULT LPAC: ib1=%#llx rem=%u ib2=%#llx rem=%u\n",
        (unsigned long long)((uint64_t(rd(GEN7_CP_LPAC_IB1_BASE_HI))<<32)|rd(GEN7_CP_LPAC_IB1_BASE)),
        rd(GEN7_CP_LPAC_IB1_REM_SIZE),
        (unsigned long long)((uint64_t(rd(GEN7_CP_LPAC_IB2_BASE_HI))<<32)|rd(GEN7_CP_LPAC_IB2_BASE)),
        rd(GEN7_CP_LPAC_IB2_REM_SIZE));

    (void)installed;(void)ib1_base;(void)ib1_rem;(void)ib2_base;(void)ib2_rem;
#if 0 /* ABI2 removed NativeAdrenoVm::commandWords; keep hardware fault register dump above. */
    NativeAdrenoVm *faultVm=nullptr;
    int vmClient=-2;
    unsigned vmAsid=0;
    if(installed==processRoot(nullptr)) {
        faultVm=&gpu->vm;vmClient=-1;
        vmAsid=gpu->context.configHandle()?gpu->context.configHandle()->asid:0;
    } else {
        for(unsigned i=0;i<NativeAdrenoMaxClients;++i) {
            PongProcessVm *sp=processSpaces[i];
            if(sp && installed==processRoot(sp)) {
                faultVm=&sp->vm;vmClient=int(i);vmAsid=sp->asid;break;
            }
        }
    }
    IOLog("PONG FAULT VM: client=%d asid=%u vm=%p poisoned=%u objs=%zu spans=%zu next_h=%llu\n",
        vmClient,vmAsid,faultVm,faultVm?unsigned(faultVm->poisoned()):1u,
        faultVm?faultVm->objectCount():0,faultVm?faultVm->spanCount():0,
        (unsigned long long)(faultVm?faultVm->nextHandle():0));

    auto logIovaInfo=[&](const char *tag,uint64_t addr) {
        if(!faultVm || !addr)return;
        const uint64_t h=faultVm->handleAt(addr);
        uint64_t base=0;size_t bytes=0;unsigned perms=0;
        const IOReturn st=h?faultVm->describe(h,&base,&bytes,&perms):kIOReturnNotFound;
        IOLog("PONG FAULT BO[%s]: addr=%#llx handle=%llu st=%#x base=%#llx bytes=%#zx perms=%#x\n",
            tag,(unsigned long long)addr,(unsigned long long)h,unsigned(st),
            (unsigned long long)base,bytes,perms);
    };
    logIovaInfo("IB1",ib1_base);
    logIovaInfo("IB2",ib2_base);
    logIovaInfo("FAR32",0xe0026000ULL);
    logIovaInfo("FAR",0xfe0026000ULL);

    if(faultVm && !faultVm->poisoned()) {
        const uint64_t maxH=faultVm->nextHandle();
        const size_t totalObjs=faultVm->objectCount();
        unsigned logged=0,hits=0;
        size_t scannedBytes=0;
        for(uint64_t h=1;h<maxH && h<16384;++h) {
            uint64_t base=0;size_t bytes=0;unsigned perms=0;
            if(faultVm->describe(h,&base,&bytes,&perms))continue;
            if(((totalObjs<=80 && logged<80) || base>=0x38000000ULL || base+bytes<=0x21000000ULL) && logged<80) {
                IOLog("PONG FAULT VM_BO[%llu]: iova=%#llx..%#llx bytes=%#zx perms=%#x\n",
                    (unsigned long long)h,(unsigned long long)base,
                    (unsigned long long)(base+bytes),bytes,perms);
                ++logged;
            }
            if(bytes>=8 && bytes<=64u*1024u*1024u && scannedBytes+bytes<=192u*1024u*1024u) {
                const volatile uint32_t *w=faultVm->commandWords(base,bytes);
                if(w) {
                    scannedBytes+=bytes;
                    const size_t nw=bytes/4;
                    for(size_t idx=0;idx<nw && hits<32;++idx) {
                        const uint32_t lo=w[idx];
                        const uint32_t hi=(idx+1<nw)?w[idx+1]:0u;
                        const bool hit64=(idx+1<nw) && (lo==0xe0026000u) && ((hi&0x1ffffu)==0xfu);
                        const bool hitLo=((lo&~0xfffu)==0xe0026000u) || (lo==0xa0026000u) || (lo==0x20026000u) || (lo==0x7f001300u);
                        const bool hitHi=(idx+1<nw) && (hi==0xfu) && ((lo&0xfff00000u)==0xe0000000u);
                        const bool hitMid=(lo!=0 && (lo&0x0fffffffu)==0x00026000u);
                        if(hit64 || hitLo || hitHi || hitMid) {
                            IOLog("PONG FAULT SCAN_BO: h=%llu base=%#llx off=%#zx lo=%#x hi=%#x w+2=%#x\n",
                                (unsigned long long)h,(unsigned long long)base,idx*4,
                                lo,hi,(idx+2<nw)?w[idx+2]:0u);
                            ++hits;
                        }
                    }
                }
            }
        }
    }

    const auto &ring=gpu->buffers[1];
    const auto *rb=static_cast<const volatile uint32_t *>(ring.mapping());
    const uint32_t rb_words=uint32_t(ring.bytes()/4),rptr=rd(GEN7_CP_RB_RPTR),wptr=rd(GEN7_CP_RB_WPTR);
    struct StreamSlice {uint64_t addr;uint32_t words;uint32_t tag;};
    StreamSlice ib1s[16]{};
    unsigned ib1_count=0;
    uint32_t ib_hdr=0;
    (void)AdrenoPM4Type7(0x3f,3,&ib_hdr);
    if(rb && rb_words>=64 && !(rb_words&(rb_words-1)) && rptr<rb_words && wptr<rb_words) {
        const uint32_t mask=rb_words-1;
        const uint32_t scan_back=256;
        const uint32_t fwd_avail=(wptr+rb_words-rptr)&mask;
        const uint32_t scan_fwd=fwd_avail<64?fwd_avail:64;
        for(uint32_t off=0;off+3<scan_back+scan_fwd;++off) {
            const uint32_t at=(rptr+rb_words-scan_back+off)&mask;
            if(rb[at]!=ib_hdr)continue;
            const uint64_t a=uint64_t(rb[(at+1)&mask])|(uint64_t(rb[(at+2)&mask])<<32);
            const uint32_t c=rb[(at+3)&mask]&0xfffffu;
            if(!c || (a&3) || !faultVm || !faultVm->handleAt(a))continue;
            if(ib1_count<16)ib1s[ib1_count++]={a,c,at};
        }
    }

    if(!faultVm || faultVm->poisoned())return;

    auto dumpWordsRow=[&](const char *prefix,uint64_t baseAddr,const volatile uint32_t *ptr,uint32_t nwords) {
        for(uint32_t i=0;i<nwords;i+=8) {
            uint32_t row[8]{};
            for(unsigned k=0;k<8 && i+k<nwords;++k)row[k]=ptr[i+k];
            IOLog("PONG FAULT %s[%#llx+%#x]: %08x %08x %08x %08x %08x %08x %08x %08x\n",
                prefix,(unsigned long long)baseAddr,i*4,
                row[0],row[1],row[2],row[3],row[4],row[5],row[6],row[7]);
        }
    };

    auto dumpStream=[&](const char *label,uint64_t addr,uint32_t words,uint32_t focus,bool printAll,bool dumpRaw,
                          bool inspectPayloads,StreamSlice *matchedIb2,StreamSlice *refs,unsigned *refCount,unsigned maxRefs) {
        if(!addr || !words)return;
        const volatile uint32_t *s=faultVm->commandWords(addr,size_t(words)*4);
        if(!s) {
            IOLog("PONG FAULT %s: unmappable addr=%#llx words=%u\n",label,(unsigned long long)addr,words);
            return;
        }
        IOLog("PONG FAULT %s_HDR: addr=%#llx words=%u focus=%u\n",
            label,(unsigned long long)addr,words,focus);
        const uint32_t winStart=printAll?0:(focus>64?focus-64:0);
        const uint32_t winEnd=printAll?words:(focus+16<words?focus+16:words);
        uint32_t at=0;
        unsigned pktPrints=0;
        while(at<words) {
            const uint32_t hdr=s[at];
            const unsigned type=hdr>>28;
            if(type!=4 && type!=7) {
                IOLog("PONG FAULT %s_BAD_PKT: @%u hdr=%#x\n",label,at,hdr);
                break;
            }
            const unsigned id=(type==4)?((hdr>>8)&0x3ffffu):((hdr>>16)&127u);
            const unsigned cnt=(type==4)?(hdr&127u):(hdr&0x3fffu);
            if(cnt>words-at-1) {
                IOLog("PONG FAULT %s_TRUNC: @%u hdr=%#x cnt=%u\n",label,at,hdr,cnt);
                break;
            }
            const uint32_t pktEnd=at+1+cnt;
            if(matchedIb2 || (refs && refCount && maxRefs)) {
                if(type==7 && id==0x3f && cnt==3) {
                    const uint64_t child=uint64_t(s[at+1])|(uint64_t(s[at+2])<<32);
                    const uint32_t cw=s[at+3]&0xfffffu;
                    if(matchedIb2 && child<=ib2_base && (ib2_base-child)<uint64_t(cw)*4) {
                        *matchedIb2={child,cw,at};
                    }
                } else if(type==7 && id==0x43 && (cnt%3)==0) {
                    for(unsigned j=0;j<cnt;j+=3) {
                        const uint32_t ctrl=s[at+1+j],dc=ctrl&0xffffu;
                        const uint64_t da=uint64_t(s[at+2+j])|(uint64_t(s[at+3+j])<<32);
                        if(!dc || (ctrl&((1u<<17)|(1u<<18))))continue;
                        if(matchedIb2 && da<=ib2_base && (ib2_base-da)<uint64_t(dc)*4) {
                            *matchedIb2={da,dc,at};
                        }
                        if(refs && refCount && *refCount<maxRefs) {
                            refs[(*refCount)++]={da,dc,ctrl>>24};
                        }
                    }
                }
            }
            if(pktEnd>=winStart && at<winEnd && pktPrints<120) {
                const uint32_t w0=cnt>0?s[at+1]:0,w1=cnt>1?s[at+2]:0,w2=cnt>2?s[at+3]:0,
                               w3=cnt>3?s[at+4]:0,w4=cnt>4?s[at+5]:0,w5=cnt>5?s[at+6]:0;
                IOLog("PONG FAULT %s[@%u..%u]: t%u id=%#x cnt=%u [%x %x %x %x %x %x]\n",
                    label,at,pktEnd,type,id,cnt,w0,w1,w2,w3,w4,w5);
                if(cnt>6) {
                    const uint32_t w6=s[at+7],w7=cnt>7?s[at+8]:0,w8=cnt>8?s[at+9]:0,
                                   w9=cnt>9?s[at+10]:0,w10=cnt>10?s[at+11]:0,w11=cnt>11?s[at+12]:0;
                    IOLog("PONG FAULT %s_EXT[@%u]: [%x %x %x %x %x %x]\n",label,at,w6,w7,w8,w9,w10,w11);
                }
                ++pktPrints;
            }
            if(inspectPayloads && type==7 && (id==0x32 || id==0x34 || id==0x36) && cnt>=3) {
                const uint64_t src=uint64_t(s[at+2])|(uint64_t(s[at+3])<<32);
                if(src && !(src&3) && faultVm->handleAt(src)) {
                    const uint32_t units=(s[at+1]>>22)&0x3ffu;
                    const uint32_t dwords=(units && units*4<=64)?units*4:32;
                    const volatile uint32_t *ls=faultVm->commandWords(src,size_t(dwords)*4);
                    if(ls)dumpWordsRow("LOAD6",src,ls,dwords);
                }
            }
            if(inspectPayloads && type==7 && id==0x38 && cnt>=6) {
                const uint64_t idxBase=uint64_t(s[at+5])|(uint64_t(s[at+6])<<32);
                if(idxBase && !(idxBase&3) && faultVm->handleAt(idxBase)) {
                    const volatile uint32_t *ibp=faultVm->commandWords(idxBase,24*4);
                    if(ibp)dumpWordsRow("INDX",idxBase,ibp,24);
                }
            }
            at=pktEnd;
        }
        if(dumpRaw) {
            const uint32_t rawStart=printAll?0:(focus>24?focus-24:0);
            const uint32_t rawEnd=printAll?words:(focus+16<words?focus+16:words);
            for(uint32_t i=rawStart;i<rawEnd;i+=8) {
                uint32_t row[8]{};
                for(unsigned k=0;k<8 && i+k<rawEnd;++k)row[k]=s[i+k];
                IOLog("PONG FAULT %s_RAW[%u]: %08x %08x %08x %08x %08x %08x %08x %08x\n",
                    label,i,row[0],row[1],row[2],row[3],row[4],row[5],row[6],row[7]);
            }
        }
    };

    StreamSlice curIb1{};
    for(unsigned i=0;i<ib1_count;++i) {
        if(ib1s[i].addr<=ib1_base && (ib1_base-ib1s[i].addr)<uint64_t(ib1s[i].words)*4) {
            curIb1=ib1s[i];
        }
    }
    if(!curIb1.addr && ib1_base) {
        uint64_t bo_base=0;size_t bo_bytes=0;unsigned perms=0;
        const uint64_t h=faultVm->handleAt(ib1_base);
        if(h && !faultVm->describe(h,&bo_base,&bo_bytes,&perms) && bo_base+bo_bytes>ib1_base) {
            const size_t remBytes=bo_base+bo_bytes-ib1_base;
            curIb1={ib1_base,uint32_t((remBytes/4)<16384?(remBytes/4):16384),0};
        }
    }
    const uint32_t ib1_off=curIb1.addr?uint32_t((ib1_base-curIb1.addr)/4):0;
    const uint32_t ib1_pos=(curIb1.words>ib1_off && ib1_rem<=curIb1.words-ib1_off)?
        (curIb1.words-ib1_rem):curIb1.words;

    StreamSlice matchedIb2{};
    dumpStream("IB1",curIb1.addr,curIb1.words,ib1_pos,false,false,false,&matchedIb2,nullptr,nullptr,0);

    if(!matchedIb2.addr && ib2_base) {
        uint64_t bo_base=0;size_t bo_bytes=0;unsigned perms=0;
        const uint64_t h=faultVm->handleAt(ib2_base);
        if(h && !faultVm->describe(h,&bo_base,&bo_bytes,&perms) && bo_base+bo_bytes>ib2_base) {
            const size_t remBytes=bo_base+bo_bytes-ib2_base;
            matchedIb2={ib2_base,uint32_t((remBytes/4)<512?(remBytes/4):512),0};
        }
    }
    const uint32_t ib2_off=matchedIb2.addr?uint32_t((ib2_base-matchedIb2.addr)/4):0;
    const uint32_t ib2_pos=(matchedIb2.words>ib2_off && ib2_rem<=matchedIb2.words-ib2_off)?
        (matchedIb2.words-ib2_rem):matchedIb2.words;
    StreamSlice ib2Ds[48]{};
    unsigned ib2DsCount=0;
    dumpStream("IB2",matchedIb2.addr,matchedIb2.words,ib2_pos,true,false,true,nullptr,ib2Ds,&ib2DsCount,48);

    uint64_t vsBase=0,bsBase=0,fsBase=0,bindlessBase[4]{};
    uint32_t vsLen=0,bsLen=0,fsLen=0;
    uint64_t argTbl=0;
    for(unsigned i=0;i<ib2DsCount;++i) {
        const auto &entry=ib2Ds[i];
        IOLog("PONG FAULT DS[%u]: grp=%u addr=%#llx words=%u\n",
            i,entry.tag,(unsigned long long)entry.addr,entry.words);
        dumpStream("DS",entry.addr,entry.words,0,true,true,true,nullptr,nullptr,nullptr,0);
        const volatile uint32_t *ds=faultVm->commandWords(entry.addr,size_t(entry.words)*4);
        if(!ds)continue;
        uint32_t p=0;
        while(p<entry.words) {
            const uint32_t hdr=ds[p],t=hdr>>28;
            if(t!=4 && t!=7)break;
            const unsigned id=(t==4)?((hdr>>8)&0x3ffffu):((hdr>>16)&127u);
            const unsigned cnt=(t==4)?(hdr&127u):(hdr&0x3fffu);
            if(cnt>entry.words-p-1)break;
            auto onReg=[&](unsigned reg,uint32_t v) {
                static uint32_t vsLo=0,vsHi=0,psLo=0,psHi=0,blLo[4]{},blHi[4]{};
                if(reg==0xa81c)vsLo=v;
                else if(reg==0xa81d){vsHi=v;const uint64_t a=uint64_t(vsLo)|(uint64_t(vsHi)<<32);if(entry.tag==2)bsBase=a;else vsBase=a;}
                else if(reg==0xa824){if(entry.tag==2)bsLen=v;else vsLen=v;}
                else if(reg==0xa983)psLo=v;
                else if(reg==0xa984){psHi=v;fsBase=uint64_t(psLo)|(uint64_t(psHi)<<32);}
                else if(reg==0xab05)fsLen=v;
                else if(reg>=0xab0a && reg<0xab12){const unsigned s=(reg-0xab0a)/2;if((reg&1)==0)blLo[s]=v;else{blHi[s]=v;bindlessBase[s]=(uint64_t(blLo[s])|(uint64_t(blHi[s])<<32))&~0xfull;}}
            };
            if(t==4) {
                for(unsigned k=0;k<cnt;++k)onReg(id+k,ds[p+1+k]);
                if(id==0xab40 && cnt>=22 && !argTbl) {
                    const uint64_t cand=uint64_t(ds[p+21])|(uint64_t(ds[p+22])<<32);
                    if(cand && !(cand&3) && faultVm->handleAt(cand))argTbl=cand;
                }
            } else if(t==7 && id==0x5c && (cnt&1)==0) {
                for(unsigned k=0;k<cnt;k+=2)onReg(ds[p+1+k],ds[p+2+k]);
            }
            p+=1+cnt;
        }
    }

    auto safeDumpRegion=[&](const char *tag,uint64_t baseAddr,uint32_t maxWords) {
        if(!baseAddr || !maxWords || (baseAddr&3))return;
        const uint64_t h=faultVm->handleAt(baseAddr);
        uint64_t boBase=0;size_t boBytes=0;unsigned boPerms=0;
        if(!h || faultVm->describe(h,&boBase,&boBytes,&boPerms) || boBase+boBytes<=baseAddr)return;
        const size_t avail=(boBase+boBytes-baseAddr)/4;
        const uint32_t nw=uint32_t(avail<maxWords?avail:maxWords);
        const volatile uint32_t *w=faultVm->commandWords(baseAddr,size_t(nw)*4);
        if(w)dumpWordsRow(tag,baseAddr,w,nw);
    };
    safeDumpRegion("ARGTBL",argTbl,64);
    for(unsigned s=0;s<4;++s) {
        if(!bindlessBase[s])continue;
        safeDumpRegion("BIND0",bindlessBase[s],64);
        safeDumpRegion("BIND_5",bindlessBase[s]+5ULL*64,32);
        safeDumpRegion("BIND_7",bindlessBase[s]+7ULL*64,32);
        safeDumpRegion("BIND_32",bindlessBase[s]+0x32ULL*64,32);
    }
    safeDumpRegion("VS_BIN",vsBase,vsLen?(vsLen*32<1024?vsLen*32:1024):512);
    safeDumpRegion("BS_BIN",bsBase,bsLen?(bsLen*32<512?bsLen*32:512):384);
    if(fsBase && fsLen) {
        const uint32_t fsTotal=fsLen*32<65536?fsLen*32:65536;
        const uint64_t h=faultVm->handleAt(fsBase);
        uint64_t boBase=0;size_t boBytes=0;unsigned boPerms=0;
        if(h && !faultVm->describe(h,&boBase,&boBytes,&boPerms) && boBase+boBytes>fsBase) {
            const size_t avail=(boBase+boBytes-fsBase)/4;
            const uint32_t nw=uint32_t(avail<fsTotal?avail:fsTotal);
            const volatile uint32_t *fw=faultVm->commandWords(fsBase,size_t(nw)*4);
            if(fw) {
                const uint32_t headW=nw<512?nw:512;
                dumpWordsRow("FS_HEAD",fsBase,fw,headW);
                uint32_t catCnt[8]{},printed=0,lastEnd=0;
                for(uint32_t i=0;i+1<nw;i+=2) {
                    const uint32_t w1=fw[i+1],cat=w1>>29;
                    ++catCnt[cat];
                    if((cat==5 || cat==6) && printed<48) {
                        uint32_t s0=(i>=6)?i-6:0;
                        if(s0<lastEnd)s0=lastEnd;
                        const uint32_t s1=(i+4<nw)?i+4:nw;
                        for(uint32_t j=s0;j+1<s1;j+=2) {
                            IOLog("PONG FAULT FS_HIT[%u/cat%u]: %08x %08x\n",j/2,cat,fw[j],fw[j+1]);
                        }
                        lastEnd=s1;
                        ++printed;
                    }
                }
                IOLog("PONG FAULT FS_CATS: words=%u c0=%u c1=%u c2=%u c3=%u c4=%u c5=%u c6=%u c7=%u\n",
                    nw,catCnt[0],catCnt[1],catCnt[2],catCnt[3],catCnt[4],catCnt[5],catCnt[6],catCnt[7]);
            }
        }
    }
#endif
}
}
void PongGpuDiscardPreparedProcessVm(PongProcessVm *p)
{
    if(!p || p->attached)return;
    if(p->tables.release())return;
    delete p;
}
IOReturn PongGpuPrepareProcessVm(PongProcessVm **out)
{
    if(!out)return kIOReturnBadArgument;*out=nullptr;
    if(!gpu || !gpu->started || !client_healthy())return kIOReturnNotReady;
    auto *p=new PongProcessVm;if(!p)return kIOReturnNoMemory;
    const IOReturn status=NativeAdrenoPrepareSmmuMemory(&p->tables,32,gpu->output_bits,0,UINT64_C(0x100000000),0,1048576,
        &p->arena,&p->state,&p->visibility);
    if(status){PongGpuDiscardPreparedProcessVm(p);return status;}
    *out=p;return kIOReturnSuccess;
}
IOReturn PongGpuCreateProcessVm(PongProcessVm **prepared,PongProcessVm **out,NativeAdrenoVm **vm)
{
    if(!prepared || !*prepared || !out || !vm)return kIOReturnBadArgument;*out=nullptr;*vm=nullptr;
    if(!gpu || !gpu->started || !client_healthy())return kIOReturnNotReady;
    unsigned slot=NativeAdrenoMaxClients;
    for(unsigned i=0;i<NativeAdrenoMaxClients;++i)if(!processSpaces[i]){slot=i;break;}
    if(slot==NativeAdrenoMaxClients)return kIOReturnNoResources;
    auto *p=*prepared;*prepared=nullptr;
    p->asid=16+slot;
    ArmSmmu4KAdmitOwnedRoot=admitProcessRoot;
    IOReturn status=kIOReturnSuccess;
    if(!status) {
        processSpaces[slot]=p; // retained table ownership before inactive attach
        p->config=*gpu->context.configHandle();p->config.lower=&p->arena.config;
        p->config.lower_tables=&p->state.tables;p->config.asid=p->asid;
        NativeAdrenoVmRegion lower{&p->tables,&p->arena,&p->state};
        // A full4GiB scatter/gather address space, not a256MiB client quota.
        status=p->vm.attach(&gpu->ops.smmu,&p->config,gpu->context.streamsHandle(),&lower,nullptr,1048576,262144);
        if(!status)p->attached=true;
    }
    for(unsigned i=0;!status && i<5;++i)
        status=p->vm.map(&gpu->buffers[i],0,iovas[i],i?3:5,0,2,&p->handles[i]);
    if(status) {
        // No process command has run on this space. Uncertain mappings keep
        // their backing; never free table pages after a failed transaction.
        if(!p->vm.poisoned()) {
            bool clean=true;
            for(auto &h:p->handles)if(h){if(p->vm.unmap(h))clean=false;else h=0;}
            if(clean && (!p->attached || !p->vm.detach())) {
                processSpaces[slot]=nullptr;
                p->attached=false;
                PongGpuDiscardPreparedProcessVm(p);
            }
        }
        return status;
    }
    processSpaces[slot]=p;*out=p;*vm=&p->vm;
    IOLog("[gpu memory] independent ASID=%u user_va=3584MiB table_pages=%zu policy=on-demand\n",p->asid,p->tables.pageCount());
    return kIOReturnSuccess;
}
bool PongAdrenoCpHasWork()
{
    uint32_t readPointer = 0, writePointer = 0, status = 0;
    if (!gpu || !gpu->started || __atomic_load_n(&gpu->irq_fatal, __ATOMIC_ACQUIRE)) return false;
    const auto &regs = gpu->ops.registers;
    return !regs.read32(regs.cookie, GEN7_CP_RB_RPTR, &readPointer) &&
           !regs.read32(regs.cookie, GEN7_CP_RB_WPTR, &writePointer) &&
           (readPointer != writePointer ||
            (!regs.read32(regs.cookie, GEN7_RBBM_STATUS, &status) && (status & (1u << 23))));
}

bool PongGpuProcessSwitchPending()
{
    return gpu && gpu->tableDrainPending;
}
IOReturn PongGpuPollProcessDrain()
{
    if(!gpu || !gpu->started || !client_healthy())return kIOReturnNotReady;
    if(!gpu->tableDrainPending)return kIOReturnSuccess;
    uint32_t observedFence=0;
    const auto state=gpu->ring.observeFence(gpu->tableDrainFence,nullptr,0,&observedFence);
    const bool idle=state==NativeAdrenoRingFenceComplete &&
        rd(GEN7_CP_RB_RPTR)==rd(GEN7_CP_RB_WPTR) && !(rd(GEN7_RBBM_STATUS)&(1u<<23));
    if(idle)return kIOReturnSuccess;
    if((state==NativeAdrenoRingFenceTimeout || state==NativeAdrenoRingFenceComplete) &&
        now(nullptr)-gpu->tableDrainBegan<100000)return kIOReturnBusy;
    gpu->poisoned=true;gpu->status.noteFault();
    note("process cache drain did not complete",unsigned(state),gpu->tableDrainFence,observedFence);
    return kIOReturnIOError;
}
IOReturn PongGpuSelectProcessVm(NativeAdrenoVm *vm)
{
    if(!gpu || !gpu->started || !vm || !client_healthy())return kIOReturnNotReady;
    uint64_t root=0;
    if(vm==&gpu->vm)root=processRoot(nullptr);
    else for(auto *p:processSpaces)if(p && &p->vm==vm){root=processRoot(p);break;}
    if(!root)return kIOReturnBadArgument;
    auto &io=gpu->ops.smmu;const uint64_t cb=gpu->context.programResult()->context_offset;
    uint64_t previous=0;
    if(io.read64(io.cookie,cb+0x20,&previous) || !ownedProcessRoot(previous))return kIOReturnIOError;
    if(previous==root && !gpu->tableDrainPending)return kIOReturnSuccess;
    // Both the final fence and the actual CP/GX idle state are required.
    if(!gpu->tableDrainPending && (gpu->submit.outstanding() || rd(GEN7_CP_RB_RPTR)!=rd(GEN7_CP_RB_WPTR) || (rd(GEN7_RBBM_STATUS)&(1u<<23))))
        return kIOReturnBusy;
    // Keep the old table installed until its actual cache-drain fence and
    // idle state are observed. Return Busy while it runs: the owner drops
    // the shared gate between retries instead of sleeping under that gate.
    // selectVm also blocks the old VM from submitting during this interval.
    if(!gpu->tableDrainPending) {
        const IOReturn drain=gpu->ring.submitTableDrain(&gpu->tableDrainFence);
        if(drain)return drain;
        gpu->tableDrainBegan=now(nullptr);gpu->tableDrainPending=true;
        return kIOReturnBusy;
    }
    const IOReturn drained=PongGpuPollProcessDrain();if(drained)return drained;
    if(previous==root){gpu->tableDrainPending=false;return kIOReturnSuccess;}
    if(io.barrier(io.cookie) || io.write64(io.cookie,cb+0x20,root) || io.barrier(io.cookie))return kIOReturnIOError;
    uint64_t observed=0;
    if(io.read64(io.cookie,cb+0x20,&observed) || observed!=root)return kIOReturnIOError;
    ArmSmmu4KProgramResult sync{};
    if(ArmSmmu4KSyncContextTlb(&io,cb,unsigned(root>>48),0,4096,&sync)!=ArmSmmu4KSuccess)return kIOReturnIOError;
    gpu->tableDrainPending=false;
    static uint64_t switches;
    if(++switches<=8 || !(switches%1024))IOLog("[gpu memory] actual CPU table switch=%llu ASID=%u ring-idle=1\n",switches,unsigned(root>>48));
    return kIOReturnSuccess;
}
IOReturn PongGpuDeactivateProcessVm(PongProcessVm *p)
{
    if(!p || !p->attached)return kIOReturnBadArgument;
    const IOReturn drained=PongGpuPollProcessDrain();if(drained)return drained;
    return gpu->submit.usesVm(&p->vm)?gpu->submit.selectVm(&gpu->vm):kIOReturnSuccess;
}
IOReturn PongGpuDestroyProcessVm(PongProcessVm *p,PongProcessVm **retired)
{
    if(!retired)return kIOReturnBadArgument;*retired=nullptr;
    if(!p || !p->attached)return kIOReturnBadArgument;
    gpu->submit.cancelAdmission(&p->vm);
    // An enumeration probe that never submitted did not install its table.
    // Destroy it without switching the active compositor into the kernel VM.
    if(gpu->submit.usesVm(&p->vm)) {
        const IOReturn selected=gpu->submit.selectVm(&gpu->vm);if(selected)return selected;
    }
    uint64_t installed=0;
    if(gpu->ops.smmu.read64(gpu->ops.smmu.cookie,gpu->context.programResult()->context_offset+0x20,&installed) ||
       installed==processRoot(p))return kIOReturnBusy;
    for(auto &h:p->handles)if(h){const IOReturn status=p->vm.unmap(h);if(status)return status;h=0;}
    ArmSmmu4KProgramResult sync{};
    if(ArmSmmu4KSyncContextTlb(&gpu->ops.smmu,gpu->context.programResult()->context_offset,p->asid,0,4096,&sync)!=ArmSmmu4KSuccess)
        return kIOReturnIOError;
    IOReturn status=p->vm.detach();if(status)return status;
    for(auto &space:processSpaces)if(space==p){space=nullptr;break;}
    p->attached=false;*retired=p;return kIOReturnSuccess;
}
