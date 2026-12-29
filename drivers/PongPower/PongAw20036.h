/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Nothing Phone (2) (pong, SM8475) AW20036 3x12 Glyph LED matrix register codec.
 *
 * Register values and factory per-channel current balancing match
 * NothingOSS SM8475 c402fcdb3a1523d10b15ef1123bced45456f7592
 * (drivers/leds/leds-aw20036.* and actual Pong DT). Channels 1 and 25 are
 * unpopulated/disabled on Pong and must always stay 0. Pure codec: no I/O,
 * no waits, no OS dependencies. */
#ifndef PONG_AW20036_H
#define PONG_AW20036_H

#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PONG_AW20036_ADDR             0x3au
#define PONG_AW20036_CHIP_ID          0x18u
#define PONG_AW20036_CHANNELS         36u
#define PONG_AW20036_ACTIVE_LEDS      34u
#define PONG_AW20036_DEFAULT_MAX_FADE 128u
#define PONG_AW20036_FACTORY_GLOBAL   0x58u
#define PONG_AW20036_FACTORY_ROWS     0x02u

/* Register addresses (page 0xc0 control, page 0xc4 paired DIM/FADE SRAM) */
enum {
    kAw20036RegChipId = 0x00u,
    kAw20036RegSleep  = 0x01u,   /* bit 7 = SLPCR.SLEEP (1=sleep, 0=active) */
    kAw20036RegReset  = 0x02u,
    kAw20036RegGlobal = 0x03u,   /* 0x58 = stock current code 5 */
    kAw20036RegRows   = 0x80u,   /* 0x02 = 3 rows */
    kAw20036RegPage   = 0xf0u,
    kAw20036PageCtrl  = 0xc0u,
    kAw20036PageSram  = 0xc4u,
    kAw20036SleepBit  = 0x80u
};

/* Factory per-channel DIM balancing (NothingOSS Pong DT). Channels 1 and 25 stay 0. */
static const uint8_t kPongAw20036Dim[PONG_AW20036_CHANNELS] = {
    38,  0,  4,  4,  4,  4,  4,  4,  4,  4,  3,  4,
    53, 63,  4,  4,  4,  4,  4,  4,  4,  2,  4,  4,
    33,  0,  4,  5, 30, 27, 63, 30, 21,  2,  4,  4
};

/* Factory init control registers (written after SW reset, before waking from sleep). */
static const uint8_t kPongAw20036InitRegs[8][2] = {
    {0x03u, PONG_AW20036_FACTORY_GLOBAL},
    {0x80u, PONG_AW20036_FACTORY_ROWS},
    {0x81u, 0x11u},
    {0x82u, 0x36u},
    {0x83u, 0xffu},
    {0x84u, 0x04u},
    {0x85u, 0x58u},
    {0x86u, 0x03u}
};

static inline uint8_t pong_aw20036_dim(uint32_t channel)
{
    return channel < PONG_AW20036_CHANNELS ? kPongAw20036Dim[channel] : 0u;
}

static inline uint8_t pong_aw20036_channel_fade(uint32_t channel, uint8_t master_fade)
{
    if (channel >= PONG_AW20036_CHANNELS || kPongAw20036Dim[channel] == 0u) return 0u;
    return master_fade;
}

static inline bool pong_aw20036_ctrl_valid(uint32_t global_reg, uint32_t rows_reg)
{
    return global_reg == PONG_AW20036_FACTORY_GLOBAL && rows_reg == PONG_AW20036_FACTORY_ROWS;
}

#ifdef __cplusplus
}
#endif
#endif /* PONG_AW20036_H */
