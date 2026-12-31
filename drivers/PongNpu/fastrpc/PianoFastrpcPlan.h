// SPDX-License-Identifier: BSD-2-Clause-Patent
// The FastRPC forward driver's plan as data and pure functions, so the host tests drive every decision the kernel
// shell executes (the NPU lane's stage S3, RESEARCH.md row S3): the boot-argument gate (nothing runs without
// piano-cdsp=1 AND piano-fastrpc=1), the stage table, the compute context bank's streams and the DSP-side address
// arithmetic, the FastRPC wire constants (the scalar word, the remote method ids, the message layout), and the
// INIT_CREATE of an unsigned PD. The marshalling itself lives in PianoFastrpcWire, the DMA pool allocator in
// PianoFastrpcPool, the reverse file service in PianoFastrpcFiles.
//
// Hardware and firmware facts as data:
//   - the GLINK channel "fastrpcglink-apps-dsp" on PianoCdsp's edge "cdsp" (the S2 bring-up owns the edge; PianoCdsp
//     offers the channel to this kext through PianoCdspGlink.h);
//   - the unsigned PD's shell fastrpc_shell_unsigned_3 and its libc++ pair, read in place from the device's dsp_a
//     partition (cdsp/ in its ext4, EROFS or FAT root through DspVolume; sha256 recorded in the host's
//     inputs/firmware/npu/source.json, never a repo blob). Ubuntu reads the same files from the same partition
//     (firmware/npu/source.json of xiaomipad-8pro-mainline). When neither partition slot carries a file (and for
//     skeletons outside the dsp_a set), a mounted system opens it from VFS directories in order: piano-fastrpc-libdir,
//     PF_LIBDIR_STAGED (/private/var/piano/npu-dsp), and PF_LIBDIR_APPS (/usr/local/lib/piano-dsp);
//   - compute context banks (sm8750.dtsi's fastrpc subtree): the CDSP has eleven compute-cb nodes (reg 1..8, 12, 13,
//     14). We omit cb14 because its masked stream overlaps cb13. Each client gets its own
//     context bank and its own 32-bit address space, with the CB's apps-SMMU streams (expanded from the DT iommus
//     entries below). The streams translate through one stage-1 bank with a 32-bit table of ours (FastrpcSmmu.h),
//     as Linux's IOMMU domain of the same CB does. A buffer is any wired pages behind one contiguous address, and
//     the DSP address is (bank << 32) | that address, with bank = the compute-cb's reg value: Linux's sid_offset
//     arithmetic with its sid_pos=32 soc data and its 32-bit dma mask (dma_addr_bits_cdsp). The banks' pages are
//     non-cacheable. Driver allocations are write-combined and cached imports use explicit cache maintenance.
#ifndef PIANO_FASTRPC_PLAN_H
#define PIANO_FASTRPC_PLAN_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* compute-cb@1 (reg 1) of sm8750.dtsi's fastrpc subtree: the bank of bank index 0 (client id 1, and the DSP root
 * process's driver arena). Kept as named constants for the single-client bring-up facts. */
#define PF_BANK 1u
#define PF_STREAM_PRIMARY 0x19c1u
#define PF_STREAM_ALT1 0x0c21u
#define PF_STREAM_ALT2 0x0c01u
#define PF_STREAM_ALT2_MASK 0x0040u  /* covers 0x0c01 and 0x0c41 */
#define PF_DSP_ADDR_BITS 32u     /* the dma width of the CDSP's compute banks (Linux's dma_addr_bits_cdsp) */

/* ---- the CDSP's compute context banks (sm8750.dtsi remoteproc@32300000/glink-edge/fastrpc) ----
 * One per client session, in DT order: reg 1..8, 12, 13. Each entry is one iommus pair: an exact stream ID, or
 * an ID and a bit mask whose bits are ignored in the match (ARM SMMU SMR.MASK; Linux arm_smmu_of_xlate): e.g.
 * 0x0c01 with mask 0x40 also matches 0x0c41. pf_compute_cb_streams() expands the pairs to the unique stream IDs
 * the bank routes. Note 0x0c2e is in both compute-cb@13 (exact) and compute-cb@14 (0x0c0e, mask 0x20), as in the DT. */
