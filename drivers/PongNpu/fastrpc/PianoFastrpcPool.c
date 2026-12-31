/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* PianoFastrpcPool.c: the pool's pure functions; see PianoFastrpcPool.h. */
#include "PianoFastrpcPool.h"
#include <string.h>

static int iova_taken(const PfIova *space, uint32_t block) {return (space->taken[block / 64] >> (block % 64)) & 1;}

static void iova_mark(PfIova *space, uint32_t first, uint32_t blocks, int taken) {
    for (uint32_t b = first; b < first + blocks; ++b) {
        const uint64_t bit = 1ull << (b % 64);
        if (taken) space->taken[b / 64] |= bit;
        else space->taken[b / 64] &= ~bit;
    }
}

void pf_iova_init(PfIova *space) {memset(space, 0, sizeof *space);}

static uint64_t iova_take(PfIova *space, uint32_t blocks, uint32_t align) {
    if (blocks > PF_IOVA_BLOCKS) return 0;
    /* Absolute alignment of the result to align blocks (Linux's "aligned to its size"): the window base is 512 MiB
     * aligned, so a 1 GiB-aligned run starts at block 256, 768, ... and not at block 0. */
    const uint64_t span = (uint64_t)align * PF_IOVA_BLOCK;
    const uint64_t rem = PF_IOVA_BASE % span;
    const uint32_t start = (uint32_t)((rem ? span - rem : 0) / PF_IOVA_BLOCK);
    if (start + blocks > PF_IOVA_BLOCKS) return 0;
    for (uint32_t slot = (PF_IOVA_BLOCKS - blocks - start) / align + 1; slot-- > 0;) {
        const uint32_t first = start + slot * align;
        uint32_t free = 0;
        while (free < blocks && !iova_taken(space, first + free)) ++free;
        if (free < blocks) continue;
        iova_mark(space, first, blocks, 1);
        space->used += blocks;
        return PF_IOVA_BASE + first * PF_IOVA_BLOCK;
    }
    return 0;
}

uint64_t pf_iova_alloc(PfIova *space, uint64_t bytes) {
    if (!bytes || bytes > PF_IOVA_BYTES) return 0;
    const uint32_t blocks = pf_iova_blocks(bytes);
    uint32_t align = 1;
    while (align < blocks) align *= 2;
    const uint64_t base = iova_take(space, blocks, align);
    return base ? base : iova_take(space, blocks, 1);
}

void pf_iova_free(PfIova *space, uint64_t base, uint64_t bytes) {
    const uint32_t blocks = pf_iova_blocks(bytes);
    iova_mark(space, (uint32_t)((base - PF_IOVA_BASE) / PF_IOVA_BLOCK), blocks, 0);
    space->used -= blocks;
}

uint64_t pf_dma_allocation_bytes(uint64_t bytes) {
    return (bytes + PF_POOL_ALIGN - 1) & ~(PF_POOL_ALIGN - 1);
}

uint64_t pf_dma_buffer_bytes(uint64_t payload, int imported) {
    if (!payload || payload > PF_IOVA_BYTES) return 0;
    return payload + (pf_iova_blocks(payload) + !!imported) * PF_POOL_ALIGN;
}

void pf_dma_budget_init(PfDmaBudget *budget, uint64_t managed_bytes) {
    /* Across all banks leave at least 4 GiB and at least a quarter of managed RAM to the OS and other
     * clients. That still allows three full 3.5 GiB windows at 16 GiB and five at 24 GiB. Divide before
     * multiplying and saturate the subtraction on small machines. */
    const uint64_t reserve = 4ull << 30;
    const uint64_t available = managed_bytes > reserve ? managed_bytes - reserve : 0;
    const uint64_t cap = managed_bytes / 4 * 3;
    *budget = (PfDmaBudget){(available < cap ? available : cap) & ~(PF_POOL_ALIGN - 1), 0, 0};
}

int pf_dma_budget_charge(PfDmaBudget *budget, uint64_t bytes) {
    if (bytes > budget->limit - budget->used) return 0;
    budget->used += bytes;
    if (budget->used > budget->high_water) budget->high_water = budget->used;
    return 1;
}

