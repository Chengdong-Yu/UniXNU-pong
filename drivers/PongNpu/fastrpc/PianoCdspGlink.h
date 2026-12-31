// SPDX-License-Identifier: BSD-2-Clause-Patent
// The CDSP edge's GLINK, offered to a client kext (the NPU lane's S3: PianoFastrpc opens the FastRPC channel
// fastrpcglink-apps-dsp on it). PianoCdsp owns the QcomGlink instance and its SMEM FIFOs and services it on its DSP
// thread; every call below may be made from any kernel thread, and every client callback runs on that DSP thread.
// The DSP's restart tears the edge down: state(0) is delivered at the stop, the channels are gone, and a client
// that wants the channel again opens it once piano_cdsp_glink_up() reads 1 after the next bring-up.
#ifndef PIANO_CDSP_GLINK_H
#define PIANO_CDSP_GLINK_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The client's two callbacks, both on PianoCdsp's DSP thread. state(0) also arrives when the DSP goes down. */
typedef struct {
    void (*state)(void *context, int up);
    void (*receive)(void *context, const uint8_t *data, uint32_t length);
} PianoCdspGlinkClient;

/* Registers a channel by name and sends OPEN. intent_count receive buffers of intent_size bytes in storage
 * (caller-owned, stays valid while the channel is open). Returns 0 once queued (state(up) confirms the open),
 * negative when the request cannot be queued (no DSP session, no slot, name too long). */
int piano_cdsp_glink_open(const char *name, uint32_t intent_size, uint32_t intent_count, uint8_t *storage,
                          const PianoCdspGlinkClient *client, void *context);

/* Sends one complete message on the channel. Bounded wait: the DSP thread drains the queue, a send the DSP cannot
 * take yet (no receive intent, no FIFO room) is retried on RX or watchdog wakes. 0 sent; -1 not sent within 2 s; -2 the DSP
 * is down or the channel is not open. */
int piano_cdsp_glink_send(const char *name, const void *data, uint32_t length);

/* 1 while the DSP session and the GLINK edge are up (the bring-up's gUp, not a per-channel fact). */
int piano_cdsp_glink_up(void);

/* FastRPC publishes its ready, live DSP process count under its own lock. This only signals the
 * CDSP thread. It must never take a bridge lock or wait for RPMh. */
void piano_cdsp_glink_fastrpc_clients(uint32_t count);

/* Cumulative CDSP GLINK service batches. Count actual IPCC GLINK wakes and
 * polls that recovered RX work separately. Neither is a per-message count. */
typedef struct {
    uint64_t irq_wakes, poll_fallbacks;
    uint32_t requested, armed;
} PianoCdspGlinkStats;
void piano_cdsp_glink_stats(PianoCdspGlinkStats *out);

/* From a client thread, queues CLOSE and waits until local callbacks are
 * detached. A stalled FIFO can delay local detach by up to two seconds. */
int piano_cdsp_glink_close(const char *name);

#ifdef __cplusplus
}
#endif
#endif
