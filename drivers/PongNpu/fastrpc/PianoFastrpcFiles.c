/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* PianoFastrpcFiles.c: the reverse file service's pure core; see PianoFastrpcFiles.h.
 * The serving loop's shape is the sensors' (SensorsRpc.c): pull with next2, unpack, dispatch, answer, pull again.
 * The apps_std method ids are the QuRT base's (data: 0 fopen, 4 fread, 9 fseek, 15 fputs, 16 getenv, ...). */
#include "PianoFastrpcFiles.h"
#include "PianoFastrpcPool.h"
#include "PianoFastrpcWire.h"
#include <string.h>

static uint32_t g32(const uint8_t *p) {return pf_get32(p);}
static uint64_t g64(const uint8_t *p) {return pf_get64(p);}
static void p32(uint8_t *p, uint32_t v) {pf_put32(p, v);}
static void p64(uint8_t *p, uint64_t v) {pf_put64(p, v);}

static int same(const char *a, const char *b) {
    for (uint32_t i = 0;; ++i) {
        if (a[i] != b[i]) return 0;
        if (!a[i]) return 1;
    }
}

void pf_serve_init(PfServe *c, const PfFs *fs, const char *library_path) {
    for (uint32_t i = 0; i < sizeof *c; ++i) ((uint8_t *)c)[i] = 0;
    c->fs = *fs;
    c->library_path = library_path;
    c->result = -1;    /* NEXT2 starts with no previous call to answer. */
}

void pf_serve_close(PfServe *c) {
    for (uint32_t i = 0; i < PF_SERVE_FILES; ++i) {
        if (!c->file[i].used) continue;
        c->fs.close(c->fs.ctx, c->file[i].fh);
        c->file[i].used = 0;
    }
    for (uint32_t i = 0; i < PF_SERVE_MAPS; ++i) c->map[i].used = c->map[i].kept = 0;
    while (c->heap) {
        PfHeapMap *span = c->heap;
        c->heap = span->next;
        c->fs.heap->free(c->fs.ctx, span);
    }
    c->heap_used = 0;
}

PfServeCounts pf_serve_counts(const PfServe *c) {
    PfServeCounts n = {c->calls, c->opens, c->missing, c->reads, c->refused, c->unknown,
                       c->unknown_handle, c->unknown_method, c->unknown_call,
                       c->file_maps, c->file_map_fallbacks, c->file_unmaps, c->file_unmaps_kept, c->bytes, {0}};
    memcpy(n.note, c->note, sizeof n.note);
    return n;
}

void pf_serve_counts_add(PfServeCounts *total, const PfServeCounts *one) {
    total->calls += one->calls;
    total->opens += one->opens;
    total->missing += one->missing;
    total->reads += one->reads;
    total->refused += one->refused;
    total->unknown += one->unknown;
    total->file_maps += one->file_maps;
    total->file_map_fallbacks += one->file_map_fallbacks;
    total->file_unmaps += one->file_unmaps;
    total->file_unmaps_kept += one->file_unmaps_kept;
    total->bytes += one->bytes;
    if (one->unknown) {
        total->unknown_handle = one->unknown_handle;
        total->unknown_method = one->unknown_method;
        total->unknown_call = one->unknown_call;
    }
    if (one->note[0]) memcpy(total->note, one->note, sizeof total->note);
}

int pf_filemap_copy(const PfFs *fs, void *fh, uint64_t size, uint8_t *dma, uint8_t *scratch, uint32_t scratch_bytes) {
    if (!scratch_bytes) return PF_EBADPARM;
    for (uint64_t done = 0; done < size;) {
        const uint32_t take = size - done < scratch_bytes ? (uint32_t)(size - done) : scratch_bytes;
        const int rc = fs->read(fs->ctx, fh, done, scratch, take);
        if (rc) return rc;
        pf_dma_write(dma + done, scratch, take);
        done += take;
    }
    return 0;
}

