/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * SM8475/cape MPSS QMI_LOC (QRTR service 16, v2) receive-only GNSS integration.
 * - Never enables cellular RF; only exchanges passive QMI_LOC requests/indications.
 * - Privacy invariant: lat_e7/lon_e7/alt_dm stay in volatile RAM only and are NEVER
 *   written to IOLog, serial logs, IORegistry properties, or disk.
 * - Non-PII telemetry (engine/session/fix/SV/CN0/errors) is published on the
 *   "PongGnss" IORegistry node.
 * - Root-only sysctl "kern.pong_gnss_fix" returns PongGnssFixSnapshot in RAM.
 */
#ifndef PONG_GNSS_H
#define PONG_GNSS_H

#include "PongQmiLoc.h"
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <libkern/c++/OSSharedPtr.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>


static constexpr uint32_t PongGnssPort = 0x109u;
static constexpr uint32_t PongGnssMagic = 0x50474e53u; /* "PGNS" */

struct PongGnssFixSnapshot {
    uint32_t magic;
    uint32_t version;
    uint64_t updated_ms;
    uint8_t  present;
    uint8_t  stage;
    uint8_t  engine_state;
    uint8_t  fix_session_state;
    uint8_t  fix_status;
    uint8_t  phone_offline;
    uint8_t  sv_visible;
    uint8_t  sv_searching;
    uint8_t  sv_tracking;
    uint8_t  sv_used;
    uint16_t max_cn0_tenths;
    uint32_t constellation_mask;
    uint32_t pos_ind_count;
    uint32_t sv_ind_count;
    uint32_t valid_fix_count;
    uint16_t last_resp_msg;
    uint16_t last_resp_result;
    uint16_t last_resp_error;
    uint16_t last_ind_msg;
    uint32_t last_ind_status;
    int32_t  lat_e7;
    int32_t  lon_e7;
    int32_t  hor_unc_dm;
    int32_t  alt_dm;
    int32_t  speed_cms;
    int32_t  heading_ddeg;
    uint32_t tech_mask;
};

struct PongGnssController {
    ZizhanQmiLoc loc{};
    PongQrtrServer endpoint{};
    IOService *node = nullptr;
    bool enabled = false;
    bool present = false;
    bool sysctlRegistered = false;
    bool dirty = false;
    uint64_t lastPublishMs = 0;
    uint64_t lastLogMs = 0;
    uint64_t updatedMs = 0;
    uint8_t txBuf[128]{};
    uint32_t lastStage = 0xffu;
    uint32_t lastFixStatus = 0xffu;
    uint32_t lastEngine = 0xffu;
    uint32_t lastRespKey = 0;
    uint32_t txErrors = 0;
    uint32_t rxPackets = 0;
    uint32_t lastSvVis = 0xffu;

    void publishNode() {
        if (!node) return;
        node->setProperty("PongGnssEnabled", enabled);
        node->setProperty("PongGnssPresent", present);
        node->setProperty("PongGnssServiceNode", uint64_t(endpoint.node), 32);
        node->setProperty("PongGnssServicePort", uint64_t(endpoint.port), 32);
        node->setProperty("PongGnssStage", uint64_t(loc.stage), 32);
        node->setProperty("PongGnssEngineState", uint64_t(loc.engine_state), 32);
        node->setProperty("PongGnssFixSessionState", uint64_t(loc.fix_session_state), 32);
        node->setProperty("PongGnssFixStatus", uint64_t(loc.fix_status), 32);
        node->setProperty("PongGnssPhoneOffline", uint64_t(loc.phone_offline), 32);
        node->setProperty("PongGnssSvVisible", uint64_t(loc.sv_visible), 32);
        node->setProperty("PongGnssSvSearching", uint64_t(loc.sv_searching), 32);
        node->setProperty("PongGnssSvTracking", uint64_t(loc.sv_tracking), 32);
        node->setProperty("PongGnssSvUsed", uint64_t(loc.sv_used), 32);
        node->setProperty("PongGnssMaxCn0Tenths", uint64_t(loc.max_cn0_tenths), 32);
        node->setProperty("PongGnssConstellationMask", uint64_t(loc.constellation_mask), 32);
        node->setProperty("PongGnssPosIndCount", uint64_t(loc.pos_ind_count), 32);
        node->setProperty("PongGnssSvIndCount", uint64_t(loc.sv_ind_count), 32);
        node->setProperty("PongGnssValidFixCount", uint64_t(loc.valid_fix_count), 32);
        node->setProperty("PongGnssLastRespMsg", uint64_t(loc.last_resp_msg), 32);
        node->setProperty("PongGnssLastRespResult", uint64_t(loc.last_resp_result), 32);
        node->setProperty("PongGnssLastRespError", uint64_t(loc.last_resp_error), 32);
        node->setProperty("PongGnssLastIndMsg", uint64_t(loc.last_ind_msg), 32);
        node->setProperty("PongGnssLastIndStatus", uint64_t(loc.last_ind_status), 32);
        node->setProperty("PongGnssRxPackets", uint64_t(rxPackets), 32);
        node->setProperty("PongGnssTxErrors", uint64_t(txErrors), 32);
    }

