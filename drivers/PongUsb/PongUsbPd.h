/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Standard USB Power Delivery 3.0 / SPR PPS decoder and PD-safe ICL helper
 * for Nothing Phone (2) (pong, SM8475, PM8350B + SMB1398).
 *
 * Adapted from UniXNU-sheng's standard USB PD / UCSI / BattMgr fast-charging
 * contract handling (no Xiaomi-proprietary MiPPS 0x2717 VDM/HMAC auth).
 * No I/O and no waits. */
#ifndef PONG_USB_PD_H
#define PONG_USB_PD_H

#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PONG_USB_PD_MAX_PDOS 7u

/* POWER_SUPPLY_USB_TYPE values used by qti_battery_charger / ShengBattmgr */
enum {
    kPongUsbTypeUnknown = 0,
    kPongUsbTypeSdp = 1,
    kPongUsbTypeDcp = 2,
    kPongUsbTypeCdp = 3,
    kPongUsbTypeAca = 4,
    kPongUsbTypeC = 5,
    kPongUsbTypePd = 6,
    kPongUsbTypePdDrp = 7,
    kPongUsbTypePdPps = 8
};

/* Decoded PDO classification */
enum {
    kPongPdoNone = 0,
    kPongPdoFixed = 1,
    kPongPdoBattery = 2,
    kPongPdoVariable = 3,
    kPongPdoPps = 4,
    kPongPdoOtherApdo = 5
};

struct PongUsbPdo {
    uint32_t raw;
    uint8_t kind;
    uint8_t pps_power_limited;
    uint32_t min_mv;
    uint32_t max_mv;
    uint32_t max_ma;
    uint32_t max_mw;
};

struct PongUsbPdInfo {
    uint8_t active;           /* connected as PD sink (power_op_mode == PD, power_dir == 0) */
    uint8_t is_pps;           /* active RDO selects a PPS APDO */
    uint8_t has_pps;          /* at least one source PDO is a PPS APDO */
    uint8_t pdos_valid;       /* source PDO list retrieved via UCSI GET_PDOS */
    uint8_t pdos_unsupported; /* PPM returned NOT_SUPPORTED for GET_PDOS */
    uint8_t pdo_count;
    uint8_t bc_status;        /* UCSI GET_CONNECTOR_STATUS pwr_status[2:0] */
    uint8_t cap_limit;        /* UCSI GET_CONNECTOR_STATUS pwr_status[6:3] */
    uint32_t rdo;
    uint32_t rdo_pos;         /* 1-based PDO index requested in RDO */
    uint32_t neg_mv;          /* negotiated voltage in mV (0 if unknown without PDOs) */
    uint32_t neg_ma;          /* negotiated operating current in mA */
    uint32_t neg_mw;          /* negotiated power in mW */
    uint32_t max_mv;          /* highest advertised source voltage in mV */
    uint32_t max_ma;          /* highest advertised source current in mA */
    uint32_t max_mw;          /* highest advertised source power in mW */
    struct PongUsbPdo pdos[PONG_USB_PD_MAX_PDOS];
};

static inline bool pong_usb_pd_decode_pdo(uint32_t raw, struct PongUsbPdo *out)
{
    memset(out, 0, sizeof(*out));
    out->raw = raw;
    if (raw == 0u) return false;

    const uint32_t type = (raw >> 30) & 0x3u;
    if (type == 0u) {
        /* USB PD Fixed Supply PDO: B19..10 voltage (50 mV), B9..0 max current (10 mA) */
        out->kind = kPongPdoFixed;
        out->min_mv = out->max_mv = ((raw >> 10) & 0x3ffu) * 50u;
        out->max_ma = (raw & 0x3ffu) * 10u;
        out->max_mw = (uint32_t)(((uint64_t)out->max_mv * out->max_ma) / 1000u);
        return true;
    }
    if (type == 1u) {
        /* USB PD Battery Supply PDO: B29..20 maxV (50 mV), B19..10 minV (50 mV), B9..0 maxP (250 mW) */
        out->kind = kPongPdoBattery;
        out->min_mv = ((raw >> 10) & 0x3ffu) * 50u;
        out->max_mv = ((raw >> 20) & 0x3ffu) * 50u;
        out->max_mw = (raw & 0x3ffu) * 250u;
        out->max_ma = out->max_mv ? (uint32_t)(((uint64_t)out->max_mw * 1000u) / out->max_mv) : 0u;
        return true;
    }
    if (type == 2u) {
        /* USB PD Variable Supply PDO: B29..20 maxV (50 mV), B19..10 minV (50 mV), B9..0 maxI (10 mA) */
        out->kind = kPongPdoVariable;
        out->min_mv = ((raw >> 10) & 0x3ffu) * 50u;
        out->max_mv = ((raw >> 20) & 0x3ffu) * 50u;
        out->max_ma = (raw & 0x3ffu) * 10u;
        out->max_mw = (uint32_t)(((uint64_t)out->max_mv * out->max_ma) / 1000u);
        return true;
    }

    /* USB PD 3.0 Augmented PDO (APDO) */
    const uint32_t apdo = (raw >> 28) & 0x3u;
    if (apdo == 0u) {
        /* SPR Programmable Power Supply (PPS) APDO (USB PD Table 6-13):
         * B27 PPS Power Limited, B24..17 maxV (100 mV), B15..8 minV (100 mV), B6..0 maxI (50 mA). */
        out->kind = kPongPdoPps;
        out->pps_power_limited = (uint8_t)((raw >> 27) & 0x1u);
        out->max_mv = ((raw >> 17) & 0xffu) * 100u;
        out->min_mv = ((raw >> 8) & 0xffu) * 100u;
        out->max_ma = (raw & 0x7fu) * 50u;
        out->max_mw = (uint32_t)(((uint64_t)out->max_mv * out->max_ma) / 1000u);
        return true;
    }

    out->kind = kPongPdoOtherApdo;
    return true;
}