void pf_next2_prepare(uint8_t *arena, uint64_t arena_dsp, uint32_t rctx, int32_t result,
                      const uint8_t *out, uint32_t out_length, PfWireArg args[4]) {
    if (!result && (out_length > PF_SERVE_OUT_CAPACITY || (out_length && !out))) result = PF_EBADSIZE;
    if (result) out_length = 0;
    if (out_length) pf_dma_write(arena + PF_SERVE_OUT_BLOB, out, out_length);
    p32(arena + PF_SERVE_PRIM_IN, rctx);
    p32(arena + PF_SERVE_PRIM_IN + 4, (uint32_t)result);
    p32(arena + PF_SERVE_PRIM_IN + 8, out_length);
    p32(arena + PF_SERVE_PRIM_IN + 12, PF_SERVE_IN_CAPACITY);
    args[0] = (PfWireArg){arena_dsp + PF_SERVE_PRIM_IN, 0, 16, 1, 0};
    args[1] = (PfWireArg){arena_dsp + PF_SERVE_OUT_BLOB, 0, out_length, 1, 0};
    args[2] = (PfWireArg){arena_dsp + PF_SERVE_PRIM_OUT, 0, 16, 1, 1};
    args[3] = (PfWireArg){arena_dsp + PF_SERVE_IN_BLOB, 0, PF_SERVE_IN_CAPACITY, 1, 1};
}

void pf_next2_reply(const uint8_t *arena, uint32_t *rctx, uint32_t *handle, uint32_t *sc, uint32_t *length) {
    const uint8_t *p = arena + PF_SERVE_PRIM_OUT;
    if (rctx) *rctx = g32(p);
    if (handle) *handle = g32(p + 4);
    if (sc) *sc = g32(p + 8);
    if (length) *length = g32(p + 12);
}

int32_t pf_serve_unpack(PfServe *c, uint32_t sc, uint32_t length, uint8_t *shadow, PfCall *call) {
    const uint8_t *blob = shadow;                       /* the in blob copied here by the caller */
    uint8_t *out = shadow + PF_SERVE_IN_CAPACITY;
    uint32_t at = 0, written = 0;
    c->out_length = 0;
    if (length > PF_SERVE_IN_CAPACITY) return PF_EBADSIZE;
    call->in_count = pf_sc_inbufs(sc);
    call->out_count = pf_sc_outbufs(sc);
    call->method = pf_sc_method(sc);
    if (call->in_count > PF_SERVE_MAX_BUFFERS || call->out_count > PF_SERVE_MAX_BUFFERS ||
        (pf_sc_inhandles(sc) || pf_sc_outhandles(sc)))
        return PF_EBADPARM;
    for (unsigned i = 0; i < call->in_count; ++i) {
        if (length - at < 4 || at > length) return PF_EBADPARM;
        const uint32_t n = g32(blob + at);
        at += 4;
        call->in[i].n = n;
        call->in[i].p = blob;
        if (!n) continue;
        at = (at + 7) & ~7u;
        if (at > length || n > length - at) return PF_EBADPARM;
        call->in[i].p = blob + at;
        at += n;
    }
    for (unsigned i = 0; i < call->out_count; ++i) {
        if (at > length || length - at < 4) return PF_EBADPARM;
        const uint32_t n = g32(blob + at);
        at += 4;
        if (written > PF_SERVE_OUT_CAPACITY || PF_SERVE_OUT_CAPACITY - written < 4) return PF_ENOMEMORY;
        p32(out + written, n);
        written += 4;
        call->out[i].n = n;
        call->out[i].p = out;
        if (!n) continue;
        const uint32_t aligned = (written + 7) & ~7u;
        if (aligned > PF_SERVE_OUT_CAPACITY || n > PF_SERVE_OUT_CAPACITY - aligned) return PF_ENOMEMORY;
        call->out[i].p = out + aligned;
        memset(out + written, 0, aligned - written + n);
        written = aligned + n;
    }
    c->out_length = written;
    if (call->method == 31) {                            /* the extended method: the id is in in[0]'s first word */
        if (!call->in_count || call->in[0].n < 4) return PF_EBADPARM;
        call->method = g32(call->in[0].p);
    }
    return PF_OK;
}

