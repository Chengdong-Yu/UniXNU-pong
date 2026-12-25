/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Owned kernel frame transport. No userspace event source, device-node
 * consumer, synthetic wake, or key generator. Goodix commits whole frames.
 */
#include "PongInput.h"
#include <kern/locks.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include "PongButtonCodes.h"
#include <string.h>
static LCK_GRP_DECLARE(pong_hid_group,"pong-kernel-hid");
static LCK_MTX_DECLARE(pong_hid_lock,&pong_hid_group);
static struct PongInputFrame current;
static unsigned ready;
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
static uint32_t touchFrames;
uint32_t pong_touch_activity_count(void);
uint32_t pong_touch_activity_count(void) {
    return __atomic_load_n(&touchFrames, __ATOMIC_RELAXED);
}
#endif
static uint64_t touchTimestamp,buttonTimestamp;
static struct Sink {PongInputSink function;void *context;unsigned busy;} sinks[3];
static void deliver(unsigned kind) {
    struct PongInputFrame frame;PongInputSink function;void *context;
    lck_mtx_lock(&pong_hid_lock);
    struct Sink *sink=&sinks[kind];function=sink->function;context=sink->context;
    frame=current;frame.timestamp=kind?buttonTimestamp:touchTimestamp;
    if(function)++sink->busy;
    lck_mtx_unlock(&pong_hid_lock);
    if(!function)return;
    function(context,&frame);
    lck_mtx_lock(&pong_hid_lock);
    if(!--sink->busy)wakeup(sink);
    lck_mtx_unlock(&pong_hid_lock);
}
int pong_input_set_sink(unsigned kind,PongInputSink function,void *context) {
    if(kind>2||(function&&!context))return EINVAL;
    lck_mtx_lock(&pong_hid_lock);struct Sink *sink=&sinks[kind];
    if(function&&sink->function){lck_mtx_unlock(&pong_hid_lock);return EBUSY;}
    sink->function=0;
    while(sink->busy)msleep(sink,&pong_hid_lock,PZERO,"pong-hid-drain",0);
    sink->context=context;sink->function=function;
    lck_mtx_unlock(&pong_hid_lock);return 0;
}
void pong_input_snapshot(struct PongInputFrame *out) {
    if(!out)return;lck_mtx_lock(&pong_hid_lock);*out=current;lck_mtx_unlock(&pong_hid_lock);
}
void pong_input_contact(uint32_t type,uint32_t finger,uint32_t x,uint32_t y,uint64_t stamp) {
    if(type<PONG_TOUCH_DOWN||type>PONG_BUTTON_UP||finger>=(type>=PONG_BUTTON_DOWN?3u:10u))return;
    lck_mtx_lock(&pong_hid_lock);
    if(type>=PONG_BUTTON_DOWN) {
        const uint32_t bit=1u<<(finger+1); // Power, Volume Increment, Decrement
        if(type==PONG_BUTTON_DOWN)current.buttons|=bit;else current.buttons&=~bit;
        current.timestamp=buttonTimestamp=stamp;++current.sequence;
    }else {
        if(type==PONG_TOUCH_UP)current.active&=~(1u<<finger);else current.active|=1u<<finger;
        current.x[finger]=(uint16_t)(x>65535?65535:x);
        current.y[finger]=(uint16_t)(y>65535?65535:y);
    }
    lck_mtx_unlock(&pong_hid_lock);
    if(type>=PONG_BUTTON_DOWN){deliver(1);deliver(2);}
}
void pong_input_commit(uint64_t stamp) {
    lck_mtx_lock(&pong_hid_lock);current.timestamp=touchTimestamp=stamp;++current.sequence;lck_mtx_unlock(&pong_hid_lock);
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
    __atomic_fetch_add(&touchFrames, 1, __ATOMIC_RELAXED);
#endif
    deliver(0);
}

void pong_input_source_ready(unsigned kind) {
    if(kind<2)__atomic_or_fetch(&ready,1u<<kind,__ATOMIC_RELEASE);
}
int pong_input_is_ready(unsigned kind) {
    return kind<3&&(__atomic_load_n(&ready,__ATOMIC_ACQUIRE)&(1u<<(kind==2?1:kind)));
}
