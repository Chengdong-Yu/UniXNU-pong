// SPDX-License-Identifier: BSD-2-Clause-Patent
// Read-only sysctls for AppleKeyStoreState and SoftwareAES/vmm-hide diagnostics.
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/sysctl.h>
#include <IOKit/IOLib.h>
#include <pexpert/pexpert.h>
#include <string.h>

#define PAD_DC __attribute__((section("__DATA_CONST,__const")))
#define PAD_LOAD(symbol) (&(symbol) ? __atomic_load_n(&(symbol), __ATOMIC_RELAXED) : 0)

// Referenced from PongKeyStoreProbe.cpp so static archive linking pulls this object in.
volatile uint32_t pong_auth_diag_linked = 1;

SYSCTL_DECL(_kern);

#include "FairPlayDiagExport.h"
extern volatile uint32_t native_aes_registered __attribute__((weak_import));
extern volatile uint32_t native_aes_fairplay_key_uses __attribute__((weak_import));
extern volatile uint32_t native_aes_fairplay_89c_uses __attribute__((weak_import));
extern volatile uint32_t native_aes_last_unsupported_bits __attribute__((weak_import));
extern volatile uint32_t native_aes_nonce_key_uses __attribute__((weak_import));
extern volatile uint32_t native_aes_unsupported_key __attribute__((weak_import));
extern volatile uint32_t native_aes_last_unsupported_selector __attribute__((weak_import));
extern volatile uint32_t native_aes_key_queries __attribute__((weak_import));
extern volatile uint32_t native_aes_refused_queries __attribute__((weak_import));
extern volatile uint32_t native_aes_last_refused_query __attribute__((weak_import));
extern volatile uint32_t native_aes_bad_requests __attribute__((weak_import));
extern volatile uint32_t native_vmm_hide_hits __attribute__((weak_import));

static int unixnu_fairplay_diag SYSCTL_HANDLER_ARGS {
#pragma unused(oidp, arg1, arg2)
  char hide[256];
  char text[SHENG_FAIRPLAY_DIAG_TEXT];
  if (!PE_parse_boot_argn("vmm-hide", hide, sizeof hide)) hide[0] = 0;
  hide[sizeof hide - 1] = 0;
  const struct sheng_fairplay_diag diag = {
      .aes_registered = PAD_LOAD(native_aes_registered),
      .vmm_hide_hits = PAD_LOAD(native_vmm_hide_hits),
      .fairplay_uses = PAD_LOAD(native_aes_fairplay_key_uses),
      .fairplay_89c_uses = PAD_LOAD(native_aes_fairplay_89c_uses),
      .nonce_uses = PAD_LOAD(native_aes_nonce_key_uses),
      .unsupported_uses = PAD_LOAD(native_aes_unsupported_key),
      .last_unsupported_selector = PAD_LOAD(native_aes_last_unsupported_selector),
      .last_unsupported_bits = PAD_LOAD(native_aes_last_unsupported_bits),
      .key_queries = PAD_LOAD(native_aes_key_queries),
      .refused_queries = PAD_LOAD(native_aes_refused_queries),
      .last_refused_query = PAD_LOAD(native_aes_last_refused_query),
      .bad_requests = PAD_LOAD(native_aes_bad_requests),
  };
  const size_t length = sheng_fairplay_diag_text(&diag, hide, text, sizeof text);
  return SYSCTL_OUT(req, text, length);
}
static const char d_fp_diag[] PAD_DC = "SoftwareAES selector, question and malformed-request counters and vmm-hide telemetry";
SYSCTL_PROC(_kern, OID_AUTO, unixnu_fairplay_diag, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            NULL, 0, unixnu_fairplay_diag, "A", d_fp_diag);

#include "AksDiagExport.h"
extern _Bool native_aks_state_enabled(void) __attribute__((weak_import));
extern uint32_t native_aks_lock_state(void) __attribute__((weak_import));
extern int native_aks_per_user_not_found(void) __attribute__((weak_import));
extern volatile uint32_t native_keyevents_stage __attribute__((weak_import));
extern volatile uint32_t native_keyevents_refused_opens __attribute__((weak_import));
extern volatile uint32_t native_aks_opens __attribute__((weak_import));
extern volatile uint32_t native_aks_calls __attribute__((weak_import));
extern volatile uint32_t native_aks_user_calls __attribute__((weak_import));
extern volatile uint32_t native_aks_overflow_calls __attribute__((weak_import));
extern volatile uint32_t native_aks_last_overflow_sel __attribute__((weak_import));
extern volatile uint32_t native_aks_sel_count[SHENG_AKS_DIAG_SELECTORS] __attribute__((weak_import));
extern volatile int32_t native_aks_sel_rc[SHENG_AKS_DIAG_SELECTORS] __attribute__((weak_import));
extern volatile uint32_t native_aks_user_sel_count[SHENG_AKS_DIAG_SELECTORS] __attribute__((weak_import));
extern volatile int32_t native_aks_user_sel_rc[SHENG_AKS_DIAG_SELECTORS] __attribute__((weak_import));
extern volatile uint32_t native_aks_ring_seq __attribute__((weak_import));
extern struct sheng_aks_ring_entry native_aks_ring[SHENG_AKS_DIAG_RING] __attribute__((weak_import));