/* ---- the files ---- */
static PfServeFile *file_of(PfServe *c, uint32_t fd) {
    const uint32_t i = fd - PF_SERVE_FD_BASE;
    return i < PF_SERVE_FILES && c->file[i].used ? &c->file[i] : 0;
}

static int text_arg(const PfBuf *b) {
    return b->n > 0 && b->n < PF_SERVE_PATH_MAX && b->p[b->n - 1] == 0;
}

static void missing(PfServe *c, const char *path) {
    c->missing++;
    if (!c->note[0]) {
        uint32_t n = 0;
        for (; path[n] && n < sizeof c->note - 1; ++n) c->note[n] = path[n];
        c->note[n] = 0;
    }
}

static int32_t unknown_call(PfServe *c, uint32_t handle, uint32_t method, const char *name) {
    c->unknown++;
    c->unknown_handle = handle;
    c->unknown_method = method;
    c->unknown_call = c->calls;
    uint32_t i = 0;
    for (; i < sizeof c->note - 1 && name[i]; ++i)
        c->note[i] = name[i] >= 32 && name[i] < 127 && name[i] != '"' ? name[i] : '.';
    c->note[i] = 0;
    return PF_EUNSUPPORTED;
}

static void print(PfServe *c, const uint8_t *p, uint32_t n) {
    if (!c->fs.print) return;
    char line[180];
    uint32_t m = n < sizeof line - 1 ? n : (uint32_t)sizeof line - 1;
    for (uint32_t i = 0; i < m; ++i) line[i] = p[i] >= 32 && p[i] < 127 ? (char)p[i] : '.';
    line[m] = 0;
    c->fs.print(c->fs.ctx, line, m);
}

static int32_t open_readonly(PfServe *c, const char *path, void **fh, uint64_t *size) {
    if (!c->fs.open(c->fs.ctx, path, fh, size)) return PF_OK;
    missing(c, path);
    return PF_EFAILED;
}

static int32_t open_file(PfServe *c, const char *path, uint32_t *fd) {
    void *fh = 0;
    uint64_t size = 0;
    if (open_readonly(c, path, &fh, &size)) return PF_EFAILED;
    for (uint32_t i = 0; i < PF_SERVE_FILES; ++i) {
        if (c->file[i].used) continue;
        c->file[i].used = 1;
        c->file[i].fh = fh;
        c->file[i].position = 0;
        c->file[i].size = size;
        *fd = i + PF_SERVE_FD_BASE;
        c->opens++;
        return PF_OK;
    }
    c->fs.close(c->fs.ctx, fh);
    return PF_ENOMEMORY;
}

static int write_mode(const PfBuf *mode) {
    for (uint32_t i = 0; i + 1 < mode->n; ++i)
        if (mode->p[i] == 'w' || mode->p[i] == 'a' || mode->p[i] == '+') return 1;
    return 0;
}

static int32_t std_fopen(PfServe *c, const PfCall *k, uint32_t *fd) {
    if (k->in_count < 3 || k->out_count < 1 || k->out[0].n < 4) return PF_EBADPARM;
    if (!text_arg(&k->in[1]) || !text_arg(&k->in[2])) return PF_EBADPARM;
    if (write_mode(&k->in[2])) {
        c->refused++;
        return PF_EUNSUPPORTED;
    }
    return open_file(c, (const char *)k->in[1].p, fd);
}

static int env_path(PfServe *c, const char *dir, size_t n, const PfBuf *name) {
    if (n >= sizeof c->path) return 0;
    const size_t slash = n && dir[n - 1] != '/';
    if (n + slash + name->n > sizeof c->path) return 0;
    memcpy(c->path, dir, n);
    if (slash) c->path[n++] = '/';
    memcpy(c->path + n, name->p, name->n);
    return 1;
}

