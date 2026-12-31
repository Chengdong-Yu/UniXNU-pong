// SPDX-License-Identifier: BSD-2-Clause-Patent
// The DSP's memory as pure functions, so the host tests drive the lifetime decisions the kernel shell executes:
//   - the address space: which 2 MiB blocks of a compute bank's 3.5 GiB a buffer owns;
//   - the budget: how much wired memory the DSP's buffers may hold;
//   - the pool: a first-fit sub-allocator over one zone of an arena. Every allocation is page-aligned and kept
//     whole; frees coalesce with their neighbours;
//   - the arena, one per DSP process: the payload zone (the shell ELF, the process's init memory, the listener's buffers,
//     invoke payloads) and the file zone.
// User buffers and the reverse heap are buffers of their own, never pool spans.
#ifndef PIANO_FASTRPC_POOL_H
#define PIANO_FASTRPC_POOL_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define PF_POOL_MAX_BLOCKS 64u
#define PF_POOL_ALIGN 0x1000ull

/* A compute bank's address space: [0x20000000, 0x100000000), 3.5 GiB in 2 MiB blocks, one space per context bank.
 * Every DSP buffer gets an address inside its bank's space. The other kexts' mappings on the apps SMMU are not-global
 * (PianoSmmuLeaf.h: nG leaves, ASID = the bank's number; every driver of the repo builds its leaves there), so each
 * of our banks' TLB entries is tagged with its own ASID and cannot answer another bank, and our IOVAs may share a value
 * with another kext's (display, camera, Wi-Fi, video, USB) without a hit. The low 512 MiB is left to the low firmware
 * and I/O windows; the top is 4 GiB (the 32-bit DSP space of PF_DSP_ADDR_BITS). */
/* SM8475 (Cape / Pong) compute_cb1..cb8 DT pool: qcom,iommu-dma-addr-pool = <0x80000000 0x78000000>. */
#define PF_IOVA_BASE 0x80000000ull
#define PF_IOVA_BLOCK 0x200000ull
#define PF_IOVA_BLOCKS 960u
#define PF_IOVA_BYTES (PF_IOVA_BLOCKS * PF_IOVA_BLOCK)
#define PF_IOVA_END (PF_IOVA_BASE + PF_IOVA_BYTES)
typedef struct {
    uint64_t taken[PF_IOVA_BLOCKS / 64];
    uint32_t used;                         /* blocks owned by buffers */
} PfIova;
static inline uint32_t pf_iova_blocks(uint64_t bytes) {return (uint32_t)((bytes + PF_IOVA_BLOCK - 1) / PF_IOVA_BLOCK);}
void pf_iova_init(PfIova *space);
/* The address of a run of whole blocks, from the top down and aligned to its size as Linux's allocator does. Any run when no
 * aligned one is left: the table works in blocks, and the DSP maps page-aligned spans of the arena too. 0: no run is free. */
uint64_t pf_iova_alloc(PfIova *space, uint64_t bytes);
/* Only after the SMMU acknowledged that no translation of the run is left. */
void pf_iova_free(PfIova *space, uint64_t base, uint64_t bytes);

/* A request in whole pages, 0 when it is empty or wraps. */
uint64_t pf_dma_allocation_bytes(uint64_t bytes);
/* Whole-page payload plus one leaf per occupied block and the wired descriptor stub for imports.
 * Zero for an empty payload or one that cannot fit in a bank. */
uint64_t pf_dma_buffer_bytes(uint64_t payload, int imported);
typedef struct {
    uint64_t limit, used, high_water;
} PfDmaBudget;
/* One budget for all wired DSP memory, including bank roots, buffers with their leaf tables and orphaned CPU
 * mappings. Caller holds the lock of PianoFastrpcDma.cpp. */
void pf_dma_budget_init(PfDmaBudget *budget, uint64_t managed_bytes);
int pf_dma_budget_charge(PfDmaBudget *budget, uint64_t bytes);
void pf_dma_budget_return(PfDmaBudget *budget, uint64_t bytes);

/* Align only the WC side. The other operand can be unaligned. The caller
 * issues the DMA barrier at handoff, after batching all copies/zeroes. */
void pf_dma_write(void *dma, const void *src, size_t bytes);
void pf_dma_read(void *dst, const void *dma, size_t bytes);
void pf_dma_zero(void *dma, size_t bytes);

typedef struct {
    uint64_t base;                         /* the arena's DSP-side address: offsets count from here in every zone */
    uint64_t first, bytes;                 /* the zone */
    uint32_t blocks;                       /* free-block count in the list below (sorted by offset) */
    struct {uint64_t off, len;} free[PF_POOL_MAX_BLOCKS];
    uint64_t used_bytes, high_water;
    uint32_t allocs, frees, failed;
} PfPool;

/* Resets the pool to one free block covering the whole zone. */
void pf_pool_init(PfPool *p, uint64_t base, uint64_t first, uint64_t bytes);
/* First-fit allocation of bytes (page-aligned up). Returns the offset into the arena, or -1 (no fit), -2 (bytes
 * 0), -3 (bytes over the zone). bytes_out receives the rounded size when not null. */
int64_t pf_pool_alloc(PfPool *p, uint64_t bytes, uint64_t *bytes_out);
/* Frees an allocation (offset, rounded size as returned). 0 ok, -1 not found (never allocated, a wrong size, another zone). */
int pf_pool_free(PfPool *p, uint64_t off, uint64_t bytes);
/* 1 when [off, off+bytes) lies inside the currently allocated area (a sanity check for unmapping). */
int pf_pool_holds(const PfPool *p, uint64_t off, uint64_t bytes);

/* No page ever changes zones. The shell maps a library file without a cache operation, so a file on a page that held a payload
 * is read through what the DSP's cache kept of the payload, and the open fails (inferred: the shell's code, and the traces of
 * the opens that failed). A file's own lines are gone when its page is used again, because the shell flushes a file's exact
 * range when it unmaps it. Linux and Qualcomm's library take a buffer of its own for each file. Pages go from one process
 * to another only after INIT_RELEASE: the DSP has then written back and dropped every line of the bank. */
typedef struct {
    PfPool payloads, files;
} PfArena;
/* files gets the last file_bytes of the arena. */
void pf_arena_init(PfArena *a, uint64_t base, uint64_t bytes, uint64_t file_bytes);
static inline uint64_t pf_arena_used(const PfArena *a) {return a->payloads.used_bytes + a->files.used_bytes;}

#ifdef __cplusplus
}
#endif
#endif
