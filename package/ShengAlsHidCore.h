/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Pure-C11 ambient light sensor HID event helpers for macOS CoreBrightness:
 * millilux-to-lux conversion, report-interval clamping, dispatch filtering,
 * and built-in display container UUID derivation. Zero kernel dependencies;
 * host-tested by scripts/check-qsh-als-host.py. */
#ifndef SHENG_ALS_HID_CORE_H
#define SHENG_ALS_HID_CORE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHENG_ALS_HID_USAGE_PAGE_APPLE_VENDOR  0xff00u
#define SHENG_ALS_HID_USAGE_ALS                0x0004u
#define SHENG_ALS_HID_EVENT_TYPE_ALS           12u
#define SHENG_ALS_HID_MAX_LUX                  100000u
#define SHENG_ALS_HID_DEFAULT_INTERVAL_US      250000u
#define SHENG_ALS_HID_MIN_INTERVAL_US          50000u
#define SHENG_ALS_HID_MAX_INTERVAL_US          5000000u

typedef struct {
    uint32_t report_interval_us;
    uint32_t last_lux;
    uint64_t last_dispatch_ms;
    uint8_t  has_dispatched;
} ShengAlsHidFilter;

static inline uint32_t sheng_als_mlux_to_lux(uint32_t mlux)
{
    const uint64_t rounded = ((uint64_t)mlux + 500ull) / 1000ull;
    return rounded > SHENG_ALS_HID_MAX_LUX ? SHENG_ALS_HID_MAX_LUX : (uint32_t)rounded;
}

static inline uint32_t sheng_als_clamp_report_interval_us(uint32_t us)
{
    if (us == 0u) return SHENG_ALS_HID_DEFAULT_INTERVAL_US;
    if (us < SHENG_ALS_HID_MIN_INTERVAL_US) return SHENG_ALS_HID_MIN_INTERVAL_US;
    if (us > SHENG_ALS_HID_MAX_INTERVAL_US) return SHENG_ALS_HID_MAX_INTERVAL_US;
    return us;
}

static inline void sheng_als_hid_filter_init(ShengAlsHidFilter *f, uint32_t interval_us)
{
    if (!f) return;
    f->report_interval_us = sheng_als_clamp_report_interval_us(interval_us);
    f->last_lux = 0u;
    f->last_dispatch_ms = 0u;
    f->has_dispatched = 0u;
}

static inline void sheng_als_hid_filter_set_interval(ShengAlsHidFilter *f, uint32_t interval_us)
{
    if (!f) return;
    f->report_interval_us = sheng_als_clamp_report_interval_us(interval_us);
}

/* Returns 1 when a HID ALS event should be dispatched to IOHIDEventService clients:
 * always on the first valid sample, whenever integer lux changes, or once per report interval. */
static inline int sheng_als_hid_filter_accept(ShengAlsHidFilter *f, uint32_t lux, uint64_t now_ms)
{
    if (!f) return 0;
    if (lux > SHENG_ALS_HID_MAX_LUX) lux = SHENG_ALS_HID_MAX_LUX;
    const uint64_t min_ms = (uint64_t)f->report_interval_us / 1000ull;
    if (!f->has_dispatched ||
        lux != f->last_lux ||
        now_ms < f->last_dispatch_ms ||
        (now_ms - f->last_dispatch_ms) >= min_ms) {
        f->has_dispatched = 1u;
        f->last_lux = lux;
        f->last_dispatch_ms = now_ms;
        return 1;
    }
    return 0;
}

/* Derives the built-in display container UUID identically to NativeLegacyDisplay::containerID
 * and NativeHidInput::publishContainerID (FNV-1a of unique-chip-id + "builtin-display-container"). */
