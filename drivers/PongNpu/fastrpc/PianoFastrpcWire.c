/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* PianoFastrpcWire.c: the marshalling's pure functions; see PianoFastrpcWire.h for the layout. */
#include "PianoFastrpcWire.h"
#include "PianoFastrpcPlan.h"
#include "PianoFastrpcPool.h"
#include <string.h>

/* Little-endian fields in both the aligned payload and arbitrary byte buffers. */
void pf_put32(uint8_t *p, uint32_t v) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    __builtin_memcpy(p, &v, sizeof v);
}
void pf_put64(uint8_t *p, uint64_t v) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap64(v);
#endif
    __builtin_memcpy(p, &v, sizeof v);
}
uint32_t pf_get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
uint64_t pf_get64(const uint8_t *p) {return (uint64_t)pf_get32(p) | (uint64_t)pf_get32(p + 4) << 32;}

/* The metadata's size for n scalars, before the 128-byte alignment of the first inline arg. */
static uint64_t meta_bytes(uint32_t n) {
    return (uint64_t)n * (16 + 8 + 16) + 8ull * PF_FDLIST_MAX + 4ull * PF_CRCLIST_MAX + 4;
}

static int64_t build(uint8_t *payload, uint64_t capacity, uint64_t payload_dsp, const PfWireArg *args, uint32_t n,
                     uint32_t sc, PfWireArg *slots) {
    if (!payload || !args || n > 32) return -1;
    if (pf_sc_inhandles(sc) || pf_sc_outhandles(sc)) return -5;
    if ((uint32_t)pf_sc_inbufs(sc) + (uint32_t)pf_sc_outbufs(sc) != n) return -1;
    const uint64_t meta = (meta_bytes(n) + PF_ALIGN - 1) & ~(uint64_t)(PF_ALIGN - 1);
    if (meta > capacity) return -2;
    pf_dma_zero(payload, (size_t)meta);
    uint8_t *const rpra = payload;
    uint8_t *const list = payload + (size_t)n * 16;
    uint8_t *const pages = list + (size_t)n * 8;
    uint64_t at = meta;                          /* the body's write cursor (a host offset) */
    /* Inline scalars in order, each 128-aligned: consecutive placement makes overlaps impossible, mapped args
     * alias freely (the DSP reads both). */
    for (uint32_t i = 0; i < n; ++i) {
        const PfWireArg *a = &args[i];
        if (a->mapped) {
            if (!a->dsp_addr || !pf_compute_cb_reg((uint32_t)(a->dsp_addr >> PF_DSP_ADDR_BITS))) return -4;
            pf_put64(rpra + (size_t)i * 16, a->dsp_addr);
            pf_put64(rpra + (size_t)i * 16 + 8, a->length);
            pf_put32(list + (size_t)i * 8, a->length ? 1 : 0);
            pf_put32(list + (size_t)i * 8 + 4, i);
            pf_put64(pages + (size_t)i * 16, pf_page_floor(a->dsp_addr));
            pf_put64(pages + (size_t)i * 16 + 8, pf_page_span(a->dsp_addr, a->length));
            continue;
        }
        if (a->length) {
            if (!slots && !a->output && !a->bytes) return -1;
            const uint64_t start = (at + PF_ALIGN - 1) & ~(uint64_t)(PF_ALIGN - 1);
            if (start > capacity || a->length > capacity - start) return -2;
            /* Zero every exposed byte once, except the inputs filled by the caller or here. */
            if (start != at) pf_dma_zero(payload + (size_t)at, (size_t)(start - at));
            if (slots) slots[i].bytes = payload + (size_t)start;
            if (a->output) pf_dma_zero(payload + (size_t)start, (size_t)a->length);   /* the DSP's space */
            else if (!slots) pf_dma_write(payload + (size_t)start, a->bytes, (size_t)a->length);
            const uint64_t dsp = payload_dsp + start;
            pf_put64(rpra + (size_t)i * 16, dsp);
            pf_put64(rpra + (size_t)i * 16 + 8, a->length);
            pf_put32(list + (size_t)i * 8, 1);
            pf_put32(list + (size_t)i * 8 + 4, i);
            pf_put64(pages + (size_t)i * 16, pf_page_floor(dsp));
            pf_put64(pages + (size_t)i * 16 + 8, pf_page_span(dsp, a->length));
            at = start + a->length;
        } else {                              /* an empty scalar: num 0, pv 0 */
            pf_put32(list + (size_t)i * 8, 0);
            pf_put32(list + (size_t)i * 8 + 4, i);
        }
    }
    return (int64_t)at;
}

