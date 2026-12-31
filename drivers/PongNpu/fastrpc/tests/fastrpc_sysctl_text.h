/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* The sysctl texts' formatters, pure: PianoFastrpc.cpp loads the kext's state into PfStatusFacts (and
   PianoFastrpcProcess.cpp into PfProcessFacts, PianoFastrpcDma.cpp into PfDmaFacts) and passes it in, so the host tests
   (fastrpc_host.cpp) pin the texts byte-exactly. Shared from tests/ the way PianoFastrpcVfs.c and NativeGOPPresenter.cpp
   share their test headers.
   machdep.piano_fastrpc_state (root only) carries the totals of the DSP processes, the serve diagnostics and the DSP's
   memory; machdep.piano_fastrpc_processes (root only) a line per process. Their sizes below are limits that no value of any
   field can reach (fastrpc_host.cpp), so a reader with a buffer of that size gets every text whole.
   machdep.piano_fastrpc_ready is world readable by design and carries STATE ONLY - one line,
   the stage name, the up flag and the last error - nothing an unprivileged reader must not see: no
   addresses, no pool sizes, no file names, no counters of other processes' calls. */
#ifndef PIANO_FASTRPC_SYSCTL_TEXT_H
#define PIANO_FASTRPC_SYSCTL_TEXT_H
#include <stddef.h>
#include <stdint.h>
#ifdef KERNEL
#include <libkern/libkern.h>
#else
#include <stdio.h>
#endif
#include "PianoFastrpcPlan.h"
#include "PianoFastrpcFiles.h"
#include "PianoFastrpcReply.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PF_STATE_TEXT_BYTES 2048u          /* the text with its final 0 */
#define PF_PROCESSES_TEXT_BYTES 4096u

/* What the state and the ready line read from the kext's state at the moment of the read. */
typedef struct {
    unsigned enabled;      /* gKnobs.enabled */
    int stage;             /* gStage, signed: negative = the bring-up failed at that stage */
    int error;             /* gError, the last errno the bring-up saw */
    unsigned up;           /* the channel serves (the ready line normalizes it to 0|1) */
} PfStatusFacts;

/* The driver's DSP processes and its calls since the boot (PianoFastrpcProcess.cpp). */
typedef struct {
    unsigned limit;                /* installed compute banks */
    unsigned live, most;           /* processes that serve now, and the most at once */
    unsigned created, failed;      /* starts that worked, and that did not */
    unsigned died, ended;          /* ended by themselves, and at a client's request */
    unsigned stuck;                /* the client is gone and the DSP has not confirmed the end: id and memory are kept */
    unsigned refused;              /* clients turned away because every id was taken */
    int create_error;              /* why the last failed start failed */
    uint64_t create_us_last, create_us_max;
    unsigned exit_notices;         /* the DSP's own notices that a process ended */
    unsigned calls, calls_max, owner_ends, timeouts;   /* clients' calls now, the most at once, ended by the owner's death */
    unsigned dma_uncertain;        /* the SMMU did not confirm an unmap: no new process for the rest of the boot */
    PfInvokeTimes times;           /* answered client calls */
    uint64_t copied_in, copied_out, mapped;   /* bytes of transport-successful client calls, mapped counts references */
    uint64_t invoke_traces;                   /* verbose invoke lines, including driver and listener sends */
    PfServeCounts serve;           /* the reverse calls of every process so far */
} PfProcessFacts;

/* One DSP process, from its first message to the DSP's confirmation of its end. */
typedef struct {
    unsigned id;
    const char *state;             /* starting, serving, dead (its client has not ended it yet), ending, stuck */
    unsigned calls, timeouts, waiting, next2_parked, reverse_calls;
    uint64_t base;                 /* the arena in the DSP's space */
    uint64_t pool_used, pool_high, files_used, files_high;
    unsigned pool_failed, files_failed;
} PfProcessLine;

/* machdep.piano_fastrpc_state's first line (root only): version, gate, stage, error, up. Returns snprintf's would-be count. */
static inline int pf_state_header_text(char *out, size_t capacity, const PfStatusFacts *f) {
    return snprintf(out, capacity, "piano-fastrpc version=1 enabled=%u stage=%d (%s) error=%d up=%u\n",
                    f->enabled, f->stage, pf_stage_name(f->stage), f->error, f->up);
}