static int32_t std_fopen_env(PfServe *c, const PfCall *k, uint32_t *fd) {
    if (k->in_count < 5 || k->out_count < 1 || k->out[0].n < 4) return PF_EBADPARM;
    if (!text_arg(&k->in[1]) || !text_arg(&k->in[3]) || !text_arg(&k->in[4])) return PF_EBADPARM;
    if (write_mode(&k->in[4])) {
        c->refused++;
        return PF_EUNSUPPORTED;
    }
    if (k->in[3].p[0] == '/') return open_file(c, (const char *)k->in[3].p, fd);
    /* env's value (our library path) + "/" + name; one candidate, no list. The candidate lives in the session
     * (c->path), not the frame: fopen_with_env runs under the serve thread's deep open chain. */
    const char *list = c->fs.getenv ? c->fs.getenv(c->fs.ctx, (const char *)k->in[1].p) : 0;
    if (!list) return PF_EFAILED;
    if (!env_path(c, list, strlen(list), &k->in[3])) return PF_EFAILED;
    return open_file(c, c->path, fd);
}

static int delimiter_byte(const PfBuf *delim, uint8_t ch) {
    for (uint32_t i = 0; i < delim->n && delim->p[i]; ++i)
        if (delim->p[i] == ch) return 1;
    return 0;
}

static int32_t open_map_env(PfServe *c, const PfCall *k, void **fh, uint64_t *size) {
    const PfBuf *name = &k->in[3];
    if (name->p[0] == '/') return open_readonly(c, (const char *)name->p, fh, size);
    const char *dir = c->fs.getenv ? c->fs.getenv(c->fs.ctx, (const char *)k->in[1].p) : 0;
    if (!dir) return PF_EFAILED;
    const PfBuf *delim = &k->in[2];
    for (;;) {
        size_t n = 0;
        while (dir[n] && !delimiter_byte(delim, (uint8_t)dir[n])) ++n;
        if (env_path(c, dir, n, name) && !open_readonly(c, c->path, fh, size)) return PF_OK;
        if (!dir[n]) return PF_EFAILED;
        dir += n + 1;
    }
}

static int32_t std_fopen_fd(PfServe *c, const PfCall *k) {
    if (!c->fs.filemap) {
        c->file_map_fallbacks++;
        return PF_EUNSUPPORTED;
    }
    const int env = k->method == 36;
    const unsigned name = env ? 3 : 1, mode = name + 1;
    if (k->in_count <= mode || k->in[0].n < (env ? 20u : 12u) || k->out_count < 1 || k->out[0].n < 8)
        return PF_EBADPARM;
    if (!text_arg(&k->in[name]) || !text_arg(&k->in[mode]) || (env && !text_arg(&k->in[1]))) return PF_EBADPARM;
    if (write_mode(&k->in[mode])) {
        c->refused++;
        return PF_EUNSUPPORTED;
    }
    void *fh = 0;
    uint64_t size = 0;
    const int32_t opened = env ? open_map_env(c, k, &fh, &size) : open_readonly(c, (const char *)k->in[name].p, &fh, &size);
    if (opened) return opened;
    uint32_t i = 0;
    while (i < PF_SERVE_MAPS && c->map[i].used) ++i;
    /* The FD reply carries a signed 32-bit length. Bare 20 lets the DSP retry via streams. */
    int32_t rc = PF_EUNSUPPORTED;
    if (size && size <= INT32_MAX && i < PF_SERVE_MAPS) {
        PfServeMap *slot = &c->map[i];
        slot->fd = (int32_t)(PF_SERVE_MAP_FD_BASE + i);
        rc = c->fs.filemap(c->fs.ctx, slot->fd, fh, size, &slot->pool_off, &slot->aligned_bytes,
                           &slot->dsp_vaddr);
    }
    c->fs.close(c->fs.ctx, fh);
    if (rc == PF_EUNSUPPORTED) c->file_map_fallbacks++;
    if (rc) return rc;
    PfServeMap *slot = &c->map[i];
    slot->size = size;
    slot->used = 1;
    slot->kept = 0;
    c->opens++;
    c->file_maps++;
    c->reads++;
    c->bytes += size;
    p32(k->out[0].p, (uint32_t)slot->fd);
    p32(k->out[0].p + 4, (uint32_t)size);
    return PF_OK;
}

