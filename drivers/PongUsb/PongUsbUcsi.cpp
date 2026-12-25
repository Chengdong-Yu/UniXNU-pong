/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Pong PMIC_RTR_ADSP_APPS UCSI bridge backed by upstream QcomDwc3 QcomUcsi.h:
 * CCI_BUSY grace + CANCEL, GET_ERROR_STATUS, GET_CONNECTOR_CAP, supported_ntfy,
 * strict ACK_CC/ACK_CI separation, and PPM_RESET recovery.
 */
#include "PongUsbUcsi.h"
#include "QcomUcsi.h"
#include <IOKit/IOLib.h>
#include <string.h>

extern "C" {
struct ShengAdspChannel;
struct ShengAdspClient {
    void (*state)(void *, int);
    void (*receive)(void *, const uint8_t *, uint32_t);
};
void sheng_adsp_probe(void);
ShengAdspChannel *sheng_adsp_channel(const char *, uint32_t, uint32_t, uint32_t,
                                     const ShengAdspClient *, void *);
int sheng_adsp_send(ShengAdspChannel *, const void *, uint32_t);
}

namespace {
IOLock *lock;
ShengAdspChannel *channel;
QcomUcsi ucsi;
constexpr uint32_t kBattmgrOwner = 32778u;
ShengAdspClient battmgrClient;
void *battmgrContext;
bool online;
int lastState = -1;
uint32_t lastStatus = UINT32_MAX;
uint32_t lastErrors = 0;
uint32_t lastRecoveries = 0;
uint64_t nextTick = 0;
uint64_t nextStatusPoll = 0;
PongUsbRole lastRole = PongUsbRole::Unknown;

void sendOut(const uint8_t *msg, uint32_t len)
{
    if (!online || !len || !channel) return;
    if (sheng_adsp_send(channel, msg, len) != 0) {
        IOLog("Pong USB: UCSI send failed len=%u state=%d\n", len, ucsi.state);
    }
}

PongUsbRole currentRoleLocked()
{
    if (!ucsi.status_valid) return PongUsbRole::Unknown;
    if (!ucsi.connected || !ucsi.usb) return PongUsbRole::Detached;
    if (ucsi.partner == kUcsiPartnerDfp) return PongUsbRole::Device;
    if (ucsi.partner == kUcsiPartnerUfp || ucsi.partner == kUcsiPartnerCableUfp) return PongUsbRole::Host;
    return PongUsbRole::Detached;
}

void logTransitionLocked()
{
    if (ucsi.state != lastState) {
        if (ucsi.state == kUcsiReady && lastState != kUcsiReady && lastState != kUcsiAskStatus &&
            lastState != kUcsiAckStatus && lastState != kUcsiIndRead && lastState != kUcsiGetCamSup &&
            lastState != kUcsiAckCamSup && lastState != kUcsiAckChangeSent && lastState != kUcsiAskPostStatus &&
            lastState != kUcsiAckPostStatus) {
            IOLog("Pong USB: UCSI ready v=%#x connectors=%u features=%#x ntfy=%#llx\n",
                  ucsi.version, unsigned(ucsi.num_connectors), unsigned(ucsi.features),
                  static_cast<unsigned long long>(ucsi.ntfy_mask));
        } else if (ucsi.state == kUcsiFailed) {
            IOLog("Pong USB: UCSI failed CCI=%#x errors=%u recoveries=%u last_err=%#x\n",
                  ucsi.cci, ucsi.errors, ucsi.recoveries, unsigned(ucsi.last_err_status));
        }
        lastState = ucsi.state;
    }
    if (ucsi.errors != lastErrors || ucsi.recoveries != lastRecoveries) {
        IOLog("Pong USB: UCSI errors=%u recoveries=%u state=%d CCI=%#x err_status=%#x\n",
              ucsi.errors, ucsi.recoveries, ucsi.state, ucsi.cci, unsigned(ucsi.last_err_status));
        lastErrors = ucsi.errors;
        lastRecoveries = ucsi.recoveries;
    }
    if (ucsi.status_valid) {
        const auto role = currentRoleLocked();
        if (role != lastRole || ucsi.status != lastStatus) {
            IOLog("Pong USB: connector status=%#x role=%u (0=unknown 1=detached 2=device 3=host)\n",
                  ucsi.status, unsigned(role));
            lastRole = role;
            lastStatus = ucsi.status;
        }
    }
}

void state(void *, int up)
{
    uint8_t out[QCOM_UCSI_MAX_MESSAGE];
    uint32_t outLen = 0;
    ShengAdspClient bmCb{};
    void *bmCtx = nullptr;
    IOLockLock(lock);
    online = up != 0;
    lastState = -1;
    lastStatus = UINT32_MAX;
    lastErrors = lastRecoveries = 0;
    lastRole = PongUsbRole::Unknown;
    nextTick = nextStatusPoll = 0;
    bmCb = battmgrClient;
    bmCtx = battmgrContext;
    IOLog("Pong USB: PMIC UCSI GLINK %s\n", online ? "up" : "down");
    if (online) outLen = ucsi_start(&ucsi, out);
    else memset(&ucsi, 0, sizeof(ucsi));
    IOLockUnlock(lock);
    if (outLen) sendOut(out, outLen);
    if (bmCb.state) bmCb.state(bmCtx, up);
}

void receive(void *, const uint8_t *data, uint32_t length)
{
    if (length < 12) return;
    const uint32_t owner = ucsi_get32(data);
    if (owner == kBattmgrOwner) {
        ShengAdspClient bmCb{};
        void *bmCtx = nullptr;
        IOLockLock(lock);
        bmCb = battmgrClient;
        bmCtx = battmgrContext;
        IOLockUnlock(lock);
        if (bmCb.receive) bmCb.receive(bmCtx, data, length);
        return;
    }
    if (owner != QCOM_UCSI_OWNER) return;
    const uint32_t opcode = ucsi_get32(data + 8);
    uint8_t out[QCOM_UCSI_MAX_MESSAGE];
    uint32_t outLen = 0;

    IOLockLock(lock);
    if (online) {
        if (opcode == kUcsiOpRead) {
            if (length < 64) {
                IOLog("Pong USB: short UCSI read reply len=%u\n", length);
            } else {
                const uint32_t result = ucsi_get32(data + length - 4);
                if (result) {
                    IOLog("Pong USB: UCSI read error result=%#x state=%d\n", result, ucsi.state);
                    ucsi.errors++;
                } else {
                    outLen = ucsi_receive(&ucsi, data, length, out);
                }
            }
        } else if (opcode == kUcsiOpWrite) {
            if (length >= 16) {
                const uint32_t result = ucsi_get32(data + 12);
                if (result) {
                    IOLog("Pong USB: UCSI write error result=%#x state=%d\n", result, ucsi.state);
                    ucsi.errors++;
                } else {
                    outLen = ucsi_receive(&ucsi, data, 12, out);
                }
            }
        } else if (opcode == kUcsiOpNotify) {
            outLen = ucsi_receive(&ucsi, data, length, out);
        }
        logTransitionLocked();
    }
    IOLockUnlock(lock);
    if (outLen) sendOut(out, outLen);
}
}