/* The totals that are not one process's. */
static inline int pf_process_state_text(char *out, size_t capacity, const PfProcessFacts *f) {
    return snprintf(out, capacity,
             "processes live=%u most=%u limit=%u created=%u failed=%u died=%u ended=%u stuck=%u refused=%u create_us_last=%llu "
             "create_us_max=%llu create_error=%d exit_notices=%u\n"
             "user calls=%u calls_max=%u owner_ends=%u timeouts=%u dma_uncertain=%u\n"
             "forward samples=%llu invoke_us_last=%llu invoke_us_min=%llu invoke_us_max=%llu\n"
             "transfer copied_in=%llu copied_out=%llu mapped=%llu invoke_traces=%llu\n",
             f->live, f->most, f->limit, f->created, f->failed, f->died, f->ended, f->stuck, f->refused,
             (unsigned long long)f->create_us_last, (unsigned long long)f->create_us_max, f->create_error, f->exit_notices,
             f->calls, f->calls_max, f->owner_ends, f->timeouts, f->dma_uncertain,
             (unsigned long long)f->times.samples, (unsigned long long)f->times.last, (unsigned long long)f->times.minimum,
             (unsigned long long)f->times.maximum, (unsigned long long)f->copied_in, (unsigned long long)f->copied_out,
             (unsigned long long)f->mapped, (unsigned long long)f->invoke_traces);
}
static inline int pf_serve_state_text(char *out, size_t capacity, const PfServeCounts *n) {
    return snprintf(out, capacity,
             "serve calls=%u opens=%u missing=%u reads=%u refused=%u unknown=%u bytes=%llu note=\"%s\"\n"
             "reverse unknown_call=%u handle=%#x method=%u file_maps=%u file_map_fallbacks=%u file_unmaps=%u "
             "file_unmaps_kept=%u\n",
             n->calls, n->opens, n->missing, n->reads, n->refused, n->unknown, (unsigned long long)n->bytes, n->note,
             n->unknown_call, n->unknown_handle, n->unknown_method, n->file_maps, n->file_map_fallbacks, n->file_unmaps,
             n->file_unmaps_kept);
}
/* One line of machdep.piano_fastrpc_processes. */
static inline int pf_process_line_text(char *out, size_t capacity, const PfProcessLine *p) {
    return snprintf(out, capacity,
             "process id=%u state=%s calls=%u timeouts=%u waiting=%u next2_parked=%u reverse_calls=%u pool base=%#llx "
             "used=%#llx high=%#llx failed=%u file_zone used=%#llx high=%#llx failed=%u\n",
             p->id, p->state, p->calls, p->timeouts, p->waiting, p->next2_parked, p->reverse_calls,
             (unsigned long long)p->base, (unsigned long long)p->pool_used, (unsigned long long)p->pool_high, p->pool_failed,
             (unsigned long long)p->files_used, (unsigned long long)p->files_high, p->files_failed);
}
/* The shell file as the next process start would find it. */
static inline int pf_shell_state_text(char *out, size_t capacity, int error, uint64_t bytes) {
    return snprintf(out, capacity, "shell error=%d bytes=%llu\n", error, (unsigned long long)bytes);
}

/* PianoCdsp's edge to the DSP (PianoCdspGlinkStats). */
static inline int pf_transport_state_text(char *out, size_t capacity, unsigned requested, unsigned armed,
                                          unsigned long long wakes, unsigned long long fallbacks) {
    return snprintf(out, capacity, "glink irq_requested=%u irq_armed=%u irq_wakes=%llu poll_fallbacks=%llu\n",
                    requested, armed, wakes, fallbacks);
}

/* The DSP's memory (PianoFastrpcDma.cpp): the wired bytes (the arenas included) against their limit, the refusals and how many
   of them found no free run of addresses, the 2 MiB address blocks in use, and the faults with the last one's registers. */
typedef struct {
    uint64_t bytes, high, limit;
    uint64_t failed, no_address, maps, unmaps, faults, fault_address;
    unsigned blocks, bank, banks, fsr, fsynr0;
    unsigned translating;                  /* the compute banks are ours and on */
} PfDmaFacts;

/* The state's last two lines. faults=0 means that the DSP touched only mapped pages since the boot. */
static inline int pf_dma_state_text(char *out, size_t capacity, const PfDmaFacts *f) {
    if (!f->translating) return snprintf(out, capacity, "dma off\n");
    return snprintf(out, capacity,
             "dma bytes=%llu high=%llu limit=%llu failed=%llu no_address=%llu maps=%llu unmaps=%llu blocks=%u\n"
             "smmu bank=%u banks=%u faults=%llu fsr=%#x fsynr0=%#x fault_address=%#llx\n",
             (unsigned long long)f->bytes, (unsigned long long)f->high, (unsigned long long)f->limit,
             (unsigned long long)f->failed, (unsigned long long)f->no_address,
             (unsigned long long)f->maps, (unsigned long long)f->unmaps, f->blocks,
             f->bank, f->banks, (unsigned long long)f->faults, f->fsr, f->fsynr0, (unsigned long long)f->fault_address);
}

/* machdep.piano_fastrpc_ready (world readable): exactly one line, "stage=<int> (<stage name>) up=<0|1>
   error=<int>". Returns snprintf's would-be count. */
static inline int pf_ready_text(char *out, size_t capacity, int stage, int error, unsigned up) {
    return snprintf(out, capacity, "stage=%d (%s) up=%u error=%d",
                    stage, pf_stage_name(stage), up ? 1u : 0u, error);
}

#ifdef __cplusplus
}
#endif
#endif /* PIANO_FASTRPC_SYSCTL_TEXT_H */