int64_t pf_wire_build(uint8_t *payload, uint64_t capacity, uint64_t payload_dsp, const PfWireArg *args, uint32_t n,
                      uint32_t sc) {
    return build(payload, capacity, payload_dsp, args, n, sc, NULL);
}

int64_t pf_wire_layout(uint8_t *payload, uint64_t capacity, uint64_t payload_dsp, PfWireArg *args, uint32_t n,
                       uint32_t sc) {
    return build(payload, capacity, payload_dsp, args, n, sc, args);
}

int pf_wire_read_outputs(uint8_t *payload, const PfWireArg *args, uint32_t n) {
    if (!payload || !args) return -1;
    /* The inline outputs sit after the metadata at their built positions: re-walk the build's placement. */
    uint64_t at = (meta_bytes(n) + PF_ALIGN - 1) & ~(uint64_t)(PF_ALIGN - 1);
    for (uint32_t i = 0; i < n; ++i) {
        const PfWireArg *a = &args[i];
        if (a->mapped || !a->length) continue;
        const uint64_t start = (at + PF_ALIGN - 1) & ~(uint64_t)(PF_ALIGN - 1);
        if (a->output && a->bytes) pf_dma_read((void *)a->bytes, payload + (size_t)start, (size_t)a->length);
        at = start + a->length;
    }
    return 0;
}

int pf_invoke_option(uint64_t structure_bytes, uint32_t n, const uint8_t *structure, uint32_t *timeout_ms, uint64_t *indirect) {
    if (n > PF_INVOKE_MAX_ARGS) return -1;
    const uint64_t need = PF_INVOKE_HEADER_BYTES + (uint64_t)n * PF_INVOKE_ARG_BYTES;
    if (structure_bytes < need) return -1;
    if (indirect) *indirect = 0;
    if (structure_bytes != need + 8 && structure_bytes != need + 16) return 0;
    const uint8_t *const trailer = structure + need;
    if (structure_bytes == need + 16) {
        if (pf_get32(trailer + 4) != PF_INVOKE_INDIRECT) return 0;
        if (indirect) *indirect = pf_get64(trailer + 8);
    } else if (pf_get32(trailer + 4)) return -1;
    if (timeout_ms) *timeout_ms = pf_get32(trailer);
    return 1;
}

void pf_msg_pack(uint8_t out[40], uint32_t client_id, uint32_t tid, uint64_t ctx, uint32_t handle, uint32_t sc,
                 uint64_t addr, uint64_t size) {
    pf_put32(out, client_id);
    pf_put32(out + 4, tid);
    pf_put64(out + 8, ctx);
    pf_put32(out + 16, handle);
    pf_put32(out + 20, sc);
    pf_put64(out + 24, addr);
    pf_put64(out + 32, size);
}

void pf_rsp_parse(const uint8_t in[16], uint64_t *ctx, int32_t *retval) {
    if (ctx) *ctx = pf_get64(in);
    if (retval) *retval = (int32_t)pf_get32(in + 8);
}

uint32_t pf_attach_build(uint8_t req[4], PfWireArg args[1], uint32_t client_id) {
    pf_put32(req, client_id);
    args[0] = (PfWireArg){0, req, 4, 0, 0};
    return pf_sc(PF_RMID_INIT_ATTACH, 1, 0);
}

uint32_t pf_release_build(uint8_t req[4], PfWireArg args[1], uint32_t client_id) {
    pf_put32(req, client_id);
    args[0] = (PfWireArg){0, req, 4, 0, 0};
    return pf_sc(PF_RMID_INIT_RELEASE, 1, 0);
}

