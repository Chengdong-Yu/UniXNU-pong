// SPDX-License-Identifier: BSD-2-Clause-Patent
// The DSP processes, their clients and every message between them (PianoFastrpcProcess.h, PianoFastrpcUser.h).
//
// Locks: a client's own lock covers its buffer table and its process pointer, and is held while its process starts or ends
// but dropped for DSP buffer requests and invokes. gBigLock covers everything else: the messages, the
// processes, the pools. It is taken after a client's lock, and nothing is sent, allocated or freed while it is held.
//
// When memory may go back: the DSP can reach a process's arena, its heap and its client's registered buffers until it has
// answered INIT_RELEASE. Its root process answers that one always, also for an id it no longer knows, and only after it has
// ended the process and written back and dropped the cache lines of the bank (CDSP.HT.3.1-00833, 0xf0127eb0). So the
// answer is the one proof there is, and a process without it keeps its id and its memory ("stuck"). The worker finishes it
// when the answer comes late, or asks again after the DSP restarted. A message that a caller stopped waiting for keeps its
// payload and its mapped buffers until its own late answer or until the end of the process, as Linux's contexts do.
//
// What no client can take from another: a process lives by its thread's calls into it (the listener) and ends by its
// INIT_RELEASE, and there is one of each at a time. Both have a place of their own in everything a message needs:
//                  the object   the message id    the thread id                          the payload
//   thread's call  PfProcess    PF_CLIENTS + id   0 of its process                       a page of its arena
//   INIT_RELEASE   PfProcess    id                kReleaseSlots of the DSP's root        a page per id of the driver's arena
// So neither can meet a full table or a full arena. Of the other messages only the clients' calls can be many: they leave
// the last kRequests ids to the requests, of which each process has two at most.
// The host tests build this file against tests/process_shim.h, where a fake DSP answers on threads of its own.
#include "PianoFastrpcProcess.h"
#ifdef PF_PROCESS_HOST_TEST
#include "tests/process_shim.h"
#else
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <sys/proc.h>
extern "C" boolean_t thread_should_abort(thread_t);   // the kernel's (kern/sched_prim.c), not in the KPI headers
static inline void dmaBarrier() {__asm__ volatile("dsb sy" ::: "memory");}
#include "PianoFastrpcDma.h"
#endif
#include <string.h>
#include <sys/errno.h>
extern "C" {
#include "PianoCdspGlink.h"
}
#include "PianoFastrpcFiles.h"
#include "PianoFastrpcPool.h"
#include "PianoFastrpcReply.h"
#include "PianoFastrpcInline.h"

namespace {
constexpr uint32_t kMaxArgs = PF_INVOKE_MAX_ARGS;
constexpr uint32_t kInvokeMs = PF_UC_INVOKE_MS;       // the driver's own requests and the listener's registration
constexpr uint32_t kSliceMs = 500;                    // a client's wait looks at its owner between these
constexpr uint32_t kFileChunk = 4096;
constexpr uint32_t kPauseMs = 500;                    // before a message that was not sent goes again
constexpr uint32_t kRequests = 2 * PF_CLIENTS + 1;    // to the DSP's root process: a process's thread, its client; capabilities
constexpr uint32_t kLastId = 255;
constexpr uint64_t kReleaseSlots = ~0ull << (PF_TID_SLOTS - PF_CLIENTS);
static_assert(PF_UC_BUFFERS == 64);  // one bit per handle in the indirect ownership mask
static_assert(PF_SERVE_MAP_FD_BASE > PF_UC_BUFFERS);
static_assert(PF_IOVA_BASE + PF_IOVA_BYTES <= 1ull << PF_DSP_ADDR_BITS);

// The listener registration's wire scratch, off the 16 KiB kernel stack.
struct PfListenScratch {
    uint8_t primIn[8], primOut[8], error[PF_SERVE_ERROR_BYTES], closeIn[8], closeOut[4];
    PfWireArg args[4];
};

enum PfMessageKind : uint8_t {PF_MESSAGE_CALL, PF_MESSAGE_CREATE, PF_MESSAGE_THREAD, PF_MESSAGE_RELEASE};
inline bool hasPlace(PfMessageKind kind) {return kind == PF_MESSAGE_THREAD || kind == PF_MESSAGE_RELEASE;}

struct PfMessage {
    PfReply reply;
    int32_t ended;               // the errno that ends the wait without an answer
    PfMessageKind kind;
    bool driver;                 // for the DSP's root process: neither its client nor the end of the process ends the wait
    bool dispatching;            // past the last locked check before GLINK, including a synchronous response
    bool sent;
    bool late;                   // its caller has left. The DSP may still use the pages
    uint32_t id, slot;
    uint64_t offset, bytes;      // the payload in memory()'s pool
    struct PfProcess *process;   // whom it is about (a reference)
    PfMessage *next;             // gAnsweredLate
    // Direct arguments and imports the DSP can address indirectly through MEM_MAP.
    PfBufferMemory *pins[kMaxArgs + PF_UC_BUFFERS];
    unsigned pinCount;
    bool cached;                // WC-only calls need no cache work on either side of the send
    bool returning;             // counted until all cache work ends, even after leaving the table
    void pin(PfBufferMemory *memory) {
        for (unsigned i = 0; i < pinCount; ++i) if (pins[i] == memory) return;
        memory->retain();
        cached |= memory->isImport();
        pins[pinCount++] = memory;
    }
    void returnToCpu();
};

struct PfProcess {
    PfProcess *next;             // gProcesses: from its creation until the DSP confirmed its end
    uint32_t refs;               // the list, the client, the listener thread, every message
    uint32_t id;                 // the DSP's client id; 0: the DSP's root process, which takes the driver's own requests
    int32_t error;               // 0: takes messages; else what its callers get
    int32_t startError;
    uint32_t busy;               // messages on their way to the DSP, and the driver's own requests until they are answered
    uint32_t handoffs;           // imports being cleaned, on the DSP, or awaiting CPU invalidation
    uint64_t tidSlots;           // of the messages to this process
    uint32_t calls, timeouts, waiting;
    bool listed, ready, failed;  // failed: the start did not work; its thread says so once it is done
    bool created, createOpen;    // INIT_CREATE was sent, and is not answered yet
    bool ending;                 // no longer its client's
    bool releasing;              // INIT_RELEASE went to the DSP, on this channel
    bool stuck;                  // the worker finishes the end
    uint64_t askAt;              // when the worker asks again, after an INIT_RELEASE that was not sent
    bool gone;                   // the DSP confirmed the end
    bool next2Parked;
    unsigned bank;               // the compute-cb bank (0..PF_CLIENTS-1) and its CB reg (DSP address bits 63:32)
    uint32_t cb;
    PfBufferMemory *arena;
    uint8_t *view;               // the arena in the kernel
    PfArena zones;
    uint64_t placeOffset;        // the page for its thread's calls; the root process's: those for every id's INIT_RELEASE
    PfBufferMemory *held[PF_UC_BUFFERS];  // buffers of its client that it had registered, by handle
    // the listener thread's own
    uint8_t *shadow;             // PF_SERVE_SHADOW_BYTES for the calls, kFileChunk to copy files
    uint64_t serveOffset;
    uint32_t failures;           // NEXT2 that the DSP refused, in a row
    PfServe serve;
    PfCall call;
    PfListenScratch listen;
    PfServeCounts counts;        // of serve, for the state's reader
    PfMessage own, release;      // its thread's call, and INIT_RELEASE
};

struct PfBuffer {
    PfBufferMemory *memory;
    uint64_t remoteVa, remoteBytes;  // MMAP: the DSP's address of it, and the length asked for
    uint64_t mapVa, mapBytes;        // MEM_MAP: the DSP's answer, and the length registered
    bool registered;                 // the DSP process may reach it. The end of the process ends that
};
} // namespace

struct PfClient {
    IOLock *lock;
    bool closed;
    int32_t mapping;             // handle in a client map/unmap transaction, or zero
    int bank;                    // compute-cb bank held by the client (-1 before its first allocation/process)
    PfProcess *process;
    PfBuffer buffers[PF_UC_BUFFERS];
};

