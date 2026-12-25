/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#ifndef PONG_KERNEL_INPUT_H
#define PONG_KERNEL_INPUT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define PONG_INPUT_CONTACTS 10
struct PongInputFrame {
    uint64_t timestamp;
    uint32_t sequence,active,buttons;
    uint16_t x[PONG_INPUT_CONTACTS],y[PONG_INPUT_CONTACTS];
};
typedef void (*PongInputSink)(void *,const struct PongInputFrame *);
/* The owner must unregister outside its workloop before releasing context.
 * Unregister waits for all callbacks to finish; no callback runs under lock. */
int pong_input_set_sink(unsigned kind,PongInputSink,void *context);
void pong_input_snapshot(struct PongInputFrame *);
void pong_input_contact(uint32_t type,uint32_t finger,uint32_t x,uint32_t y,uint64_t stamp);
void pong_input_commit(uint64_t stamp);
void pong_input_source_ready(unsigned kind);
int pong_input_is_ready(unsigned kind);
void pong_kernel_hid_start(void);
#ifdef __cplusplus
}
#endif
#endif