#define PF_CB_MATCHES 5u
#define PF_CB_STREAMS 8u
typedef struct {
    uint32_t reg;                           /* compute-cb reg: the DSP address's bank (bits 63:32) */
    uint8_t matches;
    struct {uint16_t id, mask;} match[PF_CB_MATCHES];
} PfComputeCb;
const PfComputeCb *pf_compute_cb(unsigned index);   /* index < PF_CLIENTS; NULL past it */
/* Expands cb's matches into unique stream IDs (ascending within each match). Returns the count (0 when cb is NULL). */
unsigned pf_compute_cb_streams(const PfComputeCb *cb, uint16_t out[PF_CB_STREAMS]);

/* Each DSP process has an arena of its own with two zones (PfArena). The payload zone comes first: the listener's buffers, the
 * shell, its init memory (7.4 MiB together) and the inline payloads. The file zone is the rest and holds only library files
 * while the shell loads them, one or two at a time; a file that does not fit is read through the stream calls instead. */
#define PF_POOL_BYTES 0x1d00000ull
#define PF_FILE_ZONE_BYTES 0xc00000ull
#define PF_PAYLOAD_ZONE_BYTES (PF_POOL_BYTES - PF_FILE_ZONE_BYTES)
/* The driver's own messages: a page for the end of each process, and the capability query. */
#define PF_DRIVER_POOL_BYTES 0x10000ull

/* DSP processes at once: client ids 1..PF_CLIENTS, one per disjoint compute bank. */
#define PF_CLIENTS 8u
/* 1 when reg is one of the CDSP compute-cb regs (a valid DSP address bank). */
static inline int pf_compute_cb_reg(uint32_t reg)
{
    for (unsigned i = 0; i < PF_CLIENTS; ++i) if (pf_compute_cb(i)->reg == reg) return 1;
    return 0;
}

/* The dsp_a partition's files (paths inside its FAT volume; the reverse file service maps the DSP's basenames to them). */
#define PF_DSPA_SHELL "cdsp/fastrpc_shell_unsigned_3"
#define PF_DSPA_LIBCXX "cdsp/libc++.so.1"
#define PF_DSPA_LIBCXXABI "cdsp/libc++abi.so.1"

/* The GLINK channel (qcom,glink-channels of the DT's fastrpc node). */
#define PF_CHANNEL_NAME "fastrpcglink-apps-dsp"

/* ---- where the files come from on a mounted system ----
 * The dsp_a set (shell + libc++ pair) is tried first on dsp_a and dsp_b (ext4, EROFS or FAT over NativeUfs). Any file
 * not served from dsp_a/dsp_b is searched in VFS directories in order: the directory piano-fastrpc-libdir names
 * (PF_LIBDIR_DEFAULT when omitted), the system staged directory (PF_LIBDIR_STAGED), and the application DSP library
 * directory (PF_LIBDIR_APPS), skipping duplicates and stopping on the first hit or non-ENOENT error. */
#define PF_LIBDIR_DEFAULT "/usr/lib/npu-dsp"
#define PF_LIBDIR_STAGED "/private/var/pong/npu-dsp"
#define PF_LIBDIR_APPS "/usr/local/lib/pong-dsp"
#define PF_FILE_ENOENT 2   /* Darwin's ENOENT as data (PianoFastrpc.cpp binds it to <sys/errno.h> with a static_assert) */

/* 1 when a file the library directory LIBDIR could not open (it answered ERROR) is tried in the staged copy: only a
 * missing file, and only when the library directory is not the staged copy itself. */
int pf_libdir_fallback(int error, const char *libdir);
/* Fills OUT with up to 3 distinct VFS library directories to search in order for LIBDIR. Returns the count (2 or 3). */
unsigned pf_libdir_search(const char *libdir, const char *out[3]);

