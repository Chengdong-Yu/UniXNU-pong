// SPDX-License-Identifier: BSD-2-Clause-Patent
// Weak defaults for optional upstream weak_import hooks from ArmCpu (13a27d4),
// RamBlock (847e720), and GopFramebuffer (53f49cd) that ld64 rejects as
// unresolved in static arm64e -mkernel links on Pong.
#include <stdint.h>

extern "C" {
extern int native_ufs_store_read(uint64_t rel, uint32_t blocks, void *dst);

struct PongUfsStoreRun {
    uint64_t rel;
    uint32_t blocks;
    void *dst;
};


int native_ufs_store_readv(const PongUfsStoreRun *runs, uint32_t count)
{
    if (!runs) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (!native_ufs_store_read(runs[i].rel, runs[i].blocks, runs[i].dst)) {
            return 0;
        }
    }
    return 1;
}

void *arm64_platform_idle_enter_hook = nullptr;
void *arm64_platform_idle_resume_hook = nullptr;
volatile uint32_t native_external_display_active = 0;
volatile uint32_t sheng_system_sleeping = 0;

bool sheng_sched_has_active_gpu_render(void) { return false; }

bool native_dpu_ubwc_ready(void) { return false; }
void native_dpu_set_scanout_slot(unsigned, uint64_t) {}
bool native_dpu_retain_ubwc_companion(uint64_t, void **, uint32_t *, uint32_t *, uint32_t *, uint32_t *) { return false; }
bool native_dpu_ubwc_companion_matches(uint64_t, const void *, bool) { return true; }
bool native_dpu_query_ubwc_surface(uint64_t, uint32_t *, uint32_t *, uint32_t *, uint32_t *) { return false; }
int qcom_dsi_backlight_set_level(int32_t) { return (int)0xe00002c7u; }
int sheng_backlight_set_level(int32_t) { return (int)0xe00002c7u; }
int qcom_dsi_backlight_set_nits(int32_t) { return (int)0xe00002c7u; }
uint64_t native_legacy_surface_plane_offset(void *, uint32_t) { return 0; }
uint64_t native_legacy_surface_plane_stride(void *, uint32_t) { return 0; }
uint64_t native_legacy_surface_plane_width(void *, uint32_t) { return 0; }
uint64_t native_legacy_surface_plane_height(void *, uint32_t) { return 0; }
uint64_t native_legacy_surface_plane_element(void *, uint32_t) { return 0; }
uint64_t native_legacy_surface_plane_size(void *, uint32_t) { return 0; }
void *native_legacy_surface_copy_value(void *, const char *, uint32_t *) { return nullptr; }

void sheng_display_standby_wait_awake(void) {}
int sheng_dpu_vblank_register(void (*)(void *), void *) { return -1; }
void sheng_dpu_vblank_arm(bool) {}
uint64_t sheng_dpu_vblank_last_abs(void) { return 0; }
void sheng_gpu_note_display_wait(void) {}

extern uint64_t sheng_cpu_idle_mach(int cpu);
uint64_t pong_cpu_idle_mach(unsigned int cpu) { return sheng_cpu_idle_mach((int)cpu); }

char PE_builtin_boot_args[] =
    "validation_disables=0x11040 sched_preemption_disable_debug_mode=0 interrupt-masked-debug-mode=0 "
    "timebase-user=1 boot-payload-release=1 pong_cpu_policy=2 pong_mem_max=1 pong_gpu_lock_max=1 pong_prime_core=1 armcpu-idle-latency-us=20 pong_cpu_boost=1 cpufreq-boost=1 gpu-bo-contig=16 gpu-preempt-aging-us=250000 gpu-preempt-min-slice-us=4000 gop-timed-present=1 disable-watchdogd=1 gpu-pool=0 acm_fastsim=1 vm_compression_limit=163840 disable_exc_resource=1 "
    "exec-env=iconservicesagent:CI_ENABLE_MPS=0 "
    "offline-key-events=1 aks=1 aks-sls=3 aks-data-identity=1 aks-keybag=1 "
    "vmm-hide=adid,fairplayd,fairplaydeviceidentityd,akd,corebrightnessd,apsd,identityservicesd,imagent,AirPlayXPCHelper,AirPlayUIAgent,sharingd,rapportd,ControlCenter,wifip2pd,Weather,WeatherWidget "
    "deny-exec=/usr/libexec/mobileactivationd,/usr/libexec/cryptexd,/usr/libexec/wifip2pd,/usr/libexec/PerfPowerServices,/usr/libexec/coreduetd,/usr/libexec/ReportMemoryException";
}