int pf_unmap_outcome(int transport, int32_t dsp_status) {
    return transport || dsp_status ? PF_UNMAP_KEPT : PF_UNMAP_RELEASED;
}

/* fclose_fd (35): the unmap is acknowledged before this reply (fileunmap is synchronous). The DSP's side of the
 * file is closed either way, so the answer is PF_OK; an unproven unmap only pins the span (the slot is kept, never
 * matched or reused again) until the end of the process proves the pages are the host's. */
static int32_t std_fclose_fd(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 8) return PF_EBADPARM;
    const int32_t fd = (int32_t)g32(k->in[0].p + 4);
    for (uint32_t i = 0; i < PF_SERVE_MAPS; ++i) {
        PfServeMap *slot = &c->map[i];
        if (!slot->used || slot->kept || slot->fd != fd) continue;
        const int rc = c->fs.fileunmap ? c->fs.fileunmap(c->fs.ctx, fd, slot->pool_off, slot->aligned_bytes,
                                                       slot->dsp_vaddr) : PF_UNMAP_KEPT;
        if (rc == PF_UNMAP_RELEASED) {
            slot->used = 0;
            c->file_unmaps++;
        } else {
            slot->kept = 1;
            c->file_unmaps_kept++;
        }
        return PF_OK;
    }
    return PF_EBADPARM;
}

static int32_t read_bytes(PfServe *c, PfServeFile *f, uint8_t *to, uint32_t n) {
    return c->fs.read(c->fs.ctx, f->fh, f->position, to, n) ? PF_EFAILED : PF_OK;
}

static int32_t std_fread(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 8 || k->out_count < 2 || k->out[0].n < 8) return PF_EBADPARM;
    PfServeFile *f = file_of(c, g32(k->in[0].p));
    const uint32_t asked = g32(k->in[0].p + 4);
    if (!f || asked > k->out[1].n) return PF_EBADPARM;
    const uint64_t left = f->position < f->size ? f->size - f->position : 0;
    const uint32_t n = left < asked ? (uint32_t)left : asked;
    const int32_t rc = read_bytes(c, f, k->out[1].p, n);
    if (rc) return rc;
    f->position += n;
    c->reads++;
    c->bytes += n;
    p32(k->out[0].p, n);
    p32(k->out[0].p + 4, n < asked);
    return PF_OK;
}

static int32_t std_fgets(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 8 || k->out_count < 2 || k->out[0].n < 4) return PF_EBADPARM;
    PfServeFile *f = file_of(c, g32(k->in[0].p));
    uint32_t asked = g32(k->in[0].p + 4);
    if (!f || asked > k->out[1].n) return PF_EBADPARM;
    if (!asked || f->position >= f->size) {
        p32(k->out[0].p, 1);
        return PF_OK;
    }
    if (asked > PF_SERVE_IN_CAPACITY) asked = PF_SERVE_IN_CAPACITY;
    const uint64_t left = f->size - f->position;
    uint32_t n = left < asked - 1 ? (uint32_t)left : asked - 1;
    uint32_t done = 0;
    while (done < n) {
        const uint32_t take = n - done < 128 ? n - done : 128;
        uint8_t *part = k->out[1].p + done;
        if (c->fs.read(c->fs.ctx, f->fh, f->position + done, part, take)) return PF_EFAILED;
        uint32_t i = 0;
        while (i < take && part[i] != '\n') ++i;
        done += i;
        if (i < take) {++done; break;}
    }
    n = done;
    k->out[1].p[n] = 0;
    f->position += n;
    p32(k->out[0].p, 0);
    return PF_OK;
}

static int32_t std_fseek(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 12) return PF_EBADPARM;
    PfServeFile *f = file_of(c, g32(k->in[0].p));
    if (!f) return PF_EBADPARM;
    const int64_t offset = (int32_t)g32(k->in[0].p + 4);
    const uint32_t whence = g32(k->in[0].p + 8);
    const int64_t base = whence == 0 ? 0 : whence == 1 ? (int64_t)f->position : whence == 2 ? (int64_t)f->size : -1;
    if (base < 0 || offset < -base || (offset > 0 && base > INT64_MAX - offset)) return PF_EFAILED;
    f->position = (uint64_t)(base + offset);
    return PF_OK;
}