/* ---- the FastRPC wire constants (the ABI Linux's driver and the DSP shell agree on; data, not text) ---- */
#define PF_INIT_HANDLE 1u
#define PF_DSP_UTILITIES_HANDLE 2u
#define PF_LISTENER_HANDLE 3u       /* Qualcomm FastRPC adsp_listener.h */
#define PF_MAX_STATIC_HANDLE 20u
/* remote method ids of the init handle */
#define PF_RMID_INIT_ATTACH 0u
#define PF_RMID_INIT_RELEASE 1u
#define PF_RMID_INIT_MMAP 4u
#define PF_RMID_INIT_MUNMAP 5u
#define PF_RMID_INIT_CREATE 6u
#define PF_RMID_INIT_CREATE_ATTR 7u
#define PF_RMID_INIT_CREATE_STATIC 8u
#define PF_RMID_INIT_MEM_MAP 10u
#define PF_RMID_INIT_MEM_UNMAP 11u
/* protection domains */
#define PF_ROOT_PD 0u
#define PF_USER_PD 1u
#define PF_SENSORS_PD 2u
/* process attributes */
#define PF_MODE_UNSIGNED_MODULE (1u << 3)
#define PF_ATTR_SECUREMAP 1u
/* map flags the mmap request may carry */
#define PF_MMAP_ADD_PAGES 0x1000u    /* apps_mem rflags: the application processor gives the pages */
#define PF_MAP_FD 2u                 /* INIT_MEM_MAP: register a file descriptor */
#define PF_INIT_FILELEN_MAX (2u * 1024u * 1024u)
#define PF_INIT_NAME_MAX 128u

/* The scalar word (Linux's REMOTE_SCALARS_* / FASTRPC_BUILD_SCALARS). */
static inline uint32_t pf_sc(uint32_t method, uint32_t in, uint32_t out) {
    return ((method & 0x1f) << 24) | ((in & 0xff) << 16) | ((out & 0xff) << 8);
}
static inline uint32_t pf_sc_inbufs(uint32_t sc) {return (sc >> 16) & 0xff;}
static inline uint32_t pf_sc_outbufs(uint32_t sc) {return (sc >> 8) & 0xff;}
static inline uint32_t pf_sc_inhandles(uint32_t sc) {return (sc >> 4) & 0x0f;}
static inline uint32_t pf_sc_outhandles(uint32_t sc) {return sc & 0x0f;}
static inline uint32_t pf_sc_length(uint32_t sc) {
    return pf_sc_inbufs(sc) + pf_sc_outbufs(sc) + pf_sc_inhandles(sc) + pf_sc_outhandles(sc);
}
static inline uint32_t pf_sc_method(uint32_t sc) {return (sc >> 24) & 0x1f;}

/* The 40-byte invoke message (client_id, tid, ctx, handle, sc, addr, size). */
#define PF_MSG_BYTES 40u
#define PF_RSP_BYTES 16u           /* what a response carries at least (ctx, retval, 4 pad) */
#define PF_CTX_SENTINEL 0xABCDABCDull  /* a process ended: counted and dropped, as Linux does. It can arrive after its id has
                                        * a new owner; the listener learns the same from its own answer (PF_DSP_EXITING) */
#define PF_DSP_EXITING 0x8000040du     /* the DSP's answer to every message that a process leaves behind when it ends */
/* The context word: bits 7:0 the PD, 15:8 the context id (1..255), 63:16 the sequence. */
static inline uint64_t pf_ctx_make(uint32_t id, uint32_t seq, uint32_t pd) {
    return ((uint64_t)(seq & 0xffffffffu) << 16) | ((uint64_t)(id & 0xff) << 8) | (pd & 0xff);
}
static inline uint32_t pf_ctx_id(uint64_t ctx) {return (uint32_t)(ctx >> 8) & 0xff;}
static inline uint32_t pf_ctx_seq(uint64_t ctx) {return (uint32_t)(ctx >> 16);}
static inline uint32_t pf_ctx_pd(uint64_t ctx) {return (uint32_t)ctx & 0xff;}
/* The invoke message's tid (the DSP's tidA). The shell gives every tidA it has not seen its own user thread
 * (fastrpc_uthread_dispatch "new thread tidA", a heap stack from rpc_stack_calloc) and keeps it until the PD
 * exits, and it stopped dispatching at the twelfth (pad1 m180: NEXT2 d0101 never delivered the reply of reverse call 4).
 * Linux sends the caller's thread id. Here a message owns the lowest free slot of the process it goes to (client_id 0: the
 * DSP's root process) until it is answered: messages in flight have distinct tids, a sequential caller reuses one, another
 * client's calls add none, and no two processes share a number. */
