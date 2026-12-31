/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Upstream UniXNU-sheng GpuDcvsPolicy.h adapted solely to accept the board's real
 * captured DT OPP table (mhz_table[0..top_idx]) instead of hardcoded A740 MHz values.
 */
#ifndef PONG_GPU_DCVS_POLICY_H
#define PONG_GPU_DCVS_POLICY_H

#include <stdbool.h>
#include <stdint.h>

enum {
    SHENG_GPU_THERMAL_NONE = (-2147483647 - 1)
};

typedef struct {
    const uint32_t *mhz;        /* Ascending board OPP MHz table, valid indices [0..top_idx] */
    unsigned top_idx;           /* Highest valid OPP index (count - 1) */
    unsigned floor;             /* Idle floor OPP index [0..top_idx] */
    unsigned active_floor;      /* Active floor OPP index [floor..top_idx] */
    unsigned max_level;         /* Software ceiling OPP index [floor..top_idx] */
    uint64_t idle_ns;           /* Quiet span before dropping to floor (sheng default: 400 ms) */
    bool allow_boost;           /* Enable touch & wake boosts */
    int32_t max_mc;             /* GPU cooldown threshold (millidegrees C) */
    int32_t hyst_mc;            /* Smooth thermal ramp band below max_mc (millidegrees C) */
    unsigned thermal_floor;     /* Lowest OPP thermal cooldown may drop to [0..floor] */
} ShengGpuDcvsConfig;

typedef struct {
    unsigned cur;
    unsigned hold;
    unsigned span_active;
    bool active;
    bool busy_active;
    uint64_t sum_busy;
    uint64_t sum_ns;
    uint64_t need_mhz;
    uint64_t peak_mhz;
    uint64_t run_ns;
    uint64_t quiet_ns;
    bool touch_active;
    bool wake_active;
    int32_t gpu_mc;
} ShengGpuDcvsInput;

typedef struct {
    unsigned down;
    bool cooling;
    uint8_t warm_cap;
} ShengGpuDcvsState;

typedef struct {
    unsigned want;
    unsigned reason;
    bool rested;
    bool warm_capped;
    bool cooling_sample;
} ShengGpuDcvsDecision;

static inline unsigned sheng_gpu_level_for(const uint32_t *mhz_tbl, unsigned top_idx, uint64_t mhz)
{
    unsigned l = 0u;
    while (l < top_idx && mhz_tbl[l] < mhz) ++l;
    return l;
}

static inline ShengGpuDcvsConfig sheng_gpu_dcvs_make_config(
    const uint32_t *mhz_tbl,
    unsigned top_idx,
    unsigned floor,
    unsigned active_floor,
    unsigned idle_ms,
    unsigned max_c,
    unsigned hyst_c)
{
    ShengGpuDcvsConfig cfg;
    if (floor > top_idx) floor = top_idx;
    if (active_floor < floor) active_floor = floor;
    if (active_floor > top_idx) active_floor = top_idx;
    if (idle_ms < 80u) idle_ms = 80u;
    if (idle_ms > 5000u) idle_ms = 5000u;
    if (max_c < 70u) max_c = 70u;
    if (max_c > 106u) max_c = 106u;
    if (hyst_c < 2u) hyst_c = 2u;
    if (hyst_c >= max_c - 50u) hyst_c = 5u;
    cfg.mhz = mhz_tbl;
    cfg.top_idx = top_idx;
    cfg.floor = floor;
    cfg.active_floor = active_floor;
    cfg.max_level = top_idx;
    cfg.idle_ns = (uint64_t)idle_ms * 1000000ull;
    cfg.allow_boost = true;
    cfg.max_mc = (int32_t)max_c * 1000;
    cfg.hyst_mc = (int32_t)hyst_c * 1000;
    cfg.thermal_floor = floor;
    return cfg;
}