static int32_t std_position(PfServe *c, const PfCall *k) {
    PfServeFile *f = k->in_count >= 1 && k->in[0].n >= 4 ? file_of(c, g32(k->in[0].p)) : 0;
    if (!f) return PF_EBADPARM;
    switch (k->method) {
    case 8:                                       /* ftell */
        if (k->out_count < 1 || k->out[0].n < 4) return PF_EBADPARM;
        p32(k->out[0].p, (uint32_t)f->position);
        return PF_OK;
    case 10:                                      /* flen */
        if (k->out_count < 1 || k->out[0].n < 8) return PF_EBADPARM;
        p64(k->out[0].p, f->size);
        return PF_OK;
    case 11:                                      /* rewind */
        f->position = 0;
        return PF_OK;
    case 12:                                      /* feof */
        if (k->out_count < 1 || k->out[0].n < 4) return PF_EBADPARM;
        p32(k->out[0].p, f->position >= f->size);
        return PF_OK;
    default:                                      /* ferror (13): none of ours */
        if (k->out_count < 1 || k->out[0].n < 4) return PF_EBADPARM;
        p32(k->out[0].p, 0);
        return PF_OK;
    }
}

static int32_t std_fclose(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 4) return PF_EBADPARM;
    PfServeFile *f = file_of(c, g32(k->in[0].p));
    if (!f) return PF_EBADPARM;
    c->fs.close(c->fs.ctx, f->fh);
    f->used = 0;
    return PF_OK;
}

static int32_t std_getenv(PfServe *c, const PfCall *k) {
    if (k->in_count < 2 || !text_arg(&k->in[1]) || k->out_count < 2 || k->out[0].n < 4) return PF_EBADPARM;
    const char *value = c->fs.getenv ? c->fs.getenv(c->fs.ctx, (const char *)k->in[1].p) : 0;
    if (!value) return PF_EFAILED;                  /* as a libc getenv failure reads on the DSP */
    uint32_t n = 0;
    while (value[n]) n++;
    p32(k->out[0].p, n + 1);
    if (k->out[1].n) {
        const uint32_t room = n + 1 < k->out[1].n ? n + 1 : k->out[1].n;
        memcpy(k->out[1].p, value, room - 1);
        k->out[1].p[room - 1] = 0;
    }
    return PF_OK;
}

static int32_t std_stat(PfServe *c, const PfCall *k) {
    if (k->in_count < 2 || !text_arg(&k->in[1]) || k->out_count < 1 || k->out[0].n < 96) return PF_EBADPARM;
    void *fh = 0;
    uint64_t size = 0;
    if (c->fs.open(c->fs.ctx, (const char *)k->in[1].p, &fh, &size)) {
        missing(c, (const char *)k->in[1].p);
        return PF_EFAILED;
    }
    c->fs.close(c->fs.ctx, fh);
    p32(k->out[0].p + 24, 0100444);                 /* mode: a read-only regular file */
    p32(k->out[0].p + 28, 1);                       /* nlink */
    p64(k->out[0].p + 40, size);                    /* size (after dev/ino) */
    return PF_OK;
}

static int32_t std_fexists(PfServe *c, const PfCall *k) {
    if (k->in_count < 2 || !text_arg(&k->in[1]) || k->out_count < 1 || k->out[0].n < 1) return PF_EBADPARM;
    void *fh = 0;
    uint64_t size = 0;
    const int rc = c->fs.open(c->fs.ctx, (const char *)k->in[1].p, &fh, &size);
    if (!rc) c->fs.close(c->fs.ctx, fh);
    else missing(c, (const char *)k->in[1].p);
    k->out[0].p[0] = !rc;
    return PF_OK;
}