    void snapshot(PongGnssFixSnapshot *out) const {
        if (!out) return;
        bzero(out, sizeof(*out));
        out->magic = PongGnssMagic;
        out->version = 1u;
        out->updated_ms = __atomic_load_n(&updatedMs, __ATOMIC_ACQUIRE);
        out->present = present ? 1u : 0u;
        out->stage = loc.stage;
        out->engine_state = loc.engine_state;
        out->fix_session_state = loc.fix_session_state;
        out->fix_status = loc.fix_status;
        out->phone_offline = loc.phone_offline;
        out->sv_visible = loc.sv_visible;
        out->sv_searching = loc.sv_searching;
        out->sv_tracking = loc.sv_tracking;
        out->sv_used = loc.sv_used;
        out->max_cn0_tenths = loc.max_cn0_tenths;
        out->constellation_mask = loc.constellation_mask;
        out->pos_ind_count = loc.pos_ind_count;
        out->sv_ind_count = loc.sv_ind_count;
        out->valid_fix_count = loc.valid_fix_count;
        out->last_resp_msg = loc.last_resp_msg;
        out->last_resp_result = loc.last_resp_result;
        out->last_resp_error = loc.last_resp_error;
        out->last_ind_msg = loc.last_ind_msg;
        out->last_ind_status = loc.last_ind_status;
        out->lat_e7 = loc.lat_e7;
        out->lon_e7 = loc.lon_e7;
        out->hor_unc_dm = loc.hor_unc_dm;
        out->alt_dm = loc.alt_dm;
        out->speed_cms = loc.speed_cms;
        out->heading_ddeg = loc.heading_ddeg;
        out->tech_mask = loc.tech_mask;
    }

    void init(uint64_t nowMs) {
        unsigned arg = 1;
        PE_parse_boot_argn("pong_gnss", &arg, sizeof(arg));
        enabled = (arg != 0);
        zizhan_qmi_loc_init(&loc);
        loc.stage_since_ms = nowMs;
        present = false;
        dirty = true;
        if (!node) {
            node = OSTypeAlloc(IOService);
            if (node && node->init()) {
                node->setName("PongGnss");
                if (node->attach(IOService::getPlatform())) {
                    node->registerService();
                } else {
                    IOLog("PongGnss: attach failed\n");
                    node->release();
                    node = nullptr;
                }
            } else {
                if (node) { node->release(); node = nullptr; }
                IOLog("PongGnss: IOService init failed\n");
            }
        }
        publishNode();
        IOLog("PongGnss: initialized enabled=%u port=0x%x (receive-only QMI_LOC)\n",
              enabled ? 1u : 0u, PongGnssPort);
    }

    void server(const PongQrtrServer *s, bool added, uint64_t nowMs) {
        if (!s || s->service != ZIZHAN_QMI_LOC_SERVICE) return;
        if (added) {
            if (!present || (s->instance >> 8) >= (endpoint.instance >> 8)) {
                endpoint = *s;
                present = true;
                zizhan_qmi_loc_init(&loc);
                loc.stage_since_ms = nowMs + 1500ull; /* let modem finish boot */
                dirty = true;
                IOLog("PongGnss: QMI_LOC service added inst=0x%x node=%u port=%u\n",
                      s->instance, s->node, s->port);
            }
        } else if (present && s->node == endpoint.node && s->port == endpoint.port) {
            present = false;
            zizhan_qmi_loc_init(&loc);
            dirty = true;
            IOLog("PongGnss: QMI_LOC service removed node=%u port=%u\n", s->node, s->port);
        }
    }

    bool receive(uint32_t nodeId, uint32_t portId, const void *data, uint32_t bytes, uint64_t nowMs) {
        if (!present || nodeId != endpoint.node || portId != endpoint.port) return false;
        ++rxPackets;
        const uint32_t ev = zizhan_qmi_loc_on_packet(&loc, static_cast<const uint8_t *>(data), bytes);
        if (ev) {
            dirty = true;
            if (ev & 4u) __atomic_store_n(&updatedMs, nowMs, __ATOMIC_RELEASE);
        }
        return true;
    }

    template <typename SendFn>
    void poll(uint64_t nowMs, SendFn &&sendFn) {
        if (!enabled || !present) return;
        uint32_t txLen = 0;
        if (zizhan_qmi_loc_step(&loc, nowMs, txBuf, sizeof(txBuf), &txLen) && txLen > 0) {
            const int rc = sendFn(PongGnssPort, endpoint.node, endpoint.port, txBuf, txLen);
            if (rc != 0) ++txErrors;
            dirty = true;
            const uint16_t msg = zizhan_qmi_loc_get_u16(txBuf + 3);
            IOLog("PongGnss: tx QMI_LOC msg=0x%x len=%u stage=%u rc=%d\n",
                  msg, txLen, loc.stage, rc);
        }
        const uint32_t respKey = (uint32_t(loc.last_resp_msg) << 16) ^
                                 (uint32_t(loc.last_resp_result) << 8) ^
                                 uint32_t(loc.last_resp_error);
        if (loc.stage != lastStage || loc.fix_status != lastFixStatus ||
            loc.engine_state != lastEngine || respKey != lastRespKey ||
            (loc.sv_visible != lastSvVis && nowMs - lastLogMs >= 5000ull)) {
            lastStage = loc.stage;
            lastFixStatus = loc.fix_status;
            lastEngine = loc.engine_state;
            lastRespKey = respKey;
            lastSvVis = loc.sv_visible;
            lastLogMs = nowMs;
            IOLog("PongGnss: stage=%u eng=%u sess=%u fix=%u offline=%u sv=%u/%u/%u cn0=%u mask=0x%x resp=0x%x:%u/%u ind=0x%x:%u\n",
                  loc.stage, loc.engine_state, loc.fix_session_state, loc.fix_status,
                  loc.phone_offline, loc.sv_visible, loc.sv_tracking, loc.sv_used,
                  loc.max_cn0_tenths, loc.constellation_mask,
                  loc.last_resp_msg, loc.last_resp_result, loc.last_resp_error,
                  loc.last_ind_msg, loc.last_ind_status);
        }
        if (dirty && nowMs - lastPublishMs >= 500ull) {
            dirty = false;
            lastPublishMs = nowMs;
            publishNode();
        }
    }
};

#endif /* PONG_GNSS_H */