uint32_t pf_mmap_build(uint8_t req[24], uint8_t pages[16], uint8_t rsp[8], PfWireArg args[3], uint32_t client_id,
                       uint32_t flags, uint64_t buf_dsp, uint64_t buf_len) {
    pf_put32(req, client_id);                       /* s32 client_id */
    pf_put32(req + 4, flags);                       /* u32 flags */
    pf_put64(req + 8, 0);                           /* u64 vaddr (a vaddrin is refused by the caller) */
    pf_put32(req + 16, 16);                         /* s32 num = sizeof(phy page) */
    pf_put32(req + 20, 0);                          /* Arm64 ABI padding */
    pf_put64(pages, pf_page_floor(buf_dsp));
    pf_put64(pages + 8, pf_page_span(buf_dsp, buf_len));
    args[0] = (PfWireArg){0, req, 24, 0, 0};
    args[1] = (PfWireArg){0, pages, 16, 0, 0};
    args[2] = (PfWireArg){0, rsp, 8, 0, 1};         /* out: the mmap_rsp_msg { u64 vaddr } */
    return pf_sc(PF_RMID_INIT_MMAP, 2, 1);
}

uint32_t pf_munmap_build(uint8_t req[24], PfWireArg args[1], uint32_t client_id, uint64_t dsp_vaddr, uint64_t size) {
    pf_put32(req, client_id);                       /* s32 client_id */
    pf_put32(req + 4, 0);                           /* Arm64 ABI padding */
    pf_put64(req + 8, dsp_vaddr);                   /* u64 vaddr */
    pf_put64(req + 16, size);                       /* u64 size */
    args[0] = (PfWireArg){0, req, 24, 0, 0};
    return pf_sc(PF_RMID_INIT_MUNMAP, 1, 0);
}

uint32_t pf_memmap_build(uint8_t req[32], uint8_t pages[16], uint8_t rsp[8], PfWireArg args[4], uint32_t client_id,
                         int32_t fd, uint32_t offset, uint32_t flags, uint64_t vaddrin, uint64_t buf_dsp, uint64_t len) {
    pf_put32(req, client_id);
    pf_put32(req + 4, (uint32_t)fd);
    pf_put32(req + 8, offset);
    pf_put32(req + 12, flags);
    pf_put64(req + 16, vaddrin);
    pf_put32(req + 24, 16);                         /* s32 num */
    pf_put32(req + 28, 0);                          /* s32 data_len */
    pf_put64(pages, pf_page_floor(buf_dsp));
    pf_put64(pages + 8, pf_page_span(buf_dsp, len));
    args[0] = (PfWireArg){0, req, 32, 0, 0};
    args[1] = (PfWireArg){0, pages, 16, 0, 0};
    args[2] = (PfWireArg){0, pages, 0, 0, 0};       /* the empty pages arg (length 0) */
    args[3] = (PfWireArg){0, rsp, 8, 0, 1};         /* out: the mmap_rsp_msg */
    return pf_sc(PF_RMID_INIT_MEM_MAP, 3, 1);
}

uint32_t pf_memunmap_build(uint8_t req[24], PfWireArg args[1], uint32_t client_id, int32_t fd, uint64_t dsp_vaddr,
                           uint64_t len) {
    pf_put32(req, client_id);
    pf_put32(req + 4, (uint32_t)fd);
    pf_put64(req + 8, dsp_vaddr);
    pf_put64(req + 16, len);
    args[0] = (PfWireArg){0, req, 24, 0, 0};
    return pf_sc(PF_RMID_INIT_MEM_UNMAP, 1, 0);
}

uint32_t pf_getinfo_build(uint8_t lenreq[4], PfWireArg args[2], uint32_t attrs[PF_DSP_ATTRIBUTE_COUNT]) {
    const uint32_t count = PF_DSP_ATTRIBUTE_COUNT - 1;
    pf_put32(lenreq, count);
    args[0] = (PfWireArg){0, lenreq, 4, 0, 0};
    args[1] = (PfWireArg){0, attrs + 1, count * sizeof(*attrs), 0, 1};
    return pf_sc(0, 1, 1);                          /* the utilities handle's method 0 */
}

uint32_t pf_getinfo_value(const uint32_t attrs[PF_DSP_ATTRIBUTE_COUNT], uint32_t attribute_id) {
    return pf_get32((const uint8_t *)&attrs[attribute_id]);
}
