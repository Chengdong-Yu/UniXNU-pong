/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * UCSI 1.2/2.0 over Qualcomm PMIC GLINK (owner 32779), aligned 1:1 with
 * SharkyWoA/QcomAudio qcom_battmgr_mipps.c (8531b88):
 *   - Init: FirstRead -> [ClearReset ->] PPM_RESET -> SET_NTFY_ENABLE(MIN) ->
 *     GET_CAPABILITY -> GET_CONNECTOR_CAP(1..N) -> GET_CONNECTOR_STATUS(1..N) ->
 *     SET_NTFY_ENABLE(supported_ntfy(version, features)) -> PostEnableRead -> Ready
 *   - Strict UCSI 6.5.4 separate ACK_CC (bit 17) and ACK_CI (bit 16)
 *   - UCSI 6.5.2 CANCEL on unexpected CCI_BUSY (non-PPM_RESET commands)
 *   - Async IND_READ stale CC cleanup (kUcsiAckStaleCc)
 *   - SET_UOR(DFP/Host) role swap for Xiaomi MiPPS SVID discovery
 * No I/O and no waits: the owner hands in each message and tick, and sends what
 * comes back in out. */
#ifndef QCOM_UCSI_H
#define QCOM_UCSI_H
#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stdint.h>
#include <string.h>
#define QCOM_UCSI_OWNER 32779u
#define QCOM_UCSI_V2_BUFFER 528u
#define QCOM_UCSI_MAX_MESSAGE (12u + QCOM_UCSI_V2_BUFFER + 4u)
enum {kUcsiOpRead = 0x11, kUcsiOpWrite = 0x12, kUcsiOpNotify = 0x13};
enum {kUcsiOffVersion = 0, kUcsiOffCci = 4, kUcsiOffControl = 8, kUcsiOffMessageIn = 16};
enum : uint32_t {
    kUcsiCciNotSupported = 1u << 25,
    kUcsiCciCancelComplete = 1u << 26,
    kUcsiCciResetComplete = 1u << 27,
    kUcsiCciBusy = 1u << 28,
    kUcsiCciAckComplete = 1u << 29,
    kUcsiCciError = 1u << 30,
    kUcsiCciCommandComplete = 1u << 31
};
enum : uint16_t {
    kUcsiCapAltModeDetails = 1u << 2,
    kUcsiCapPdoDetails = 1u << 3,
    kUcsiCapExtSupplyNtfy = 1u << 5,
    kUcsiCapPdReset = 1u << 7,
    kUcsiCapGetAttentionVdo = 1u << 9,
    kUcsiCapFwUpdateReq = 1u << 10,
    kUcsiCapSecurityReq = 1u << 11,
    kUcsiCapSetRetimerMode = 1u << 12
};
/* ucsi.h commands & notification masks matching SharkyWoA qcom_battmgr_mipps.h */
static const uint64_t
    kUcsiReset = 0x01ull,
    kUcsiCancel = 0x02ull,
    kUcsiClearReset = 0x05ull,
    kUcsiCmdEnableMin = 0x05ull | (1ull << 16) | (1ull << 31),
    kUcsiEnableAll = 0x05ull | 0xdbe70000ull,
    kUcsiGetCapability = 0x06ull,
    kUcsiCmdGetConnCap = 0x07ull,
    kUcsiCmdGetAltModes = 0x0cull,
    kUcsiCmdGetCamSup = 0x0dull,
    kUcsiCmdGetPdos = 0x10ull,
    kUcsiStatus = 0x12ull | (1ull << 16),
    kUcsiGetErrorStatus = 0x13ull,
    kUcsiAckCommand = 0x04ull | (1ull << 17),
    kUcsiAckChange = 0x04ull | (1ull << 16),
    kUcsiDataHost = 0x09ull | (1ull << 16) | (1ull << 23) | (1ull << 25);