static inline ShengGpuDcvsDecision sheng_gpu_dcvs_decide(
    const ShengGpuDcvsConfig *cfg,
    const ShengGpuDcvsInput *in,
    ShengGpuDcvsState *st)
{
    ShengGpuDcvsDecision out = {in->cur, 0u, false, false, false};
    const unsigned top = cfg->max_level <= cfg->top_idx ? cfg->max_level : cfg->top_idx;
    const unsigned tfloor = cfg->thermal_floor <= cfg->floor ? cfg->thermal_floor : cfg->floor;
    const unsigned need_lvl = sheng_gpu_level_for(cfg->mhz, cfg->top_idx, in->need_mhz * 11ull / 10ull);

    if (in->sum_busy * 100ull >= in->sum_ns * 85ull || in->run_ns >= 50000000ull) {
        out.want = top;
        out.reason = 1u;
    } else if (need_lvl > in->cur) {
        out.want = need_lvl > top ? top : need_lvl;
        out.reason = 2u;
    } else if (in->span_active) {
        const unsigned min_active = in->busy_active ? cfg->active_floor : cfg->floor;
        if (in->cur < min_active) {
            out.want = min_active;
            out.reason = 7u;
        } else if (in->cur > min_active && in->peak_mhz * 10ull <= (uint64_t)cfg->mhz[in->cur - 1u] * 8ull) {
            if (++st->down >= 4u + in->hold) {
                out.want = in->cur - 1u;
                out.reason = 3u;
            }
        } else {
            st->down = 0u;
        }
    } else if (in->quiet_ns >= cfg->idle_ns) {
        out.want = cfg->floor;
        out.reason = 4u;
        out.rested = true;
    }

    if (cfg->allow_boost && in->touch_active) {
        out.want = top;
        out.reason = 5u;
    } else if (cfg->allow_boost && in->wake_active) {
        const uint64_t min_wake = (uint64_t)cfg->mhz[top] * 85ull / 100ull;
        const uint64_t dbl = (uint64_t)cfg->mhz[in->cur] * 2ull;
        unsigned wake = sheng_gpu_level_for(cfg->mhz, cfg->top_idx, dbl > min_wake ? dbl : min_wake);
        if (wake > top) wake = top;
        if (out.want < wake) {
            out.want = wake;
            out.reason = 6u;
        }
    }
    if (out.want > top) {
        out.want = top;
        out.reason = 3u;
    }
    if (out.want < cfg->floor) {
        out.want = cfg->floor;
        out.reason = 7u;
    }

    /* Smooth thermal headroom envelope with 1 C DTS hysteresis (UniXNU-sheng GpuDcvsPolicy.h). */
    const int32_t resume_mc = cfg->max_mc - cfg->hyst_mc;
    if (in->gpu_mc != SHENG_GPU_THERMAL_NONE) {
        if (in->gpu_mc >= cfg->max_mc) {
            st->cooling = true;
            st->warm_cap = 0u;
        } else if (in->gpu_mc <= resume_mc) {
            st->cooling = false;
            st->warm_cap = 0u;
        }
        if (st->cooling) {
            if (out.want > tfloor) {
                out.want = tfloor;
                out.reason = 3u;
            }
            out.cooling_sample = true;
        } else if (in->gpu_mc > resume_mc) {
            const uint32_t headroom = (uint32_t)(cfg->max_mc - in->gpu_mc);
            const uint32_t span_levels = top > tfloor ? (uint32_t)(top - tfloor) : 0u;
            const uint32_t step = (span_levels * headroom + (uint32_t)cfg->hyst_mc / 2u) / (uint32_t)cfg->hyst_mc;
            unsigned limit = tfloor + (unsigned)step;
            if (limit > top) limit = top;
            if (st->warm_cap != 0u && limit > st->warm_cap) {
                const int32_t hyst_mc = in->gpu_mc + 1000;
                if (hyst_mc >= cfg->max_mc) {
                    limit = st->warm_cap;
                } else {
                    const uint32_t h_head = (uint32_t)(cfg->max_mc - hyst_mc);
                    const uint32_t h_step = (span_levels * h_head + (uint32_t)cfg->hyst_mc / 2u) / (uint32_t)cfg->hyst_mc;
                    const unsigned h_limit = tfloor + (unsigned)h_step;
                    if (h_limit <= st->warm_cap) limit = st->warm_cap;
                }
            }
            st->warm_cap = limit < top ? (uint8_t)limit : 0u;
            if (out.want > limit) {
                out.want = limit;
                out.reason = 3u;
                out.warm_capped = true;
            }
        }
    } else {
        st->cooling = false;
        st->warm_cap = 0u;
    }
    return out;
}

#endif /* PONG_GPU_DCVS_POLICY_H */