static int32_t std_fprint(PfServe *c, const PfCall *k) {
    if (k->in_count < 2 || !k->in[1].n) return PF_EBADPARM;
    print(c, k->in[1].p, k->in[1].n);
    return PF_OK;
}

static int32_t apps_std(PfServe *c, const PfCall *k) {
    uint32_t fd = 0;
    int32_t rc;
    switch (k->method) {
    case 0:                                         /* fopen(name, mode) */
        rc = std_fopen(c, k, &fd);
        if (!rc) p32(k->out[0].p, fd);
        return rc;
    case 2: case 14: case 17: case 18: case 23:     /* fflush, clearerr, setenv, unsetenv, fsync: no-ops */
        return PF_OK;
    case 3: return std_fclose(c, k);
    case 4: return std_fread(c, k);
    case 5: c->refused++; return PF_EUNSUPPORTED;   /* fwrite: read-only */
    case 8: case 10: case 11: case 12: case 13: return std_position(c, k);
    case 9: return std_fseek(c, k);
    case 15: return std_fprint(c, k);
    case 16: return std_getenv(c, k);
    case 19:                                        /* fopen_with_env(env, delimiter, name, mode) */
        rc = std_fopen_env(c, k, &fd);
        if (!rc) p32(k->out[0].p, fd);
        return rc;
    case 20: return std_fgets(c, k);
    case 22: return std_fexists(c, k);
    case 24: c->refused++; return PF_EUNSUPPORTED;  /* fremove */
    case 29: case 30: case 32: case 33:             /* mkdir, rmdir, ftrunc, frename: read-only */
        c->refused++;
        return PF_EUNSUPPORTED;
    case 31: return std_stat(c, k);
    case 34: case 36: return std_fopen_fd(c, k);
    case 35: return std_fclose_fd(c, k);
    default: return unknown_call(c, PF_LOCAL_STD, k->method, "apps_std");
    }
}

static int32_t apps_remotectl(PfServe *c, const PfCall *k) {
    if (k->method == 0) {                           /* open */
        if (k->in_count < 2 || !k->in[1].n || k->in[1].p[k->in[1].n - 1] ||
            k->out_count < 2 || k->out[0].n < 8)
            return PF_EBADPARM;
        const char *name = (const char *)k->in[1].p;
        const uint32_t handle = same(name, "apps_std") ? PF_LOCAL_STD :
                                same(name, "apps_mem") ? PF_LOCAL_MEM :
                                same(name, "adspmsgd_apps") ? PF_LOCAL_MSGD : 0;
        if (!handle) {
            unknown_call(c, PF_LOCAL_REMOTECTL, k->method, name);
            return 5;                               /* reverse-module lookup failed */
        }
        p32(k->out[0].p, handle);
        return PF_OK;
    }
    if (k->method == 1) return k->out_count >= 2 ? PF_OK : PF_EBADPARM;
    return unknown_call(c, PF_LOCAL_REMOTECTL, k->method, "apps_remotectl");
}

/* adspmsgd_apps.log uses a counted byte sequence. The backend prints a bounded, sanitized prefix. */
static int32_t apps_msgd(PfServe *c, const PfCall *k) {
    if (k->method != 0) return unknown_call(c, PF_LOCAL_MSGD, k->method, "adspmsgd_apps");
    if (k->in_count < 2 || k->in[0].n < 4) return PF_EBADPARM;
    const uint32_t length = g32(k->in[0].p);
    if (length > k->in[1].n) return PF_EBADPARM;
    if (length) print(c, k->in[1].p, length);
    return PF_OK;
}

/* apps_mem's map64 (the IDL: method 2, primIn { i32 heapid, u32 ion_flags, u32 rflags, pad, u64 vin, i64 len },
 * primROut { u64 vapps, u64 vadsp }): DMA backing at the address the ops callback picked, made known with the init
 * handle's mmap. The answer is the DSP's whole 64-bit address: the shell validates it against its own tables, and a
 * 32-bit truncation made it refuse the map (D2's 0x80000606). The span is recorded by that address, so the DSP's
 * request_unmap64 finds it again. */