enum QcomUcsiState {
    kUcsiIdleOff,
    kUcsiFirstRead,
    kUcsiClearing,
    kUcsiResetting,
    kUcsiEnabling,
    kUcsiAckEnable,
    kUcsiAskStatus,
    kUcsiAckStatus,
    kUcsiAckChangeSent,
    kUcsiReady,
    kUcsiSetDataHost,
    kUcsiAckDataHost,
    kUcsiFailed,
    /* UCSI 1.2/2.0 init, connector-change, error-status, and recovery states */
    kUcsiEnableMin,
    kUcsiAckEnableMin,
    kUcsiGetCap,
    kUcsiAckGetCap,
    kUcsiGetConnCap,
    kUcsiAckGetConnCap,
    kUcsiGetInitStatus,
    kUcsiAckInitStatus,
    kUcsiPostEnableRead,
    kUcsiIndRead,
    kUcsiAckStaleCc,
    kUcsiCancelling,
    kUcsiAckCancel,
    kUcsiGetInitAltModes,
    kUcsiAckInitAltModes,
    kUcsiGetCamSup,
    kUcsiAckCamSup,
    kUcsiAskPostStatus,
    kUcsiAckPostStatus,
    kUcsiGetErrStatus,
    kUcsiAckErrStatus,
    kUcsiGetPdos,
    kUcsiAckGetPdos
};
enum {kUcsiPartnerDfp = 1, kUcsiPartnerUfp = 2, kUcsiPartnerCableUfp = 4};
enum {kUcsiPwrOpModePd = 3};
enum : uint16_t {
    kUcsiChangePwrOpMode = 1u << 2,
    kUcsiChangePdos = 1u << 5,
    kUcsiChangePwrLevel = 1u << 6,
    kUcsiChangePdReset = 1u << 7,
    kUcsiChangePartner = 1u << 11,
    kUcsiChangeConnect = 1u << 14
};
enum {kUcsiPollMs = 20, kUcsiPollsPerCommand = 250, kUcsiBusyGracePolls = 150, kUcsiMaxRecoveries = 3, kUcsiPdMaxErrors = 2};
struct QcomUcsi {
    int state;
    uint32_t buffer_bytes, version, cci, status, polls, polling, changes, errors, connection_generation;
    int change_pending, change_read;   /* connector change latched; status read and awaiting ACK_CI */
    int connected, partner, usb, status_valid;   /* latest GET_CONNECTOR_STATUS */
    int data_host_requested, data_host_error, connect_change_latched;
    int usb_host_attached;   /* external USB host active on DWC3 XDCI; blocks SET_UOR(DFP) */
    /* UCSI 1.2/2.0 metadata & recovery tracking */
    uint8_t num_connectors, init_conn_idx, active_conn, pending_conn_change;
    uint16_t features;
    uint32_t last_conn_cap;
    uint64_t ntfy_mask;
    uint8_t power_op_mode, power_dir;
    uint8_t cam_supported, post_change_pending, post_loops;
    uint16_t init_alt_svid, last_err_status;
    int cmd_had_error, cmd_need_err_status, ready, cancel_next_state, err_resume_state;
    uint32_t busy_polls, recoveries;
    /* Standard USB PD sink contract & partner Source PDO discovery via GET_PDOS (0x10) */
    uint32_t pd_rdo, pd_pdos[7], pd_queried_gen, pd_queried_rdo, pd_contract_gen;
    uint8_t pd_pwr_status, pd_pdo_count, pd_pdo_offset, pd_pdo_req;
    uint8_t pd_pdos_valid, pd_pdos_unsupported, pd_query_needed, pd_fetch_more, pd_errors;
};
static inline void ucsi_put32(uint8_t *p, uint32_t v) {p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);}
static inline uint32_t ucsi_get32(const uint8_t *p) {return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;}
static inline uint16_t ucsi_get16(const uint8_t *p) {return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));}
static inline uint64_t ucsi_supported_ntfy(uint32_t version, uint16_t features) {
    uint64_t ntfy = 0xdbe70000ull;
    /* Xiaomi sheng ADSP UCSI v1.1 (0x0110) reports features=0x0000 while supporting full base mask.
     * Only strip optional feature bits when the PPM explicitly advertises a non-zero bitmask. */
    if (features != 0u) {
        if (!(features & kUcsiCapAltModeDetails)) ntfy &= ~(1ull << 24);
        if (!(features & kUcsiCapPdoDetails)) ntfy &= ~((1ull << 22) | (1ull << 21));
        if (!(features & kUcsiCapExtSupplyNtfy)) ntfy &= ~(1ull << 17);
        if (!(features & kUcsiCapPdReset)) ntfy &= ~(1ull << 23);
    }
    if (version <= 0x0120u) return ntfy;
    ntfy |= (1ull << 32); /* UCSI_NTFY_SINK_PATH_STS_CHANGE */
    if (features & kUcsiCapGetAttentionVdo) ntfy |= (1ull << 19);
    if (features & kUcsiCapFwUpdateReq) ntfy |= (1ull << 20);
    if (features & kUcsiCapSecurityReq) ntfy |= (1ull << 26);
    if (features & kUcsiCapSetRetimerMode) ntfy |= (1ull << 29);
    return ntfy;
}
static inline uint32_t ucsi_read_request(uint8_t *out) {
    ucsi_put32(out, QCOM_UCSI_OWNER); ucsi_put32(out + 4, 1); ucsi_put32(out + 8, kUcsiOpRead);
    return 12;
}
static inline uint32_t ucsi_write_request(const struct QcomUcsi *u, uint8_t *out, uint64_t control) {
    memset(out, 0, 12 + u->buffer_bytes + 4);
    ucsi_put32(out, QCOM_UCSI_OWNER); ucsi_put32(out + 4, 1); ucsi_put32(out + 8, kUcsiOpWrite);
    ucsi_put32(out + 12 + kUcsiOffControl, (uint32_t)control);
    ucsi_put32(out + 12 + kUcsiOffControl + 4, (uint32_t)(control >> 32));
    return 12 + u->buffer_bytes + 4;
}
/* The channel came up: ask for the buffer. Returns the bytes to send. */
static inline uint32_t ucsi_start(struct QcomUcsi *u, uint8_t *out) {
    memset(u, 0, sizeof *u);
    u->state = kUcsiFirstRead;
    u->num_connectors = 1;
    u->init_conn_idx = 1;
    u->active_conn = 1;
    return ucsi_read_request(out);
}
static inline uint32_t ucsi_command(struct QcomUcsi *u, int state, uint8_t *out, uint64_t control) {
    u->state = state; u->polls = 0; u->polling = 0; u->cmd_had_error = 0; u->cmd_need_err_status = 0; u->busy_polls = 0;
    return ucsi_write_request(u, out, control);
}
static inline uint32_t ucsi_ack_after_cmd(struct QcomUcsi *u, int ack_state, uint32_t cci, uint8_t *out) {
    const int had_err = (cci & (kUcsiCciError | kUcsiCciNotSupported)) != 0u;
    const int need_err_st = (cci & kUcsiCciError) != 0u && !(cci & kUcsiCciNotSupported);
    const uint32_t n = ucsi_command(u, ack_state, out, kUcsiAckCommand);
    u->cmd_had_error = had_err;
    u->cmd_need_err_status = need_err_st;
    return n;
}
static inline uint32_t ucsi_read_error_status(struct QcomUcsi *u, int resume_state, uint8_t *out) {
    u->err_resume_state = resume_state;
    return ucsi_command(u, kUcsiGetErrStatus, out, kUcsiGetErrorStatus);
}
static inline uint64_t ucsi_get_pdos_cmd(uint8_t conn, uint8_t offset, uint8_t count) {
    /* UCSI GET_PDOS (0x10): bits 22:16 conn, bit 23 partner=1, bits 31:24 offset,
     * bits 33:32 num_pdos-1, bit 34 src=1, bits 36:35 type=0 (current supported). */
    return kUcsiCmdGetPdos |
           ((uint64_t)conn << 16) |
           (1ull << 23) |
           ((uint64_t)offset << 24) |
           ((uint64_t)(count - 1u) << 32) |
           (1ull << 34);
}
static inline void ucsi_pd_clear_contract(struct QcomUcsi *u) {
    u->pd_rdo = 0u;
    u->pd_pwr_status = 0u;
    memset(u->pd_pdos, 0, sizeof(u->pd_pdos));
    u->pd_pdo_count = 0u;
    u->pd_pdo_offset = 0u;
    u->pd_pdo_req = 0u;
    u->pd_pdos_valid = 0u;
    u->pd_query_needed = 0u;
    u->pd_fetch_more = 0u;
    u->pd_errors = 0u;
}
static inline void ucsi_apply_conn_status(struct QcomUcsi *u, uint32_t status) {
    /* UCSI_CONSTAT: change_connect bit 14, opmode bits 18:16, connected bit 19,
     * power_dir bit 20, partner flag USB bit 21, partner type bits 31:29. */
    const int connected = (int)((status >> 19) & 1u);
    const int connect_change = (int)((status >> 14) & 1u);
    if (!u->status_valid || connected != u->connected || (connect_change && !u->connect_change_latched)) {
        if (u->status_valid) u->usb_host_attached = 0;
        u->connection_generation++;
        u->data_host_requested = u->data_host_error = 0;
    }
    if (connect_change) u->connect_change_latched = 1;
    u->status = status;
    u->connected = connected;
    u->power_op_mode = (uint8_t)((status >> 16) & 7u);
    u->power_dir = (uint8_t)((status >> 20) & 1u);
    u->usb = (int)((status >> 21) & 1u);
    u->partner = (int)(status >> 29);
    u->status_valid = 1;
    if (!u->connected || u->partner != kUcsiPartnerDfp) u->usb_host_attached = 0;
    if (!u->connected) {u->data_host_requested = 0; u->data_host_error = 0;}
}
static inline void ucsi_apply_conn_status_ex(struct QcomUcsi *u, uint32_t status, uint32_t rdo, uint8_t pwr_status) {
    const uint32_t prev_gen = u->connection_generation;
    const uint8_t prev_op = u->power_op_mode;
    const uint8_t prev_dir = u->power_dir;
    ucsi_apply_conn_status(u, status);
    const uint16_t chg = (uint16_t)(status & 0xffffu);
    if (!u->connected || u->power_op_mode != kUcsiPwrOpModePd) {
        if (u->pd_rdo || u->pd_pdos_valid || u->pd_pdo_count || prev_op == kUcsiPwrOpModePd)
            u->pd_contract_gen++;
        ucsi_pd_clear_contract(u);
        return;
    }
    const bool new_gen = (u->connection_generation != prev_gen);
    const bool role_chg = (prev_op != u->power_op_mode || prev_dir != u->power_dir);
    const bool pd_chg = (chg & (kUcsiChangePwrOpMode | kUcsiChangePdos | kUcsiChangePwrLevel |
                                kUcsiChangePdReset | kUcsiChangePartner | kUcsiChangeConnect)) != 0u;
    if (new_gen) {
        u->pd_errors = 0u;
        memset(u->pd_pdos, 0, sizeof(u->pd_pdos));
        u->pd_pdo_count = 0u;
        u->pd_pdos_valid = 0u;
    }
    if (new_gen || role_chg || pd_chg || rdo != u->pd_rdo || pwr_status != u->pd_pwr_status) {
        u->pd_rdo = rdo;
        u->pd_pwr_status = pwr_status;
        u->pd_contract_gen++;
    }
    if (u->power_dir == 0u && !u->pd_pdos_unsupported && u->pd_errors < kUcsiPdMaxErrors) {
        if (!u->pd_pdos_valid || u->pd_queried_gen != u->connection_generation ||
            u->pd_queried_rdo != rdo ||
            (chg & (kUcsiChangePdos | kUcsiChangePdReset | kUcsiChangePwrOpMode | kUcsiChangePartner))) {
            u->pd_query_needed = 1u;
        }
    } else if (u->power_dir != 0u) {
        u->pd_query_needed = 0u;
    }
}
static inline uint32_t ucsi_after_cancel_or_err(struct QcomUcsi *u, int state, uint8_t *out) {
    switch (state) {
    case kUcsiEnableMin:
    case kUcsiGetCap:
    case kUcsiEnabling:
        u->state = kUcsiFailed; u->polling = 0; return 0;
    case kUcsiGetConnCap:
        if (u->features & kUcsiCapAltModeDetails) {
            return ucsi_command(u, kUcsiGetInitAltModes, out,
                                kUcsiCmdGetAltModes | ((uint64_t)u->init_conn_idx << 24));
        }
        return ucsi_command(u, kUcsiGetInitStatus, out, 0x12ull | ((uint64_t)u->init_conn_idx << 16));
    case kUcsiGetInitAltModes:
        return ucsi_command(u, kUcsiGetInitStatus, out, 0x12ull | ((uint64_t)u->init_conn_idx << 16));
    case kUcsiGetInitStatus:
        if (u->init_conn_idx < u->num_connectors) {
            u->init_conn_idx++;
            return ucsi_command(u, kUcsiGetConnCap, out, kUcsiCmdGetConnCap | ((uint64_t)u->init_conn_idx << 16));
        }
        u->ntfy_mask = ucsi_supported_ntfy(u->version, u->features);
        return ucsi_command(u, kUcsiEnabling, out, 0x05ull | u->ntfy_mask);
    case kUcsiSetDataHost:
        u->data_host_error = 1;
        u->post_loops = 0;
        u->state = kUcsiReady; u->polling = 0; return 0;
    case kUcsiAskStatus:
    case kUcsiGetCamSup:
        if (u->change_read || u->pending_conn_change) {
            u->pending_conn_change = 0;
            u->change_read = 0; u->changes++;
            return ucsi_command(u, kUcsiAckChangeSent, out, kUcsiAckChange);
        }
        u->post_loops = 0;
        u->state = kUcsiReady; u->polling = 0; return 0;
    case kUcsiAskPostStatus:
        u->post_loops = 0;
        u->state = kUcsiReady; u->polling = 0; return 0;
    case kUcsiGetPdos:
        if (u->pd_pdo_offset == 0u && u->pd_pdo_count == 0u && u->pd_errors == 0u)
            u->pd_errors++;
        if (u->pd_pdo_count > 0u) u->pd_pdos_valid = 1u;
        u->pd_fetch_more = 0u;
        u->pd_queried_gen = u->connection_generation;
        u->pd_queried_rdo = u->pd_rdo;
        u->pd_contract_gen++;
        u->state = kUcsiReady; u->polling = 0; return 0;
    case kUcsiGetErrStatus:
        return ucsi_after_cancel_or_err(u, u->err_resume_state, out);
    default:
        u->state = u->ready ? kUcsiReady : kUcsiFailed; u->polling = 0; return 0;
    }
}
static inline uint32_t ucsi_busy_cancel(struct QcomUcsi *u, uint8_t *out) {
    u->cmd_had_error = 1;
    u->errors++;
    u->cancel_next_state = u->state;
    return ucsi_command(u, kUcsiCancelling, out, kUcsiCancel);
}
/* A complete read answer. */
static inline uint32_t ucsi_advance(struct QcomUcsi *u, uint8_t *out, const uint8_t *buffer) {
    const uint32_t cci = ucsi_get32(buffer + kUcsiOffCci);
    const uint8_t *mi = buffer + kUcsiOffMessageIn;
    u->cci = cci;
    if (!u->version) u->version = ucsi_get16(buffer + kUcsiOffVersion);
    /* Check BUSY: poll briefly for transient PPM busy before escalating to CANCEL per UCSI 6.5.2. */
    if (cci & kUcsiCciBusy) {
        if (u->state == kUcsiPostEnableRead || u->state == kUcsiIndRead) {
            u->state = kUcsiReady; u->polling = 0; u->busy_polls = 0; return 0;
        }
        if (u->state != kUcsiResetting && u->state != kUcsiFirstRead && u->state != kUcsiReady &&
            u->state != kUcsiCancelling && u->state != kUcsiAckCancel) {
            if (u->ready && ++u->busy_polls < kUcsiBusyGracePolls) {
                u->polling = 1;
                return 0;
            }
            u->busy_polls = 0;
            return ucsi_busy_cancel(u, out);
        }
        u->polling = u->state != kUcsiReady;
        return 0;
    }
    u->busy_polls = 0;
    const uint32_t conn = (cci >> 1) & 0x7fu;
    if (conn >= 1u && conn <= 3u && !u->change_read && u->ready) {
        u->change_pending = 1;
        u->pending_conn_change = (uint8_t)conn;
    }
    switch (u->state) {
    case kUcsiFirstRead:
        if (!u->version) {u->state = kUcsiFailed; u->polling = 0; return 0;}
        /* SharkyWoA: if RESET_COMPLETE is latched, clear via SET_NTFY_ENABLE(0) first. */
        if (cci & kUcsiCciResetComplete) return ucsi_command(u, kUcsiClearing, out, kUcsiClearReset);
        return ucsi_command(u, kUcsiResetting, out, kUcsiReset);
    case kUcsiClearing:
        if (cci & kUcsiCciCommandComplete) return ucsi_command(u, kUcsiResetting, out, kUcsiReset);
        break;
    case kUcsiResetting:
        if (cci & kUcsiCciResetComplete) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) {u->errors++; u->state = kUcsiFailed; u->polling = 0; return 0;}
            return ucsi_command(u, kUcsiEnableMin, out, kUcsiCmdEnableMin);
        }
        if ((cci & ~kUcsiCciResetComplete) != 0u && u->polls < 10u) {
            u->polls++;
            return ucsi_write_request(u, out, kUcsiReset);
        }
        break;
    case kUcsiEnableMin:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) u->errors++;
            return ucsi_ack_after_cmd(u, kUcsiAckEnableMin, cci, out);
        }
        break;
    case kUcsiAckEnableMin:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiEnableMin, out);
            if (u->cmd_had_error) {u->state = kUcsiFailed; u->polling = 0; return 0;}
            return ucsi_command(u, kUcsiGetCap, out, kUcsiGetCapability);
        }
        break;
    case kUcsiGetCap:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) {
                u->errors++;
            } else {
                uint8_t ncon = mi[4] & 0x7fu;
                if (ncon == 0u) ncon = 1u;
                if (ncon > 3u) ncon = 3u;
                u->num_connectors = ncon;
                u->features = ucsi_get16(mi + 5);
            }
            return ucsi_ack_after_cmd(u, kUcsiAckGetCap, cci, out);
        }
        break;
    case kUcsiAckGetCap:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetCap, out);
            if (u->cmd_had_error) {u->state = kUcsiFailed; u->polling = 0; return 0;}
            u->init_conn_idx = 1;
            return ucsi_command(u, kUcsiGetConnCap, out, kUcsiCmdGetConnCap | ((uint64_t)u->init_conn_idx << 16));
        }
        break;
    case kUcsiGetConnCap:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) u->errors++;
            else if (u->init_conn_idx == 1u) u->last_conn_cap = ucsi_get32(mi);
            return ucsi_ack_after_cmd(u, kUcsiAckGetConnCap, cci, out);
        }
        break;
    case kUcsiAckGetConnCap:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetConnCap, out);
            /* Match Linux ucsi_register_altmodes(): only query connector alt modes when UCSI_CAP_ALT_MODE_DETAILS is set. */
            if (u->features & kUcsiCapAltModeDetails) {
                return ucsi_command(u, kUcsiGetInitAltModes, out,
                                    kUcsiCmdGetAltModes | ((uint64_t)u->init_conn_idx << 24));
            }
            return ucsi_command(u, kUcsiGetInitStatus, out, 0x12ull | ((uint64_t)u->init_conn_idx << 16));
        }
        break;
    case kUcsiGetInitAltModes:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (!(cci & (kUcsiCciError | kUcsiCciNotSupported)) && u->init_conn_idx == 1u)
                u->init_alt_svid = ucsi_get16(mi);
            return ucsi_ack_after_cmd(u, kUcsiAckInitAltModes, cci, out);
        }
        break;
    case kUcsiAckInitAltModes:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetInitAltModes, out);
            return ucsi_command(u, kUcsiGetInitStatus, out, 0x12ull | ((uint64_t)u->init_conn_idx << 16));
        }
        break;
    case kUcsiGetInitStatus:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) u->errors++;
            else if (u->init_conn_idx == 1u) ucsi_apply_conn_status_ex(u, ucsi_get32(mi), ucsi_get32(mi + 4), mi[8]);
            return ucsi_ack_after_cmd(u, kUcsiAckInitStatus, cci, out);
        }
        break;
    case kUcsiAckInitStatus:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetInitStatus, out);
            if (u->init_conn_idx < u->num_connectors) {
                u->init_conn_idx++;
                return ucsi_command(u, kUcsiGetConnCap, out, kUcsiCmdGetConnCap | ((uint64_t)u->init_conn_idx << 16));
            }
            u->ntfy_mask = ucsi_supported_ntfy(u->version, u->features);
            return ucsi_command(u, kUcsiEnabling, out, 0x05ull | u->ntfy_mask);
        }
        break;
    case kUcsiEnabling:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) u->errors++;
            return ucsi_ack_after_cmd(u, kUcsiAckEnable, cci, out);
        }
        break;
    case kUcsiAckEnable:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiEnabling, out);
            if (u->cmd_had_error) {u->state = kUcsiFailed; u->polling = 0; return 0;}
            u->ready = 1; u->recoveries = 0; u->post_loops = 0;
            u->state = kUcsiPostEnableRead; u->polls = 0; u->polling = 0;
            return ucsi_read_request(out);
        }
        break;
    case kUcsiPostEnableRead:
    case kUcsiIndRead:
        if (conn >= 1u && conn <= 3u) {
            u->active_conn = (uint8_t)conn;
            u->change_pending = 0;
            u->pending_conn_change = (uint8_t)conn;
            u->change_read = 1;
            return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)conn << 16));
        }
        if (u->state == kUcsiIndRead && (cci & (kUcsiCciCommandComplete | kUcsiCciError))) {
            return ucsi_command(u, kUcsiAckStaleCc, out, kUcsiAckCommand);
        }
        u->state = kUcsiReady; u->polling = 0;
        return 0;
    case kUcsiAckStaleCc:
        if (cci & kUcsiCciAckComplete) {
            u->state = kUcsiReady; u->polling = 0;
            return 0;
        }
        break;
    case kUcsiCancelling:
        if (cci & (kUcsiCciCancelComplete | kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            return ucsi_command(u, kUcsiAckCancel, out, kUcsiAckCommand);
        }
        break;
    case kUcsiAckCancel:
        if (cci & kUcsiCciAckComplete) {
            return ucsi_after_cancel_or_err(u, u->cancel_next_state, out);
        }
        break;
    case kUcsiAskStatus:
        if (cci & (kUcsiCciError | kUcsiCciNotSupported)) {
            u->errors++;
            return ucsi_ack_after_cmd(u, kUcsiAckStatus, cci, out);
        }
        if (cci & kUcsiCciCommandComplete) {
            if (u->active_conn == 1u) ucsi_apply_conn_status_ex(u, ucsi_get32(mi), ucsi_get32(mi + 4), mi[8]);
            return ucsi_ack_after_cmd(u, kUcsiAckStatus, cci, out);
        }
        break;
    case kUcsiAckStatus:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiAskStatus, out);
            /* Query GET_CAM_SUPPORTED before ACK_CI per Linux ucsi_handle_connector_change() so PPMs
             * expecting the alt-mode query do not stall; NOT_SUPPORTED/ERROR is non-fatal. */
            if (u->change_read) {
                return ucsi_command(u, kUcsiGetCamSup, out, kUcsiCmdGetCamSup | ((uint64_t)u->active_conn << 16));
            }
            if (u->change_pending) {
                const uint8_t next_conn = u->pending_conn_change ? u->pending_conn_change : 1u;
                u->active_conn = next_conn;
                u->change_pending = 0; u->change_read = 1;
                return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)next_conn << 16));
            }
            u->post_loops = 0;
            u->state = kUcsiReady; u->polling = 0;
            return 0;
        }
        break;
    case kUcsiGetCamSup:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (!(cci & (kUcsiCciError | kUcsiCciNotSupported)) && u->active_conn == 1u)
                u->cam_supported = mi[0];
            return ucsi_ack_after_cmd(u, kUcsiAckCamSup, cci, out);
        }
        break;
    case kUcsiAckCamSup:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetCamSup, out);
            /* UCSI 6.5.4: separate ACK_CC_CI with CONNECTOR_CHANGE bit (bit 16 ONLY). */
            u->change_read = 0; u->pending_conn_change = 0; u->changes++;
            return ucsi_command(u, kUcsiAckChangeSent, out, kUcsiAckChange);
        }
        break;
    case kUcsiAckChangeSent:
        if (cci & kUcsiCciAckComplete) {
            u->connect_change_latched = 0;
            if (u->change_pending) {
                const uint8_t next_conn = u->pending_conn_change ? u->pending_conn_change : 1u;
                u->active_conn = next_conn;
                u->change_pending = 0; u->change_read = 1;
                return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)next_conn << 16));
            }
            /* Re-read GET_CONNECTOR_STATUS after ACK_CI so changes that occurred between the initial
             * status read and ACK_CI (and were cleared by the PPM on ACK) are never missed. */
            const uint8_t post_conn = u->active_conn ? u->active_conn : 1u;
            u->post_change_pending = 0;
            return ucsi_command(u, kUcsiAskPostStatus, out, 0x12ull | ((uint64_t)post_conn << 16));
        }
        break;
    case kUcsiAskPostStatus:
        if (cci & (kUcsiCciError | kUcsiCciNotSupported)) {
            u->errors++;
            u->post_change_pending = 0;
            return ucsi_ack_after_cmd(u, kUcsiAckPostStatus, cci, out);
        }
        if (cci & kUcsiCciCommandComplete) {
            const uint32_t st = ucsi_get32(mi);
            if (u->active_conn == 1u) ucsi_apply_conn_status_ex(u, st, ucsi_get32(mi + 4), mi[8]);
            u->post_change_pending = ((st & 0xffffu) != 0u) ? 1u : 0u;
            return ucsi_ack_after_cmd(u, kUcsiAckPostStatus, cci, out);
        }
        break;
    case kUcsiAckPostStatus:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiAskPostStatus, out);
            if (u->change_pending || (u->post_change_pending && u->post_loops < 4u)) {
                const uint8_t next_conn = (u->change_pending && u->pending_conn_change)
                    ? u->pending_conn_change : (u->active_conn ? u->active_conn : 1u);
                if (!u->change_pending) u->post_loops++;
                u->post_change_pending = 0;
                u->active_conn = next_conn;
                u->change_pending = 0; u->change_read = 1;
                return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)next_conn << 16));
            }
            u->post_change_pending = 0; u->post_loops = 0;
            u->state = kUcsiReady; u->polling = 0;
            return 0;
        }
        break;
    case kUcsiGetErrStatus:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (!(cci & (kUcsiCciError | kUcsiCciNotSupported))) u->last_err_status = ucsi_get16(mi);
            return ucsi_command(u, kUcsiAckErrStatus, out, kUcsiAckCommand);
        }
        break;
    case kUcsiAckErrStatus:
        if (cci & kUcsiCciAckComplete) {
            return ucsi_after_cancel_or_err(u, u->err_resume_state, out);
        }
        break;
    case kUcsiReady:
        if (u->change_pending) {
            const uint8_t next_conn = u->pending_conn_change ? u->pending_conn_change : 1u;
            u->active_conn = next_conn;
            u->change_pending = 0; u->change_read = 1; u->post_loops = 0;
            return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)next_conn << 16));
        }
        return 0;
    case kUcsiSetDataHost:
        if (cci & (kUcsiCciCommandComplete | kUcsiCciError | kUcsiCciNotSupported)) {
            if (cci & (kUcsiCciError | kUcsiCciNotSupported)) {u->errors++; u->data_host_error = 1;}
            return ucsi_ack_after_cmd(u, kUcsiAckDataHost, cci, out);
        }
        break;
    case kUcsiAckDataHost:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiSetDataHost, out);
            if (u->data_host_error) {u->state = kUcsiReady; u->polling = 0; return 0;}
            u->active_conn = 1;
            return ucsi_command(u, kUcsiAskStatus, out, kUcsiStatus);
        }
        break;
    case kUcsiGetPdos:
        if (cci & kUcsiCciNotSupported) {
            u->pd_fetch_more = 0u;
            if (u->pd_pdo_offset == 0u) u->pd_pdos_unsupported = 1u;
            return ucsi_ack_after_cmd(u, kUcsiAckGetPdos, cci, out);
        }
        if (cci & kUcsiCciError) {
            u->pd_fetch_more = 0u;
            if (u->pd_pdo_offset == 0u && u->pd_errors < kUcsiPdMaxErrors) u->pd_errors++;
            return ucsi_ack_after_cmd(u, kUcsiAckGetPdos, cci, out);
        }
        if (cci & kUcsiCciCommandComplete) {
            const uint32_t data_len = (cci >> 8) & 0xffu;
            const uint8_t limit = u->pd_pdo_req;
            uint8_t got = 0u;
            if (data_len >= 4u) {
                uint32_t n = data_len / 4u;
                if (n > limit) n = limit;
                for (uint32_t i = 0u; i < n; ++i) {
                    const uint32_t pdo = ucsi_get32(mi + i * 4u);
                    if (!pdo) break;
                    if (u->pd_pdo_offset + got < 7u) u->pd_pdos[u->pd_pdo_offset + got] = pdo;
                    got++;
                }
            } else if (data_len == 0u) {
                for (uint32_t i = 0u; i < limit; ++i) {
                    const uint32_t pdo = ucsi_get32(mi + i * 4u);
                    if (!pdo) break;
                    if (u->pd_pdo_offset + got < 7u) u->pd_pdos[u->pd_pdo_offset + got] = pdo;
                    got++;
                }
            }
            u->pd_pdo_count = (uint8_t)(u->pd_pdo_offset + got);
            u->pd_fetch_more = (u->pd_pdo_offset == 0u && got == 4u) ? 1u : 0u;
            return ucsi_ack_after_cmd(u, kUcsiAckGetPdos, cci, out);
        }
        break;
    case kUcsiAckGetPdos:
        if (cci & kUcsiCciAckComplete) {
            if (u->cmd_need_err_status) return ucsi_read_error_status(u, kUcsiGetPdos, out);
            if (u->change_pending) {
                const uint8_t next_conn = u->pending_conn_change ? u->pending_conn_change : 1u;
                u->pd_fetch_more = 0u;
                if (u->pd_pdo_count > 0u) u->pd_pdos_valid = 1u;
                u->pd_contract_gen++;
                u->active_conn = next_conn;
                u->change_pending = 0; u->change_read = 1; u->post_loops = 0;
                return ucsi_command(u, kUcsiAskStatus, out, 0x12ull | ((uint64_t)next_conn << 16));
            }
            if (u->pd_fetch_more && !u->cmd_had_error) {
                u->pd_fetch_more = 0u;
                u->pd_pdo_offset = 4u;
                u->pd_pdo_req = 3u;
                return ucsi_command(u, kUcsiGetPdos, out, ucsi_get_pdos_cmd(1u, 4u, 3u));
            }
            u->pd_fetch_more = 0u;
            if (u->pd_pdo_count > 0u) u->pd_pdos_valid = 1u;
            u->pd_queried_gen = u->connection_generation;
            u->pd_queried_rdo = u->pd_rdo;
            u->pd_contract_gen++;
            u->state = kUcsiReady; u->polling = 0;
            return 0;
        }
        break;
    default:
        return 0;
    }
    u->polling = 1;   /* state did not advance: tick reads again */
    return 0;
}
/* A message of the USB-C owner. Returns the bytes to send. */
static inline uint32_t ucsi_receive(struct QcomUcsi *u, const uint8_t *data, uint32_t length, uint8_t *out) {
    if (length < 12 || ucsi_get32(data) != QCOM_UCSI_OWNER || u->state == kUcsiIdleOff) return 0;
    const uint32_t opcode = ucsi_get32(data + 8);
    if (u->state == kUcsiFailed) {
        if (opcode != kUcsiOpNotify) return 0;
        u->recoveries = 0; u->busy_polls = 0; u->ready = 0;
        u->change_pending = 0; u->change_read = 0; u->pending_conn_change = 0;
        u->state = kUcsiFirstRead; u->polls = 0; u->polling = 0;
        return ucsi_read_request(out);
    }
    if (opcode == kUcsiOpNotify) {
        if (u->state == kUcsiReady) u->state = kUcsiIndRead;
        return ucsi_read_request(out);
    }
    if (opcode == kUcsiOpWrite) return ucsi_read_request(out);
    if (opcode != kUcsiOpRead || length < 16 + 48) return 0;
    const uint32_t bytes = length - 16;
    if (bytes != 48 && bytes != QCOM_UCSI_V2_BUFFER) return 0;
    u->buffer_bytes = bytes;
    return ucsi_advance(u, out, data + 12);
}
/* Every kUcsiPollMs while polling is set. Returns the bytes to send. */
static inline uint32_t ucsi_tick(struct QcomUcsi *u, uint8_t *out) {
    if (!u->polling) return 0;
    if (++u->polls > kUcsiPollsPerCommand) {
        if (u->ready && u->recoveries < kUcsiMaxRecoveries) {
            u->errors++;
            u->recoveries++;
            u->ready = 0;
            u->change_pending = 0; u->change_read = 0; u->pending_conn_change = 0;
            return ucsi_command(u, kUcsiResetting, out, kUcsiReset);
        }
        u->state = kUcsiFailed; u->polling = 0; return 0;
    }
    u->polling = 0;
    return ucsi_read_request(out);
}
static inline int ucsi_pd_query_needed(const struct QcomUcsi *u) {
    return u && u->ready && u->state == kUcsiReady && !u->polling && !u->change_pending &&
           u->status_valid && u->connected && u->power_op_mode == kUcsiPwrOpModePd &&
           u->power_dir == 0u && !u->pd_pdos_unsupported && u->pd_query_needed &&
           u->pd_errors < kUcsiPdMaxErrors;
}
static inline uint32_t ucsi_request_pdos(struct QcomUcsi *u, uint8_t *out) {
    if (!ucsi_pd_query_needed(u)) return 0;
    u->active_conn = 1u;
    u->pd_pdo_offset = 0u;
    u->pd_pdo_req = 4u;
    u->pd_pdo_count = 0u;
    u->pd_pdos_valid = 0u;
    u->pd_query_needed = 0u;
    u->pd_fetch_more = 0u;
    memset(u->pd_pdos, 0, sizeof(u->pd_pdos));
    return ucsi_command(u, kUcsiGetPdos, out, ucsi_get_pdos_cmd(1u, 0u, 4u));
}
static inline void ucsi_set_usb_host_attached(struct QcomUcsi *u, int attached) {
    u->usb_host_attached = attached ? 1 : 0;
}
/* MiPPS authentication uses the host data role. SET_UOR leaves the power role
 * and the firmware's PD/PPS contract unchanged. Refuse DR_Swap while an
 * external USB host is actively attached to the DWC3 device controller. */