void pf_dma_budget_return(PfDmaBudget *budget, uint64_t bytes) {
    budget->used -= bytes;
}

/* The DMA side is accessed through byte buffers and wire records. Keep the
 * aligned word accesses volatile and valid for either representation. */
typedef uint64_t PfDmaWord __attribute__((__may_alias__));
typedef uint32_t PfDmaScalar __attribute__((__may_alias__));

void pf_dma_write(void *dma, const void *src, size_t bytes) {
    volatile uint8_t *out = (volatile uint8_t *)dma;
    const uint8_t *in = (const uint8_t *)src;
    while (bytes && ((uintptr_t)out & 7)) {
        *out++ = *in++;
        --bytes;
    }
    if (!bytes) return;
    volatile PfDmaWord *words = (volatile PfDmaWord *)out;
    while (bytes >= 2 * sizeof *words) {
        uint64_t pair[2];
        __builtin_memcpy(pair, in, sizeof pair);
        words[0] = pair[0];
        words[1] = pair[1];
        words += 2;
        in += sizeof pair;
        bytes -= sizeof pair;
    }
    if (bytes >= sizeof *words) {
        uint64_t word;
        __builtin_memcpy(&word, in, sizeof word);
        *words++ = word;
        in += sizeof word;
        bytes -= sizeof word;
    }
    out = (volatile uint8_t *)words;
    /* A common inline argument is just one 32-bit integer. */
    if (bytes >= sizeof(PfDmaScalar)) {
        uint32_t scalar;
        __builtin_memcpy(&scalar, in, sizeof scalar);
        *(volatile PfDmaScalar *)out = scalar;
        out += sizeof scalar;
        in += sizeof scalar;
        bytes -= sizeof scalar;
    }
    while (bytes--) *out++ = *in++;
}

void pf_dma_read(void *dst, const void *dma, size_t bytes) {
    uint8_t *out = (uint8_t *)dst;
    const volatile uint8_t *in = (const volatile uint8_t *)dma;
    while (bytes && ((uintptr_t)in & 7)) {
        *out++ = *in++;
        --bytes;
    }
    if (!bytes) return;
    const volatile PfDmaWord *words = (const volatile PfDmaWord *)in;
    while (bytes >= 2 * sizeof *words) {
        uint64_t pair[2];
        pair[0] = words[0];
        pair[1] = words[1];
        __builtin_memcpy(out, pair, sizeof pair);
        words += 2;
        out += sizeof pair;
        bytes -= sizeof pair;
    }
    if (bytes >= sizeof *words) {
        const uint64_t word = *words++;
        __builtin_memcpy(out, &word, sizeof word);
        out += sizeof word;
        bytes -= sizeof word;
    }
    in = (const volatile uint8_t *)words;
    if (bytes >= sizeof(PfDmaScalar)) {
        const uint32_t scalar = *(const volatile PfDmaScalar *)in;
        __builtin_memcpy(out, &scalar, sizeof scalar);
        out += sizeof scalar;
        in += sizeof scalar;
        bytes -= sizeof scalar;
    }
    while (bytes--) *out++ = *in++;
}

void pf_dma_zero(void *dma, size_t bytes) {
    volatile uint8_t *out = (volatile uint8_t *)dma;
    while (bytes && ((uintptr_t)out & 7)) {*out++ = 0; --bytes;}
    if (!bytes) return;
    volatile PfDmaWord *words = (volatile PfDmaWord *)out;
    while (bytes >= 2 * sizeof *words) {
        words[0] = 0;
        words[1] = 0;
        words += 2;
        bytes -= 2 * sizeof *words;
    }
    if (bytes >= sizeof *words) {*words++ = 0; bytes -= sizeof *words;}
    out = (volatile uint8_t *)words;
    if (bytes >= sizeof(PfDmaScalar)) {
        *(volatile PfDmaScalar *)out = 0;
        out += sizeof(PfDmaScalar);
        bytes -= sizeof(PfDmaScalar);
    }
    while (bytes--) *out++ = 0;
}