extern "C" int pong_pmic_glink_send(const void *data, uint32_t length)
{
    if (!channel || !data || !length) return -1;
    return sheng_adsp_send(channel, data, length);
}

extern "C" void pong_pmic_glink_register_battmgr(const ShengAdspClient *client, void *context)
{
    if (!lock || !client) return;
    bool isUp = false;
    IOLockLock(lock);
    battmgrClient = *client;
    battmgrContext = context;
    isUp = online;
    IOLockUnlock(lock);
    if (isUp && client->state) client->state(context, 1);
}

bool pong_usb_ucsi_start()
{
    lock = IOLockAlloc();
    if (!lock) return false;
    sheng_adsp_probe();
    const ShengAdspClient client = { state, receive };
    channel = sheng_adsp_channel("PMIC_RTR_ADSP_APPS", 1024, 4, 0, &client, nullptr);
    return channel != nullptr;
}

void pong_usb_ucsi_set_host_attached(bool attached)
{
    if (!lock) return;
    IOLockLock(lock);
    ucsi_set_usb_host_attached(&ucsi, attached ? 1 : 0);
    IOLockUnlock(lock);
}

PongUsbRole pong_usb_ucsi_poll(uint64_t now, PongUsbPowerStatus *power)
{
    if (power) *power = {};
    if (!channel) return PongUsbRole::Unknown;
    uint8_t out[QCOM_UCSI_MAX_MESSAGE];
    uint32_t outLen = 0;
    PongUsbRole observed = PongUsbRole::Unknown;

    IOLockLock(lock);
    if (online) {
        if (ucsi.polling && now >= nextTick) {
            outLen = ucsi_tick(&ucsi, out);
            nextTick = now + kUcsiPollMs;
        } else if (ucsi.state == kUcsiReady && !ucsi.polling && !ucsi.change_pending && now >= nextStatusPoll) {
            nextStatusPoll = now + 1000;
            outLen = ucsi_command(&ucsi, kUcsiAskStatus, out, kUcsiStatus);
        }
        logTransitionLocked();
        observed = currentRoleLocked();
        if (power && (observed == PongUsbRole::Device || observed == PongUsbRole::Host)) {
            power->source = ucsi.power_dir != 0;
            power->operatingMode = ucsi.power_op_mode;
        }
    }
    IOLockUnlock(lock);
    if (outLen) sendOut(out, outLen);
    return observed;
}
