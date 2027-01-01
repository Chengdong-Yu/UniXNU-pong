// SPDX-License-Identifier: BSD-2-Clause-Patent
// macOS: answers FairPlayIOKit's by-name lookups of /chosen unique-device-id (16 bytes derived
// from SHA-256(label || /chosen unique-chip-id)) and /product product-id (20-byte K114cAP constant).
// Leaves Pong's auto_serial root serial-number / mlb-serial-number untouched.
// Boot arg fp-identity=0 disables all answers.
#include <IOKit/IORegistryEntry.h>
#include <libkern/OSAtomic.h>
#include <libkern/OSKextLibPrivate.h>
#include <libkern/c++/OSData.h>
#include <libkern/crypto/sha2.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include "FairPlayIdentity.h"

extern "C" boolean_t preemption_enabled(void);

namespace {

OSData *volatile gAnswer[3];

bool enabled()
{
    static int cached = -1;
    if (cached < 0) {
        unsigned value = 1;
        if (!PE_parse_boot_argn("fp-identity", &value, sizeof value)) {
            value = 1;
        }
        cached = value ? 1 : 0;
    }
    return cached > 0;
}

bool chipId(uint64_t *chip)
{
    DTEntry chosen = nullptr;
    void const *value = nullptr;
    unsigned int size = 0;
    if (SecureDTLookupEntry(nullptr, "/chosen", &chosen) != kSuccess ||
        SecureDTGetProperty(chosen, "unique-chip-id", &value, &size) != kSuccess ||
        !value || size < sizeof *chip) {
        return false;
    }
    memcpy(chip, value, sizeof *chip);
    return *chip != 0;
}

OSData *answer(enum pong_fp_answer kind)
{
    if (OSData *ready = gAnswer[kind]) {
        return ready;
    }
    if (kind == PONG_FP_PRODUCT_ID) {
        OSData *made = OSData::withBytes(pong_fp_product_id, sizeof pong_fp_product_id);
        if (made && !OSCompareAndSwapPtr(nullptr, made, (void *volatile *)&gAnswer[kind])) {
            made->release();
        }
        return gAnswer[kind];
    }
    uint64_t chip = 0;
    if (!chipId(&chip)) {
        return nullptr;
    }
    uint8_t digest[SHA256_DIGEST_LENGTH];
    SHA256_CTX context;
    SHA256_Init(&context);
    SHA256_Update(&context, pong_fp_device_id_label, sizeof(pong_fp_device_id_label) - 1);
    SHA256_Update(&context, &chip, sizeof chip);
    SHA256_Final(digest, &context);
    uint8_t value[PONG_FP_DEVICE_ID_BYTES];
    pong_fp_device_id_from_digest(digest, value);
    memset(digest, 0, sizeof digest);
    OSData *made = OSData::withBytes(value, sizeof value);
    memset(value, 0, sizeof value);
    if (!made) {
        return nullptr;
    }
    if (!OSCompareAndSwapPtr(nullptr, made, (void *volatile *)&gAnswer[kind])) {
        made->release();
    }
    return gAnswer[kind];
}

} // namespace

extern "C" OSObject *unixnu_dt_property_fallback(const IORegistryEntry *entry, const char *key,
                                                 const void *caller)
{
    if (!entry || !caller || !pong_fp_key_wanted(key) || !enabled() || !preemption_enabled()) {
        return nullptr;
    }
    OSKextLoadedKextSummary summary;
    if (OSKextGetLoadedKextSummaryForAddress(caller, &summary) != KERN_SUCCESS) {
        return nullptr;
    }
    const enum pong_fp_answer kind = pong_fp_answer_for(key, summary.name, sizeof summary.name);
    return kind == PONG_FP_NONE ? nullptr : answer(kind);
}

// UniXNU-sheng 4cc1f37b SoftwareAesProbe.cpp calls this hook to publish derived
// root serial-number / mlb-serial-number. Pong leaves auto_serial values intact.
extern "C" void sheng_fp_publish_platform_properties(void) {}