namespace {
IOLock *gBigLock, *gSendLock;
uint32_t gBankUsers;             // bits of the compute-cb banks held by clients (under gBigLock)
PfProcess *gProcesses;
PfProcess *gRoot;
PfMessage *gMessages[256];       // by the id in the context word; 0 is none
PfMessage *gAnsweredLate;        // the worker frees them. Also what it sleeps on
PfProcessFacts gFacts;           // the counters; pf_process_facts() adds what the processes hold
uint32_t gCapabilities[PF_DSP_ATTRIBUTE_COUNT];
bool gCapabilitiesKnown, gAsking;
uint32_t gAnswers;               // of the capability queries so far. Also what their askers sleep on
int gAskError;                   // the last one's
bool gChannelUp;                 // the channel takes messages
bool gServing, gStopping;        // clients are served: the channel is up
bool gTrace;
constexpr size_t kChannelStorageBytes = 2 * 4096;
uint8_t *gChannelStorage;        // allocated once: GLINK can still have a queued OPEN or CLOSE when the worker exits

uint64_t dspAddress(const PfProcess *p, uint64_t iova) {return pf_dsp_addr(p->cb, iova);}
uint64_t arenaDsp(const PfProcess *p, uint64_t offset) {return dspAddress(p, p->zones.payloads.base + offset);}
// A detached process keeps its bank through the last CPU invalidation, even for its original client.
bool bankPendingLocked(const PfClient *client) {
    for (const PfProcess *p = gProcesses; p; p = p->next)
        if (p != client->process && p->bank == (unsigned)client->bank) return true;
    return false;
}
// gBigLock is held. Gives the client the lowest free compute-cb bank; EBUSY when all installed banks are held.
int bankForLocked(PfClient *client, unsigned *out) {
    if (client->bank >= 0 && bankPendingLocked(client)) return EBUSY;
    if (client->bank < 0) {
        int found = -1;
        // A closed client's process can still be waiting for INIT_RELEASE.
        uint32_t busy = gBankUsers;
        for (const PfProcess *p = gProcesses; p; p = p->next) busy |= 1u << p->bank;
        const unsigned banks = pf_dma_bank_count();
        for (unsigned b = 0; b < banks; ++b)
            if (!(busy & (1u << b))) {found = (int)b; gBankUsers |= 1u << b; break;}
        if (found < 0) return EBUSY;
        client->bank = found;
    }
    *out = (unsigned)client->bank;
    return 0;
}
uint64_t deadlineIn(uint32_t milliseconds) {
    uint64_t deadline;
    clock_interval_to_deadline(milliseconds, kMillisecondScale, &deadline);
    return deadline;
}
uint64_t microsecondsSince(uint64_t start) {
    uint64_t ns;
    absolutetime_to_nanoseconds(mach_absolute_time() - start, &ns);
    return ns / 1000;
}
// The calling thread's process is exiting, or the thread itself is being terminated (a full thread_abort, not a signal's
// safe one): nobody is left to take the answer.
bool ownerGone() {return thread_should_abort(current_thread()) || proc_exiting(current_proc());}

// ---- memory ----
// A span of one of a process's zones; pages of a new arena are zero already.
int64_t takeSpan(PfProcess *p, PfPool &zone, uint64_t bytes, uint64_t *rounded) {
    IOLockLock(gBigLock);
    const int64_t offset = pf_pool_alloc(&zone, bytes, rounded);
    IOLockUnlock(gBigLock);
    if (offset >= 0) pf_dma_zero(p->view + offset, *rounded);
    return offset;
}
void freeSpan(PfPool &zone, uint64_t offset, uint64_t bytes) {
    IOLockLock(gBigLock);
    pf_pool_free(&zone, offset, bytes);
    IOLockUnlock(gBigLock);
}
bool makeArena(PfProcess *p, uint64_t bytes, uint64_t fileBytes) {
    PfBufferMemory *const arena = PfBufferMemory::make(bytes, true, p->bank);
    uint8_t *const view = arena ? static_cast<uint8_t *>(arena->getBytesNoCopy()) : nullptr;
    if (!view) {
        if (arena) arena->release();
        return false;
    }
    IOLockLock(gBigLock);
    p->arena = arena;
    p->view = view;
    pf_arena_init(&p->zones, arena->iova, arena->bytes(), fileBytes);
    IOLockUnlock(gBigLock);
    return true;
}

// The last reference: the DSP confirmed the end, and no thread of ours is in the process any more.
void destroyProcess(PfProcess *p) {
    pf_serve_close(&p->serve);
    const PfServeCounts counts = pf_serve_counts(&p->serve);
    IOLockLock(gBigLock);
    pf_serve_counts_add(&gFacts.serve, &counts);
    IOLockUnlock(gBigLock);
    for (PfBufferMemory *memory : p->held) if (memory) memory->release();
    if (p->arena) p->arena->release();
    if (p->shadow) IOFreeData(p->shadow, PF_SERVE_SHADOW_BYTES + kFileChunk);
    IOFreeType(p, PfProcess);
}
void releaseReference(PfProcess *p) {
    IOLockLock(gBigLock);
    const bool last = !--p->refs;
    IOLockUnlock(gBigLock);
    if (last) destroyProcess(p);
}

// ---- messages ----
// The end of a process must reach the DSP however full its arena is, so that payload is the driver's.
PfProcess *memory(const PfMessage *m) {return m->kind == PF_MESSAGE_RELEASE ? gRoot : m->process;}
PfProcess *receiver(const PfMessage *m) {return m->driver ? gRoot : m->process;}

void leaveBusyLocked(PfProcess *p) {
    if (!--p->busy) IOLockWakeup(gBigLock, &p->busy, false);
}
void wakeWorkerLocked() {IOLockWakeup(gBigLock, &gAnsweredLate, false);}

PfMessage *newMessage(PfProcess *p, PfMessageKind kind) {
    if (!hasPlace(kind)) return static_cast<PfMessage *>(IOMallocType(PfMessage));
    // The last use is over. The thread makes no call after one without an answer; INIT_RELEASE goes again only when it was
    // not sent, or after forgetOldChannelLocked, and the worker frees before it asks.
    PfMessage &m = kind == PF_MESSAGE_THREAD ? p->own : p->release;
    m = {};
    return &m;
}
void deleteMessage(PfMessage *m) {
    if (!hasPlace(m->kind)) IOFreeType(m, PfMessage);
}
void PfMessage::returnToCpu() {
    if (!returning) return;
    if (sent) for (unsigned i = 0; i < pinCount; ++i) pins[i]->invalidateForCpu();
    IOLockLock(gBigLock);
    if (!--process->handoffs) IOLockWakeup(gBigLock, &process->handoffs, false);
    IOLockUnlock(gBigLock);
}
// The message has left the table and nobody waits for it: everything it held goes back.
void freeMessage(PfMessage *m) {
    PfProcess *const p = m->process;
    // A timeout does not transfer ownership. For a late call this runs only after a reply or confirmed process end.
    if (m->late) m->returnToCpu();
    if (!hasPlace(m->kind)) freeSpan(memory(m)->zones.payloads, m->offset, m->bytes);
    for (unsigned i = 0; i < m->pinCount; ++i) m->pins[i]->release();
    deleteMessage(m);
    releaseReference(p);
}
void leaveTableLocked(PfMessage *m) {
    if (gMessages[m->id] != m) return;   // the end of its process took it out already
    gMessages[m->id] = nullptr;
    receiver(m)->tidSlots &= ~(1ull << m->slot);
}

void endMessageLocked(PfMessage *m, int error) {
    if (m->late || m->reply.done || m->ended) return;
    m->ended = error;
    IOLockWakeup(gBigLock, m, false);
}
// GLINK remains open at idle. Publish transitions under the same lock that orders readiness and death.
void publishClientsLocked() {
    unsigned live = 0;
    for (const PfProcess *q = gProcesses; q; q = q->next) live += q->ready && !q->error;
    if (live > gFacts.most) gFacts.most = live;
    piano_cdsp_glink_fastrpc_clients(live);
}

// From here on the process takes no message, and no call into it goes on waiting.
void failProcessLocked(PfProcess *p, int error) {
    if (!p->error) {
        p->error = error;
        if (p->ready) publishClientsLocked();
    }
    for (PfMessage *m : gMessages) if (m && m->process == p && !m->driver) endMessageLocked(m, p->error);
}
void loseChannelLocked() {
    if (!gChannelUp) return;
    gChannelUp = gServing = gCapabilitiesKnown = false;
    for (PfMessage *m : gMessages) if (m) endMessageLocked(m, m->driver ? EPIPE : ECONNRESET);
    for (PfProcess *p = gProcesses; p; p = p->next) failProcessLocked(p, ECONNRESET);
    wakeWorkerLocked();
}

// Only user calls and map requests need these. Keep driver calls' stack frames small.
struct PfCallBuffers {
    PfClient *client;
    const PfKernArg *args;
    PfBufferMemory *mapping;    // map/unmap requests name the buffer inside the payload
    uint64_t indirect = 0;      // caller-declared MEM_MAP handles referenced by opaque arguments
};
struct PfCallRules {
    PfMessageKind kind = PF_MESSAGE_CALL;
    bool driver = false;                 // a request to the DSP's root process
    uint32_t timeoutMs = kInvokeMs;      // 0: none
    const PfCallBuffers *buffers = nullptr;
    PfClient *client() const {return buffers ? buffers->client : nullptr;}
};

// Everything the message needs, or an errno with nothing taken: EBUSY and ENOMEM can only meet a message without a place.
int enterTable(PfMessage *m, uint64_t bytes, bool client) {
    static uint32_t sequence;
    PfProcess *const p = m->process;
    PfProcess *const to = receiver(m);
    IOLockLock(gBigLock);
    int rc = m->kind != PF_MESSAGE_RELEASE && p->error ? p->error : gChannelUp ? 0 : EPIPE;
    const bool place = hasPlace(m->kind), release = m->kind == PF_MESSAGE_RELEASE;
    const uint32_t last = client ? kLastId - kRequests : kLastId;
    uint32_t id = release ? p->id : place ? PF_CLIENTS + p->id : 2 * PF_CLIENTS + 1;
    if (!place) while (id < last && gMessages[id]) ++id;
    const uint64_t slots = to->tidSlots | (place ? 0 : m->driver ? kReleaseSlots : 1);
    const uint32_t slot = ~slots ? (uint32_t)__builtin_ctzll(~slots) : PF_TID_SLOTS;
    if (!rc && (gMessages[id] || slot == PF_TID_SLOTS)) rc = EBUSY;
    int64_t offset = -1;
    if (place) {
        offset = (int64_t)(release ? gRoot->placeOffset + (p->id - 1) * PF_POOL_ALIGN : p->placeOffset);
        m->bytes = PF_POOL_ALIGN;
    } else if (!rc) {
        offset = pf_pool_alloc(&p->zones.payloads, bytes, &m->bytes);
        if (offset < 0) rc = ENOMEM;
    }
    if (!rc) {
        if (!++sequence) sequence = 1;
        m->id = id;
        m->slot = slot;
        m->offset = (uint64_t)offset;
        m->reply.context = pf_ctx_make(id, sequence, PF_USER_PD);
        to->tidSlots |= 1ull << slot;
        gMessages[id] = m;
        ++p->refs;
        // A user copy can fault. Its message owns a process reference and its span, but teardown
        // need only drain actual sends. failProcessLocked cancels any still building their payload.
        if (m->driver) ++p->busy;
        if (m->kind == PF_MESSAGE_CREATE) p->created = p->createOpen = true;
        if (release) p->releasing = true;
    }
    IOLockUnlock(gBigLock);
    return rc;
}

// Builds the payload and sends the message; an errno says that it was not sent and has left nothing with the DSP.
int sendMessage(PfMessage *m, uint32_t handle, uint32_t sc, PfWireArg *args, uint32_t n, const PfKernArg *user) {
    PfProcess *const from = memory(m);
    uint8_t *const payload = from->view + m->offset;
    const uint64_t address = arenaDsp(from, m->offset);
    const int64_t used = user ? pf_wire_layout(payload, m->bytes, address, args, n, sc)
                              : pf_wire_build(payload, m->bytes, address, args, n, sc);
    if (used < 0) return EINVAL;
    for (uint32_t i = 0; user && i < n; ++i) {
        if (args[i].mapped || args[i].output || !args[i].length) continue;
        const int rc = user[i].transfer(const_cast<void *>(args[i].bytes));
        if (rc) return rc;
    }
    pf_dma_zero(payload + used, m->bytes - (uint64_t)used);  // page tail, after the builder filled metadata, gaps and body
    uint8_t wire[PF_MSG_BYTES];
    const uint32_t to = m->driver ? 0 : m->process->id;
    pf_msg_pack(wire, to, pf_wire_tid(to, m->slot), m->reply.context, handle, sc, address,
                pf_page_span(address, (uint64_t)used));
    if (gTrace)
        pf_say("invoke: client %u handle %u sc %#x ctx %llx payload +%#llx/%llu", m->process->id, handle, sc,
               (unsigned long long)m->reply.context, (unsigned long long)m->offset, (unsigned long long)used);
    // All potentially faulting user reads are done. Finish cleaning before publishing even an output buffer:
    // a dirty CPU line must never evict over the DSP's stores.
    if (m->cached) {
        IOLockLock(gBigLock);
        const int cancelled = m->ended;
        if (!cancelled) {
            ++m->process->handoffs;
            m->returning = true;
        }
        IOLockUnlock(gBigLock);
        if (cancelled) return cancelled;
        for (unsigned i = 0; i < m->pinCount; ++i) m->pins[i]->cleanForDsp();
    }
    // One barrier per ownership change covers the whole payload: it is written before its address is published, and read
    // after the answer arrived.
    dmaBarrier();
    // One sender at a time: the bridge has eight slots, and "no slot" would read like "no DSP". A message that has ended
    // already must not go: the DSP can have restarted since, and its new processes have the old ones' ids.
    IOLockLock(gSendLock);
    IOLockLock(gBigLock);
    if (gTrace) ++gFacts.invoke_traces;
    const int ended = m->ended;
    if (!ended) {
        m->dispatching = true;
        if (!m->driver) ++m->process->busy;
    }
    IOLockUnlock(gBigLock);
    const int rc = ended ? 0 : piano_cdsp_glink_send(PF_CHANNEL_NAME, wire, PF_MSG_BYTES);
    IOLockUnlock(gSendLock);
    if (ended) return ended;
    if (rc == -2 && !piano_cdsp_glink_up()) {
        IOLockLock(gBigLock);
        loseChannelLocked();
        IOLockUnlock(gBigLock);
    }
    return rc == -2 ? EPIPE : rc ? EIO : 0;
}

// gBigLock is held; the sleeps drop it.
int waitLocked(PfMessage *m, const PfCallRules &rules) {
    const bool finite = rules.timeoutMs != 0;
    const uint64_t deadline = finite ? deadlineIn(rules.timeoutMs) : 0;
    return m->reply.wait([m] {return m->ended;}, [&] {
        if (!rules.client()) {
            if (finite) return IOLockSleepDeadline(gBigLock, m, deadline, THREAD_UNINT) == THREAD_TIMED_OUT;
            IOLockSleep(gBigLock, m, THREAD_UNINT);
            return false;
        }
        const int woke = IOLockSleepDeadline(gBigLock, m, pf_wait_slice_deadline(deadlineIn(kSliceMs), finite, deadline),
                                             THREAD_INTERRUPTIBLE);
        const PfSliceWake wake = woke == THREAD_TIMED_OUT ? PF_SLICE_TIMED_OUT :
                                 woke == THREAD_INTERRUPTED ? PF_SLICE_INTERRUPTED : PF_SLICE_WOKEN;
        if (pf_wait_slice_ends(wake, wake != PF_SLICE_WOKEN && ownerGone())) {
            ++gFacts.owner_ends;
            m->ended = EINTR;
        }
        return finite && mach_absolute_time() >= deadline;
    });
}

// Sends one message and waits for its answer. 0: the DSP answered and *status is its word. Else an errno; ETIMEDOUT, EPIPE,
// ECONNRESET and EINTR can also mean that the DSP has the message and works on it.
int invoke(PfProcess *p, uint32_t handle, uint32_t sc, PfWireArg *args, uint32_t n, const PfCallRules &rules, int32_t *status) {
    static PfWireArg none;
    if (n > kMaxArgs) return EINVAL;
    uint64_t need = (uint64_t)n * 40 + 8ull * PF_FDLIST_MAX + 4ull * PF_CRCLIST_MAX + 4 + PF_ALIGN;
    for (uint32_t i = 0; i < n; ++i) {
        if (args[i].mapped && (args[i].dsp_addr >> 32) != p->cb) return EINVAL;
        if (!args[i].mapped && args[i].length) need += PF_ALIGN + args[i].length;
    }
    PfMessage *m = newMessage(p, rules.kind);
    if (!m) return ENOMEM;
    m->process = p;
    m->kind = rules.kind;
    m->driver = rules.driver;
    PfClient *const client = rules.client();
    const PfKernArg *const user = rules.buffers ? rules.buffers->args : nullptr;
    int rc = enterTable(m, need, client != nullptr);
    if (rc) {deleteMessage(m); return rc;}
    for (uint32_t i = 0; user && i < n; ++i)
        if (user[i].memory) m->pin(static_cast<PfBufferMemory *>(user[i].memory));
    if (rules.buffers && rules.buffers->mapping) m->pin(rules.buffers->mapping);
    if (client && rules.buffers->indirect) {
        // Inline bytes are opaque. Only the caller knows which registrations this call will access.
        IOLockLock(client->lock);
        if (client->process != p) rc = ECONNRESET;
        for (uint64_t bits = rules.buffers->indirect; !rc && bits; bits &= bits - 1) {
            const unsigned index = (unsigned)__builtin_ctzll(bits);
            const PfBuffer &b = client->buffers[index];
            if (client->mapping == (int32_t)index + 1) rc = EBUSY;
            else if (!b.mapBytes) rc = EINVAL;
            else m->pin(b.memory);
        }
        IOLockUnlock(client->lock);
    }
    if (!rc) rc = sendMessage(m, handle, sc, n ? args : &none, n, user);

    IOLockLock(gBigLock);
    m->sent = !rc;
    if (!m->driver && m->dispatching) leaveBusyLocked(p);
    if (!rc) {
        ++p->waiting;
        rc = waitLocked(m, rules);
        --p->waiting;
    }
    if (m->driver) leaveBusyLocked(p);
    ++p->calls;
    // A local descriptor failure is not a DSP timeout or a reason to touch the bank fault registers.
    const bool transportError = rc && (!rules.client() || m->dispatching || m->ended);
    if (transportError && rc == ETIMEDOUT) {++p->timeouts; ++gFacts.timeouts;}
    const uint64_t context = m->reply.context;
    const int32_t value = m->reply.value;
    // The driver's own payloads go with the channel, as Linux's do. All others wait for the proof of the process's end.
    const bool keep = m->sent && !m->reply.done && !p->gone && !(rc == EPIPE && memory(m) == gRoot);
    if (m->kind == PF_MESSAGE_CREATE && !(keep && rc == ETIMEDOUT)) p->createOpen = false;
    if (m->kind == PF_MESSAGE_CREATE && !m->sent) p->created = false;
    if (m->kind == PF_MESSAGE_RELEASE && !m->sent) p->releasing = false;
    if (keep) m->late = true;
    else leaveTableLocked(m);
    IOLockUnlock(gBigLock);

    // Invalidate before even inline copyout, which can alias the caller's imported pages.
    if (!keep) m->returnToCpu();
    if (!rc) {
        dmaBarrier();
        // The span remains ours until freeMessage. Use only the saved kernel slots, never DSP-returned pointers.
        if (user) {
            for (uint32_t i = 0; !rc && i < n; ++i) {
                if (!args[i].mapped && args[i].output && args[i].length)
                    rc = user[i].transfer(const_cast<void *>(args[i].bytes));
            }
        } else pf_wire_read_outputs(memory(m)->view + m->offset, n ? args : &none, n);
        *status = value;
    }
    if (!keep) freeMessage(m);      // a kept one is the table's: its late answer can have freed it already
    if (transportError) {
        pf_say("invoke: error %d: client %u handle %u sc %#x ctx %llx%s", rc, p->id, handle, sc,
               (unsigned long long)context, keep ? " (its memory waits for the late answer)" : "");
        pf_dma_check_fault();
    }
    return rc;
}
// The driver's request about a process, to the DSP's root process.
int request(PfProcess *p, uint32_t sc, PfWireArg *args, uint32_t n, int32_t *status) {
    PfCallRules rules;
    rules.driver = true;
    return invoke(p, PF_INIT_HANDLE, sc, args, n, rules, status);
}
// The message did not go: there was no room for it, or the bridge did not take it within its 2 s. It can go again.
bool notSent(int rc) {return rc == EIO || rc == EBUSY || rc == ENOMEM;}
// After a request with this result the DSP may have done what was asked.
bool uncertain(int rc) {return rc == ETIMEDOUT || rc == EPIPE;}

// ---- PianoCdsp's DSP thread ----
void channelState(void *, int up) {
    IOLockLock(gBigLock);
    if (up) {
        gChannelUp = true;
        IOLockWakeup(gBigLock, &gChannelUp, false);
    } else {
        loseChannelLocked();
    }
    IOLockUnlock(gBigLock);
    pf_say("FastRPC GLINK channel %s", up ? "open" : "closed");
}

// Only the full context of a message, including its sequence, can answer it.
void receiveResponse(void *, const uint8_t *data, uint32_t length) {
    if (length < PF_RSP_BYTES) return;
    uint64_t context;
    int32_t value;
    pf_rsp_parse(data, &context, &value);
    IOLockLock(gBigLock);
    PfMessage *const m = gMessages[pf_ctx_id(context)];
    if (context == PF_CTX_SENTINEL) {
        ++gFacts.exit_notices;
    } else if (m && m->late && m->reply.context == context) {
        // The caller has left. This thread must not free memory: the worker does.
        PfProcess *const p = m->process;
        if (m->kind == PF_MESSAGE_CREATE) p->createOpen = false;
        if (m->kind == PF_MESSAGE_RELEASE && !value) p->gone = true;
        leaveTableLocked(m);
        m->next = gAnsweredLate;
        gAnsweredLate = m;
        wakeWorkerLocked();
    } else if (m && m->dispatching && m->reply.complete(context, value)) {
        IOLockWakeup(gBigLock, m, false);
    }
    IOLockUnlock(gBigLock);
}

// ---- the file service's backend; the context is the process ----
PfProcess *processOf(void *context) {return static_cast<PfProcess *>(context);}

// Each reverse heap request is a buffer of its own.
PfHeapMap *heapAlloc(void *context, uint64_t bytes) {
    auto *span = static_cast<PfHeapMap *>(IOMallocType(PfHeapMap));
    if (!span) return nullptr;
    PfProcess *const p = processOf(context);
    PfBufferMemory *const memory = PfBufferMemory::make(bytes, false, p ? p->bank : 0);
    if (memory) {
        *span = {nullptr, memory, memory->iova, memory->bytes(), 0, 0};
        return span;
    }
    pf_say("apps_mem.request_map64: no memory for %llu bytes", (unsigned long long)bytes);
    IOFreeType(span, PfHeapMap);
    return nullptr;
}
void heapFree(void *, PfHeapMap *span) {
    static_cast<PfBufferMemory *>(span->memory)->release();
    IOFreeType(span, PfHeapMap);
}
PfHeapMapResult heapMap(void *context, PfHeapMap *span) {
    PfProcess *const p = processOf(context);
    uint8_t req[24], pages[16], rsp[8] = {};
    PfWireArg args[3];
    int32_t status = 0;
    const uint32_t sc = pf_mmap_build(req, pages, rsp, args, p->id, PF_MMAP_ADD_PAGES,
                                      static_cast<PfBufferMemory *>(span->memory)->dsp(), span->bytes);
    const int rc = request(p, sc, args, 3, &status);
    if (uncertain(rc)) return PF_HEAP_UNCERTAIN;
    if (rc || status) return PF_HEAP_REJECTED;
    span->dsp_vaddr = pf_get64(rsp);
    if (!span->dsp_vaddr) return PF_HEAP_UNCERTAIN;  // success without an address may still have installed a mapping
    if (gTrace)
        pf_say("apps_mem.request_map64: client %u, %llu bytes at %#llx, dsp_vaddr %#llx", p->id,
               (unsigned long long)span->bytes, (unsigned long long)span->iova, (unsigned long long)span->dsp_vaddr);
    return PF_HEAP_MAPPED;
}
int heapUnmap(void *context, const PfHeapMap *span) {
    PfProcess *const p = processOf(context);
    uint8_t req[24];
    PfWireArg args[1];
    int32_t status = 0;
    const uint32_t sc = pf_munmap_build(req, args, p->id, span->dsp_vaddr, span->bytes);
    const int rc = request(p, sc, args, 1, &status);
    const int outcome = pf_unmap_outcome(rc, status);
    if (outcome == PF_UNMAP_KEPT)
        pf_say("apps_mem.request_unmap64 %#llx: client %u, transport %d, DSP %#x: kept until the process ends",
               (unsigned long long)span->dsp_vaddr, p->id, rc, (unsigned)status);
    return outcome;
}
const PfHeapOps gHeapOps = {heapAlloc, heapMap, heapUnmap, heapFree};

int fsOpen(void *, const char *path, void **file, uint64_t *size) {return pf_file_open(path, file, size);}
int fsRead(void *, void *file, uint64_t offset, uint8_t *to, uint32_t n) {return pf_file_read(file, offset, to, n);}
void fsClose(void *, void *file) {pf_file_close(file);}
const char *fsGetenv(void *, const char *name) {
    return !strcmp(name, "ADSP_LIBRARY_PATH") || !strcmp(name, "DSP_LIBRARY_PATH") ? pf_library_path() : nullptr;
}
void fsPrint(void *context, const char *bytes, uint32_t) {pf_say("dsp %u: %s", processOf(context)->id, bytes);}

int fsFileMap(void *context, int32_t fd, void *file, uint64_t size, uint64_t *offset, uint64_t *bytes, uint64_t *vaddr) {
    PfProcess *const p = processOf(context);
    const int64_t span = takeSpan(p, p->zones.files, size, bytes);   // zeroes the full rounded span
    if (span < 0) return PF_EUNSUPPORTED;
    *offset = (uint64_t)span;
    if (pf_filemap_copy(&p->serve.fs, file, size, p->view + span, p->shadow + PF_SERVE_SHADOW_BYTES, kFileChunk)) {
        freeSpan(p->zones.files, *offset, *bytes);
        return PF_EFAILED;
    }
    uint8_t req[32], pages[16], rsp[8] = {};
    PfWireArg args[4];
    int32_t status = 0;
    const uint32_t sc = pf_memmap_build(req, pages, rsp, args, p->id, fd, 0, PF_MAP_FD, 0, arenaDsp(p, *offset), *bytes);
    const int rc = request(p, sc, args, 4, &status);
    if (rc || status) {
        if (!uncertain(rc)) freeSpan(p->zones.files, *offset, *bytes);
        return notSent(rc) ? PF_EUNSUPPORTED : PF_EFAILED;      // the shell can use the stream calls instead
    }
    *vaddr = pf_get64(rsp);
    if (!*vaddr) return PF_EFAILED;      // an acknowledged map may still own the pages: they stay taken
    if (gTrace)
        pf_say("file map: client %u fd %d, %llu bytes at +%#llx", p->id, fd, (unsigned long long)*bytes,
               (unsigned long long)*offset);
    return PF_OK;
}

// The shell's fclose_fd (reverse method 35), served the way Android's apps_std_fclose_fd serves it: INIT_MEM_UNMAP goes out
// from the listener's thread and is acknowledged BEFORE the method-35 reply is returned in the next NEXT2. Only an
// acknowledged unmap gives the span back to the zone; anything else keeps it (the DSP may still own the pages).
// pad1 m187 (ANA/PROTO-ccai-fastrpc-040d): a parked "notice" variant could only be sent after the NEXT2 carrying the reply
// returned, which parks until the DSP's next reverse call, so the unmap never reached the DSP and the process exited at the
// module's close. No circular wait: the shell answered this exact INIT_MEM_UNMAP inside the dlopen on CDSP silicon
// (s36p13c, ctx b0101), and the same synchronous order passes on the ADSP (PianoSensors SensorsRpc.c, m187).
int fsFileUnmap(void *context, int32_t fd, uint64_t offset, uint64_t bytes, uint64_t vaddr) {
    PfProcess *const p = processOf(context);
    uint8_t req[24];
    PfWireArg args[1];
    int32_t status = 0;
    const uint32_t sc = pf_memunmap_build(req, args, p->id, fd, vaddr, pf_page_span(arenaDsp(p, offset), bytes));
    const int rc = request(p, sc, args, 1, &status);
    if (pf_unmap_outcome(rc, status) == PF_UNMAP_KEPT) {
        pf_say("INIT_MEM_UNMAP: client %u fd %d, transport %d, DSP %#x: kept until the process ends", p->id, fd, rc,
               (unsigned)status);
        return PF_UNMAP_KEPT;
    }
    freeSpan(p->zones.files, offset, bytes);
    return PF_UNMAP_RELEASED;
}

// ---- a process's thread. noinline: each step keeps its own frame under the kext's 384-byte limit ----
int loadShell(PfProcess *p, uint64_t *offset, uint64_t *bytes) {
    void *file = nullptr;
    int rc = pf_file_open(PF_DSPA_SHELL, &file, bytes);
    if (rc) {
        pf_say("shell: could not open %s (error %d)", PF_DSPA_SHELL, rc);
        return rc;
    }
    if (!*bytes || *bytes > PF_INIT_FILELEN_MAX) rc = EFBIG;
    constexpr uint64_t kShellAlign = 0x100000ull;
    uint64_t rounded = 0;
    const int64_t span = rc ? -1 : takeSpan(p, p->zones.payloads, *bytes + kShellAlign, &rounded);
    if (!rc && span < 0) rc = ENOMEM;
    const uint64_t aligned = rc ? 0 : (((uint64_t)span + kShellAlign - 1) & ~(kShellAlign - 1));
    for (uint64_t done = 0; !rc && done < *bytes;) {
        const uint32_t take = *bytes - done < PF_SERVE_SHADOW_BYTES ? (uint32_t)(*bytes - done) : PF_SERVE_SHADOW_BYTES;
        rc = pf_file_read(file, done, p->shadow, take);
        if (!rc) pf_dma_write(p->view + aligned + done, p->shadow, take);
        done += take;
    }
    pf_file_close(file);
    *offset = aligned;
    return rc;
}

// INIT_CREATE of an unsigned process: the shell and its init memory.
__attribute__((noinline)) int createOnDsp(PfProcess *p, uint64_t shell, uint64_t shellBytes) {
    // SM8475 (CDSP.HT.2.7) fastrpc_shell_unsigned_3 requires 1 MiB-aligned initmem with 2 MiB unsigned headroom (7 MiB).
    constexpr uint64_t kInitAlign = 0x100000ull;
    constexpr uint64_t kUnsignedExtra = 0x200000ull;
    const uint64_t initBytes = pf_init_mem_bytes(shellBytes) + kUnsignedExtra;
    uint64_t rounded = 0;
    const int64_t init = takeSpan(p, p->zones.payloads, initBytes + kInitAlign, &rounded);
    if (init < 0) return ENOMEM;
    const uint64_t initOff = ((uint64_t)init + kInitAlign - 1) & ~(kInitAlign - 1);
    static const char name[] = "piano-fastrpc";
    const PfInitCreate in = {p->id, PF_MODE_UNSIGNED_MODULE, 0, name, arenaDsp(p, shell), shellBytes,
                             arenaDsp(p, initOff), initBytes};
    uint32_t sc = 0, method = 0;
    uint64_t address[1] = {0}, size[1] = {0};
    uint8_t req[24], pages[16];
    if (pf_init_create_plan(&in, &sc, address, size, req, &method)) return EINVAL;
    pf_put64(pages, address[0]);
    pf_put64(pages + 8, size[0]);
    PfWireArg args[4] = {
        {0, req, sizeof req, 0, 0},
        {0, name, sizeof name, 0, 0},
        {in.file_dsp, nullptr, shellBytes, 1, 0},
        {0, pages, sizeof pages, 0, 0},
    };
    PfCallRules rules;
    rules.kind = PF_MESSAGE_CREATE;
    rules.driver = true;
    int32_t status = 0;
    const int rc = invoke(p, PF_INIT_HANDLE, sc, args, 4, rules, &status);
    if (status) pf_say("INIT_CREATE: client %u refused by the DSP: %#x", p->id, (unsigned)status);
    return rc ? rc : status ? EIO : 0;
}

// The thread's call into its process: one at a time, and none after one that got no answer.
int call(PfProcess *p, uint32_t handle, uint32_t sc, PfWireArg *args, uint32_t n, int32_t *status, uint32_t timeoutMs = kInvokeMs) {
    PfCallRules rules;
    rules.kind = PF_MESSAGE_THREAD;
    rules.timeoutMs = timeoutMs;
    return invoke(p, handle, sc, args, n, rules, status);
}
// The listener registration (remotectl open "adsp_default_listener", register, close, init2), the sensors' order.
int registerListener(PfProcess *p) {
    static const char name[] = "adsp_default_listener";
    PfListenScratch &s = p->listen;
    int32_t status = 0;
    pf_put32(s.primIn, sizeof name);
    pf_put32(s.primIn + 4, PF_SERVE_ERROR_BYTES);
    s.args[0] = (PfWireArg){0, s.primIn, sizeof s.primIn, 0, 0};
    s.args[1] = (PfWireArg){0, name, sizeof name, 0, 0};
    s.args[2] = (PfWireArg){0, s.primOut, sizeof s.primOut, 0, 1};
    s.args[3] = (PfWireArg){0, s.error, sizeof s.error, 0, 1};
    int rc = call(p, PF_LOCAL_REMOTECTL, pf_sc(0, 2, 2), s.args, 4, &status);
    const uint32_t handle = pf_get32(s.primOut), refused = pf_get32(s.primOut + 4);
    if (rc) return rc;
    if (status || !handle || refused) {
        pf_say("listener: client %u, open answered %#x, handle %u, error %#x", p->id, (unsigned)status, handle, refused);
        return EIO;
    }
    rc = call(p, handle, pf_sc(0, 0, 0), nullptr, 0, &status);
    if (rc) return rc;
    const int32_t registered = status;
    pf_put32(s.closeIn, handle);
    s.args[0] = (PfWireArg){0, s.closeIn, sizeof s.closeIn, 0, 0};
    s.args[1] = (PfWireArg){0, s.closeOut, sizeof s.closeOut, 0, 1};
    s.args[2] = (PfWireArg){0, s.error, 0, 0, 1};
    rc = call(p, PF_LOCAL_REMOTECTL, pf_sc(1, 1, 2), s.args, 3, &status);  // a close that the DSP refuses changes nothing
    // Registration uses a dynamic handle. INIT2 and NEXT2 use the static listener.
    status = registered;
    if (!rc && !status) rc = call(p, PF_LISTENER_HANDLE, pf_sc(3, 0, 0), nullptr, 0, &status);
    if (status) pf_say("listener: client %u refused by the DSP: %#x", p->id, (unsigned)status);
    return rc ? rc : status ? EIO : 0;
}

int startProcess(PfProcess *p) {
    p->shadow = static_cast<uint8_t *>(IOMallocData(PF_SERVE_SHADOW_BYTES + kFileChunk));
    if (!p->shadow || !makeArena(p, PF_POOL_BYTES, PF_FILE_ZONE_BYTES)) return ENOMEM;
    memset(p->shadow, 0, PF_SERVE_SHADOW_BYTES + kFileChunk);
    uint64_t rounded = 0, shell = 0, shellBytes = 0;
    const int64_t place = takeSpan(p, p->zones.payloads, PF_POOL_ALIGN, &rounded);
    const int64_t serve = takeSpan(p, p->zones.payloads, PF_SERVE_BYTES, &rounded);
    if (place < 0 || serve < 0) return ENOMEM;
    p->placeOffset = (uint64_t)place;
    p->serveOffset = (uint64_t)serve;
    int rc = loadShell(p, &shell, &shellBytes);
    if (!rc) rc = createOnDsp(p, shell, shellBytes);
    if (!rc) rc = registerListener(p);
    return rc;
}

// One pulled reverse call; false: the process has ended.
__attribute__((noinline)) bool serveOne(PfProcess *p) {
    PfServe &serve = p->serve;
    uint8_t *const arena = p->view + p->serveOffset;
    PfWireArg args[4];
    pf_next2_prepare(arena, arenaDsp(p, p->serveOffset), serve.rctx, serve.result, p->shadow + PF_SERVE_IN_CAPACITY,
                     serve.out_length, args);
    int32_t status = 0;
    __atomic_store_n(&p->next2Parked, true, __ATOMIC_RELAXED);
    // It stays pending until the DSP has a call to serve, so it has no limit.
    const int rc = call(p, PF_LISTENER_HANDLE, PF_NEXT2_SC, args, 4, &status, 0);
    __atomic_store_n(&p->next2Parked, false, __ATOMIC_RELAXED);
    if (notSent(rc)) {IOSleep(kPauseMs); return true;}   // the same one goes again, with the last call's result
    if (rc) return false;
    if (status == 46) {           // AEE_EINTERRUPTED: Qualcomm restarts NEXT2 without its old reverse context
        serve.rctx = 0;
        serve.result = -1;
        serve.out_length = 0;
        return true;
    }
    if (status) {
        pf_say("NEXT2: client %u, DSP %#x, reverse ctx %#x", p->id, (unsigned)status, serve.rctx);
        if ((uint32_t)status == PF_DSP_EXITING || ++p->failures > 2) return false;
        serve.result = status;
        serve.out_length = 0;
        IOSleep(kPauseMs);
        return true;
    }
    p->failures = 0;
    uint32_t handle = 0, sc = 0, length = 0;
    pf_next2_reply(arena, &serve.rctx, &handle, &sc, &length);
    if (length <= PF_SERVE_IN_CAPACITY) pf_dma_read(p->shadow, arena + PF_SERVE_IN_BLOB, length);
    const uint32_t callsBefore = serve.calls, unknownBefore = serve.unknown;
    serve.result = pf_serve_call(&serve, handle, sc, length, p->shadow, &p->call);
    if (serve.unknown != unknownBefore)
        pf_say("unknown reverse call %u: client %u handle %#x method %u name %s", serve.unknown_call, p->id,
               serve.unknown_handle, serve.unknown_method, serve.note);
    if (serve.calls == callsBefore)
        pf_say("invalid reverse frame: client %u ctx %#x handle %#x sc %#x in %u result %d", p->id, serve.rctx, handle, sc,
               length, serve.result);
    else if (gTrace)
        pf_say("reverse call %u: client %u ctx %#x handle %#x method %u sc %#x in %u result %d out %u", serve.calls, p->id,
               serve.rctx, handle, p->call.method, sc, length, serve.result, serve.out_length);
    return true;
}

__attribute__((noinline)) void publishCounts(PfProcess *p) {
    IOLockLock(gBigLock);
    p->counts = pf_serve_counts(&p->serve);
    IOLockUnlock(gBigLock);
}

// The process's thread: starts it, tells the client, and is its listener until it ends.
void processThread(void *context, wait_result_t) {
    PfProcess *const p = processOf(context);
    thread_set_thread_name(current_thread(), "piano-fastrpc");
    const uint64_t began = mach_absolute_time();
    const int rc = startProcess(p);
    const uint64_t us = microsecondsSince(began);
    IOLockLock(gBigLock);
    if (rc) {
        p->startError = rc;
        p->failed = true;
        if (!p->ending) {++gFacts.failed; gFacts.create_error = rc;}   // else its client is gone already
        failProcessLocked(p, ECONNRESET);
    } else {
        p->ready = true;
        ++gFacts.created;
        gFacts.create_us_last = us;
        if (us > gFacts.create_us_max) gFacts.create_us_max = us;
        publishClientsLocked();
    }
    IOLockWakeup(gBigLock, p, false);
    IOLockUnlock(gBigLock);
    if (rc) pf_say("process %u: start failed: error %d", p->id, rc);
    else pf_say("process %u: serving after %llu us", p->id, (unsigned long long)us);
    if (!rc) {
        while (serveOne(p)) publishCounts(p);
        IOLockLock(gBigLock);
        const bool died = !p->error;
        gFacts.died += died;
        failProcessLocked(p, ECONNRESET);
        IOLockUnlock(gBigLock);
        if (died) pf_say("process %u: ended by itself", p->id);
    }
    releaseReference(p);
}

const PfFs gFs = {nullptr, fsOpen, fsRead, fsClose, fsGetenv, fsPrint, &gHeapOps, fsFileMap, fsFileUnmap};

// A new process with the lowest free id, starting. It carries a reference for the caller.
int newProcess(PfClient *client, PfProcess **out) {
    PfProcess *p = static_cast<PfProcess *>(IOMallocType(PfProcess));
    if (!p) return ENOMEM;
    PfFs fs = gFs;
    fs.ctx = p;
    pf_serve_init(&p->serve, &fs, pf_library_path());
    IOLockLock(gBigLock);
    int rc = gServing && !gFacts.dma_uncertain ? 0 : EPIPE;
    uint32_t taken = 0;
    for (const PfProcess *q = gProcesses; q; q = q->next) taken |= 1u << q->id;
    p->id = (uint32_t)__builtin_ctz(~(taken | 1u));
    if (!rc && p->id > PF_CLIENTS) {++gFacts.refused; rc = EBUSY;}
    if (!rc) {
        unsigned bank = 0;
        if (bankForLocked(client, &bank)) {++gFacts.refused; rc = EBUSY;}
        else {p->bank = bank; p->cb = pf_compute_cb(bank)->reg;}
    }
    if (!rc) {
        p->refs = 3;                     // the list, the thread, the caller
        p->listed = true;
        p->next = gProcesses;
        gProcesses = p;
    }
    IOLockUnlock(gBigLock);
    if (rc) {IOFreeType(p, PfProcess); return rc;}
    thread_t thread;
    if (kernel_thread_start(processThread, p, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    } else {
        IOLockLock(gBigLock);
        --p->refs;
        p->startError = gFacts.create_error = ENOMEM;
        p->failed = true;
        ++gFacts.failed;
        failProcessLocked(p, ECONNRESET);
        IOLockUnlock(gBigLock);
    }
    *out = p;
    return 0;
}

// ---- a process's end ----
// Asks the DSP for the end, once INIT_CREATE is answered: before that the DSP would say "no such process" and make it
// afterwards, over memory that is no longer its own. What this call cannot finish is left to the worker.
void releaseOnDsp(PfProcess *p) {
    IOLockLock(gBigLock);
    if (!p->created) p->gone = true;
    const bool ask = !p->gone && !p->createOpen && !p->releasing && gChannelUp;
    IOLockUnlock(gBigLock);
    int rc = 0;
    int32_t status = 0;
    if (ask) {
        uint8_t req[4];
        PfWireArg args[1];
        PfCallRules rules;
        rules.kind = PF_MESSAGE_RELEASE;
        rules.driver = true;
        const uint32_t sc = pf_release_build(req, args, p->id);
        rc = invoke(p, PF_INIT_HANDLE, sc, args, 1, rules, &status);
    }
    PfMessage *messages = nullptr;
    IOLockLock(gBigLock);
    if (ask && !rc && !status) p->gone = true;
    if (notSent(rc)) p->askAt = deadlineIn(kPauseMs);    // the worker asks again
    const bool last = p->gone && p->listed;
    if (last) {
        // Take queued replies too. The worker may be this very thread, or stopped during teardown.
        for (PfMessage **link = &gAnsweredLate; *link;) {
            PfMessage *m = *link;
            if (m->process != p) {link = &m->next; continue;}
            *link = m->next;
            m->next = messages;
            messages = m;
        }
        // Its messages leave the table, for the next owner of the id. One that is not late has a caller, who frees it.
        for (PfMessage *m : gMessages) {
            if (!m || m->process != p) continue;
            leaveTableLocked(m);
            if (!m->late) continue;
            m->next = messages;
            messages = m;
        }
    }
    const bool wasStuck = p->stuck;
    if (!p->gone) {p->stuck = true; wakeWorkerLocked();}
    IOLockUnlock(gBigLock);
    if (!last) {
        if (!wasStuck) pf_say("process %u: the DSP has not confirmed its end (error %d, DSP %#x): its id and its memory are kept", p->id, rc,
               (unsigned)status);
        return;
    }
    while (messages) {
        PfMessage *const m = messages;
        messages = m->next;
        freeMessage(m);
    }
    // A worker may already have dequeued a reply, or a normal caller may be invalidating outside
    // the lock. Neither can start a new handoff after failProcessLocked. Publish a free bank last.
    IOLockLock(gBigLock);
    while (p->handoffs) IOLockSleep(gBigLock, &p->handoffs, THREAD_UNINT);
    for (PfProcess **link = &gProcesses; *link; link = &(*link)->next)
        if (*link == p) {*link = p->next; break;}
    p->stuck = p->listed = false;
    IOLockUnlock(gBigLock);
    pf_say("process %u: ended", p->id);
    releaseReference(p);                 // the list's
}

// For whoever owns the process: its client, or the worker when the driver stops. The first one ends it.
void endProcess(PfProcess *p) {
    IOLockLock(gBigLock);
    const bool first = !p->ending;
    if (first) {
        p->ending = true;
        ++gFacts.ended;
        failProcessLocked(p, ECONNRESET);
        // No message of this process may follow its INIT_RELEASE: the id can have a new owner by then.
        while (p->busy) IOLockSleep(gBigLock, &p->busy, THREAD_UNINT);
    }
    IOLockUnlock(gBigLock);
    if (first) releaseOnDsp(p);
}

// ---- clients. The client's lock is held in all of these ----
// The client has no process any more. Buffers that the DSP may still reach stay with the process, too.
PfProcess *detachProcess(PfClient *client) {
    PfProcess *const p = client->process;
    if (!p) return nullptr;
    client->process = nullptr;
    for (unsigned i = 0; i < PF_UC_BUFFERS; ++i) {
        PfBuffer &buffer = client->buffers[i];
        if (!buffer.registered) continue;
        p->held[i] = buffer.memory;
        PfBufferMemory *const memory = buffer.remoteBytes ? nullptr : buffer.memory;  // an MMAP buffer was the process's heap
        if (memory) memory->retain();
        buffer = {};
        buffer.memory = memory;
    }
    return p;
}
void endClientProcess(PfClient *client) {
    PfProcess *const p = detachProcess(client);
    if (!p) return;
    endProcess(p);
    releaseReference(p);
}

// The client's process, ready, with a reference for the call; made when there is none. A dead process is returned as it is:
// its calls answer ECONNRESET until the client ends it.
int processFor(PfClient *client, PfProcess **out) {
    if (client->closed) return ENOTCONN;
    if (!client->process) {
        const int rc = newProcess(client, &client->process);
        if (rc) return rc;
    }
    PfProcess *const p = client->process;
    bool left = false;
    IOLockLock(gBigLock);
    while (!p->ready && !p->failed && !left) {
        const int woke = IOLockSleepDeadline(gBigLock, p, deadlineIn(kSliceMs), THREAD_INTERRUPTIBLE);
        left = woke != THREAD_AWAKENED && ownerGone();
    }
    const int rc = left ? EINTR : p->failed ? p->startError : 0;     // EINTR: pf_uc_close ends it
    if (!rc) ++p->refs;
    IOLockUnlock(gBigLock);
    if (rc && !left) endClientProcess(client);
    if (!rc) *out = p;
    return rc;
}

PfBuffer *bufferOf(PfClient *client, int32_t handle) {
    if (client->closed || handle <= 0 || handle > (int32_t)PF_UC_BUFFERS) return nullptr;
    PfBuffer &buffer = client->buffers[handle - 1];
    return buffer.memory ? &buffer : nullptr;
}
int allocBuffer(PfClient *client, uint64_t bytes, int32_t *handle) {
    if (client->closed) return ENOTCONN;
    const uint64_t size = pf_dma_allocation_bytes(bytes);
    if (!size) return EINVAL;
    unsigned bank = 0;
    IOLockLock(gBigLock);
    const int bankRc = bankForLocked(client, &bank);
    IOLockUnlock(gBigLock);
    if (bankRc) return bankRc;
    for (unsigned i = 0; i < PF_UC_BUFFERS; ++i) {
        if (client->buffers[i].memory) continue;
        PfBufferMemory *const memory = PfBufferMemory::make(size, false, bank);
        if (!memory) {
            pf_say("rpcmem: no memory for %llu bytes", (unsigned long long)size);
            return ENOMEM;
        }
        client->buffers[i] = {};
        client->buffers[i].memory = memory;
        *handle = (int32_t)i + 1;
        if (gTrace)
            pf_say("rpcmem: handle %u, %llu bytes at %#llx", i + 1, (unsigned long long)size, (unsigned long long)memory->iova);
        return 0;
    }
    return ENOMEM;
}
// A registered buffer cannot go while its process lives. One of a dead process stays with that until its end is confirmed.
int freeBuffer(PfClient *client, int32_t handle) {
    PfBuffer *const buffer = bufferOf(client, handle);
    if (!buffer) return client->closed ? ENOTCONN : EINVAL;
    if (buffer->registered) {
        IOLockLock(gBigLock);
        const bool dead = client->process->error != 0;
        IOLockUnlock(gBigLock);
        if (!dead) return EBUSY;
        client->process->held[handle - 1] = buffer->memory;
    } else {
        buffer->memory->release();       // XNU retains the descriptor while any CPU mapping still exists
    }
    *buffer = {};
    return 0;
}

// One outstanding client request to the root, as before. Its process is already ready. Keep the
// handle and process stable until the caller commits the DSP outcome under the lock. Other handles
// can be pinned, and ordinary calls can take process references, even if this reply is slow.
// noinline: its call rules stay off the frames of the callers, which hold the request (384-byte limit).
__attribute__((noinline)) int bufferRequest(PfClient *client, int32_t handle, uint32_t sc, PfWireArg *args, uint32_t n, int32_t *status) {
    PfProcess *const p = client->process;
    client->mapping = handle;
    PfCallRules rules;
    rules.driver = true;
    const PfCallBuffers buffers = {nullptr, nullptr, client->buffers[handle - 1].memory};
    rules.buffers = &buffers;
    IOLockUnlock(client->lock);
    const int rc = invoke(p, PF_INIT_HANDLE, sc, args, n, rules, status);
    IOLockLock(client->lock);
    client->mapping = 0;
    IOLockWakeup(client->lock, &client->mapping, false);
    return rc;
}

int mapRemote(PfClient *client, uint64_t bytes, int32_t *handle, uint64_t *dsp) {
    PfProcess *p = nullptr;
    int rc = processFor(client, &p);
    if (rc) return rc;
    int32_t h = 0;
    rc = allocBuffer(client, bytes, &h);
    if (!rc) {
        PfBuffer &buffer = client->buffers[h - 1];
        uint8_t req[24], pages[16], rsp[8] = {};
        PfWireArg args[3];
        int32_t status = 0;
        const uint32_t sc = pf_mmap_build(req, pages, rsp, args, p->id, PF_MMAP_ADD_PAGES, buffer.memory->dsp(),
                                          buffer.memory->bytes());
        rc = bufferRequest(client, h, sc, args, 3, &status);
        buffer.remoteVa = rc || status ? 0 : pf_get64(rsp);
        buffer.remoteBytes = bytes;
        buffer.registered = uncertain(rc) || (!rc && !status);
        if (!rc && !buffer.remoteVa) rc = EIO;
        if (rc && !buffer.registered) freeBuffer(client, h);
        *dsp = buffer.remoteVa;
        *handle = h;
    }
    releaseReference(p);
    return rc;
}
int unmapRemote(PfClient *client, uint64_t dsp, uint64_t bytes) {
    for (unsigned i = 0; i < PF_UC_BUFFERS; ++i) {
        PfBuffer &buffer = client->buffers[i];
        if (!buffer.memory || buffer.remoteVa != dsp) continue;
        if (bytes != buffer.remoteBytes && bytes != buffer.memory->bytes()) return EINVAL;
        uint8_t req[24];
        PfWireArg args[1];
        int32_t status = 0;
        const uint32_t sc = pf_munmap_build(req, args, client->process->id, dsp, buffer.memory->bytes());
        const int rc = bufferRequest(client, (int32_t)i + 1, sc, args, 1, &status);
        if (pf_unmap_outcome(rc, status) == PF_UNMAP_KEPT) return rc ? rc : EIO;
        buffer.registered = false;
        return freeBuffer(client, (int32_t)i + 1);
    }
    return EINVAL;
}

// The pages travel as one entry (the buffer's own DSP address and the asked length, offset aside as on Linux), the fd is the
// buffer's handle number, and the DSP's answer is what the unmap names.
__attribute__((noinline)) int registerBuffer(PfClient *client, int32_t handle, uint32_t flags, uint64_t offset,
                                             uint64_t length, uint64_t *vaddr, int32_t *status) {
    PfBuffer *const buffer = bufferOf(client, handle);
    if (!buffer || !length || offset > buffer->memory->bytes() || length > buffer->memory->bytes() - offset) return EINVAL;
    if (buffer->registered) return EALREADY;         // one registration per buffer (as the reference library's list)
    PfProcess *p = nullptr;
    int rc = processFor(client, &p);
    if (rc) return rc;
    uint8_t req[32], pages[16], rsp[8] = {};
    PfWireArg args[4];
    const uint32_t sc = pf_memmap_build(req, pages, rsp, args, p->id, handle, (uint32_t)offset, flags, 0,
                                        buffer->memory->dsp(), length);
    rc = bufferRequest(client, handle, sc, args, 4, status);
    buffer->registered = uncertain(rc) || (!rc && !*status);
    releaseReference(p);
    if (rc || *status) return rc ? rc : EIO;
    buffer->mapVa = pf_get64(rsp);
    buffer->mapBytes = length;
    *vaddr = buffer->mapVa;
    return 0;
}
// The registration ends only when the DSP acknowledged it; until then the buffer cannot be freed.
int unregisterBuffer(PfClient *client, int32_t handle, uint64_t vaddr, int32_t *status) {
    PfBuffer *const buffer = bufferOf(client, handle);
    if (!buffer || !buffer->mapBytes || buffer->mapVa != vaddr) return EINVAL;
    uint8_t req[24];
    PfWireArg args[1];
    const uint32_t sc = pf_memunmap_build(req, args, client->process->id, handle, vaddr, buffer->mapBytes);
    const int rc = bufferRequest(client, handle, sc, args, 1, status);
    if (pf_unmap_outcome(rc, *status) == PF_UNMAP_KEPT) return rc ? rc : EIO;
    buffer->registered = false;
    buffer->mapVa = buffer->mapBytes = 0;
    return 0;
}

enum class ClientAccess {Change, Invoke, Pin};
struct ClientLock {
    IOLock *const lock;
    explicit ClientLock(PfClient *client, ClientAccess access = ClientAccess::Change, int32_t handle = 0)
        : lock(client->lock) {
        IOLockLock(lock);
        while (client->mapping && (access == ClientAccess::Change ||
               (access == ClientAccess::Pin && handle == client->mapping)))
            IOLockSleep(lock, &client->mapping, THREAD_UNINT);
    }
    ~ClientLock() {IOLockUnlock(lock);}
};

// ---- the DSP's capabilities ----
// Asked at the first query after each start of the DSP, and again after a failure, as Linux's driver does.
int queryCapabilities() {
    uint32_t *attributes = static_cast<uint32_t *>(IOMallocData(sizeof gCapabilities));
    if (!attributes) return ENOMEM;
    memset(attributes, 0, sizeof gCapabilities);
    uint8_t length[4];
    PfWireArg args[2];
    PfCallRules rules;
    rules.driver = true;
    int32_t status = 0;
    const uint32_t sc = pf_getinfo_build(length, args, attributes);
    int rc = invoke(gRoot, PF_DSP_UTILITIES_HANDLE, sc, args, 2, rules, &status);
    if (!rc && status) rc = EIO;
    if (!rc) {
        IOLockLock(gBigLock);
        memcpy(gCapabilities, attributes, sizeof gCapabilities);
        gCapabilitiesKnown = gChannelUp;
        IOLockUnlock(gBigLock);
    }
    IOFreeData(attributes, sizeof gCapabilities);
    if (rc) pf_say("capability query: error %d, DSP %#x", rc, (unsigned)status);
    return rc;
}
// gBigLock is held, and dropped while the DSP is asked. One thread asks, and its answer is for all who came meanwhile. 0 or
// an errno.
int askCapabilitiesLocked() {
    if (gCapabilitiesKnown) return 0;
    if (gAsking) {
        for (const uint32_t before = gAnswers; gAnswers == before;) IOLockSleep(gBigLock, &gAnswers, THREAD_UNINT);
        return gAskError;
    }
    gAsking = true;
    IOLockUnlock(gBigLock);
    const int rc = queryCapabilities();
    IOLockLock(gBigLock);
    gAsking = false;
    gAskError = rc;
    ++gAnswers;
    IOLockWakeup(gBigLock, &gAnswers, false);
    return rc;
}

// ---- the worker ----
// The DSP started again, so nothing answers the old channel's messages: every process that is still to be ended is asked for
// again. The driver's own late payloads go back (a process's go with the process).
void forgetOldChannelLocked() {
    for (PfMessage *m : gMessages) {
        if (!m || !m->late || memory(m) != gRoot) continue;
        leaveTableLocked(m);
        m->next = gAnsweredLate;
        gAnsweredLate = m;
    }
    for (PfProcess *p = gProcesses; p; p = p->next) p->createOpen = p->releasing = false;
}

// gBigLock is held, and dropped while one message goes. False when there is none.
bool freeAnsweredLocked() {
    PfMessage *const m = gAnsweredLate;
    if (!m) return false;
    gAnsweredLate = m->next;
    IOLockUnlock(gBigLock);
    freeMessage(m);
    IOLockLock(gBigLock);
    return true;
}

// A process whose end the worker can finish now, with a reference; else *next is when it can ask again, 0: at no known time.
PfProcess *stuckLocked(uint64_t *next) {
    *next = 0;
    const uint64_t now = mach_absolute_time();
    for (PfProcess *p = gProcesses; p; p = p->next) {
        if (!p->stuck || !(p->gone || (gChannelUp && !p->createOpen && !p->releasing))) continue;
        if (p->gone || p->askAt <= now) {++p->refs; return p;}
        if (!*next || p->askAt < *next) *next = p->askAt;
    }
    return nullptr;
}
} // namespace

bool pf_process_init(bool trace) {
    gTrace = trace;
    gChannelStorage = static_cast<uint8_t *>(IOMallocData(kChannelStorageBytes));
    gSendLock = IOLockAlloc();
    IOLock *const lock = IOLockAlloc();
    if (!gChannelStorage || !lock || !gSendLock) {
        if (gChannelStorage) {IOFreeData(gChannelStorage, kChannelStorageBytes); gChannelStorage = nullptr;}
        if (gSendLock) {IOLockFree(gSendLock); gSendLock = nullptr;}
        if (lock) IOLockFree(lock);
        return false;
    }
    __atomic_store_n(&gBigLock, lock, __ATOMIC_RELEASE);     // last: the state text can be read from here on
    return true;
}

int pf_process_start() {
    PfProcess *root = static_cast<PfProcess *>(IOMallocType(PfProcess));
    if (!root) return ENOMEM;
    root->refs = 1;
    root->bank = 0;                                          // compute-cb@1, shared with client bank 0
    root->cb = pf_compute_cb(0)->reg;
    if (!makeArena(root, PF_DRIVER_POOL_BYTES, 0)) {
        IOFreeType(root, PfProcess);
        return ENOMEM;
    }
    uint64_t rounded = 0;
    root->placeOffset = (uint64_t)takeSpan(root, root->zones.payloads, PF_CLIENTS * PF_POOL_ALIGN, &rounded);
    gRoot = root;
    return 0;
}

int pf_channel_open() {
    const PianoCdspGlinkClient client = {channelState, receiveResponse};
    IOLockLock(gBigLock);
    forgetOldChannelLocked();
    IOLockUnlock(gBigLock);
    if (piano_cdsp_glink_open(PF_CHANNEL_NAME, 4096, 2, gChannelStorage, &client, nullptr)) return EPIPE;
    const uint64_t deadline = deadlineIn(kInvokeMs);
    IOLockLock(gBigLock);
    while (!gChannelUp && !gStopping && piano_cdsp_glink_up() &&
           IOLockSleepDeadline(gBigLock, &gChannelUp, deadline, THREAD_UNINT) != THREAD_TIMED_OUT) {}
    const bool up = gChannelUp;
    IOLockUnlock(gBigLock);
    return up ? 0 : ETIMEDOUT;
}

void pf_channel_serve() {
    IOLockLock(gBigLock);
    gServing = gChannelUp && !gStopping;
    while (gServing) {
        if (freeAnsweredLocked()) continue;
        uint64_t next;
        if (PfProcess *const p = stuckLocked(&next)) {
            IOLockUnlock(gBigLock);
            releaseOnDsp(p);
            releaseReference(p);
            IOLockLock(gBigLock);
        } else if (next) {
            IOLockSleepDeadline(gBigLock, &gAnsweredLate, next, THREAD_UNINT);
        } else {
            IOLockSleep(gBigLock, &gAnsweredLate, THREAD_UNINT);
        }
    }
    IOLockUnlock(gBigLock);
}

void pf_channel_close() {
    piano_cdsp_glink_close(PF_CHANNEL_NAME);
    IOLockLock(gBigLock);
    loseChannelLocked();
    IOLockUnlock(gBigLock);
    IOLockLock(gSendLock);               // a send on its way leaves before the next channel can open
    IOLockUnlock(gSendLock);
}

void pf_process_request_stop() {
    if (!gBigLock) return;
    IOLockLock(gBigLock);
    gStopping = true;
    gServing = false;
    for (PfProcess *p = gProcesses; p; p = p->next) failProcessLocked(p, ECONNRESET);
    IOLockWakeup(gBigLock, &gChannelUp, false);
    wakeWorkerLocked();
    IOLockUnlock(gBigLock);
}

void pf_process_stop() {
    for (;;) {
        IOLockLock(gBigLock);
        PfProcess *p = gProcesses;
        while (p && p->ending) p = p->next;
        if (p) ++p->refs;
        IOLockUnlock(gBigLock);
        if (!p) break;
        endProcess(p);
        releaseReference(p);
    }
    pf_channel_close();
    IOLockLock(gBigLock);
    forgetOldChannelLocked();
    while (freeAnsweredLocked()) {}
    IOLockUnlock(gBigLock);
}

bool pf_process_serving() {
    if (!__atomic_load_n(&gBigLock, __ATOMIC_ACQUIRE)) return false;
    IOLockLock(gBigLock);
    const bool serving = gServing && !gFacts.dma_uncertain;
    IOLockUnlock(gBigLock);
    return serving;
}

// The driver's DMA code: the SMMU did not confirm that a buffer's translation is gone. Its pages stay wired, but nothing it
// says can be trusted from here on, so every process ends and no new one starts.
void pf_dma_unconfirmed() {
    IOLockLock(gBigLock);
    gFacts.dma_uncertain = 1;
    for (PfProcess *p = gProcesses; p; p = p->next) failProcessLocked(p, ECONNRESET);
    IOLockUnlock(gBigLock);
}

void pf_process_facts(PfProcessFacts *facts) {
    *facts = {};
    if (!__atomic_load_n(&gBigLock, __ATOMIC_ACQUIRE)) return;
    IOLockLock(gBigLock);
    *facts = gFacts;
    facts->limit = pf_dma_bank_count();
    for (const PfProcess *p = gProcesses; p; p = p->next) {
        facts->live += p->ready && !p->error;
        facts->stuck += p->stuck;
        pf_serve_counts_add(&facts->serve, &p->counts);
    }
    IOLockUnlock(gBigLock);
}

bool pf_process_line(uint32_t after, PfProcessLine *line) {
    if (!__atomic_load_n(&gBigLock, __ATOMIC_ACQUIRE)) return false;
    IOLockLock(gBigLock);
    const PfProcess *p = nullptr;
    for (const PfProcess *q = gProcesses; q; q = q->next) if (q->id > after && (!p || q->id < p->id)) p = q;
    if (p) {
        const PfPool &pool = p->zones.payloads, &files = p->zones.files;
        *line = {p->id,
                 p->stuck ? "stuck" : p->ending ? "ending" : p->error ? "dead" : p->ready ? "serving" : "starting",
                 p->calls, p->timeouts, p->waiting, __atomic_load_n(&p->next2Parked, __ATOMIC_RELAXED), p->counts.calls,
                 pool.base, pool.used_bytes, pool.high_water, files.used_bytes, files.high_water, pool.failed, files.failed};
    }
    IOLockUnlock(gBigLock);
    return p != nullptr;
}

// ---- PianoFastrpcUser.h ----
PfClient *pf_uc_open() {
    PfClient *client = static_cast<PfClient *>(IOMallocType(PfClient));
    if (!client) return nullptr;
    client->bank = -1;
    client->lock = IOLockAlloc();
    if (client->lock) return client;
    IOFreeType(client, PfClient);
    return nullptr;
}

void pf_uc_close(PfClient *client) {
    ClientLock hold(client);
    client->closed = true;
    endClientProcess(client);
    for (PfBuffer &buffer : client->buffers) {
        if (buffer.memory) buffer.memory->release();
        buffer = {};
    }
    if (client->bank >= 0) {
        IOLockLock(gBigLock);
        gBankUsers &= ~(1u << client->bank);
        client->bank = -1;
        IOLockUnlock(gBigLock);
    }
}

void pf_uc_destroy(PfClient *client) {
    pf_uc_close(client);
    IOLockFree(client->lock);
    IOFreeType(client, PfClient);
}

int pf_uc_end_process(PfClient *client) {
    ClientLock hold(client);
    if (client->closed) return ENOTCONN;
    endClientProcess(client);
    IOLockLock(gBigLock);
    const bool pending = bankPendingLocked(client);
    IOLockUnlock(gBigLock);
    return pending ? ETIMEDOUT : 0;
}

int pf_uc_invoke(PfClient *client, uint32_t handle, uint32_t sc, const PfKernArg *args, uint32_t n, PfWireArg *wire,
                 int32_t *retval, uint32_t timeoutMs, uint64_t indirect) {
    if (handle == PF_INIT_HANDLE) return EPERM;
    if (n > kMaxArgs) return EINVAL;
    PfProcess *p = nullptr;
    {
        ClientLock hold(client, ClientAccess::Invoke);
        // A module's handle belongs to the process that opened it. Without that process it names nothing.
        const int rc = !client->closed && !client->process && handle > PF_MAX_STATIC_HANDLE ? ECONNRESET :
                       processFor(client, &p);
        if (rc) return rc;
    }
    uint64_t copiedIn = 0, copiedOut = 0, mapped = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const PfKernArg &a = args[i];
        if (a.memory) {
            wire[i] = (PfWireArg){a.dsp, nullptr, a.length, 1, a.output};
            mapped += a.length;
        } else {
            wire[i] = (PfWireArg){0, nullptr, a.length, 0, a.output};
            (a.output ? copiedOut : copiedIn) += a.length;
        }
    }
    IOLockLock(gBigLock);
    if (++gFacts.calls > gFacts.calls_max) gFacts.calls_max = gFacts.calls;
    IOLockUnlock(gBigLock);
    PfCallRules rules;
    const PfCallBuffers buffers = {client, args, nullptr, indirect};
    rules.buffers = &buffers;
    rules.timeoutMs = timeoutMs;
    const uint64_t began = mach_absolute_time();
    const int rc = invoke(p, handle, sc, wire, n, rules, retval);
    uint64_t ns;
    absolutetime_to_nanoseconds(mach_absolute_time() - began, &ns);
    IOLockLock(gBigLock);
    --gFacts.calls;
    if (!rc) {
        gFacts.times.record(ns);
        gFacts.copied_in += copiedIn;
        gFacts.copied_out += copiedOut;
        gFacts.mapped += mapped;
    }
    IOLockUnlock(gBigLock);
    releaseReference(p);
    return rc;
}

