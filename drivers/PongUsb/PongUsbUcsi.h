#pragma once

#include <stdint.h>
#include "PongUsbPd.h"

enum class PongUsbRole { Unknown, Detached, Device, Host };

struct PongUsbPowerStatus {
    bool source = false;
    unsigned operatingMode = 0;
};

bool pong_usb_ucsi_start();
void pong_usb_ucsi_set_host_attached(bool attached);
PongUsbRole pong_usb_ucsi_poll(uint64_t now, PongUsbPowerStatus *power = nullptr);
bool pong_usb_ucsi_pd_info(PongUsbPdInfo *out);