static inline void sheng_als_format_container_uuid(uint64_t seed, char out[37])
{
    static const char label[] = "builtin-display-container";
    static const char hex[] = "0123456789ABCDEF";
    uint8_t u[16];
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned i = 0; i < 8u; ++i) {
        h = (h ^ ((seed >> (8u * i)) & 0xffu)) * 0x100000001b3ull;
    }
    for (unsigned half = 0; half < 2u; ++half) {
        for (unsigned k = 0; label[k]; ++k) {
            h = (h ^ (uint8_t)label[k]) * 0x100000001b3ull;
        }
        h = (h ^ (uint64_t)half) * 0x100000001b3ull;
        for (unsigned i = 0; i < 8u; ++i) {
            u[half * 8u + i] = (uint8_t)(h >> (8u * i));
        }
    }
    u[6] = (uint8_t)((u[6] & 0x0fu) | 0x50u);
    u[8] = (uint8_t)((u[8] & 0x3fu) | 0x80u);
    static const uint8_t dash_after[16] = { 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0 };
    unsigned p = 0u;
    for (unsigned i = 0; i < 16u; ++i) {
        out[p++] = hex[(u[i] >> 4) & 0xfu];
        out[p++] = hex[u[i] & 0xfu];
        if (dash_after[i]) out[p++] = '-';
    }
    out[p] = '\0';
}

#define SHENG_ALS_COLOR_SPACE_XYZ              1u
#define SHENG_ALS_FIELD_COLOR_SPACE            0xc0006u
#define SHENG_ALS_FIELD_COLOR_COMPONENT0       0xc0007u
#define SHENG_ALS_FIELD_COLOR_COMPONENT1       0xc0008u
#define SHENG_ALS_FIELD_COLOR_COMPONENT2       0xc0009u
#define SHENG_ALS_FIELD_CCT                    0xc000au
#define SHENG_ALS_FIELD_ILLUMINANCE            0xc000bu
#define SHENG_ALS_MIN_CCT_K                    2000u
#define SHENG_ALS_MAX_CCT_K                    12000u

typedef struct {
    uint32_t x_mlux;
    uint32_t y_mlux;
    uint32_t z_mlux;
    uint32_t x_q16;
    uint32_t y_q16;
    uint32_t cct_k;
    uint8_t  valid;
} ShengAlsColorSample;

/* Pure-integer linear-RGB -> CIE XYZ (scaled so Y = mlux) + xy chromaticity + McCamy CCT.
 * Returns 1 when (r_milli, g_milli, b_milli) yields a valid chromaticity, 0 otherwise. */
static inline int sheng_als_rgb_to_xyz_cct(uint32_t mlux, int32_t r_milli, int32_t g_milli, int32_t b_milli,
                                           ShengAlsColorSample *out)
{
    if (!out) return 0;
    out->x_mlux = 0u;
    out->y_mlux = 0u;
    out->z_mlux = 0u;
    out->x_q16 = 0u;
    out->y_q16 = 0u;
    out->cct_k = 0u;
    out->valid = 0u;
    if (r_milli <= 0 && g_milli <= 0 && b_milli <= 0) return 0;

    uint64_t r = r_milli > 0 ? (uint64_t)r_milli : 0ull;
    uint64_t g = g_milli > 0 ? (uint64_t)g_milli : 0ull;
    uint64_t b = b_milli > 0 ? (uint64_t)b_milli : 0ull;
    while ((r | g | b) > 65535ull) {
        r >>= 1;
        g >>= 1;
        b >>= 1;
    }
    if ((r | g | b) == 0ull) return 0;

    /* sRGB D65 linear matrix scaled by 10000 */
    const uint64_t X0 = 4124ull * r + 3576ull * g + 1805ull * b;
    const uint64_t Y0 = 2126ull * r + 7152ull * g +  722ull * b;
    const uint64_t Z0 =  193ull * r + 1192ull * g + 9505ull * b;
    const uint64_t S = X0 + Y0 + Z0;
    if (Y0 == 0ull || S == 0ull) return 0;

    const uint64_t x_q16 = (X0 * 65536ull + S / 2ull) / S;
    const uint64_t y_q16 = (Y0 * 65536ull + S / 2ull) / S;
    const int64_t num = (int64_t)x_q16 - 21758LL;       /* 0.3320 * 65536 */
    const int64_t den = 12177LL - (int64_t)y_q16;       /* 0.1858 * 65536 */
    if (den > -1000LL && den < 1000LL) return 0;

    int64_t n_q16 = (num * 65536LL) / den;
    if (n_q16 > 65536LL) n_q16 = 65536LL;
    if (n_q16 < -65536LL) n_q16 = -65536LL;
    const int64_t n2_q16 = (n_q16 * n_q16) >> 16;
    const int64_t n3_q16 = (n2_q16 * n_q16) >> 16;
    const int64_t cct_q16 = 449LL * n3_q16 + 3525LL * n2_q16 + (68233LL * n_q16) / 10LL + 361780347LL;
    int64_t cct = cct_q16 >> 16;
    if (cct < (int64_t)SHENG_ALS_MIN_CCT_K) cct = (int64_t)SHENG_ALS_MIN_CCT_K;
    if (cct > (int64_t)SHENG_ALS_MAX_CCT_K) cct = (int64_t)SHENG_ALS_MAX_CCT_K;

    const uint64_t clamped_mlux = mlux > (SHENG_ALS_HID_MAX_LUX * 1000u)
                                      ? (uint64_t)(SHENG_ALS_HID_MAX_LUX * 1000u)
                                      : (uint64_t)mlux;
    const uint64_t max_xyz = (uint64_t)SHENG_ALS_HID_MAX_LUX * 3000ull;
    uint64_t xm = (clamped_mlux * X0 + Y0 / 2ull) / Y0;
    uint64_t zm = (clamped_mlux * Z0 + Y0 / 2ull) / Y0;
    if (xm > max_xyz) xm = max_xyz;
    if (zm > max_xyz) zm = max_xyz;

    out->x_mlux = (uint32_t)xm;
    out->y_mlux = (uint32_t)clamped_mlux;
    out->z_mlux = (uint32_t)zm;
    out->x_q16 = (uint32_t)x_q16;
    out->y_q16 = (uint32_t)y_q16;
    out->cct_k = (uint32_t)cct;
    out->valid = 1u;
    return 1;
}

