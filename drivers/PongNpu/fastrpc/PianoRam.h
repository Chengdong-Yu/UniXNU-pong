/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Minimal PianoRam shim for Pong SM8475 (phystokv linear-map check & PA top). */
#pragma once
#include <stdint.h>
#include <stdbool.h>
extern "C" {
extern unsigned long gPhysBase, gPhysSize;
boolean_t pmap_valid_page(ppnum_t);
bool arm_vm_outside_range(unsigned int, uint64_t *, uint64_t *);
}
namespace pianoram {
struct Gate { uint64_t top; };
inline Gate gate() {
    uint64_t top = uint64_t(gPhysBase) + uint64_t(gPhysSize);
    for (unsigned i = 0; i < 8; ++i) {
        uint64_t base = 0, size = 0;
        if (arm_vm_outside_range(i, &base, &size) && size && base + size > top) top = base + size;
    }
    return { top };
}
inline bool linearMapped(uint64_t pa) {
    if (pa >= gPhysBase && pa < gPhysBase + gPhysSize) return true;
    return pmap_valid_page(ppnum_t(pa >> 14));
}
}
