// SPDX-License-Identifier: BSD-2-Clause-Patent
// Pure helpers for PongFairPlayIdentity.cpp (FairPlay-only device identity).
// Answers FairPlayIOKit's lookups of /chosen unique-device-id and /product product-id
// without exposing product-id to MobileGestalt or overriding Pong's auto_serial
// serial-number / mlb-serial-number properties.
#ifndef PONG_FAIRPLAY_IDENTITY_H
#define PONG_FAIRPLAY_IDENTITY_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    PONG_FP_DEVICE_ID_BYTES = 16,  // /chosen unique-device-id
    PONG_FP_PRODUCT_ID_BYTES = 20, // /product product-id: FairPlayIOKit::GetProductID requires 20 bytes
};

enum pong_fp_answer {
    PONG_FP_NONE = 0,
    PONG_FP_DEVICE_ID = 1,
    PONG_FP_PRODUCT_ID = 2,
};

static const char pong_fp_bundle[] = "com.apple.driver.FairPlayIOKit";
static const char pong_fp_device_id_label[] = "UniXNU FairPlay unique-device-id";
// K114cAP's model constant for Mac17,11 (kept out of the DT so MobileGestalt does not turn on Photos HDR).
static const uint8_t pong_fp_product_id[PONG_FP_PRODUCT_ID_BYTES] = {
    0xd7, 0xd8, 0xc5, 0x29, 0xda, 0x92, 0xe0, 0x37, 0xb5, 0xc4,
    0xef, 0x4d, 0x7b, 0x51, 0x76, 0x5b, 0x65, 0x7f, 0x1d, 0xe5};

static inline int pong_fp_key_wanted(const char *key)
{
    return key && (!strcmp(key, "unique-device-id") || !strcmp(key, "product-id"));
}

static inline enum pong_fp_answer pong_fp_answer_for(const char *key, const char *bundle, size_t capacity)
{
    if (!key || !bundle) {
        return PONG_FP_NONE;
    }
    const size_t want = sizeof(pong_fp_bundle) - 1;
    size_t length = 0;
    while (length < capacity && bundle[length]) {
        ++length;
    }
    if (length != want || length == capacity || memcmp(bundle, pong_fp_bundle, want) != 0) {
        return PONG_FP_NONE;
    }
    if (!strcmp(key, "unique-device-id")) {
        return PONG_FP_DEVICE_ID;
    }
    if (!strcmp(key, "product-id")) {
        return PONG_FP_PRODUCT_ID;
    }
    return PONG_FP_NONE;
}

static inline void pong_fp_device_id_from_digest(const uint8_t digest[32],
                                                 uint8_t out[PONG_FP_DEVICE_ID_BYTES])
{
    memcpy(out, digest, PONG_FP_DEVICE_ID_BYTES);
}

#endif