static inline void pong_usb_pd_decode_info(bool pd_sink, uint32_t rdo, uint8_t pwr_status,
                                           const uint32_t *raw_pdos, uint8_t pdo_count,
                                           bool pdos_valid, bool pdos_unsupported,
                                           struct PongUsbPdInfo *out)
{
    memset(out, 0, sizeof(*out));
    out->pdos_unsupported = pdos_unsupported ? 1u : 0u;
    out->bc_status = (uint8_t)(pwr_status & 0x7u);
    out->cap_limit = (uint8_t)((pwr_status >> 3) & 0xfu);
    if (!pd_sink) return;

    out->active = 1u;
    out->rdo = rdo;
    out->rdo_pos = (rdo >> 28) & 0x7u;

    if (pdos_valid && raw_pdos && pdo_count > 0u) {
        if (pdo_count > PONG_USB_PD_MAX_PDOS) pdo_count = PONG_USB_PD_MAX_PDOS;
        out->pdos_valid = 1u;
        out->pdo_count = pdo_count;
        for (uint8_t i = 0u; i < pdo_count; ++i) {
            struct PongUsbPdo *p = &out->pdos[i];
            if (!pong_usb_pd_decode_pdo(raw_pdos[i], p)) continue;
            if (p->kind == kPongPdoPps) out->has_pps = 1u;
            if (p->kind == kPongPdoOtherApdo) continue;
            if (p->max_mv > out->max_mv) out->max_mv = p->max_mv;
            if (p->max_ma > out->max_ma) out->max_ma = p->max_ma;
            if (p->max_mw > out->max_mw) out->max_mw = p->max_mw;
        }
    }

    if (rdo == 0u || out->rdo_pos == 0u) return;

    if (out->pdos_valid && out->rdo_pos <= out->pdo_count) {
        const struct PongUsbPdo *sel = &out->pdos[out->rdo_pos - 1u];
        if (sel->kind == kPongPdoFixed || sel->kind == kPongPdoVariable) {
            const uint32_t op_ma = ((rdo >> 10) & 0x3ffu) * 10u;
            const uint32_t max_op_ma = (rdo & 0x3ffu) * 10u;
            out->neg_mv = sel->max_mv;
            out->neg_ma = op_ma ? op_ma : max_op_ma;
            out->neg_mw = (uint32_t)(((uint64_t)out->neg_mv * out->neg_ma) / 1000u);
        } else if (sel->kind == kPongPdoBattery) {
            const uint32_t op_mw = ((rdo >> 10) & 0x3ffu) * 250u;
            const uint32_t max_op_mw = (rdo & 0x3ffu) * 250u;
            out->neg_mw = op_mw ? op_mw : max_op_mw;
            out->neg_mv = sel->max_mv;
            out->neg_ma = out->neg_mv ? (uint32_t)(((uint64_t)out->neg_mw * 1000u) / out->neg_mv) : 0u;
        } else if (sel->kind == kPongPdoPps) {
            /* USB PD 3.0 Table 6-22 PPS RDO: B19..9 Output Voltage (20 mV), B6..0 Operating Current (50 mA). */
            out->is_pps = 1u;
            out->neg_mv = ((rdo >> 9) & 0x7ffu) * 20u;
            out->neg_ma = (rdo & 0x7fu) * 50u;
            out->neg_mw = (uint32_t)(((uint64_t)out->neg_mv * out->neg_ma) / 1000u);
        }
    } else if (out->rdo_pos == 1u) {
        /* USB PD requires Source PDO 1 to be Fixed 5 V; decode safely even without GET_PDOS. */
        const uint32_t op_ma = ((rdo >> 10) & 0x3ffu) * 10u;
        const uint32_t max_op_ma = (rdo & 0x3ffu) * 10u;
        out->neg_mv = 5000u;
        out->neg_ma = op_ma ? op_ma : max_op_ma;
        out->neg_mw = (uint32_t)(((uint64_t)out->neg_mv * out->neg_ma) / 1000u);
    }
}

/* Matches UniXNU-sheng ShengBattmgr.c wanted_limit()/check_limit() rule:
 * never touch OP_USB_SET input current limit (prop 5) on PD/PD_DRP/PD_PPS (6..8)
 * or whenever a UCSI PD contract is active; only SDP (1) and CDP (3) may be raised. */
static inline uint32_t pong_usb_pd_wanted_icl_ua(int port, uint32_t sdp_limit_ua, bool pd_contract)
{
    if (pd_contract) return 0u;
    if (port >= kPongUsbTypePd && port <= kPongUsbTypePdPps) return 0u;
    if (port == kPongUsbTypeSdp) return sdp_limit_ua;
    if (port == kPongUsbTypeCdp) return 1500000u;
    return 0u;
}

#ifdef __cplusplus
}
#endif

#endif