static int unixnu_aks_diag SYSCTL_HANDLER_ARGS {
#pragma unused(oidp, arg1, arg2)
  struct sheng_aks_diag *diag = IOMallocData(sizeof *diag);
  char *text = IOMallocData(SHENG_AKS_DIAG_TEXT);
  int error = ENOMEM;
  if (diag && text) {
    memset(diag, 0, sizeof *diag);
    diag->enabled = &native_aks_state_enabled ? (uint32_t)native_aks_state_enabled() : 0u;
    diag->stage = PAD_LOAD(native_keyevents_stage);
    diag->lock_state = &native_aks_lock_state ? native_aks_lock_state() : 0u;
    diag->per_user_not_found = &native_aks_per_user_not_found ? (uint32_t)(native_aks_per_user_not_found() > 0) : 0u;
    diag->opens = PAD_LOAD(native_aks_opens);
    diag->refused_opens = PAD_LOAD(native_keyevents_refused_opens);
    diag->calls = PAD_LOAD(native_aks_calls);
    diag->user_calls = PAD_LOAD(native_aks_user_calls);
    diag->overflow_calls = PAD_LOAD(native_aks_overflow_calls);
    diag->last_overflow_sel = PAD_LOAD(native_aks_last_overflow_sel);
    for (unsigned s = 0; s < SHENG_AKS_DIAG_SELECTORS; ++s) {
      if (&native_aks_sel_count) diag->count[s] = __atomic_load_n(&native_aks_sel_count[s], __ATOMIC_RELAXED);
      if (&native_aks_sel_rc) diag->last_rc[s] = __atomic_load_n(&native_aks_sel_rc[s], __ATOMIC_RELAXED);
      if (&native_aks_user_sel_count) diag->user_count[s] = __atomic_load_n(&native_aks_user_sel_count[s], __ATOMIC_RELAXED);
      if (&native_aks_user_sel_rc) diag->last_user_rc[s] = __atomic_load_n(&native_aks_user_sel_rc[s], __ATOMIC_RELAXED);
    }
    if (&native_aks_ring_seq && &native_aks_ring) {
      diag->ring_seq = __atomic_load_n(&native_aks_ring_seq, __ATOMIC_ACQUIRE);
      for (unsigned i = 0; i < SHENG_AKS_DIAG_RING; ++i) {
        const uint32_t seq = __atomic_load_n(&native_aks_ring[i].seq, __ATOMIC_ACQUIRE);
        struct sheng_aks_ring_entry copy = {
            .pid = __atomic_load_n(&native_aks_ring[i].pid, __ATOMIC_RELAXED),
            .selector = __atomic_load_n(&native_aks_ring[i].selector, __ATOMIC_RELAXED),
            .in_count = __atomic_load_n(&native_aks_ring[i].in_count, __ATOMIC_RELAXED),
            .in0_i32 = __atomic_load_n(&native_aks_ring[i].in0_i32, __ATOMIC_RELAXED),
            .rc = __atomic_load_n(&native_aks_ring[i].rc, __ATOMIC_RELAXED),
        };
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (seq && __atomic_load_n(&native_aks_ring[i].seq, __ATOMIC_RELAXED) == seq) {
          copy.seq = seq;
          diag->ring[i] = copy;
        }
      }
    }
    const size_t length = sheng_aks_diag_text(diag, text, SHENG_AKS_DIAG_TEXT);
    error = SYSCTL_OUT(req, text, length);
  }
  if (diag) IOFreeData(diag, sizeof *diag);
  if (text) IOFreeData(text, SHENG_AKS_DIAG_TEXT);
  return error;
}
static const char d_aks_diag[] PAD_DC = "AppleKeyStoreState selector, per-user handle and recent-call telemetry";
SYSCTL_PROC(_kern, OID_AUTO, unixnu_aks_diag, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            NULL, 0, unixnu_aks_diag, "A", d_aks_diag);
