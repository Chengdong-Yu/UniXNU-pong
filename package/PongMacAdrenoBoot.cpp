// SPDX-License-Identifier: MIT
#include <IOKit/IOLib.h>
#include <arm/pmap_public.h>
#include <pexpert/pexpert.h>

extern "C" unsigned long gPhysBase, gPhysSize;
extern "C" void pong_adreno_start_optional(void);
extern "C" uint64_t arm_vm_excluded_bytes(pmap_paddr_t, pmap_paddr_t);
extern "C" bool arm_vm_outside_range(unsigned int, pmap_paddr_t *, pmap_paddr_t *);

extern "C" {
unsigned int pong_adreno_zap_reserved;
}

extern "C" void pong_macos_adreno_start(void)
{
    unsigned enabled = 0;
    if (!PE_parse_boot_argn("pong_adreno_start", &enabled, sizeof(enabled)) || enabled != 1) return;

    // Pong firmware's PIL Reserved descriptor and the live board DTS both
    // reserve this PAS13 range. Check that the kernel has also left it out.
    constexpr pmap_paddr_t zap = 0x8b91a000, end = 0x8b91c000;
    const pmap_paddr_t limit = gPhysBase + gPhysSize;
    bool reserved = end <= gPhysBase || zap >= limit || arm_vm_excluded_bytes(zap, end) == end - zap;
    pmap_paddr_t base, top;
    for (unsigned i = 0; reserved && arm_vm_outside_range(i, &base, &top); ++i) {
        if (base < end && zap < top) reserved = false;
    }
    if (!reserved) {
        IOLog("Pong A730: SKIP, PAS13 range is not excluded from kernel memory\n");
        return;
    }
    pong_adreno_zap_reserved = 1;
    pong_adreno_start_optional();
}
