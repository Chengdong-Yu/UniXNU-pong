/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Pure macOS 27.3 (Mac17,11 / k114cap) PROLED glowing Apple logo compatibility
 * definitions and PWM state reducer. Zero board/SoC/LED-chip dependencies.
 *
 * ADT table values are extracted verbatim from DeviceTree.k114cap.im4p
 * (/device-tree/arm-io/pwm1/bklb-backlight) in macOS 27.3 (26C5035r). */
#ifndef PROLED_BACKLIGHT_COMPAT_H
#define PROLED_BACKLIGHT_COMPAT_H

#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stdint.h>
#include "LedBacklightBoard.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PROLED_K114C_DEFAULT_HZ       25000u
#define PROLED_K114C_DEFAULT_PERIOD_NS (1000000000ull / PROLED_K114C_DEFAULT_HZ)
#define PROLED_K114C_DEVICE_FLAGS     16u   /* 0x10 */
#define PROLED_K114C_PWM_BL_CTRL      1u
#define PROLED_K114C_USE_ENABLE_PULSE 1u

/* /device-tree/arm-io/pwm1 reg (addr 0x0305044000, size 0x4000) */
static const uint8_t kProledK114cPwm1Reg[16] = {
    0x00, 0x40, 0x04, 0x05, 0x03, 0x00, 0x00, 0x00,
    0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

/* Q16.16 LE nits breakpoints: 10, 20, 50, 100, 200, 500, 600, 1000 */
static const uint32_t kProledK114cNitsPart1[8] = {
    10u << 16, 20u << 16, 50u << 16, 100u << 16,
    200u << 16, 500u << 16, 600u << 16, 1000u << 16
};

/* Q16.16 LE PWM percentages: 1, 2, 5, 10, 20, 50, 60, 100 */
static const uint32_t kProledK114cPctPart2[8] = {
    1u << 16, 2u << 16, 5u << 16, 10u << 16,
    20u << 16, 50u << 16, 60u << 16, 100u << 16
};

typedef struct {
    bool enabled;
    bool direct_mode;
    uint32_t duty_q16;
    uint64_t period_ns;
    uint64_t high_ns;
    uint64_t low_ns;
} ProledPwmState;

typedef struct {
    bool has_enabled;
    bool enabled;
    bool has_duty;
    uint32_t duty_q16;
    bool has_periods;
    uint64_t high_ns;
    uint64_t low_ns;
    bool has_freq;
    uint64_t hz;
    bool from_direct;
} ProledPwmUpdate;

static inline void proled_pwm_state_init(ProledPwmState *s)
{
    s->enabled = false;
    s->direct_mode = false;
    s->duty_q16 = 0u;
    s->period_ns = PROLED_K114C_DEFAULT_PERIOD_NS;
    s->high_ns = 0u;
    s->low_ns = PROLED_K114C_DEFAULT_PERIOD_NS;
}

static inline void proled_pwm_apply_update(ProledPwmState *s, const ProledPwmUpdate *u)
{
    if (u->from_direct) s->direct_mode = true;
    if (u->has_freq && u->hz > 0u) {
        s->period_ns = led_period_ns_from_hz(u->hz, PROLED_K114C_DEFAULT_PERIOD_NS);
        s->high_ns = (s->period_ns * s->duty_q16 + 32768ull) >> 16;
        s->low_ns = s->period_ns >= s->high_ns ? s->period_ns - s->high_ns : 0ull;
    }
    if (u->has_periods) {
        s->high_ns = u->high_ns;
        s->low_ns = u->low_ns;
        if (u->high_ns <= UINT64_MAX - u->low_ns && (u->high_ns + u->low_ns) > 0u) {
            s->period_ns = u->high_ns + u->low_ns;
        }
        s->duty_q16 = led_duty_q16_from_period(u->high_ns, u->low_ns);
        if (!u->has_enabled) s->enabled = (u->high_ns > 0u);
    } else if (u->has_duty) {
        s->duty_q16 = u->duty_q16 > 65536u ? 65536u : u->duty_q16;
        s->high_ns = (s->period_ns * s->duty_q16 + 32768ull) >> 16;
        s->low_ns = s->period_ns >= s->high_ns ? s->period_ns - s->high_ns : 0ull;
        if (!u->has_enabled && u->from_direct) s->enabled = (s->duty_q16 > 0u);
    }
    if (u->has_enabled) {
        s->enabled = u->enabled;
        if (u->enabled && s->duty_q16 == 0u && u->from_direct && !u->has_periods && !u->has_duty) {
            s->duty_q16 = 65536u;
            s->high_ns = s->period_ns;
            s->low_ns = 0ull;
        }
    }
}

#ifdef __cplusplus
}
#endif
#endif /* PROLED_BACKLIGHT_COMPAT_H */
