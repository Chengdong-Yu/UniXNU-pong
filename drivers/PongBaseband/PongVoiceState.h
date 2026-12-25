/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Actual VOICE AllCallStatus, without numbers, SIP URIs or inferred states.
 * Source identifies the physical endpoint/client, not an assumed SIM slot.
 * valid0 is unknown, distinct from a real empty call list.
 */
#define PONG_VOICE_STATE_VERSION 1u
#define PONG_VOICE_MAX_CALLS 8u
struct PongVoiceCall {
    uint32_t id,state,type,direction,mode,multipart,als;
};
struct PongVoiceState {
    uint32_t version,bytes,valid,count;
    uint64_t generation,timestamp;
    uint32_t local,node,port,reserved;
    struct PongVoiceCall calls[PONG_VOICE_MAX_CALLS];
};
#ifdef __cplusplus
extern "C" {
#endif
/* Thread context only: copies under the transport lock. Consumers queue
 * their own work, never wait for DSP completion in a state callback.
 */
bool pong_baseband_copy_voice_state(struct PongVoiceState *);
#ifdef __cplusplus
}
#endif
