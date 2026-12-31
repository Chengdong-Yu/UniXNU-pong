// SPDX-License-Identifier: BSD-2-Clause-Patent
// The FastRPC payload marshalling, written from the behaviour the Linux driver and the DSP shell agree on (the
// NPU lane's S3; the GPL reference was studied for behaviour and format only, nothing here is its text):
//
//   >>> start of metadata (what the DSP parses before the args' bytes) <<<
//   n x remote arg   { u64 pv; u64 len; }      the DSP-side address and length of each scalar
//   n x invoke buf   { u32 num; u32 pgidx; }   num = 1 when the scalar has pages, pgidx = the scalar's index
//   n x phy page     { u64 addr; u64 size; }   first page (DSP address) and the page-rounded span
//   u64 x 16         the fd list (zero: the DSP never hands buffers back through it here)
//   u32 x 64         the crc list (zero)
//   u32              the poll word (zero: poll mode is not enabled)
//   >>> the inline args follow, each aligned to 128 bytes <<<
//
// For an INLINE scalar the bytes travel in the payload: pv points into it (payload_dsp + offset) and the page
// entry describes that span. For a MAPPED scalar (a pool buffer: the shell ELF at INIT_CREATE, rpcmem buffers)
// the bytes stay in place: pv and the page entry carry the buffer's DSP address (bank << 32 | physical), the way
// the sensors' arena is presented. Outputs the same way; inline outputs are copied back after the invoke.
// Inline args get separate slots even if the caller aliases their sources.
// Dma-handle scalars (args beyond the buffer counts, sc's handle nibbles) are not supported: -5.
#ifndef PIANO_FASTRPC_WIRE_H
#define PIANO_FASTRPC_WIRE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

void pf_put32(uint8_t *p, uint32_t v);
void pf_put64(uint8_t *p, uint64_t v);
uint32_t pf_get32(const uint8_t *p);
uint64_t pf_get64(const uint8_t *p);

typedef struct {
    uint64_t dsp_addr;   /* mapped: the buffer's DSP address (bank << 32 | physical); inline: 0 */
    const void *bytes;   /* inline: the input bytes (a host address); 0 for an inline output */
    uint64_t length;
    uint8_t mapped;      /* 1: a mapped pool buffer */
    uint8_t output;      /* 1: the DSP writes this scalar */
} PfWireArg;

/* Builds the payload into payload (a pool window, capacity bytes, payload_dsp its DSP address) for the sc's
 * buffer scalars. Returns the bytes used (the invoke message's size, before the page rounding), or:
 *   -1 bad arguments (null, counts disagree with sc, length 0 with bytes for an inline input)
 *   -2 the payload does not fit the capacity
 *   -4 a mapped scalar's length does not fit its span or the DSP address is 0
 *   -5 a handle scalar requested (sc's in/out-handle nibbles nonzero): not supported */
int64_t pf_wire_build(uint8_t *payload, uint64_t capacity, uint64_t payload_dsp, const PfWireArg *args, uint32_t n,
                      uint32_t sc);

/* Same wire layout, but set each nonempty inline arg's bytes to its slot in the owned payload. The caller
 * fills all inputs before publishing and reads outputs from these saved slots only after completion. Both
 * builders zero the metadata, gaps and outputs. The sender must zero the page tail after the used bytes. */
int64_t pf_wire_layout(uint8_t *payload, uint64_t capacity, uint64_t payload_dsp, PfWireArg *args, uint32_t n,
                       uint32_t sc);

/* Copies the inline output scalars' bytes back from the payload. 0 ok, -1 bad arguments. */
int pf_wire_read_outputs(uint8_t *payload, const PfWireArg *args, uint32_t n);

/* The user client's invoke structure: the 16-byte header, n args of 24 bytes, and an optional wait or indirect
 * ownership trailer right after the args. Bit (handle - 1) names a registration used by this invoke. */
#define PF_INVOKE_HEADER_BYTES 16u
#define PF_INVOKE_ARG_BYTES 24u
#define PF_INVOKE_MAX_ARGS 32u
#define PF_INVOKE_INDIRECT 0x494e4452u
typedef struct PfDspInvokeIndirect {
    uint32_t timeout_ms, flags;  /* PF_INVOKE_INDIRECT */
    uint64_t handles;
} PfDspInvokeIndirect;
/* Read the 8-byte wait option or its 16-byte PF_INVOKE_INDIRECT extension with a handle mask.
 * Both follow the n args. Neither length matches the first port's fixed array of 32 args.
 * A prefix match would treat unused slots as flags and timeout (pad2 12-19, dspqueue wait_signal).
 * Returns 1 with *timeout_ms read (0 means no limit), 0 for no option or an unknown extension,
 * -1 for too many args, a short input or reserved flags in the legacy 8-byte option. */
int pf_invoke_option(uint64_t structure_bytes, uint32_t n, const uint8_t *structure, uint32_t *timeout_ms, uint64_t *indirect);

/* The 40-byte invoke message and the 16-byte response (little-endian fields). */
void pf_msg_pack(uint8_t out[40], uint32_t client_id, uint32_t tid, uint64_t ctx, uint32_t handle, uint32_t sc,
                 uint64_t addr, uint64_t size);
void pf_rsp_parse(const uint8_t in[16], uint64_t *ctx, int32_t *retval);

/* The init handle's request builders: each fills the inline arg bytes and the arg array (the out rsp bytes are
 * filled by the DSP through the invoke's copy-back), and returns the sc. */
uint32_t pf_attach_build(uint8_t req[4], PfWireArg args[1], uint32_t client_id);                 /* RMID 0 */
uint32_t pf_release_build(uint8_t req[4], PfWireArg args[1], uint32_t client_id);                /* RMID 1 */
uint32_t pf_mmap_build(uint8_t req[24], uint8_t pages[16], uint8_t rsp[8], PfWireArg args[3], uint32_t client_id,
                       uint32_t flags, uint64_t buf_dsp, uint64_t buf_len);                      /* RMID 4 */
uint32_t pf_munmap_build(uint8_t req[24], PfWireArg args[1], uint32_t client_id, uint64_t dsp_vaddr, uint64_t size);
                                                                                                 /* RMID 5 */
uint32_t pf_memmap_build(uint8_t req[32], uint8_t pages[16], uint8_t rsp[8], PfWireArg args[4], uint32_t client_id,
                         int32_t fd, uint32_t offset, uint32_t flags, uint64_t vaddrin, uint64_t buf_dsp, uint64_t len);
                                                                                                 /* RMID 10 */
uint32_t pf_memunmap_build(uint8_t req[24], PfWireArg args[1], uint32_t client_id, int32_t fd, uint64_t dsp_vaddr,
                           uint64_t len);                                                        /* RMID 11 */
/* The DSP capability query on the utilities handle (2): sc and the two args (the capacity word in, the attributes
 * array out). attr_buf[0] stays the caller's; the DSP fills attr_buf[1..]. */
#define PF_DSP_ATTRIBUTE_COUNT 256u
/* Attribute 0 describes host domain support. The utilities handle returns attributes 1 through 255. */
uint32_t pf_getinfo_build(uint8_t lenreq[4], PfWireArg args[2], uint32_t attrs[PF_DSP_ATTRIBUTE_COUNT]);
uint32_t pf_getinfo_value(const uint32_t attrs[PF_DSP_ATTRIBUTE_COUNT], uint32_t attribute_id);

#ifdef __cplusplus
}
#endif
#endif
