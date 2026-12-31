// SPDX-License-Identifier: BSD-2-Clause-Patent
// The FastRPC reverse file service's core (the NPU lane's S3): what PianoSensors' SensorsRpc.c serves for the
// sensors PD on the ADSP, reworked for the CDSP's unsigned shell, one PfServe per DSP process, with the file
// backend behind an ops table so the host tests drive every call without a filesystem. The protocol facts are the
// QuRT base's (the DSP's own error numbers, the call blob's layout, the next2 pull): the DSP never sends us
// unsolicited GLINK data - every reverse call is pulled with a next2 invoke on our registered listener, exactly the
// sensors' serving loop.
//
// The serve arena (one pool allocation, uncached on the CPU):
//   0x00000 the primary in block   { u32 rctx; i32 result; u32 out_length; u32 in_capacity; }
//   0x00010 the primary out block  { u32 rctx; u32 handle; u32 sc; u32 length; } (+ the error text room)
//   0x00400 the in blob (0xf000)   the DSP's call bytes land here
//   0x10000 the out blob (0x10000) our answer's bytes
// Calls are dispatched on a normal-memory shadow. NEXT2 copies the previous answer into the mapped arena;
// the invoke payload contains only descriptors. The arena receives the next request in a separate buffer.
#ifndef PIANO_FASTRPC_FILES_H
#define PIANO_FASTRPC_FILES_H
#include <stddef.h>
#include <stdint.h>
#include "PianoFastrpcPlan.h"    /* pf_sc */
#include "PianoFastrpcWire.h"    /* PfWireArg */
#ifdef __cplusplus
extern "C" {
#endif

/* The serve arena's offsets (one pool allocation of PF_SERVE_BYTES). */
#define PF_SERVE_PRIM_IN 0x00000u
#define PF_SERVE_PRIM_OUT 0x00010u
#define PF_SERVE_IN_BLOB 0x00400u
#define PF_SERVE_IN_CAPACITY 0xf000u
#define PF_SERVE_OUT_BLOB 0x10000u
#define PF_SERVE_OUT_CAPACITY 0x80000u
#define PF_SERVE_BYTES 0x90000u
#define PF_SERVE_SHADOW_BYTES (PF_SERVE_IN_CAPACITY + PF_SERVE_OUT_CAPACITY)
#define PF_SERVE_ERROR_BYTES 64u
#define PF_SERVE_MAX_BUFFERS 8u
#define PF_SERVE_FILES 8u
#define PF_SERVE_FD_BASE 16u
#define PF_SERVE_MAPS 16u
#define PF_SERVE_MAP_FD_BASE 1024u  /* above every client buffer handle: both are fd numbers of the same DSP process */
#define PF_SERVE_PATH_MAX 128u

/* The DSP's own error numbers (the QuRT base's; the result of a served call). */
enum {PF_OK = 0, PF_EFAILED = 1, PF_ENOMEMORY = 2, PF_EBADPARM = 14, PF_EUNSUPPORTED = 20, PF_ENOSUCHMAP = 0x48,
      PF_EBADSIZE = 0x4d};

/* Local interface handles (what our remotectl open answers with). */
#define PF_LOCAL_REMOTECTL 0u
#define PF_LOCAL_STD 1u
#define PF_LOCAL_MEM 2u
#define PF_LOCAL_MSGD 3u

typedef struct {
    uint8_t used;
    void *fh;
    uint64_t position, size;
} PfServeFile;

typedef struct {
    uint8_t used;
    uint8_t kept;      /* closed, but the DSP did not acknowledge the unmap: the span stays pinned until the process ends */
    int32_t fd;
    uint64_t pool_off, aligned_bytes, size, dsp_vaddr;
} PfServeMap;

/* fileunmap's answers. RELEASED: the DSP acknowledged INIT_MEM_UNMAP and the pool span is free again. KEPT: the
 * unmap was not proven (transport error, timeout or a DSP refusal), so the DSP may still own the pages: the span
 * stays allocated and its slot is never reused; both go with the process's arena. */
enum {PF_UNMAP_RELEASED = 0, PF_UNMAP_KEPT = 1};
/* The kernel's decision after its synchronous INIT_MEM_UNMAP: RELEASED only when the invoke completed (transport 0) and
 * the DSP answered 0; every other outcome keeps the span pinned. */
int pf_unmap_outcome(int transport, int32_t dsp_status);

/* One DMA backing allocation per heap request. The listener owns the list for the life of the process. */
typedef struct PfHeapMap {
    struct PfHeapMap *next;
    void *memory;       /* the DMA buffer */
    uint64_t iova, bytes, dsp_vaddr;
    uint8_t kept;       /* possibly still visible to the DSP; reclaimed when the process's end is proven */
} PfHeapMap;

typedef enum {PF_HEAP_MAPPED, PF_HEAP_REJECTED, PF_HEAP_UNCERTAIN} PfHeapMapResult;
typedef struct {
    PfHeapMap *(*alloc)(void *ctx, uint64_t bytes);
    PfHeapMapResult (*map)(void *ctx, PfHeapMap *span);
    int (*unmap)(void *ctx, const PfHeapMap *span);   /* PF_UNMAP_RELEASED or PF_UNMAP_KEPT */
    void (*free)(void *ctx, PfHeapMap *span);
} PfHeapOps;

typedef struct {
    void *ctx;
    /* A read-only open; nonzero is the error the DSP sees (PF_* or an errno-like positive). */
    int (*open)(void *ctx, const char *path, void **fh, uint64_t *size);
    int (*read)(void *ctx, void *fh, uint64_t offset, uint8_t *to, uint32_t n);
    void (*close)(void *ctx, void *fh);
    /* Null when unset. "ADSP_LIBRARY_PATH" tells the shell where our libraries live. */
    const char *(*getenv)(void *ctx, const char *name);
    /* The DSP's stdout (fputs); 0 keeps it. The text is printable-checked already. */
    void (*print)(void *ctx, const char *bytes, uint32_t n);
    const PfHeapOps *heap;
    /* Return PF_OK on success, PF_EUNSUPPORTED for local resource limits before a management RPC,
     * or PF_EFAILED for I/O or channel failures. The file handle is valid only during filemap.
     * fileunmap owns the DMA span after a successful map. It runs the shell's fclose_fd contract the way
     * Android's apps_std_fclose_fd does: INIT_MEM_UNMAP is sent and acknowledged BEFORE the method-35 reply
     * goes back, and only an acknowledged unmap returns the span to the pool (PF_UNMAP_RELEASED); anything
     * else answers PF_UNMAP_KEPT and the span stays pinned. The shell's loader is built against that order:
     * a parked notice never reached the DSP on pad1 (m187) and the PD exited at the module's close. */
    int (*filemap)(void *ctx, int32_t fd, void *fh, uint64_t size, uint64_t *pool_off,
                   uint64_t *aligned_bytes, uint64_t *dsp_vaddr);
    int (*fileunmap)(void *ctx, int32_t fd, uint64_t pool_off, uint64_t aligned_bytes, uint64_t dsp_vaddr);
} PfFs;

typedef struct {
    PfFs fs;
    PfServeFile file[PF_SERVE_FILES];
    PfServeMap map[PF_SERVE_MAPS];
    PfHeapMap *heap;                     /* live and retained request_map64 backing (dsp_vaddr keyed) */
    const char *library_path;          /* what getenv("ADSP_LIBRARY_PATH") answers (a fixed string) */
    uint32_t next_id;                  /* the invoke context ids of the serve's own invokes */
    uint32_t rctx;                     /* the DSP call being answered */
    int32_t result;
    uint32_t out_length;
    uint64_t heap_used;
    char note[PF_SERVE_PATH_MAX];      /* the last unknown module, or the first missing path */
    char path[PF_SERVE_PATH_MAX];      /* the fopen_with_env candidate; the listener thread's scratch (the 16 KiB kernel
                                        * stack stays clear of the path buffers) */
    /* counters */
    uint32_t calls, opens, missing, reads, refused, unknown;
    uint32_t unknown_handle, unknown_method, unknown_call;
    uint32_t file_maps, file_map_fallbacks;
    uint32_t file_unmaps, file_unmaps_kept;   /* fclose_fd unmaps the DSP acknowledged / did not prove */
    uint32_t heap_maps;                       /* request_map64 spans handed to the DSP */
    uint32_t heap_unmaps, heap_unmaps_kept;   /* request_unmap64 releases the DSP acknowledged / did not prove */
    uint64_t bytes;
} PfServe;

/* One call buffer: in buffers are read-only, out buffers are the answer's space (mutable). */
typedef struct {
    const uint8_t *p;
    uint32_t n;
} PfBuf;
typedef struct {
    uint8_t *p;
    uint32_t n;
} PfBufMut;

/* One pulled call after pf_serve_unpack: the buffers live in the shadow (in: c->shadow, out: c->shadow +
 * PF_SERVE_IN_CAPACITY). */
typedef struct {
    PfBuf in[PF_SERVE_MAX_BUFFERS];
    PfBufMut out[PF_SERVE_MAX_BUFFERS];
    unsigned in_count, out_count;
    uint32_t method;
} PfCall;

void pf_serve_init(PfServe *c, const PfFs *fs, const char *library_path);
/* The process has ended for certain and its listener no longer dispatches: open files are closed and the heap's backing goes
 * back. File map spans go with the process's arena. */
void pf_serve_close(PfServe *c);

/* What one process's reverse calls amounted to; the state text adds the processes up. */
typedef struct {
    uint32_t calls, opens, missing, reads, refused, unknown;
    uint32_t unknown_handle, unknown_method, unknown_call;
    uint32_t file_maps, file_map_fallbacks, file_unmaps, file_unmaps_kept;
    uint64_t bytes;
    char note[PF_SERVE_PATH_MAX];
} PfServeCounts;
PfServeCounts pf_serve_counts(const PfServe *c);
void pf_serve_counts_add(PfServeCounts *total, const PfServeCounts *one);

/* Copy a file into an uncached DMA span using normal-memory scratch. */
int pf_filemap_copy(const PfFs *fs, void *fh, uint64_t size, uint8_t *dma, uint8_t *scratch, uint32_t scratch_bytes);

/* NEXT2 sends the whole previous reply as mapped in[1]. Qualcomm's method 5 (get_in_bufs2)
 * retrieves excess incoming request bytes when a listener offers a smaller receive window. */
#define PF_NEXT2_SC pf_sc(4, 2, 2)   /* (next2, 2 in, 2 out); pf_sc comes from PianoFastrpcPlan.h */
void pf_next2_prepare(uint8_t *arena, uint64_t arena_dsp, uint32_t rctx, int32_t result,
                      const uint8_t *out, uint32_t out_length, PfWireArg args[4]);
void pf_next2_reply(const uint8_t *arena, uint32_t *rctx, uint32_t *handle, uint32_t *sc, uint32_t *length);

/* Reads the DSP's call out of the in blob into the shadow and lays the call out (the out buffers zeroed in the
 * shadow's upper half). PF_OK, or PF_EBADPARM/PF_EBADSIZE/PF_ENOMEMORY. shadow is PF_SERVE_SHADOW_BYTES. */
int32_t pf_serve_unpack(PfServe *c, uint32_t sc, uint32_t length, uint8_t *shadow, PfCall *call);

/* Serves one call (the result is *also* c->result): the local dispatch remotectl/apps_std/apps_mem. Writes the
 * out bytes into the shadow, sets c->out_length. */
int32_t pf_serve_call(PfServe *c, uint32_t handle, uint32_t sc, uint32_t length, uint8_t *shadow, PfCall *call);

#ifdef __cplusplus
}
#endif
#endif