static int32_t apps_mem_map64(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 32 || k->out_count < 1 || k->out[0].n < 16)
        return PF_EBADPARM;
    const uint32_t rflags = g32(k->in[0].p + 8);
    const uint64_t asked = g64(k->in[0].p + 24);
    const PfHeapOps *ops = c->fs.heap;
    const uint64_t length = pf_dma_allocation_bytes(asked);
    if (!ops || !(rflags & PF_MMAP_ADD_PAGES) || !length) return PF_ENOMEMORY;
    PfHeapMap *span = ops->alloc(c->fs.ctx, length);
    if (!span) return PF_ENOMEMORY;
    const PfHeapMapResult rc = ops->map(c->fs.ctx, span);
    if (rc == PF_HEAP_REJECTED) {
        ops->free(c->fs.ctx, span);
        return PF_ENOMEMORY;
    }
    span->kept = rc == PF_HEAP_UNCERTAIN;
    span->next = c->heap;
    c->heap = span;
    c->heap_used += span->bytes;
    if (span->kept) return PF_ENOMEMORY;
    c->heap_maps++;
    p64(k->out[0].p, 0);
    p64(k->out[0].p + 8, span->dsp_vaddr);
    return PF_OK;
}

/* apps_mem's unmap64 (the IDL: method 3, primIn { u64 vadsp, i64 len }): the span map64 handed out for that address
 * is released once the DSP acknowledged the unmap; an unproven unmap pins it until the end of the process.
 * The DSP's length may be the one it asked for or its page-rounded form: it is only refused when it names more
 * than we mapped. An address we never handed out answers AEE_ENOSUCHMAP (the reference's answer) and nothing is released. */
static int32_t apps_mem_unmap64(PfServe *c, const PfCall *k) {
    if (k->in_count < 1 || k->in[0].n < 16) return PF_EBADPARM;
    const uint64_t vadsp = g64(k->in[0].p);
    const uint64_t len = g64(k->in[0].p + 8);
    const PfHeapOps *ops = c->fs.heap;
    for (PfHeapMap **link = &c->heap; *link; link = &(*link)->next) {
        PfHeapMap *span = *link;
        if (span->kept || span->dsp_vaddr != vadsp) continue;
        if (len > span->bytes) return PF_EBADPARM;
        const int rc = ops->unmap ? ops->unmap(c->fs.ctx, span) : PF_UNMAP_KEPT;
        if (rc == PF_UNMAP_RELEASED) {
            *link = span->next;
            c->heap_used -= span->bytes;
            c->heap_unmaps++;
            ops->free(c->fs.ctx, span);
        } else {
            span->kept = 1;
            c->heap_unmaps_kept++;
        }
        return PF_OK;
    }
    return PF_ENOSUCHMAP;
}

static int32_t apps_mem(PfServe *c, const PfCall *k) {
    if (k->method == 2) return apps_mem_map64(c, k);
    if (k->method == 3) return apps_mem_unmap64(c, k);
    if (k->method > 7) return unknown_call(c, PF_LOCAL_MEM, k->method, "apps_mem");
    return PF_EUNSUPPORTED;                         /* the 32-bit pair and the share/dma-handle maps: not served */
}

int32_t pf_serve_call(PfServe *c, uint32_t handle, uint32_t sc, uint32_t length, uint8_t *shadow, PfCall *call) {
    int32_t rc = pf_serve_unpack(c, sc, length, shadow, call);
    if (rc) {
        c->out_length = 0;
        return rc;
    }
    c->calls++;
    switch (handle) {
    case PF_LOCAL_REMOTECTL: rc = apps_remotectl(c, call); break;
    case PF_LOCAL_STD: rc = apps_std(c, call); break;
    case PF_LOCAL_MEM: rc = apps_mem(c, call); break;
    case PF_LOCAL_MSGD: rc = apps_msgd(c, call); break;
    default: rc = unknown_call(c, handle, call->method, "?"); break;
    }
    if (rc) c->out_length = 0;
    c->result = rc;
    return rc;
}