#define PF_TID_BASE 1000u
#define PF_TID_SLOTS 64u
static inline uint32_t pf_wire_tid(uint32_t client_id, uint32_t slot) {
    return (client_id + 1) * PF_TID_BASE + slot + 1;
}

/* DSP address arithmetic: the bank in bits 63:32 over an address of the bank's 32-bit space. */
static inline uint64_t pf_dsp_addr(uint32_t bank, uint64_t below_4g) {
    return ((uint64_t)bank << 32) | (below_4g & 0xffffffffull);
}
static inline uint64_t pf_page_floor(uint64_t a) {return a & ~0xfffull;}
static inline uint64_t pf_page_span(uint64_t addr, uint64_t len) {
    return len ? pf_page_floor(addr + len - 1) - pf_page_floor(addr) + 0x1000ull : 0;
}
#define PF_ALIGN 128u              /* the inline args' alignment in the payload */
#define PF_FDLIST_MAX 16u
#define PF_CRCLIST_MAX 64u

/* The stages (the numbers the sysctl and the log use; piano-fastrpc-stop=N ends before stage N). 4, 6 and 7 were the steps
 * that make a DSP process; every client's own process takes them now. */
enum {
    PF_WAIT_DSP = 1,   /* the CDSP's GLINK edge up (PianoCdsp's bring-up) */
    PF_SMMU = 2,       /* the compute-cb@1 streams through our stage-1 bank */
    PF_POOL = 3,       /* the driver's own message memory wired and mapped */
    PF_CHANNEL = 5,    /* the fastrpcglink-apps-dsp channel opened */
    PF_SERVE = 8,      /* clients accepted */
    PF_STOPPED = 9,
};
const char *pf_stage_name(int stage);

/* The boot-argument knobs (piano-fastrpc=N and its sub-knobs). */
typedef struct {
    uint32_t enabled;   /* piano-fastrpc=1: the only value that runs anything */
    uint32_t delay;     /* seconds before the bring-up (piano-fastrpc-delay, default 3) */
    uint32_t stop;      /* stop before stage N (piano-fastrpc-stop; 0: none) */
    uint32_t trace;     /* verbose calls and mappings (piano-fastrpc-trace, default off) */
} PfKnobs;
PfKnobs pf_knobs_default(void);
int pf_requested(const PfKnobs *k);                 /* 1 when piano-cdsp=1 AND piano-fastrpc=1 */
int pf_stage_allowed(const PfKnobs *k, int stage);  /* the gate and piano-fastrpc-stop */

/* The INIT_CREATE argument plan (pure): what the four in-buffers carry for an unsigned PD with the given facts.
 * file/imem are mapped pool buffers (their DSP addresses); the name is NUL-terminated, at most PF_INIT_NAME_MAX.
 * attrs != 0 selects RMID 7. Returns 0, negative on bad arguments (imem 0, name empty, filelen over the cap). */
typedef struct {
    uint32_t client_id;
    uint32_t attrs;      /* the process attributes word (PF_MODE_UNSIGNED_MODULE at least) */
    uint32_t siglen;
    const char *name;
    uint64_t file_dsp, file_len;   /* the shell ELF as a mapped buffer */
    uint64_t imem_dsp, imem_len;   /* the PD's init memory */
} PfInitCreate;
int pf_init_create_plan(const PfInitCreate *in, uint32_t *sc, uint64_t pages_addr[1], uint64_t pages_size[1],
                        uint8_t inbuf[24], uint32_t *rmid);

/* The INIT_CREATE init memory's size (Linux's formula): ALIGN(max(PF_INIT_FILELEN_MAX, 4 * filelen), 1 MiB). */
uint64_t pf_init_mem_bytes(uint64_t filelen);

#ifdef __cplusplus
}
#endif
#endif