void pf_pool_init(PfPool *p, uint64_t base, uint64_t first, uint64_t bytes) {
    for (uint32_t i = 0; i < sizeof *p; ++i) ((uint8_t *)p)[i] = 0;
    p->base = base;
    p->first = first;
    p->bytes = bytes;
    if (!bytes) return;
    p->free[0].off = first;
    p->free[0].len = bytes;
    p->blocks = 1;
}

int64_t pf_pool_alloc(PfPool *p, uint64_t bytes, uint64_t *bytes_out) {
    if (!p || !bytes) return -2;
    const uint64_t want = (bytes + PF_POOL_ALIGN - 1) & ~(PF_POOL_ALIGN - 1);
    if (want < bytes || want > p->bytes) return -3;
    for (uint32_t i = 0; i < p->blocks; ++i) {
        if (p->free[i].len < want) continue;
        const uint64_t off = p->free[i].off;
        p->free[i].off += want;
        p->free[i].len -= want;
        if (!p->free[i].len) {
            for (uint32_t k = i; k + 1 < p->blocks; ++k) p->free[k] = p->free[k + 1];
            p->blocks--;
        }
        p->allocs++;
        p->used_bytes += want;
        if (p->used_bytes > p->high_water) p->high_water = p->used_bytes;
        if (bytes_out) *bytes_out = want;
        return (int64_t)off;
    }
    p->failed++;
    return -1;
}

int pf_pool_free(PfPool *p, uint64_t off, uint64_t bytes) {
    if (!p || !bytes) return -1;
    const uint64_t len = (bytes + PF_POOL_ALIGN - 1) & ~(PF_POOL_ALIGN - 1);
    if (len < bytes || off < p->first || off + len > p->first + p->bytes || off + len < off) return -1;
    if (off & (PF_POOL_ALIGN - 1)) return -1;             /* allocations live at page-aligned offsets */
    /* A freed interval cannot overlap any available bytes. */
    for (uint32_t i = 0; i < p->blocks; ++i) {
        if (off < p->free[i].off + p->free[i].len && p->free[i].off < off + len) return -1;
    }
    /* find the insertion point (the list stays sorted by offset) */
    uint32_t at = p->blocks;
    for (uint32_t i = 0; i < p->blocks; ++i) {
        if (p->free[i].off > off) {at = i; break;}
    }
    if (p->blocks >= PF_POOL_MAX_BLOCKS) return -1;
    for (uint32_t k = p->blocks; k > at; --k) p->free[k] = p->free[k - 1];
    p->free[at].off = off;
    p->free[at].len = len;
    p->blocks++;
    /* coalesce right, then left */
    if (at + 1 < p->blocks && p->free[at].off + p->free[at].len == p->free[at + 1].off) {
        p->free[at].len += p->free[at + 1].len;
        for (uint32_t k = at + 1; k + 1 < p->blocks; ++k) p->free[k] = p->free[k + 1];
        p->blocks--;
    }
    if (at && p->free[at - 1].off + p->free[at - 1].len == p->free[at].off) {
        p->free[at - 1].len += p->free[at].len;
        for (uint32_t k = at; k + 1 < p->blocks; ++k) p->free[k] = p->free[k + 1];
        p->blocks--;
    }
    p->frees++;
    p->used_bytes -= len;
    return 0;
}

int pf_pool_holds(const PfPool *p, uint64_t off, uint64_t bytes) {
    if (!p || !bytes) return 0;
    if (off < p->first || off + bytes > p->first + p->bytes || off + bytes < off) return 0;
    /* Any overlap with a free block means the interval is not wholly allocated. */
    for (uint32_t i = 0; i < p->blocks; ++i) {
        if (off < p->free[i].off + p->free[i].len && p->free[i].off < off + bytes) return 0;
    }
    return 1;
}

void pf_arena_init(PfArena *a, uint64_t base, uint64_t bytes, uint64_t file_bytes) {
    pf_pool_init(&a->payloads, base, 0, bytes - file_bytes);
    pf_pool_init(&a->files, base, bytes - file_bytes, file_bytes);
}