int pf_uc_alloc_buffer(PfClient *client, uint32_t bytes, uint32_t, int32_t *handle) {
    ClientLock hold(client);             // the flags are heap hints: DMA memory has one cache mode
    return allocBuffer(client, bytes, handle);
}
// Import the caller's own wired pages as a buffer of its bank: no copy, no new pages. A buffer handle works like an
// allocated one (invoke args, MEM_MAP, FREE); free unmaps the SMMU translation and only then unwires the caller's pages.
int pf_uc_import_buffer(PfClient *client, void *task, uint64_t address, uint64_t bytes, int32_t *handle) {
    ClientLock hold(client);
    if (client->closed) return ENOTCONN;
    if (!task || !address || (address & 0xfff) || !bytes || (bytes & 0xfff)) return EINVAL;
    unsigned bank = 0;
    IOLockLock(gBigLock);
    const int bankRc = bankForLocked(client, &bank);
    IOLockUnlock(gBigLock);
    if (bankRc) return bankRc;
    for (unsigned i = 0; i < PF_UC_BUFFERS; ++i) {
        if (client->buffers[i].memory) continue;
        PfBufferMemory *const memory = PfBufferMemory::import(static_cast<task_t>(task), address, bytes, bank);
        if (!memory) {
            pf_say("import: no memory for %llu bytes at %#llx", (unsigned long long)bytes, (unsigned long long)address);
            return ENOMEM;
        }
        client->buffers[i] = {};
        client->buffers[i].memory = memory;
        *handle = (int32_t)i + 1;
        if (gTrace)
            pf_say("import: handle %u, %llu bytes at %#llx (DSP %#llx)", i + 1, (unsigned long long)bytes,
                   (unsigned long long)address, (unsigned long long)memory->dsp());
        return 0;
    }
    return ENOMEM;
}
int pf_uc_free_buffer(PfClient *client, int32_t handle) {
    ClientLock hold(client);
    return freeBuffer(client, handle);
}
int pf_uc_buffer_pin(PfClient *client, int32_t handle, uint64_t length, uint64_t *dsp, IOMemoryDescriptor **memory) {
    ClientLock hold(client, ClientAccess::Pin, handle);
    const PfBuffer *const buffer = bufferOf(client, handle);
    if (!buffer || length > buffer->memory->bytes()) return client->closed ? ENOTCONN : EINVAL;
    buffer->memory->retain();
    *memory = buffer->memory;
    *dsp = buffer->memory->dsp();
    return 0;
}
IOMemoryDescriptor *pf_uc_buffer_memory(PfClient *client, int32_t handle) {
    ClientLock hold(client, ClientAccess::Pin, handle);
    const PfBuffer *const buffer = bufferOf(client, handle);
    if (!buffer) return nullptr;
    buffer->memory->retain();
    return buffer->memory;
}
int pf_uc_mmap(PfClient *client, uint32_t flags, uint64_t vaddrin, uint64_t bytes, int32_t *handle, uint64_t *dsp) {
    if (flags != PF_MMAP_ADD_PAGES || vaddrin) return EOPNOTSUPP;
    if (!bytes || bytes > UINT32_MAX) return EINVAL;
    ClientLock hold(client);
    return mapRemote(client, bytes, handle, dsp);
}
int pf_uc_munmap(PfClient *client, uint64_t dsp, uint64_t bytes) {
    ClientLock hold(client);
    return client->closed ? ENOTCONN : dsp ? unmapRemote(client, dsp, bytes) : EINVAL;
}
int pf_uc_memmap(PfClient *client, int32_t handle, uint32_t flags, uint64_t offset, uint64_t length, uint64_t *vaddrout,
                 int32_t *dspStatus) {
    ClientLock hold(client);
    return client->closed ? ENOTCONN : registerBuffer(client, handle, flags, offset, length, vaddrout, dspStatus);
}
int pf_uc_memunmap(PfClient *client, int32_t handle, uint64_t vaddrout, int32_t *dspStatus) {
    ClientLock hold(client);
    return client->closed ? ENOTCONN : unregisterBuffer(client, handle, vaddrout, dspStatus);
}

int pf_uc_set_option(uint32_t request_id, uint32_t) {
    return request_id == 1 ? EOPNOTSUPP : EINVAL;       // FASTRPC_POLL_MODE is 1: the only request the ABI names
}
int pf_uc_get_info(uint32_t attribute_id, uint32_t *capability) {
    if (attribute_id >= PF_DSP_ATTRIBUTE_COUNT) return EOVERFLOW;
    IOLockLock(gBigLock);
    const int rc = gServing ? askCapabilitiesLocked() : EPIPE;
    // Attribute 0 is DOMAIN_SUPPORT: this driver is the CDSP's.
    if (!rc) *capability = attribute_id ? pf_getinfo_value(gCapabilities, attribute_id) : 1;
    IOLockUnlock(gBigLock);
    return rc;
}