/* Pure-integer IEEE-754 binary64 encoder for non-negative rational num/den (zero FP instructions). */
static inline uint64_t sheng_als_f64_bits_from_ratio(uint64_t num, uint64_t den)
{
    if (num == 0ull || den == 0ull) return 0ull;
    int64_t exp = 0;
    uint64_t q = 0ull;
    uint64_t rem = 0ull;
    if (num >= den) {
        uint64_t d = den;
        while (d <= (num >> 1) && exp < 1023) {
            d <<= 1;
            ++exp;
        }
        q = 1ull;
        rem = num - d;
        uint64_t mant = 0ull;
        for (int i = 0; i < 52; ++i) {
            if (rem >= (d >> 1) && (d & 1ull) == 0ull) {
                rem = (rem << 1) - d;
                mant = (mant << 1) | 1ull;
            } else if ((rem >> 63) == 0ull && (rem << 1) >= d) {
                rem = (rem << 1) - d;
                mant = (mant << 1) | 1ull;
            } else {
                rem <<= 1;
                mant <<= 1;
            }
        }
        /* Round-to-nearest */
        if ((rem >> 63) != 0ull || (rem << 1) >= d) {
            ++mant;
            if (mant >= (1ull << 52)) {
                mant = 0ull;
                ++exp;
            }
        }
        (void)q;
        if (exp >= 1024) return 0x7ff0000000000000ull;
        return ((uint64_t)(exp + 1023) << 52) | (mant & ((1ull << 52) - 1ull));
    } else {
        uint64_t n = num;
        while (n < den && exp > -1022) {
            if (n > (UINT64_MAX >> 1)) {
                den >>= 1;
            } else {
                n <<= 1;
            }
            --exp;
        }
        if (n < den) return 0ull;
        rem = n - den;
        uint64_t mant = 0ull;
        for (int i = 0; i < 52; ++i) {
            if ((rem >> 63) != 0ull) {
                rem = (rem << 1) - den;
                mant = (mant << 1) | 1ull;
            } else {
                uint64_t doubled = rem << 1;
                if (doubled >= den) {
                    rem = doubled - den;
                    mant = (mant << 1) | 1ull;
                } else {
                    rem = doubled;
                    mant <<= 1;
                }
            }
        }
        if ((rem >> 63) != 0ull || (rem << 1) >= den) {
            ++mant;
            if (mant >= (1ull << 52)) {
                mant = 0ull;
                ++exp;
            }
        }
        return ((uint64_t)(exp + 1023) << 52) | (mant & ((1ull << 52) - 1ull));
    }
}

#ifdef __cplusplus
}
#endif

#endif /* SHENG_ALS_HID_CORE_H */
