/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Generic board-agnostic LED backlight hardware contract and fixed-point PWM math.
 * Contains no SoC, board LED chip, IOKit, or OS service dependencies. */
#ifndef LED_BACKLIGHT_BOARD_H
#define LED_BACKLIGHT_BOARD_H

#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *chip_name;   /* Human-readable controller label for diagnostics */
    const char *bus_label;   /* Human-readable bus/address description */
    uint32_t active_leds;
    uint8_t default_max_level;
} LedBacklightInfo;

typedef struct {
    uint32_t chip_id;
    uint32_t sleep_reg;
    uint32_t global_reg;
    uint32_t aux_reg;
    uint32_t enable_pin_cfg;
    uint32_t enable_pin_io;
    uint32_t error_code;
    uint32_t error_status;
    uint32_t updates;
} LedBacklightStatus;

typedef struct {
    const LedBacklightInfo *info;
    bool (*init)(uint32_t attempt, LedBacklightStatus *out_status);
    bool (*set_level)(uint8_t level, LedBacklightStatus *out_status);
    void (*close)(void);
} LedBacklightBoardOps;

/* Unit-independent PWM ratio high / (high + low) scaled to Q16 [0..65536]. */
static inline uint32_t led_duty_q16_from_period(uint64_t high, uint64_t low)
{
    if (high == 0u) return 0u;
    if (low == 0u) return 65536u;
    if (high > UINT64_MAX - low) {
        high >>= 1;
        low >>= 1;
    }
    const uint64_t total = high + low;
    if (total == 0u) return 0u;
    if (high <= (UINT64_MAX >> 16)) {
        const uint64_t q = (high * 65536ull + (total / 2ull)) / total;
        return q > 65536ull ? 65536u : (uint32_t)q;
    }
    const uint64_t scaled_h = high >> 16;
    const uint64_t scaled_t = total >> 16;
    if (scaled_t == 0u) return 65536u;
    const uint64_t q = (scaled_h * 65536ull + (scaled_t / 2ull)) / scaled_t;
    return q > 65536ull ? 65536u : (uint32_t)q;
}

static inline uint32_t led_duty_q16_from_percent(uint64_t pct)
{
    if (pct >= 100ull) return 65536u;
    return (uint32_t)((pct * 65536ull + 50ull) / 100ull);
}

static inline uint32_t led_duty_q16_from_level(uint32_t level, uint32_t max_level)
{
    if (level == 0u || max_level == 0u) return 0u;
    if (level >= max_level) return 65536u;
    return (uint32_t)(((uint64_t)level * 65536ull + (max_level / 2u)) / max_level);
}

static inline uint8_t led_level_for_duty(uint32_t duty_q16, uint8_t max_level)
{
    if (duty_q16 == 0u || max_level == 0u) return 0u;
    if (duty_q16 >= 65536u) return max_level;
    const uint32_t v = (uint32_t)(((uint64_t)duty_q16 * max_level + 32768ull) >> 16);
    if (v == 0u) return 1u;
    return v > max_level ? max_level : (uint8_t)v;
}

static inline uint32_t led_percent_from_duty_q16(uint32_t duty_q16)
{
    if (duty_q16 >= 65536u) return 100u;
    return (uint32_t)(((uint64_t)duty_q16 * 100ull + 32768ull) >> 16);
}

static inline uint64_t led_period_ns_from_hz(uint64_t hz, uint64_t fallback_ns)
{
    if (hz == 0u) return fallback_ns;
    const uint64_t ns = 1000000000ull / hz;
    return ns ? ns : 1ull;
}

#ifdef __cplusplus
}
#endif
#endif /* LED_BACKLIGHT_BOARD_H */