static inline uint32_t ucsi_request_data_host(struct QcomUcsi *u, uint8_t *out) {
    if (u->state != kUcsiReady || !u->connected || u->data_host_requested || u->data_host_error ||
        u->power_op_mode != kUcsiPwrOpModePd || u->partner != kUcsiPartnerDfp ||
        u->usb_host_attached) return 0;
    u->data_host_requested = 1;
    return ucsi_command(u, kUcsiSetDataHost, out, kUcsiDataHost);
}
static inline int ucsi_data_host(const struct QcomUcsi *u) {
    if (u->state == kUcsiFailed || u->data_host_error) return -95;
    if (!u->status_valid || u->state != kUcsiReady) return 0;
    if (!u->connected) return -107;
    if (u->partner == kUcsiPartnerUfp) return 1;
    if (u->usb_host_attached) return -16;
    return 0;
}

/* Synopsys DWC3 device register fields (offsets from kCore + 0xc000:
 * DCFG=0x700, DCTL=0x704, DSTS=0x70c, DALEPENA=0x720) used to detect an
 * actively enumerated external USB host without false positives on chargers. */
enum : uint32_t {
    kDwc3DcfgDevAddrShift = 3u,
    kDwc3DcfgDevAddrMask = 0x7fu << 3,
    kDwc3DctlRunStop = 1u << 31,
    kDwc3DctlCsftRst = 1u << 30,
    kDwc3DstsSpeedMask = 0x7u,
    kDwc3DstsSpeedSs = 4u,
    kDwc3DstsSpeedSsp = 5u,
    kDwc3DstsLinkShift = 18u,
    kDwc3DstsLinkMask = 0xfu,
    kDwc3DstsLinkDisconnected = 4u,
    kDwc3DstsLinkRxDet = 5u,
    kDwc3DstsLinkSsInactive = 6u,
    kDwc3DstsDevCtrlHlt = 1u << 22,
    kDwc3DalepenaNonEp0Mask = ~0x3u
};
struct QcomDwc3HostTracker {
    volatile uint32_t session_gen;   /* non-zero; bumped on disconnect, power-off, reset, or role exit */
    volatile uint32_t latched_gen;   /* matches session_gen once a USB host enumerated in this session */
    volatile uint32_t device_role;   /* 1 while DWC3 core is in device role */
    volatile uint32_t powered_on;    /* 1 while XDCI_POWER_ON is active (0 after XDCI_POWER_OFF/sleep) */
    volatile uint32_t vbus_off;      /* 1 when VBUS is explicitly 0 (fallback when UCSI is unavailable) */
    volatile uint32_t ucsi_gen;      /* last valid UCSI connection_generation observed */
};
static inline void qcom_dwc3_host_tracker_init(struct QcomDwc3HostTracker *t) {
    __atomic_store_n(&t->session_gen, 1u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->latched_gen, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->device_role, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->powered_on, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->vbus_off, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&t->ucsi_gen, 0u, __ATOMIC_RELEASE);
}
static inline void qcom_dwc3_host_tracker_invalidate(struct QcomDwc3HostTracker *t) {
    uint32_t next = __atomic_add_fetch(&t->session_gen, 1u, __ATOMIC_ACQ_REL);
    if (next == 0u) next = __atomic_add_fetch(&t->session_gen, 1u, __ATOMIC_ACQ_REL);
    (void)next;
}
static inline void qcom_dwc3_host_tracker_set_role(struct QcomDwc3HostTracker *t, bool in_device_role) {
    if (!in_device_role) {
        __atomic_store_n(&t->device_role, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&t->powered_on, 0u, __ATOMIC_RELEASE);
        qcom_dwc3_host_tracker_invalidate(t);
    } else {
        __atomic_store_n(&t->device_role, 1u, __ATOMIC_RELEASE);
    }
}
static inline void qcom_dwc3_host_tracker_set_power(struct QcomDwc3HostTracker *t, bool on) {
    if (!on) {
        __atomic_store_n(&t->powered_on, 0u, __ATOMIC_RELEASE);
        qcom_dwc3_host_tracker_invalidate(t);
    } else {
        __atomic_store_n(&t->powered_on, 1u, __ATOMIC_RELEASE);
    }
}
static inline void qcom_dwc3_host_tracker_controller_reset(struct QcomDwc3HostTracker *t) {
    qcom_dwc3_host_tracker_invalidate(t);
}
static inline void qcom_dwc3_host_tracker_reset_ucsi(struct QcomDwc3HostTracker *t) {
    __atomic_store_n(&t->ucsi_gen, 0u, __ATOMIC_RELEASE);
}
static inline void qcom_dwc3_host_tracker_set_vbus(struct QcomDwc3HostTracker *t, int online,
                                                   const struct QcomUcsi *u) {
    const uint32_t off = (online == 0) ? 1u : 0u;
    __atomic_store_n(&t->vbus_off, off, __ATOMIC_RELEASE);
    const bool ucsi_ok = (u && u->status_valid && u->state != kUcsiFailed);
    if (off && !ucsi_ok) qcom_dwc3_host_tracker_invalidate(t);
}
static inline void qcom_dwc3_host_tracker_sync_ucsi(struct QcomDwc3HostTracker *t,
                                                    const struct QcomUcsi *u) {
    if (!u || !u->status_valid || u->state == kUcsiFailed) {
        if (__atomic_load_n(&t->vbus_off, __ATOMIC_ACQUIRE)) qcom_dwc3_host_tracker_invalidate(t);
        return;
    }
    const uint32_t gen = u->connection_generation;
    const uint32_t prev = __atomic_exchange_n(&t->ucsi_gen, gen, __ATOMIC_ACQ_REL);
    if (prev != 0u && prev != gen) qcom_dwc3_host_tracker_invalidate(t);
    if (!u->connected || u->partner != kUcsiPartnerDfp) qcom_dwc3_host_tracker_invalidate(t);
}
static inline bool qcom_dwc3_regs_disconnected(uint32_t dcfg, uint32_t dctl,
                                               uint32_t dsts, uint32_t dalepena) {
    if (dcfg == 0xffffffffu || dctl == 0xffffffffu || dsts == 0xffffffffu || dalepena == 0xffffffffu) return false;
    if (!(dctl & kDwc3DctlRunStop) || (dctl & kDwc3DctlCsftRst) || (dsts & kDwc3DstsDevCtrlHlt)) return true;
    const uint32_t speed = dsts & kDwc3DstsSpeedMask;
    const uint32_t link = (dsts >> kDwc3DstsLinkShift) & kDwc3DstsLinkMask;
    const bool ss = (speed == kDwc3DstsSpeedSs || speed == kDwc3DstsSpeedSsp);
    return link == kDwc3DstsLinkDisconnected ||
           (ss && (link == kDwc3DstsLinkRxDet || link == kDwc3DstsLinkSsInactive));
}
static inline bool qcom_dwc3_regs_host_enumerated(uint32_t dcfg, uint32_t dctl,
                                                  uint32_t dsts, uint32_t dalepena) {
    if (dcfg == 0xffffffffu || dctl == 0xffffffffu || dsts == 0xffffffffu || dalepena == 0xffffffffu) return false;
    if (qcom_dwc3_regs_disconnected(dcfg, dctl, dsts, dalepena)) return false;
    if (((dcfg & kDwc3DcfgDevAddrMask) >> kDwc3DcfgDevAddrShift) != 0u) return true;
    if ((dalepena & kDwc3DalepenaNonEp0Mask) != 0u) return true;
    const uint32_t speed = dsts & kDwc3DstsSpeedMask;
    const uint32_t link = (dsts >> kDwc3DstsLinkShift) & kDwc3DstsLinkMask;
    if ((speed == kDwc3DstsSpeedSs || speed == kDwc3DstsSpeedSsp) && link <= 3u) return true;
    return false;
}
static inline bool qcom_dwc3_host_tracker_observe_regs(struct QcomDwc3HostTracker *t,
                                                       uint32_t dcfg, uint32_t dctl,
                                                       uint32_t dsts, uint32_t dalepena) {
    if (!__atomic_load_n(&t->device_role, __ATOMIC_ACQUIRE) ||
        !__atomic_load_n(&t->powered_on, __ATOMIC_ACQUIRE)) return false;
    const uint32_t gen = __atomic_load_n(&t->session_gen, __ATOMIC_ACQUIRE);
    if (gen == 0u) return false;
    if (qcom_dwc3_regs_disconnected(dcfg, dctl, dsts, dalepena)) {
        if (__atomic_load_n(&t->latched_gen, __ATOMIC_ACQUIRE) == gen) {
            qcom_dwc3_host_tracker_invalidate(t);
        }
        return false;
    }
    if (qcom_dwc3_regs_host_enumerated(dcfg, dctl, dsts, dalepena)) {
        if (__atomic_load_n(&t->session_gen, __ATOMIC_ACQUIRE) == gen &&
            __atomic_load_n(&t->device_role, __ATOMIC_ACQUIRE) &&
            __atomic_load_n(&t->powered_on, __ATOMIC_ACQUIRE)) {
            __atomic_store_n(&t->latched_gen, gen, __ATOMIC_RELEASE);
            return __atomic_load_n(&t->session_gen, __ATOMIC_ACQUIRE) == gen;
        }
        return false;
    }
    return __atomic_load_n(&t->latched_gen, __ATOMIC_ACQUIRE) == gen;
}
static inline bool qcom_dwc3_host_tracker_attached(struct QcomDwc3HostTracker *t,
                                                   const struct QcomUcsi *u,
                                                   bool have_regs,
                                                   uint32_t dcfg, uint32_t dctl,
                                                   uint32_t dsts, uint32_t dalepena) {
    qcom_dwc3_host_tracker_sync_ucsi(t, u);
    if (!__atomic_load_n(&t->device_role, __ATOMIC_ACQUIRE) ||
        !__atomic_load_n(&t->powered_on, __ATOMIC_ACQUIRE)) return false;
    if (u && u->status_valid && u->state != kUcsiFailed) {
        if (!u->connected || u->partner != kUcsiPartnerDfp) return false;
    } else if (__atomic_load_n(&t->vbus_off, __ATOMIC_ACQUIRE)) {
        return false;
    }
    if (have_regs) return qcom_dwc3_host_tracker_observe_regs(t, dcfg, dctl, dsts, dalepena);
    const uint32_t gen = __atomic_load_n(&t->session_gen, __ATOMIC_ACQUIRE);
    return gen != 0u && __atomic_load_n(&t->latched_gen, __ATOMIC_ACQUIRE) == gen;
}

#ifdef __cplusplus
extern "C" {
#endif
bool qcom_dwc3_usb_host_attached(void);
#ifdef __cplusplus
}
#endif
#endif
