/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include <IOKit/IOService.h>
#include <libkern/OSKextLib.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include "PongPlatformResources.h"
#include "../PongBaseband/PongModemRuntime.h"
extern kmod_info_t g_kernel_kmod_info;
#include "../PongBootCapture/PongBootCapture.h"
extern "C" void pong_usb_native_start(void);
extern "C" {
void PongAudioServiceStaticInit(void);
void PongBasebandServiceStaticInit(void);
void pong_glyph_start_optional(void);
void pong_software_aes_start_optional(void);
void pong_watchdog_start_optional(void);
void pong_kernel_hid_start(void);
void pong_baseband_pdp_start_optional(void);
bool pong_audio_service_classes_ready(void) {
 static uint32_t state;
 uint32_t expected=0;
 if(__atomic_compare_exchange_n(&state,&expected,1,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
  void *h=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
  if(!h){__atomic_store_n(&state,3,__ATOMIC_RELEASE);return false;}
  PongAudioServiceStaticInit();
  __atomic_store_n(&state,OSMetaClass::postModLoad(h)==0?2u:3u,__ATOMIC_RELEASE);
 }
 // Never repeat partially failed C++ meta-class constructors or wait on
 // another optional caller. Actual endpoint publication stays independent.
 return __atomic_load_n(&state,__ATOMIC_ACQUIRE)==2;
}
bool pong_baseband_service_classes_ready(void) {
 static uint32_t state;
 uint32_t expected=0;
 if(__atomic_compare_exchange_n(&state,&expected,1,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
  void *h=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
  if(!h){__atomic_store_n(&state,3,__ATOMIC_RELEASE);return false;}
  PongBasebandServiceStaticInit();
  __atomic_store_n(&state,OSMetaClass::postModLoad(h)==0?2u:3u,__ATOMIC_RELEASE);
 }
 // An optional cellular class failure cannot prevent USB/audio publication.
 return __atomic_load_n(&state,__ATOMIC_ACQUIRE)==2;
}
void sheng_adsp_probe(void);
void sheng_audio_probe(void);
void pong_slpi_probe(void);
void pong_video_probe(void) __attribute__((weak_import));
void sheng_battery_start(void);
void PongBatteryStaticInit(void);
volatile int32_t native_battery_stats[16];
void pong_power_start_optional(void) {
 pong_rpmh_init();
 PongBootCapture::preparePanicReturn();
 PongBootCapture::prepareNativeRestart();
 PongBootCapture::start();
 pong_software_aes_start_optional();
 pong_watchdog_start_optional();
 // Register the transport classes independently of ADSP readiness. Actual
 // USB/audio services still publish only after their own hardware succeeds.
 pong_usb_native_start();
 pong_glyph_start_optional();
 pong_kernel_hid_start();
 pong_baseband_pdp_start_optional();
 unsigned enabled=0;PE_parse_boot_argn("pong_adsp",&enabled,sizeof(enabled));
 if(enabled!=2)return;
 static uint32_t started;
 if(__atomic_exchange_n(&started,1,__ATOMIC_ACQ_REL))return;
 sheng_adsp_probe();
 pong_modem_start_optional();
 // DSP channel registration is ready synchronously; remote opens follow
 // only after firmware and PAS prerequisites complete on its worker.
 void *h=OSMetaClass::preModLoad(g_kernel_kmod_info.name);
 if(h){PongBatteryStaticInit();if(!OSMetaClass::postModLoad(h))sheng_battery_start();}
 sheng_audio_probe();
 pong_slpi_probe();
 if(pong_video_probe)pong_video_probe();
}
}
