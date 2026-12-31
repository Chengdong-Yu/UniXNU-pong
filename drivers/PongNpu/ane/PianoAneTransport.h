// SPDX-License-Identifier: BSD-2-Clause-Patent
//
// The PianoAne transport core (docs/drivers/ane.md): the request table and its state machine, the bound rules for the
// helper's access to a caller, deadline bookkeeping on an injected clock, the async-pending lifecycle and the
// helper-death sweep. No IOKit type appears here, so the host tests compile it unchanged.
//
// Locking: the kext (PianoAne.cpp) and the host tests hold ONE lock around every Core method except the static
// allocators and drain(). Nothing here sleeps, allocates or calls out. Every resource that leaves a table is put on a
// Garbage list, which the caller drains AFTER dropping the lock; drain() calls Env for the IOKit side effects (async
// sends and reference releases, surface unlocks, unmaps, releases) in the order the helper-death contract names:
// requests (abort completions, references, client releases), then surface mappings (locks undone first), then
// caller-range mappings, then evidence bytes.
//
// Lifetimes: a Request is reference counted (the table, the waiting caller and every in-progress helper access each
// hold one); it is destroyed only at zero, so an access running outside the lock never sees freed memory and an async
// reference is released after the last send that uses it. Surface mappings are counted the same way.
//
// Evidence: what a request's caller named is decided only from the kext's own copies (the inline input snapshot taken
// at submission and the bytes CopyIn read for this request), never from bytes re-read from the caller or supplied by
// the helper.
#ifndef PIANO_ANE_TRANSPORT_H
#define PIANO_ANE_TRANSPORT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "PianoAneAbi.h"
#include "PianoAneControl.h"

namespace pianoane::transport {

// IOReturn values (PianoAne.cpp static_asserts them against IOKit's names).
constexpr uint32_t kReturnSuccess = 0;
constexpr uint32_t kReturnNoMemory = 0xe00002bdu;
constexpr uint32_t kReturnBadArgument = 0xe00002c2u;
constexpr uint32_t kReturnExclusiveAccess = 0xe00002c5u;
constexpr uint32_t kReturnUnsupported = 0xe00002c7u;
constexpr uint32_t kReturnTimeout = 0xe00002d6u;
constexpr uint32_t kReturnNotAttached = 0xe00002d9u;
constexpr uint32_t kReturnNoSpace = 0xe00002dbu;
constexpr uint32_t kReturnNotPermitted = 0xe00002e2u;
constexpr uint32_t kReturnAborted = 0xe00002ebu;
constexpr uint32_t kReturnNotFound = 0xe00002f0u;

constexpr uint32_t kMaxInFlight = kPianoAneMaxInFlight;
constexpr uint64_t kMaxCopy = kPianoAneMaxCopyBytes;
constexpr uint64_t kMaxAddressCopy = kPianoAneMaxAddressCopyBytes;
constexpr uint64_t kMaxCallerMap = kPianoAneMaxCallerMapBytes;
constexpr uint64_t kEvidenceBudget = kPianoAneEvidenceBudget;
constexpr uint64_t kEvidenceMinCharge = kPianoAneEvidenceMinCharge;
constexpr uint32_t kMaxSurfaceMaps = kPianoAneMaxSurfaceMaps;
constexpr uint32_t kMaxSurfaceLocks = kPianoAneMaxSurfaceLocks;
constexpr uint32_t kMaxInline = kPianoAneMaxInline;
constexpr uint32_t kMaxAsyncArgs = kPianoAneMaxAsyncArgs;
constexpr uint32_t kAsyncRefWords = 8;          // OSAsyncReference64
constexpr uint32_t kClientOpenBytes = kPianoAneClientOpenBytes;
constexpr uint32_t kClientOpenSnapshots = kPianoAneClientOpenSnapshots;
constexpr uint32_t kNoticeCapacity = 256;
constexpr uint64_t kUsPerMs = 1000;
constexpr uint64_t kDefaultDeadlineUs = uint64_t{kPianoAneDefaultDeadlineMs} * kUsPerMs;
constexpr uint64_t kMaxDeadlineUs = uint64_t{kPianoAneMaxDeadlineMs} * kUsPerMs;
constexpr uint64_t kDefaultAsyncUs = uint64_t{kPianoAneDefaultAsyncMs} * kUsPerMs;
constexpr uint64_t kNoDeadline = UINT64_MAX;    // a request held for its shared events: no time bound (as on the hardware)
constexpr uint64_t kCallerMapTokenBit = uint64_t{1} << 63;
constexpr unsigned kMethodRows = 22;            // 11 regular + 11 direct (PianoAneAbi.h)

// EventWait: held by the kext until every wait event of the request reached its value (the helper sees only an answered
// one's announcement).
enum class State : uint8_t { Queued, Dequeued, Cancelled, AsyncPending, Ended, EventWait };
enum class Op : uint8_t { CopyIn, CopyOut, MapCaller, MapSurface };
enum class Step : uint8_t { Wait, Done };

inline uint64_t load64(const uint8_t *p)
{
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; ++i) v |= uint64_t{p[i]} << (8 * i);
    return v;
}

inline uint32_t load32(const uint8_t *p)
{
    return uint32_t{p[0]} | uint32_t{p[1]} << 8 | uint32_t{p[2]} << 16 | uint32_t{p[3]} << 24;
}

// [a, a + n) with n >= 1 inside a named range: two consecutive u64 (A, then L) at an offset that is a multiple of 4,
// both inside the blob, L >= 1 and A + L not overflowing. The caller has checked n >= 1 and that a + n does not overflow.
inline bool blobNamesRange(const uint8_t *bytes, uint64_t size, uint64_t a, uint64_t n)
{
    for (uint64_t o = 0; size >= 16 && o <= size - 16; o += 4) {
        const uint64_t base = load64(bytes + o), length = load64(bytes + o + 8);
        if (length == 0 || base > UINT64_MAX - length) continue;
        if (a >= base && n <= length && a - base <= length - n) return true;
    }
    return false;
}

// One u64 equal to a at an offset that is a multiple of 4.
inline bool blobNamesAddress(const uint8_t *bytes, uint64_t size, uint64_t a)
{
    for (uint64_t o = 0; size >= 8 && o <= size - 8; o += 4) {
        if (load64(bytes + o) == a) return true;
    }
    return false;
}

// One u32 equal to id at an offset that is a multiple of 4.
inline bool blobNamesSurface(const uint8_t *bytes, uint64_t size, uint32_t id)
{
    for (uint64_t o = 0; size >= 4 && o <= size - 4; o += 4) {
        if (load32(bytes + o) == id) return true;
    }
    return false;
}

// A client's selector-0 inputs (the open call carries its completion callback and refcon), kept for the life of its
// user client: the only place besides a request's own evidence an async target may come from (Addendum 2). Owned by
// the user client object (requests retain it); read and written only under the core's lock.
struct ClientEvidence {
    uint8_t open[kClientOpenSnapshots][kClientOpenBytes];
    uint32_t count;               // valid snapshots
    uint32_t next;                // the slot the next snapshot replaces
    bool dropped;                 // the client closed
};

// ---- shared events (docs/drivers/ane.md; PianoAneAbi.h has the block's layout) ----

// One entry of a request's list: the event the kext retained for it (Env::resolveEvent, released with the set).
struct EventEntry {
    void *event;
    uint64_t value;
    uint32_t type;
    bool armed;                   // a wait not reached when the list was loaded: the kext registers a notification
    bool reached;                 // a wait whose value was reached (under the lock)
    uint8_t action;               // a signal: the action that signals it (1 start: types 2, 3; 2 end: type 0; 0 never)
};

struct EventSet;

// A signal action, taken once under the lock and performed after it (Core::runSignal), before the outcome it precedes
// reaches the client; a pending action holds a reference on its set. Everything but taken and next is fixed when the
// list is loaded, so the thread performing it reads nothing another thread writes.
struct EventSignal {
    EventSignal *next;
    EventSet *set;
    uint32_t count;               // its entries
    uint8_t by;                   // 1 start, 2 end
    bool taken;                   // queued once (under the lock)
};

// A request's shared events, from the caller's list (loadEvents). Reference counted with atomics, as an action may
// still signal after its request ended: the request holds one, each pending action one; the last release releases
// every event.
struct EventSet {
    uint32_t refs;
    uint32_t waits;
    uint32_t signals;
    uint32_t open;                // waits not reached (under the lock)
    EventSignal start;            // types 2 and 3: when the helper takes the request
    EventSignal end;              // type 0: when a request the helper took ends
    EventEntry wait[kMaxEvents];
    EventEntry signal[kMaxEvents];
};

// What a forwarded call carries into submission (all copied; nothing here is referenced after prepare()).
struct Submission {
    uint64_t clientId;
    void *client;                 // the user client (the kext retains it for the request's life)
    int32_t pid;
    uint32_t openType;
    const char *process;          // NUL-terminated, <= 31 characters kept
    Path path;
    uint32_t selector;
    bool async;
    uint32_t scalarInCount;       // <= kPianoAneMaxScalarIn
    const uint64_t *scalarIn;
    const void *structIn;         // the inline input (IOKit's in-band buffer)
    uint32_t structInSize;        // <= kMaxInline
    uint32_t structOutSize;
    uint32_t scalarOutMax;
    const uint64_t *asyncRef;     // IOExternalMethodArguments::asyncReference (its first word holds the wake port)
    uint32_t asyncRefCount;
    uint64_t wakePort;            // IOExternalMethodArguments::asyncWakePort
    ClientEvidence *clientEvidence;
};

struct Blob {
    Blob *next;
    uint32_t size;
    uint32_t reserved;
    uint8_t *bytes() { return reinterpret_cast<uint8_t *>(this + 1); }
    const uint8_t *bytes() const { return reinterpret_cast<const uint8_t *>(this + 1); }
};

struct CallerMap {
    CallerMap *next;
    uint64_t token;
    uint64_t requestId;
    void *handle;                 // the kext's mapping (memory descriptor + map)
    uint64_t address;             // in the helper
    uint64_t length;
};

// The surface locks taken through the transport with one (kind, options): how many IOSurface holds for the helper, and
// how many locks or unlocks of the record run outside the lock. A record is in use while either is nonzero; records
// never move while in use.
struct LockRecord {
    uint32_t kind;
    uint32_t options;
    uint32_t count;
    uint32_t pending;
};

struct SurfaceMap {
    SurfaceMap *next;
    uint64_t token;
    uint64_t clientId;
    uint64_t generation;
    void *handle;                 // the kext's mapping (surface retained + map)
    uint32_t surfaceId;
    uint32_t refs;
    bool live;
    bool orphaned;
    LockRecord locks[kMaxSurfaceLocks];
};

struct Request {
    Request *next;                // garbage link
    uint64_t allocSize;
    uint64_t id;
    uint64_t clientId;
    void *client;
    uint32_t refs;
    State state;
    bool async;
    bool asyncOwned;              // the kext owns the wake port's send right (a successful async return)
    bool abortPending;            // the request ends by abort (deadline, helper death)
    bool abortTarget;             // SetAbortCompletion gave an accepted callback and refcon: send before the release
    bool cancelNotice;            // the helper still has to see kind 3
    bool replyReady;              // the caller's outcome is final
    bool callerWaiting;           // the calling thread has not finished (callerFinish): it tears down `retired`
    uint32_t accesses;            // accesses to the caller's task begun and not ended: the caller does not return
    uint32_t methodRow;
    uint32_t status;
    uint32_t reason;
    uint64_t enqueueUs;
    uint64_t queuedUs;            // when it became queued (a request held for its events: when its waits were reached)
    uint64_t deadlineUs;          // kNoDeadline while held for its events
    uint64_t asyncStartUs;
    uint64_t asyncDeadlineUs;
    PianoAneRequestHeader header;
    uint32_t replySize;
    uint32_t scalarOutCount;
    uint64_t scalarOut0;
    uint64_t asyncRef[kAsyncRefWords];
    uint32_t asyncRefCount;
    uint64_t wakePort;
    ClientEvidence *clientEvidence;
    uint32_t abortResult;
    uint32_t abortCount;
    uint64_t abortCallback;
    uint64_t abortRefcon;
    uint64_t abortArgs[kMaxAsyncArgs];
    Blob *evidence;
    uint32_t evidenceCount;
    uint64_t evidenceBytes;
    CallerMap *maps;
    CallerMap *retired;           // caller maps that ended while the caller waits: it releases them before returning
    EventSet *events;             // its shared events (null: none)
    bool answer;                  // an async no-wait call with events: the kext answers it once its waits are armed
    bool answered;                // the kext answered the call (kPianoAneRequestAnswered): no caller waits; it ends with
                                  // exactly one message (the helper's final one, or the failure message, abortSends)
    bool announce;                // answered: the helper still has to see its announcement (kPianoAneRequestAnnounce)
    bool notified;                // answered: the helper's final message was sent (prepareNotify)
    bool closed;                  // its client closed: nothing is sent or signalled for it any more, it only releases
    bool registering;             // its wait notifications are being registered: it stays held until settleEvents
    bool ran;                     // the helper took it: its type-0 signals are due when it ends
    bool startDue;                // dequeued: its type-2/3 signals go when unpin() settles the WaitRequest
    uint8_t *inlineBytes() { return reinterpret_cast<uint8_t *>(this + 1); }
    const uint8_t *inlineBytes() const { return reinterpret_cast<const uint8_t *>(this + 1); }
    uint8_t *reply() { return inlineBytes() + header.structIn; }
};

// An ending request's abort completion goes (after its type-0 signals, before its reference is released): it was
// aborted, the kext owns its async reference, the helper set a target, and its client did not close (nobody would hear).
inline bool abortSends(const Request *r) { return r->asyncOwned && r->abortPending && r->abortTarget && !r->closed; }

struct Garbage {
    EventSignal *signals = nullptr;   // performed first: before any abort completion or release of the same drain
    Request *requests = nullptr;
    SurfaceMap *surfaceMaps = nullptr;
    CallerMap *callerMaps = nullptr;
    Blob *blobs = nullptr;
    bool wakeCallers = false;
    bool wakeHelper = false;
    bool rearmTimer = false;
};

struct Access {
    Request *request = nullptr;
    void *client = nullptr;
    uint64_t address = 0;
    uint64_t length = 0;
    uint32_t surfaceId = 0;
    uint64_t generation = 0;
};

struct LockAccess {
    SurfaceMap *map = nullptr;
    void *handle = nullptr;
    uint32_t slot = 0;
    uint32_t kind = 0;
    uint32_t options = 0;
    bool lock = false;
};

// One async notification prepared under the lock and sent after it (the request stays pinned until finishNotify).
struct Notify {
    Request *request = nullptr;
    EventSignal *signal = nullptr;    // a final notification's type-0 signals: performed before the send
    uint64_t ref[kAsyncRefWords] = {};
    uint64_t wakePort = 0;
    uint64_t callback = 0;
    uint64_t refcon = 0;
    uint64_t args[kMaxAsyncArgs] = {};
    uint32_t count = 0;
    uint32_t result = 0;
};

struct Outcome {
    uint32_t status;
    uint32_t reason;
    uint64_t requestId;
    uint64_t waitUs;
    bool asyncAdopted;
};

// MapCallerRange's page layout (review F2). A mapping is page-granular while the named range is byte-precise, so only
// the pages wholly inside the range are mapped from the caller; a partly covered first or last page is a private
// zero-filled page holding just the range's bytes of it (a copy taken at map time). The helper's address is the
// mapping's start + headOffset, its length the range's; every other byte it can read in the mapping is zero.
struct MapSplit {
    uint64_t headOffset;          // the range's first byte within its page
    uint64_t headBytes;           // bytes copied into the private first page (0: the first page is wholly inside)
    uint64_t middleAddress;       // the whole pages mapped from the caller: [middleAddress, + middleBytes)
    uint64_t middleBytes;
    uint64_t tailAddress;         // the last page's start when it is a private page
    uint64_t tailBytes;           // bytes copied into the private last page (0: none)
    uint64_t pages;               // pages of the mapping (head + middle + tail)
    bool direct;                  // page-aligned start and end: one direct mapping of the caller's pages
};

// False only for what beginAccess already refuses (length 0, address + length overflowing) or a page size that is
// not a power of two.
inline bool splitCallerMap(uint64_t address, uint64_t length, uint64_t page, MapSplit &out)
{
    out = MapSplit{};
    if (!page || (page & (page - 1)) || !length || address > UINT64_MAX - length) return false;
    const uint64_t mask = page - 1, end = address + length;
    const uint64_t first = address & ~mask, last = (end - 1) & ~mask;   // the pages of the first and the last byte
    out.headOffset = address & mask;
    out.pages = (last - first) / page + 1;
    if (!out.headOffset && !(end & mask)) {
        out.direct = true;
        out.middleAddress = address;
        out.middleBytes = length;
        return true;
    }
    if (first == last) {                                     // one partly covered page
        out.headBytes = length;
        return true;
    }
    out.headBytes = out.headOffset ? page - out.headOffset : 0;
    out.middleAddress = out.headOffset ? first + page : first;
    out.tailBytes = end & mask;
    out.tailAddress = out.tailBytes ? last : 0;
    const uint64_t middleEnd = out.tailBytes ? last : end;
    out.middleBytes = middleEnd - out.middleAddress;
    return true;
}

// Env: static alloc(size) (zeroed) / release(pointer, size), and the side effects drain() performs:
// sendAsync(ref, wakePort, callback, refcon, result, args, n) (the kext: setAsyncReference64 on a copy of ref, then
// sendAsyncResult64), releaseAsync(ref), releaseClient(client), releaseCallerMap(handle),
// undoSurfaceLock(handle, kind, options), releaseSurfaceMap(handle); and armTimer(deadlineUs), which armDeadlines()
// calls under the lock (the kext: thread_call_enter_delayed, which does not block). The shared events, outside the
// lock: resolveEvent(client, port) (a retained event of the user client's task, or null), eventValue(event) (its
// completed value), signalEvent(event, value), releaseEvent(event).
template <class Env>
class Core {
public:
    // ---- allocation outside the lock ----

    static Request *prepare(const Submission &s)
    {
        if (s.structInSize > kMaxInline || s.scalarInCount > kPianoAneMaxScalarIn || s.structOutSize > 0x10000) {
            return nullptr;
        }
        const uint64_t size = sizeof(Request) + uint64_t{s.structInSize} + s.structOutSize;
        auto *r = static_cast<Request *>(Env::alloc(size));
        if (!r) return nullptr;
        r->allocSize = size;
        r->clientId = s.clientId;
        r->client = s.client;
        r->async = s.async;
        r->methodRow = (s.path == Path::Direct ? 11u : 0u) + (s.selector < 11 ? s.selector : 0u);
        PianoAneRequestHeader &h = r->header;
        h.size = sizeof(PianoAneRequestHeader);
        h.kind = kPianoAneKindCall;
        h.clientId = s.clientId;
        h.pid = s.pid;
        h.openType = s.openType;
        if (s.process) {
            size_t i = 0;
            for (; i + 1 < sizeof(h.process) && s.process[i]; ++i) h.process[i] = s.process[i];
            h.process[i] = 0;
        }
        h.path = s.path == Path::Direct ? kPianoAnePathDirect : kPianoAnePathRegular;
        h.selector = s.selector;
        h.flags = s.async ? kPianoAneRequestAsync : 0;
        h.scalarInCount = s.scalarInCount;
        for (uint32_t i = 0; i < s.scalarInCount; ++i) h.scalarIn[i] = s.scalarIn[i];
        h.structIn = s.structInSize;
        h.structOut = s.structOutSize;
        h.scalarOutMax = s.scalarOutMax;
        if (s.structInSize) memcpy(r->inlineBytes(), s.structIn, s.structInSize);
        if (s.async && s.asyncRef) {
            r->asyncRefCount = s.asyncRefCount < kAsyncRefWords ? s.asyncRefCount : kAsyncRefWords;
            for (uint32_t i = 0; i < r->asyncRefCount; ++i) r->asyncRef[i] = s.asyncRef[i];
        }
        r->wakePort = s.wakePort;
        r->clientEvidence = s.clientEvidence;
        r->abortResult = kReturnAborted;
        return r;
    }

    static Blob *newBlob(uint64_t size)
    {
        if (size > kMaxCopy) return nullptr;
        auto *b = static_cast<Blob *>(Env::alloc(sizeof(Blob) + size));
        if (b) b->size = static_cast<uint32_t>(size);
        return b;
    }

    static void freeBlob(Blob *b)
    {
        if (b) Env::release(b, sizeof(Blob) + b->size);
    }

    static CallerMap *newCallerMap() { return static_cast<CallerMap *>(Env::alloc(sizeof(CallerMap))); }
    static void freeCallerMap(CallerMap *m) { Env::release(m, sizeof(CallerMap)); }
    static SurfaceMap *newSurfaceMap() { return static_cast<SurfaceMap *>(Env::alloc(sizeof(SurfaceMap))); }
    static void freeSurfaceMap(SurfaceMap *m) { Env::release(m, sizeof(SurfaceMap)); }

    // A request that never entered the table (prepare() succeeded, submit() not called).
    static void discard(Request *r)
    {
        if (!r) return;
        if (r->events) releaseEvents(r->events);
        Env::release(r, r->allocSize);
    }

    // ---- shared events, outside the lock ----

    // Before submit, outside the lock. Read the list address from the same inline snapshot the helper sees.
    // Both the copy and the port lookups use the retained user client. The caller can free the list as soon
    // as we answer, so keep only the resolved entries. The list itself is never helper access evidence.
    template <class Read>
    static uint32_t loadEvents(Request *r, Read &&read)
    {
        const auto &h = r->header;
        if (h.path != kPianoAnePathDirect || h.selector != kProgramSendRequestSelector ||
            h.structIn < kRequestEvents + sizeof(uint64_t)) return kReturnSuccess;
        const uint64_t list = load64(r->inlineBytes() + kRequestEvents);
        if (!list) return kReturnSuccess;
        auto *block = static_cast<uint8_t *>(Env::alloc(kEventsBytes));
        if (!block) return kReturnNoMemory;
        uint32_t status = read(r->client, list, kEventsBytes, block);
        if (status == kReturnSuccess) status = resolveEvents(r->client, block, &r->events);
        Env::release(block, kEventsBytes);
        // The no-wait call returns as soon as registration succeeds. Waiting on the helper here could
        // deadlock the caller that will supply the producer of the missing signal.
        r->answer = r->events && r->async && h.scalarInCount && h.scalarIn[0] == 0;
        return status;
    }

private:
    // The request's list, as the kext copied it from the caller during the call (block: kEventsBytes): each count at
    // most kMaxEvents, else kReturnBadArgument (the reference driver's status); every port resolved in the user
    // client's task (Env::resolveEvent), else kReturnNotFound and nothing is kept. A wait already reached is reached
    // now and needs no notification. Two empty lists give no set (*out null).
    static uint32_t resolveEvents(void *client, const uint8_t *block, EventSet **out)
    {
        *out = nullptr;
        const uint32_t waits = load32(block + kEventsWaitCount), signals = load32(block + kEventsSignalCount);
        if (waits > kMaxEvents || signals > kMaxEvents) return kReturnBadArgument;
        if (!waits && !signals) return kReturnSuccess;
        auto *s = static_cast<EventSet *>(Env::alloc(sizeof(EventSet)));
        if (!s) return kReturnNoMemory;
        s->refs = 1;
        s->start.by = 1;
        s->end.by = 2;
        uint32_t result = kReturnSuccess;
        for (uint32_t i = 0; i < waits + signals && result == kReturnSuccess; ++i) {
            const bool wait = i < waits;
            const uint8_t *e = block + (wait ? kEventsWaits + i * kEventStride : kEventsSignals + (i - waits) * kEventStride);
            EventEntry &entry = wait ? s->wait[s->waits] : s->signal[s->signals];
            entry.event = Env::resolveEvent(client, load32(e + kEventPort));
            if (!entry.event) {
                result = kReturnNotFound;
                break;
            }
            entry.type = load32(e + kEventType);
            entry.value = load64(e + kEventValue);
            if (wait) {
                ++s->waits;
                entry.reached = Env::eventValue(entry.event) >= entry.value;
                entry.armed = !entry.reached;
                s->open += entry.armed;
            } else {
                ++s->signals;
                entry.action = entry.type == kSignalAtEnd                                      ? s->end.by
                               : entry.type == kSignalAtSend || entry.type == kSignalAtStart ? s->start.by
                                                                                             : 0;
                s->start.count += entry.action == s->start.by;
                s->end.count += entry.action == s->end.by;
            }
        }
        if (result != kReturnSuccess) {
            releaseEvents(s);
            return result;
        }
        s->start.set = s->end.set = s;
        *out = s;
        return kReturnSuccess;
    }

public:
    // The registration step, outside the lock while registering(r) after submit(): listen(id, event, value) for each
    // armed wait (armed, event and value are fixed after loadEvents; the caller's reference keeps the set). Returns the
    // first failure, for settleEvents.
    template <class Listen>
    static uint32_t armWaits(const Request *r, Listen &&listen)
    {
        const EventSet *s = r->events;
        for (uint32_t i = 0; i < s->waits; ++i) {
            if (!s->wait[i].armed) continue;
            const uint32_t rc = listen(r->id, s->wait[i].event, s->wait[i].value);
            if (rc != kReturnSuccess) return rc;
        }
        return kReturnSuccess;
    }

    static void releaseEvents(EventSet *s)
    {
        if (__atomic_sub_fetch(&s->refs, 1, __ATOMIC_ACQ_REL)) return;
        for (uint32_t i = 0; i < s->waits; ++i) Env::releaseEvent(s->wait[i].event);
        for (uint32_t i = 0; i < s->signals; ++i) Env::releaseEvent(s->signal[i].event);
        Env::release(s, sizeof(EventSet));
    }

    // One prepared signal action: its entries signalled with their values, then its reference dropped.
    static void runSignal(EventSignal *a)
    {
        EventSet *s = a->set;
        const uint8_t by = a->by;
        for (uint32_t i = 0; i < s->signals; ++i) {
            if (s->signal[i].action == by) Env::signalEvent(s->signal[i].event, s->signal[i].value);
        }
        releaseEvents(s);
    }

    // ---- the side effects, outside the lock ----

    static void drain(Garbage &g)
    {
        while (EventSignal *a = g.signals) {
            g.signals = a->next;
            runSignal(a);
        }
        while (Request *r = g.requests) {
            g.requests = r->next;
            if (abortSends(r)) {
                Env::sendAsync(r->asyncRef, r->wakePort, r->abortCallback, r->abortRefcon, r->abortResult, r->abortArgs,
                               r->abortCount);
            }
            if (r->asyncOwned) Env::releaseAsync(r->asyncRef);
            if (r->client) Env::releaseClient(r->client);
            if (r->events) releaseEvents(r->events);
            Env::release(r, r->allocSize);
        }
        while (SurfaceMap *m = g.surfaceMaps) {
            g.surfaceMaps = m->next;
            for (const LockRecord &l : m->locks) {
                for (uint32_t i = 0; i < l.count; ++i) Env::undoSurfaceLock(m->handle, l.kind, l.options);
            }
            if (m->handle) Env::releaseSurfaceMap(m->handle);
            freeSurfaceMap(m);
        }
        while (CallerMap *m = g.callerMaps) {
            g.callerMaps = m->next;
            if (m->handle) Env::releaseCallerMap(m->handle);
            freeCallerMap(m);
        }
        while (Blob *b = g.blobs) {
            g.blobs = b->next;
            freeBlob(b);
        }
    }

    // ---- helper lifecycle (under the lock) ----

    bool helperAttached() const { return fAttached; }
    bool helperDetaching() const { return fDetaching; }
    // Client calls go to the helper (2.5) only while it is ready, the state in which an engine is offered; else 2.1. A
    // helper that is attached and not ready changes nothing for any client.
    bool forwarding() const { return fAttached && fReady && !fDetaching; }
    uint64_t generation() const { return fGeneration; }
    bool isHelper(uint64_t generation) const { return fAttached && !fDetaching && generation == fGeneration; }

    // A helper operation (one control call) is admitted for its connection's generation and counted until it ended,
    // its side effects included: helperGone() waits for them, so no operation of an old connection runs once the next
    // helper can attach (and none can adopt the next generation's ids or tokens). Every state-changing method below
    // also checks the operation's generation under the lock, so an operation admitted before a detach began changes
    // nothing after it.
    bool beginHelperOp(uint64_t generation)
    {
        if (!isHelper(generation)) return false;
        ++fHelperOps;
        return true;
    }
    // True when the last operation of a detaching helper ended (the kext wakes the exit waiting in helperGone).
    bool endHelperOp()
    {
        if (fHelperOps) --fHelperOps;
        return fDetaching && !fHelperOps;
    }
    uint32_t helperOps() const { return fHelperOps; }

    // A new connection needs a live transport (listener and deadline timer) and the previous sweep finished.
    uint64_t attachHelper(int32_t pid)
    {
        if (fAttached || fDetaching || fEventsStopped) return 0;
        fAttached = true;
        fReady = false;
        fHelperPid = pid;
        ++fGeneration;
        ++fStats[kPianoAneStat_helper_attaches];
        return fGeneration;
    }

    // The helper's exit, step 1 (helper close or death): ready is cleared and the helper no longer counts as attached
    // for new calls (they take the no-helper path) or for its own requests. The kext then removes what it published
    // (2.4) and runs step 2. Returns false for a stale generation.
    bool beginDetach(uint64_t generation)
    {
        if (!fAttached || fDetaching || generation != fGeneration) return false;
        fDetaching = true;
        fReady = false;
        fAneType = 0;
        ++fStats[kPianoAneStat_helper_detaches];
        return true;
    }

    // Step 2, the sweep: every waiting caller gets its refusal (helper_died); every request leaves the table (an async
    // pending or answered one with its abort completion: for an answered call the failure message the helper set at its
    // announcement, after its type 0; without a target silently, an answered call counted events_lost); every surface
    // mapping leaves its table.
    // drain() then does the IOKit side in the contract's order, and helperGone() lets the next helper attach.
    void sweepDetached(Garbage &g)
    {
        if (!fDetaching) return;
        for (Request *&slot : fSlots) {
            Request *r = slot;
            if (!r) continue;
            switch (r->state) {
                case State::EventWait:
                case State::Queued:
                case State::Dequeued:
                    finishCaller(r, kReturnUnsupported, kPianoAneReason_helper_died);
                    if (r->answered) markAbort(r);   // the call returned: only its failure message can tell it
                    break;
                case State::AsyncPending:
                    markAbort(r);
                    break;
                case State::Cancelled:
                case State::Ended:
                    break;
            }
            end(r, g);
        }
        while (SurfaceMap *m = fSurfaceMaps) {
            fSurfaceMaps = m->next;
            retireSurfaceMap(m, g);
        }
        fNoticeHead = fNoticeCount = 0;
        g.wakeCallers = g.wakeHelper = true;
    }

    // Both steps at once (the host tests; the kext runs them with the unpublish between).
    void detachHelper(uint64_t generation, Garbage &g)
    {
        if (beginDetach(generation)) sweepDetached(g);
    }

    // Step 3, once the operations still running for the old connection ended (false: wait for endHelperOp, retry).
    bool helperGone()
    {
        if (!fDetaching) return true;
        if (fHelperOps) return false;
        fDetaching = false;
        fAttached = false;
        fHelperPid = 0;
        return true;
    }

    void setReady(bool ready, uint32_t aneType)
    {
        fReady = ready;
        fAneType = ready ? aneType : 0;
    }
    bool ready() const { return fReady; }
    uint32_t aneType() const { return fAneType; }
    int32_t helperPid() const { return fHelperPid; }

    // ---- clients (under the lock) ----

    uint64_t newClientId() { return ++fNextClientId; }

    void countOpen(Path path, bool refused)
    {
        if (refused) ++fStats[kPianoAneStat_opens_refused];
        else ++fStats[path == Path::Direct ? kPianoAneStat_opens_direct : kPianoAneStat_opens_regular];
    }

    // A call answered without the transport (2.1): no helper, or no method row matched.
    void countDirectReply(bool noHelper, bool matched, uint32_t status, uint32_t selector, Path path)
    {
        ++fStats[kPianoAneStat_calls_total];
        if (noHelper) ++fStats[kPianoAneStat_calls_no_helper];
        if (status == kReturnSuccess) return;
        const uint32_t reason = !matched ? kPianoAneReason_unmatched : kPianoAneReason_no_helper;
        ++fStats[!matched ? kPianoAneStat_refused_unmatched : kPianoAneStat_refused_no_helper];
        noteRefusal(selector, path, reason);
    }

    // A client's selector-0 input (kClientOpenBytes, inline): kept as client evidence. An input equal to one already
    // kept adds nothing (a client reopening with the same values never evicts); past kClientOpenSnapshots distinct
    // ones the oldest goes (a per-client kernel memory bound, 64 x 0x88 bytes).
    void noteClientOpen(ClientEvidence *ce, const uint8_t *bytes)
    {
        if (!ce || ce->dropped || !bytes) return;
        for (uint32_t i = 0; i < ce->count; ++i) {
            if (!memcmp(ce->open[i], bytes, kClientOpenBytes)) return;
        }
        memcpy(ce->open[ce->next], bytes, kClientOpenBytes);
        ce->next = (ce->next + 1) % kClientOpenSnapshots;
        if (ce->count < kClientOpenSnapshots) ++ce->count;
        ++fStats[kPianoAneStat_client_opens_kept];
    }

    // The owning client closed: its client evidence is dropped; tell the helper (kind 2) and cancel its requests (as
    // on a deadline, reason caller_abort); an async pending one ends and its reference is released without a
    // completion. Nobody hears any more: none of its requests sends a message or signals an event after this, each
    // only releases (closed). Its surface mappings stay valid and count as orphaned.
    void clientClosed(uint64_t clientId, ClientEvidence *ce, Garbage &g)
    {
        if (ce) {
            memset(ce->open, 0, sizeof ce->open);
            ce->count = ce->next = 0;
            ce->dropped = true;
        }
        for (Request *&slot : fSlots) {
            Request *r = slot;
            if (!r || r->clientId != clientId) continue;
            r->closed = true;
            switch (r->state) {
                case State::EventWait:
                case State::Queued:
                    finishCaller(r, kReturnAborted, kPianoAneReason_caller_abort);
                    end(r, g);
                    break;
                case State::Dequeued:
                    finishCaller(r, kReturnAborted, kPianoAneReason_caller_abort);
                    r->state = State::Cancelled;
                    r->cancelNotice = true;
                    break;
                case State::AsyncPending:
                    end(r, g);
                    break;
                case State::Cancelled:
                case State::Ended:
                    break;
            }
        }
        for (SurfaceMap *m = fSurfaceMaps; m; m = m->next) {
            if (m->clientId == clientId) m->orphaned = true;
        }
        if (fAttached && !fDetaching) pushNotice(kPianoAneKindClientClosed, 0, clientId);
        g.wakeCallers = g.wakeHelper = true;
    }

    // ---- a forwarded call (under the lock) ----

    // Takes ownership of r (prepared). On refusal r goes to the garbage list and *refusal is set.
    // Returns true when the request is queued; *first is set for the first forwarded call of its (path, selector).
    bool submit(Request *r, uint64_t nowUs, bool clientClosed, Garbage &g, Outcome *refusal, bool *first)
    {
        ++fStats[kPianoAneStat_calls_total];
        uint32_t reason = kPianoAneReason_none;
        Request **free = nullptr;
        if (fEventsStopped) reason = kPianoAneReason_no_helper;
        else if (!fAttached || fDetaching) reason = kPianoAneReason_helper_died;
        else if (clientClosed) reason = kPianoAneReason_caller_abort;
        else {
            // A held request occupies one slot, just like a runnable request.
            for (Request *&slot : fSlots) {
                if (!slot) {
                    free = &slot;
                    break;
                }
            }
            if (!free) reason = kPianoAneReason_queue_full;
        }
        if (reason != kPianoAneReason_none) {
            const uint32_t status = reason == kPianoAneReason_caller_abort ? kReturnAborted : kReturnUnsupported;
            countRefusal(reason, r->header.selector, r->header.path);
            *refusal = Outcome{status, reason, 0, 0, false};
            r->refs = 0;
            r->state = State::Ended;
            r->asyncOwned = false;
            r->next = g.requests;
            g.requests = r;
            return false;
        }
        r->id = ++fNextRequestId;
        r->header.requestId = r->id;
        r->state = State::Queued;
        r->callerWaiting = true;
        r->refs = 2;                       // the table and the waiting caller
        r->enqueueUs = r->queuedUs = nowUs;
        r->deadlineUs = nowUs + kDefaultDeadlineUs;
        *free = r;
        ++fStats[kPianoAneStat_calls_forwarded];
        const uint32_t bit = 1u << r->methodRow;
        *first = !(fFirstSeen & bit);
        fFirstSeen |= bit;
        if (r->events) {
            ++fStats[kPianoAneStat_events_requests];
            fStats[kPianoAneStat_events_waits] += r->events->waits;
            // Held (EventWait) while notifications are registered outside the lock, then by settleEvents until every
            // wait is reached; a request without such a wait is held only for settleEvents (registering). No time
            // bound while held: its deadline starts when it is queued (queue()).
            r->state = State::EventWait;
            r->registering = true;
            r->deadlineUs = kNoDeadline;
            return true;
        }
        g.wakeHelper = true;
        return true;
    }

    // A request with events after submit(): true while its wait notifications are to be registered (outside the lock,
    // for every wait marked armed; armed never changes after loadEvents).
    bool registering(const Request *r) const { return r->registering; }

    // After the registration (status: the first failure, or success): a failure refuses the call with that status
    // (nothing ran; notifications already registered stay with their events and find nothing later). Else the request
    // is queued once every wait is reached, and a call to answer (loadEvents) is answered now: true, the caller
    // returns success with no outputs at once (the kext then owns the async reference, kPianoAneRequestAnswered), and
    // the helper is shown its announcement before anything else of it, so that it can set the failure message before
    // the call can be lost.
    bool settleEvents(Request *r, uint32_t status, uint64_t nowUs, Garbage &g)
    {
        if (!r->registering) return false;
        r->registering = false;
        // During unpublish the old helper is already gone for WaitRequest. Leave the caller's reference
        // with the caller for the detach sweep, instead of answering a call nobody can acknowledge.
        if (r->state != State::EventWait || fDetaching) return false;
        if (status != kReturnSuccess) {
            finishCaller(r, status, kPianoAneReason_no_memory);
            end(r, g);
            return false;
        }
        if (!r->events->open) queue(r, nowUs, g);
        if (!r->answer) return false;
        r->answered = true;
        r->announce = true;
        r->header.flags |= kPianoAneRequestAnswered;
        r->asyncOwned = true;
        r->callerWaiting = false;
        r->replyReady = true;
        r->status = kReturnSuccess;
        ++fStats[kPianoAneStat_events_answered];
        ++fStats[kPianoAneStat_calls_completed];
        g.wakeHelper = true;
        unref(r, g);   // the caller's reference: it returns now
        return true;
    }

    // An IOSurface notification (any thread, under the lock): event reached at least value (the value it was
    // registered with). id is the request's, as registered; a request that ended (or went on) meanwhile is not found
    // or not held, and nothing changes.
    void eventReached(uint64_t id, const void *event, uint64_t value, uint64_t nowUs, Garbage &g)
    {
        Request *r = find(id);
        bool changed = false;
        if (!fDetaching && r && r->events && r->state == State::EventWait) {
            EventSet *s = r->events;
            for (uint32_t i = 0; i < s->waits; ++i) {
                EventEntry &e = s->wait[i];
                if (e.reached || e.event != event || e.value > value) continue;
                e.reached = true;
                --s->open;
                ++fStats[kPianoAneStat_events_waits_reached];
                changed = true;
            }
            if (!s->open && !r->registering) queue(r, nowUs, g);
        }
        if (!changed) ++fStats[kPianoAneStat_events_callbacks_stale];
    }

    // The kext stops: every request still held for its events ends (no notification can release it any more): a
    // waiting caller with kReturnNotAttached, an answered call with its failure message (after its type 0; the kext's
    // drain at stop still sends); later notifications find nothing. A callback may already have queued its request.
    // Stop forwarding in this same locked step. True means the stop owns the normal detach sweep for all remaining
    // requests, including those still waiting for a final notification when the timer goes away.
    bool beginStop(Garbage &g)
    {
        fEventsStopped = true;
        for (Request *&slot : fSlots) {
            Request *r = slot;
            if (!r || r->state != State::EventWait) continue;
            finishCaller(r, kReturnNotAttached, kPianoAneReason_no_helper);
            if (r->answered) markAbort(r);
            end(r, g);
        }
        g.wakeCallers = true;
        return beginDetach(fGeneration);
    }
    bool eventsStopped() const { return fEventsStopped; }

    uint64_t deadlineUs(const Request *r) const { return r->deadlineUs; }

    // After callerCheck returned Done: true while an access to the caller's task that was admitted before the request
    // ended is still running (CopyIn / CopyOut / MapCallerRange / MapSurface). The calling thread waits for it (the
    // last access to end wakes the callers) before callerFinish, so no access touches its memory after it returned and
    // reused it (review F1). The accesses are the kext's own bounded VM and lookup calls; the helper's side of a copy
    // is done before or after the access, never inside it.
    bool callerBusy(const Request *r) const { return r->accesses != 0; }

    // After each wake of the caller (or before its first sleep): Done when its outcome is final. A timed-out or
    // aborted wait cancels the request: still held or queued, it leaves the table; dequeued, it stays known to the
    // helper as kind 3 until the helper completes it. Held for its events there is no deadline (kNoDeadline): only its
    // waits reached (queue() wakes it to take up its deadline), a signal to the thread, the client's close, the
    // helper's exit or the kext's stop end the wait.
    Step callerCheck(Request *r, uint64_t nowUs, bool interrupted, Garbage &g)
    {
        if (r->replyReady) return Step::Done;
        if (!interrupted && nowUs < r->deadlineUs) return Step::Wait;
        finishCaller(r, interrupted ? kReturnAborted : kReturnUnsupported,
                     interrupted ? kPianoAneReason_caller_abort : kPianoAneReason_deadline);
        if (r->state == State::Queued || r->state == State::EventWait) {
            end(r, g);
        } else if (r->state == State::Dequeued) {
            r->state = State::Cancelled;
            r->cancelNotice = true;
            g.wakeHelper = true;
        }
        return Step::Done;
    }

    // The caller's result (only after callerCheck returned Done and callerBusy false), then its reference is dropped.
    // The caller maps its request ended while it waited go to the caller's garbage: the calling thread unmaps them
    // from the helper (drain) before it returns. Maps of a cancelled request stay with it until its late Complete,
    // Unmap or the helper's death.
    Outcome callerFinish(Request *r, uint64_t nowUs, uint8_t *structOut, uint32_t *structOutSize,
                         uint64_t *scalarOut, uint32_t *scalarOutCount, Garbage &g)
    {
        Outcome out{r->status, r->reason, r->id, nowUs - r->enqueueUs, false};
        r->callerWaiting = false;
        while (CallerMap *m = r->retired) {
            r->retired = m->next;
            m->next = g.callerMaps;
            g.callerMaps = m;
        }
        *structOutSize = 0;
        *scalarOutCount = 0;
        if (r->reason == kPianoAneReason_none) {
            // The helper's Complete: its status and outputs (IPC returns no outputs with an error status).
            if (r->replySize && structOut) memcpy(structOut, r->reply(), r->replySize);
            *structOutSize = r->replySize;
            if (r->scalarOutCount && scalarOut) scalarOut[0] = r->scalarOut0;
            *scalarOutCount = r->scalarOutCount;
            out.asyncAdopted = r->asyncOwned;
            ++fStats[kPianoAneStat_calls_completed];
        } else {
            countRefusal(r->reason, r->header.selector, r->header.path);
        }
        if (out.waitUs > fStats[kPianoAneStat_max_wait_us]) fStats[kPianoAneStat_max_wait_us] = out.waitUs;
        unref(r, g);
        return out;
    }

    // ---- the helper's requests (under the lock) ----

    // The next item for WaitRequest: a notice (kind 2 / 3), the oldest announcement of an answered call (its header
    // with kPianoAneRequestAnnounce and its inline bytes; its state does not change), or the oldest queued call, which
    // becomes dequeued. An answered call's announcement always comes before the call (both wait in the table; the
    // announcement is set in the same locked step that answers it, before it can be queued). A call or announcement is
    // pinned (*pinned) so the caller of dequeue can copy its inline bytes after the lock; unpin() it then. The item
    // must fit the helper's buffer (capacity: the header, plus a call's inline bytes); one that does not stays where
    // it is and *noSpace is set (the helper retries with a larger buffer; the order is kept).
    bool takeNext(uint64_t generation, uint64_t nowUs, PianoAneRequestHeader &out, Request **pinned,
                  uint64_t capacity = UINT64_MAX, bool *noSpace = nullptr)
    {
        *pinned = nullptr;
        if (noSpace) *noSpace = false;
        if (!isHelper(generation)) return false;
        const bool headerFits = capacity >= sizeof(PianoAneRequestHeader);
        if (fNoticeCount) {
            if (!headerFits) {
                if (noSpace) *noSpace = true;
                return false;
            }
            const Notice &n = fNotices[fNoticeHead];
            fNoticeHead = (fNoticeHead + 1) % kNoticeCapacity;
            --fNoticeCount;
            out = PianoAneRequestHeader{};
            out.size = sizeof(PianoAneRequestHeader);
            out.kind = n.kind;
            out.requestId = n.requestId;
            out.clientId = n.clientId;
            return true;
        }
        Request *oldest = nullptr, *announce = nullptr;
        for (Request *r : fSlots) {
            if (!r) continue;
            if (r->cancelNotice) {
                if (!headerFits) {
                    if (noSpace) *noSpace = true;
                    return false;
                }
                r->cancelNotice = false;
                out = PianoAneRequestHeader{};
                out.size = sizeof(PianoAneRequestHeader);
                out.kind = kPianoAneKindCallCancelled;
                out.requestId = r->id;
                out.clientId = r->clientId;
                return true;
            }
            if (r->announce && (!announce || r->id < announce->id)) announce = r;
            if (r->state == State::Queued && (!oldest || r->id < oldest->id)) oldest = r;
        }
        Request *next = announce ? announce : oldest;
        if (!next) return false;
        if (capacity < sizeof(PianoAneRequestHeader) + uint64_t{next->header.structIn}) {
            if (noSpace) *noSpace = true;
            return false;
        }
        out = next->header;
        out.inlineBytes = next->header.structIn;
        if (next == announce) {
            announce->announce = false;
            out.flags |= kPianoAneRequestAnnounce;
            out.remainingMs = 0;
            ++fStats[kPianoAneStat_events_announced];
        } else {
            oldest->state = State::Dequeued;
            oldest->ran = true;
            oldest->startDue = oldest->events != nullptr;
            out.remainingMs = static_cast<uint32_t>(oldest->deadlineUs > nowUs ? (oldest->deadlineUs - nowUs) / kUsPerMs : 0);
        }
        ++next->refs;
        *pinned = next;
        return true;
    }

    // After a WaitRequest copied the call out: its start signals (types 2, 3: sent, started) are queued here, so the
    // WaitRequest performs them before it returns the call to the helper.
    void unpin(Request *r, Garbage &g)
    {
        if (r->startDue) {
            r->startDue = false;
            g.signals = queueSignal(r->events->start, g.signals);
        }
        unref(r, g);
    }

    void countWait() { ++fStats[kPianoAneStat_helper_waits]; }

    // Complete: status, scalar outputs (count <= the caller's capacity, which matchMethod bounded by the method's
    // maxScalarOut) and the struct output (exactly the caller's size, or none). A wrong shape refuses the request
    // (bad_complete). A cancelled request's Complete is accepted and ignored. For a successful async call the request
    // becomes async pending with the given deadline (0 = default, cap 600 s).
    uint32_t complete(uint64_t generation, uint64_t id, uint32_t status, uint64_t scalarCount, uint64_t scalar0,
                      uint64_t asyncMs, const void *structOut, uint64_t structOutSize, uint64_t nowUs, Garbage &g)
    {
        if (!isHelper(generation)) return kReturnNotAttached;
        Request *r = find(id);
        if (!r || (r->state != State::Dequeued && r->state != State::Cancelled)) {
            ++fStats[kPianoAneStat_completes_refused];
            return kReturnNotFound;
        }
        if (r->state == State::Cancelled) {
            ++fStats[kPianoAneStat_completes_ignored];
            end(r, g);
            return kReturnSuccess;
        }
        if (r->answered && (status != kReturnSuccess || scalarCount || structOutSize || asyncMs == kPianoAneAsyncFinal)) {
            // The call was answered: its outcome goes only by a message. An error ends it with the failure message
            // the helper set at its announcement (none set: silently, events_lost); outputs, or a final reply (no
            // message would ever come), have nowhere to go and end it the same way.
            const bool error = status != kReturnSuccess;
            ++fStats[error ? kPianoAneStat_async_dropped : kPianoAneStat_completes_refused];
            markAbort(r);
            end(r, g);
            return error ? kReturnSuccess : kReturnBadArgument;
        }
        if (scalarCount > r->header.scalarOutMax || (structOutSize && structOutSize != r->header.structOut)) {
            ++fStats[kPianoAneStat_completes_refused];
            finishCaller(r, kReturnUnsupported, kPianoAneReason_bad_complete);
            end(r, g);
            g.wakeCallers = true;
            return kReturnBadArgument;
        }
        r->status = status;
        r->reason = kPianoAneReason_none;
        r->scalarOutCount = static_cast<uint32_t>(scalarCount);
        r->scalarOut0 = scalarCount ? scalar0 : 0;
        r->replySize = static_cast<uint32_t>(structOutSize);
        if (structOutSize) memcpy(r->reply(), structOut, structOutSize);
        r->replyReady = true;
        // The request's access to its caller ends here (its caller maps go); its CopyIn evidence stays while it is
        // async pending, as the async target rule's "evidence of the request being completed" (it grants no access).
        releaseMaps(r, g);
        if (r->async && status == kReturnSuccess && asyncMs == kPianoAneAsyncFinal) {
            // A final reply (the reference driver answers in the call and sends nothing): the successful return
            // gives the kext the wake port's send right, released once with the request; no async pending.
            r->asyncOwned = true;
            ++fStats[kPianoAneStat_async_final];
            end(r, g);
        } else if (r->async && status == kReturnSuccess) {
            r->state = State::AsyncPending;
            r->asyncOwned = true;
            r->asyncStartUs = nowUs;
            const uint64_t ms = asyncMs ? asyncMs : kPianoAneDefaultAsyncMs;
            r->asyncDeadlineUs = nowUs + (ms > kPianoAneMaxDeadlineMs ? kMaxDeadlineUs : ms * kUsPerMs);
            ++fStats[kPianoAneStat_async_pending_total];
            g.rearmTimer = true;
        } else {
            // A refused async call returns its error to IPC, which destroys the wake port's send right at once.
            if (r->async) ++fStats[kPianoAneStat_async_dropped];
            end(r, g);
        }
        g.wakeCallers = true;
        return kReturnSuccess;
    }

    // The abort completion an async request sends on its deadline or the helper's death. Without a target (callback,
    // refcon) the abort only releases the reference (async_aborted_silent); a target must pass the same rule as
    // AsyncNotify's. An answered call takes it from its announcement on, while still held or queued too: it is its
    // failure message, sent if the call ends without the helper's own message.
    uint32_t setAbortCompletion(uint64_t generation, uint64_t id, uint32_t result, bool hasTarget, uint64_t callback,
                                uint64_t refcon, const uint64_t *args, uint64_t count)
    {
        if (!isHelper(generation)) return kReturnNotAttached;
        Request *r = find(id);
        const bool live = r && (r->state == State::Dequeued || r->state == State::AsyncPending ||
                                (r->answered && (r->state == State::EventWait || r->state == State::Queued)));
        if (!live || !r->async) return kReturnNotFound;
        if (count > kMaxAsyncArgs) return kReturnBadArgument;
        if (hasTarget && !(targetNamed(r, callback) && targetNamed(r, refcon))) return refuseAsyncTarget();
        r->abortTarget = hasTarget;
        r->abortCallback = hasTarget ? callback : 0;
        r->abortRefcon = hasTarget ? refcon : 0;
        r->abortResult = result;
        r->abortCount = static_cast<uint32_t>(count);
        for (uint64_t i = 0; i < count; ++i) r->abortArgs[i] = args[i];
        return kReturnSuccess;
    }

    // AsyncNotify, part 1: an async pending request's reference, its wake port, the target and the args copied out;
    // final ends the request (its reference is released after the send). The callback is an address the client will
    // jump to, so it and the refcon must each be named by the client's own bytes (targetNamed). The request stays
    // pinned until finishNotify.
    uint32_t prepareNotify(uint64_t generation, uint64_t id, uint32_t result, bool final, uint64_t callback,
                           uint64_t refcon, const uint64_t *args, uint64_t count, Notify &n, Garbage &g)
    {
        if (!isHelper(generation)) return kReturnNotAttached;
        Request *r = find(id);
        if (!r || r->state != State::AsyncPending) return kReturnNotFound;
        if (count > kMaxAsyncArgs) return kReturnBadArgument;
        if (!targetNamed(r, callback) || !targetNamed(r, refcon)) return refuseAsyncTarget();
        ++r->refs;
        n.request = r;
        memcpy(n.ref, r->asyncRef, sizeof n.ref);
        n.wakePort = r->wakePort;
        n.callback = callback;
        n.refcon = refcon;
        n.count = static_cast<uint32_t>(count);
        n.result = result;
        for (uint64_t i = 0; i < count; ++i) n.args[i] = args[i];
        ++fStats[kPianoAneStat_async_sent];
        if (final) {
            // Its type-0 signals precede the message that completes it (the reference signals before the result). An
            // answered call's one message is this one: its failure message is not sent any more.
            if (r->events) n.signal = queueSignal(r->events->end, n.signal);
            r->notified = true;
            end(r, g);
        }
        return kReturnSuccess;
    }

    void finishNotify(Notify &n, Garbage &g)
    {
        if (n.request) unref(n.request, g);
        n.request = nullptr;
    }

    // A prepared notification's signals, outside the lock and before the send.
    static void signalBeforeSend(Notify &n)
    {
        if (n.signal) runSignal(n.signal);
        n.signal = nullptr;
    }

    // ExtendDeadline: adds time, capped at 600 s from when the call was queued or from the async start; returns the
    // remaining ms. A request held for its events has no deadline to extend.
    uint32_t extendDeadline(uint64_t generation, uint64_t id, uint64_t extraMs, uint64_t nowUs, uint64_t *remainingMs,
                            Garbage &g)
    {
        if (!isHelper(generation)) return kReturnNotAttached;
        Request *r = find(id);
        if (!r || r->state == State::Cancelled || r->state == State::Ended || r->state == State::EventWait) {
            return kReturnNotFound;
        }
        const uint64_t extra = extraMs > kPianoAneMaxDeadlineMs ? kMaxDeadlineUs : extraMs * kUsPerMs;
        uint64_t &deadline = r->state == State::AsyncPending ? r->asyncDeadlineUs : r->deadlineUs;
        const uint64_t start = r->state == State::AsyncPending ? r->asyncStartUs : r->queuedUs;
        const uint64_t cap = start + kMaxDeadlineUs;
        deadline = deadline + extra > cap ? cap : deadline + extra;
        *remainingMs = deadline > nowUs ? (deadline - nowUs) / kUsPerMs : 0;
        if (r->state == State::AsyncPending || r->answered) g.rearmTimer = true;
        return kReturnSuccess;
    }

    // Async pending requests past their deadline: abort completion once, then release. Returns the earliest remaining
    // async deadline (0 = none).
    uint64_t expireAsync(uint64_t nowUs, Garbage &g)
    {
        uint64_t next = 0;
        for (Request *&slot : fSlots) {
            Request *r = slot;
            if (!r) continue;
            if (r->answered && (r->state == State::Queued || r->state == State::Dequeued)) {
                // An answered call before its Complete (queued, dequeued; held for its events it has no time bound):
                // nobody waits in the call, so its deadline is kept here. Past it, it ends with its failure message
                // (queued: now; dequeued: the helper is told (kind 3) and its Complete ends it).
                if (r->deadlineUs > nowUs) {
                    if (!next || r->deadlineUs < next) next = r->deadlineUs;
                    continue;
                }
                countRefusal(kPianoAneReason_deadline, r->header.selector, r->header.path);
                markAbort(r);
                if (r->state == State::Dequeued) {
                    r->state = State::Cancelled;
                    r->cancelNotice = true;
                    g.wakeHelper = true;
                } else {
                    end(r, g);
                }
                continue;
            }
            if (r->state != State::AsyncPending) continue;
            if (r->asyncDeadlineUs <= nowUs) {
                markAbort(r);
                end(r, g);
            } else if (!next || r->asyncDeadlineUs < next) {
                next = r->asyncDeadlineUs;
            }
        }
        return next;
    }

    // The deadline timer, one locked step: expire what is due, then arm the timer at the earliest remaining async
    // deadline. Computing and arming together means no arm can carry a deadline computed before another thread's
    // (the last arm always reflects the table it saw, and every later change re-arms).
    void armDeadlines(uint64_t nowUs, Garbage &g)
    {
        if (fEventsStopped) return;   // settle() may resume after stop took the timer for cancellation
        const uint64_t next = expireAsync(nowUs, g);
        if (next) Env::armTimer(next);
    }

    // ---- bounded access to the caller (under the lock; the access itself runs outside it) ----

    // The rules of 2.6 for a request the helper has dequeued and not completed. On success the request is pinned
    // (finish with endCopyIn / endAccess / endMapCaller / endMapSurface).
    uint32_t beginAccess(uint64_t generation, Op op, uint64_t id, uint64_t address, uint64_t length, Access &out)
    {
        out = Access{};
        if (!isHelper(generation)) return kReturnNotAttached;
        Request *r = find(id);
        if (!r || r->state != State::Dequeued) return refuseRule(kPianoAneRule_not_in_flight);
        if (op == Op::MapSurface) {
            const uint32_t sid = static_cast<uint32_t>(address);
            if (address > UINT32_MAX) return refuseRule(kPianoAneRule_bad_argument);
            if (sid == 0) return refuseRule(kPianoAneRule_surface_zero);
            if (!evidenceNamesSurface(r, sid)) return refuseRule(kPianoAneRule_surface_not_named);
            if (fSurfaceLive + fSurfaceReserved >= kMaxSurfaceMaps) return refuseRule(kPianoAneRule_surface_limit);
            ++fSurfaceReserved;
            out.surfaceId = sid;
        } else {
            const uint64_t limit = op == Op::MapCaller ? kMaxCallerMap : kMaxCopy;
            if (length == 0) return refuseRule(kPianoAneRule_zero_length);
            if (length > limit) return refuseRule(kPianoAneRule_too_long);
            if (address > UINT64_MAX - length) return refuseRule(kPianoAneRule_overflow);
            const bool named = evidenceNamesRange(r, address, length) ||
                               (op == Op::CopyIn && length <= kMaxAddressCopy && evidenceNamesAddress(r, address));
            if (!named) return refuseRule(kPianoAneRule_not_named);
        }
        ++r->refs;
        ++r->accesses;
        out.request = r;
        out.client = r->client;
        out.address = address;
        out.length = length;
        out.generation = generation;
        return kReturnSuccess;
    }

    // CopyIn's bytes, read by the kext from the caller: kept as evidence while the request is still dequeued and within
    // the 4 MiB budget, else freed (counted when only the budget refused them). No count limit: a CopyIn smaller than
    // kEvidenceMinCharge is charged that much, which bounds the blobs (and their kernel memory) by the budget alone.
    void endCopyIn(Access &a, Blob *bytes, bool copied, Garbage &g)
    {
        Request *r = a.request;
        if (copied) {
            ++fStats[kPianoAneStat_copyin_calls];
            fStats[kPianoAneStat_copyin_bytes] += a.length;
        } else {
            ++fStats[kPianoAneStat_rule_io_error];
        }
        if (bytes && copied && r->state == State::Dequeued) {
            const uint64_t charge = bytes->size < kEvidenceMinCharge ? kEvidenceMinCharge : bytes->size;
            if (r->evidenceBytes + charge <= kEvidenceBudget) {
                bytes->next = r->evidence;
                r->evidence = bytes;
                r->evidenceBytes += charge;
                ++r->evidenceCount;
                bytes = nullptr;
            } else {
                ++fStats[kPianoAneStat_evidence_not_kept];
            }
        }
        if (bytes) {
            bytes->next = g.blobs;
            g.blobs = bytes;
        }
        endCallerAccess(r, g);
        unref(r, g);
        a.request = nullptr;
    }

    void endCopyOut(Access &a, bool copied, Garbage &g)
    {
        if (copied) {
            ++fStats[kPianoAneStat_copyout_calls];
            fStats[kPianoAneStat_copyout_bytes] += a.length;
        } else {
            ++fStats[kPianoAneStat_rule_io_error];
        }
        endCallerAccess(a.request, g);
        unref(a.request, g);
        a.request = nullptr;
    }

    // A caller-range mapping made outside the lock (m->handle set, or null when the mapping failed). It lives with the
    // request (until Complete, Unmap or helper death). A request that ended or was cancelled meanwhile does not get
    // it: the waiting caller releases it before it returns (retired), as it does the maps its Complete ended.
    uint32_t endMapCaller(Access &a, CallerMap *m, uint64_t *token, Garbage &g)
    {
        Request *r = a.request;
        uint32_t result = kReturnSuccess;
        if (!m || !m->handle) {
            ++fStats[kPianoAneStat_rule_io_error];
            result = kReturnNoMemory;
            if (m) {
                m->next = g.callerMaps;
                g.callerMaps = m;
            }
        } else if (!isHelper(a.generation) || r->state != State::Dequeued) {
            result = kReturnNotFound;
            retireCallerMap(r, m, g);
        } else {
            m->token = kCallerMapTokenBit | ++fNextToken;
            m->requestId = r->id;
            m->next = r->maps;
            r->maps = m;
            ++fCallerLive;
            ++fStats[kPianoAneStat_caller_maps_total];
            *token = m->token;
        }
        endCallerAccess(r, g);
        unref(r, g);
        a.request = nullptr;
        return result;
    }

    // A surface mapping made outside the lock (m->handle set, or null when the lookup or mapping failed). It outlives
    // the request; it ends at Unmap or helper death.
    uint32_t endMapSurface(Access &a, SurfaceMap *m, uint64_t *token, Garbage &g)
    {
        Request *r = a.request;
        --fSurfaceReserved;
        uint32_t result = kReturnSuccess;
        if (!m || !m->handle) {
            ++fStats[kPianoAneStat_rule_lookup_failed];
            result = kReturnNotFound;
            if (m) {
                m->next = g.surfaceMaps;
                g.surfaceMaps = m;
            }
        } else if (!isHelper(a.generation)) {
            // The helper left (or is leaving) while the mapping was made: released, never installed.
            result = kReturnNotFound;
            m->next = g.surfaceMaps;
            g.surfaceMaps = m;
        } else {
            m->token = ++fNextToken;
            m->clientId = r->clientId;
            m->generation = a.generation;
            m->surfaceId = a.surfaceId;
            m->refs = 1;
            m->live = true;
            m->orphaned = clientGone(r);
            m->next = fSurfaceMaps;
            fSurfaceMaps = m;
            ++fSurfaceLive;
            ++fStats[kPianoAneStat_surface_maps_total];
            *token = m->token;
        }
        endCallerAccess(r, g);
        unref(r, g);
        a.request = nullptr;
        return result;
    }

    void endAccess(Access &a, Garbage &g)
    {
        if (a.request) {
            endCallerAccess(a.request, g);
            unref(a.request, g);
        }
        a.request = nullptr;
    }

    // Unmap: a caller-range mapping (token bit 63) or a surface mapping.
    uint32_t unmap(uint64_t generation, uint64_t token, Garbage &g)
    {
        if (!isHelper(generation)) return kReturnNotAttached;
        if (token & kCallerMapTokenBit) {
            for (Request *r : fSlots) {
                if (!r) continue;
                for (CallerMap **link = &r->maps; *link; link = &(*link)->next) {
                    CallerMap *m = *link;
                    if (m->token != token) continue;
                    *link = m->next;
                    --fCallerLive;
                    m->next = g.callerMaps;
                    g.callerMaps = m;
                    return kReturnSuccess;
                }
            }
            return refuseRule(kPianoAneRule_unknown_token);
        }
        for (SurfaceMap **link = &fSurfaceMaps; *link; link = &(*link)->next) {
            SurfaceMap *m = *link;
            if (m->token != token) continue;
            *link = m->next;
            retireSurfaceMap(m, g);
            return kReturnSuccess;
        }
        return refuseRule(kPianoAneRule_unknown_token);
    }

    // SurfaceLock on a live surface mapping. A lock is counted on its (kind, options) record once IOSurface took it
    // (undone at Unmap / death, as many times as it is held); any number of locks of one (kind, options) share a
    // record, kMaxSurfaceLocks distinct ones per mapping. An unlock needs a held lock of the same kind (one with the
    // same options first) and IOSurface validates its options; it is uncounted once IOSurface released it.
    uint32_t beginLock(uint64_t generation, uint64_t token, uint32_t kind, uint32_t options, bool lock, LockAccess &out)
    {
        out = LockAccess{};
        if (!isHelper(generation)) return kReturnNotAttached;
        SurfaceMap *m = nullptr;
        if (!(token & kCallerMapTokenBit)) {
            for (SurfaceMap *s = fSurfaceMaps; s; s = s->next) {
                if (s->token == token) {
                    m = s;
                    break;
                }
            }
        }
        if (!m) return refuseRule(kPianoAneRule_unknown_token);
        if (kind > kPianoAneDeviceLockSurface) return refuseRule(kPianoAneRule_bad_argument);
        uint32_t slot = kMaxSurfaceLocks;
        if (lock) {
            uint32_t unused = kMaxSurfaceLocks;
            for (uint32_t i = 0; i < kMaxSurfaceLocks; ++i) {
                const LockRecord &l = m->locks[i];
                if (!l.count && !l.pending) {
                    if (unused == kMaxSurfaceLocks) unused = i;
                } else if (l.kind == kind && l.options == options) {
                    slot = i;
                    break;
                }
            }
            if (slot == kMaxSurfaceLocks) {
                if (unused == kMaxSurfaceLocks) return refuseRule(kPianoAneRule_lock_limit);
                slot = unused;
                m->locks[slot] = LockRecord{kind, options, 0, 0};
            }
            LockRecord &l = m->locks[slot];
            if (l.count >= UINT32_MAX - l.pending) return refuseRule(kPianoAneRule_lock_limit);   // the counter
            ++l.pending;
        } else {
            for (uint32_t i = 0; i < kMaxSurfaceLocks; ++i) {
                const LockRecord &l = m->locks[i];
                if (!l.count || l.kind != kind) continue;
                if (slot == kMaxSurfaceLocks) slot = i;
                if (l.options == options) {
                    slot = i;
                    break;
                }
            }
            if (slot == kMaxSurfaceLocks) return refuseRule(kPianoAneRule_lock_unbalanced);
            LockRecord &l = m->locks[slot];
            --l.count;
            ++l.pending;
        }
        ++m->refs;
        out.map = m;
        out.handle = m->handle;
        out.slot = slot;
        out.kind = kind;
        out.options = options;
        out.lock = lock;
        return kReturnSuccess;
    }

    void endLock(LockAccess &a, bool ok, Garbage &g)
    {
        SurfaceMap *m = a.map;
        if (!m) return;
        LockRecord &l = m->locks[a.slot];
        --l.pending;
        if (a.lock && ok) {
            ++l.count;
            ++fLocksLive;
            ++fStats[kPianoAneStat_surface_locks_total];
        } else if (!a.lock && ok) {
            --fLocksLive;
        } else if (!a.lock) {
            ++l.count;   // IOSurface kept the lock: still held, still undone later
        }
        if (!ok) ++fStats[kPianoAneStat_rule_io_error];
        unrefSurface(m, g);
        a.map = nullptr;
    }

    // A caller refusal outside the request table (no memory for the request): counted like the others.
    void countRefusal(uint32_t reason, uint32_t selector, Path path)
    {
        countRefusal(reason, selector, path == Path::Direct ? kPianoAnePathDirect : kPianoAnePathRegular);
    }

    void countRefusal(uint32_t reason, uint32_t selector, uint32_t path)
    {
        static const unsigned index[kPianoAneReasonCount] = {
            kPianoAneStatCount, kPianoAneStat_refused_no_helper, kPianoAneStat_refused_unmatched,
            kPianoAneStat_refused_queue_full, kPianoAneStat_refused_deadline, kPianoAneStat_refused_helper_died,
            kPianoAneStat_refused_caller_abort, kPianoAneStat_refused_bad_complete, kPianoAneStat_refused_no_memory,
            kPianoAneStat_refused_bad_events,
        };
        if (reason < kPianoAneReasonCount && index[reason] < kPianoAneStatCount) ++fStats[index[reason]];
        noteRefusal(selector, path == kPianoAnePathDirect ? Path::Direct : Path::Regular, reason);
    }

    // ---- readouts (under the lock) ----

    uint64_t stat(unsigned index) const { return index < kPianoAneStatCount ? gauge(index) : 0; }

    void stats(PianoAneStats &out) const
    {
        out.version = kPianoAneControlVersion;
        out.count = kPianoAneStatCount;
        for (unsigned i = 0; i < kPianoAneStatCount; ++i) out.values[i] = gauge(i);
    }

    uint32_t lastRefusalSelector() const { return fLastSelector; }
    uint32_t lastRefusalPath() const { return fLastPath; }
    uint32_t lastRefusalReason() const { return fLastReason; }
    uint32_t refusalsByReason(unsigned reason) const { return reason < kPianoAneReasonCount ? fByReason[reason] : 0; }

    // The console's rate limit for deadline lines: true at most once per second; *suppressed is the count skipped.
    bool deadlineLine(uint64_t nowUs, uint64_t *suppressed)
    {
        if (fLastDeadlineLogUs && nowUs - fLastDeadlineLogUs < 1000000) {
            ++fDeadlineSuppressed;
            return false;
        }
        fLastDeadlineLogUs = nowUs ? nowUs : 1;
        *suppressed = fDeadlineSuppressed;
        fDeadlineSuppressed = 0;
        return true;
    }

    // Host tests: no request, no mapping left.
    bool idle() const
    {
        for (const Request *r : fSlots) {
            if (r) return false;
        }
        return !fSurfaceMaps && !fCallerLive && !fSurfaceLive && !fSurfaceReserved && !fLocksLive && !fHelperOps;
    }

private:
    struct Notice {
        uint32_t kind;
        uint32_t reserved;
        uint64_t requestId;
        uint64_t clientId;
    };

    Request *find(uint64_t id)
    {
        if (!id) return nullptr;
        for (Request *r : fSlots) {
            if (r && r->id == id) return r;
        }
        return nullptr;
    }

    // Queued for the helper. A request held for its events takes up its deadline only now (an answered one the async
    // bound, watched by the timer; a waiting caller its call's, which it takes up when woken).
    void queue(Request *r, uint64_t nowUs, Garbage &g)
    {
        r->state = State::Queued;
        r->queuedUs = nowUs;
        r->deadlineUs = nowUs + (r->answer ? kDefaultAsyncUs : kDefaultDeadlineUs);
        if (r->answer) g.rearmTimer = true;
        if (r->callerWaiting) g.wakeCallers = true;
        g.wakeHelper = true;
    }

    // Takes the action once (its entries: type 0 for the end action; 2 and 3 for the start), pins the set, and pushes
    // the action on list; an action with no entry, or taken before, is not pushed.
    EventSignal *queueSignal(EventSignal &a, EventSignal *list)
    {
        if (a.taken || !a.count) return list;
        a.taken = true;
        fStats[kPianoAneStat_events_signalled] += a.count;
        __atomic_add_fetch(&a.set->refs, 1, __ATOMIC_ACQ_REL);
        a.next = list;
        return &a;
    }

    bool clientGone(const Request *r) const { return r->state == State::Cancelled && r->reason == kPianoAneReason_caller_abort; }

    void finishCaller(Request *r, uint32_t status, uint32_t reason)
    {
        if (r->replyReady) return;
        r->status = status;
        r->reason = reason;
        r->replyReady = true;
    }

    void noteRefusal(uint32_t selector, Path path, uint32_t reason)
    {
        fLastSelector = selector;
        fLastPath = path == Path::Direct ? kPianoAnePathDirect : kPianoAnePathRegular;
        fLastReason = reason;
        if (reason < kPianoAneReasonCount) ++fByReason[reason];
    }

    uint32_t refuseRule(unsigned rule)
    {
        static const unsigned index[kPianoAneRuleCount] = {
            kPianoAneStat_rule_not_in_flight, kPianoAneStat_rule_not_named, kPianoAneStat_rule_too_long,
            kPianoAneStat_rule_overflow, kPianoAneStat_rule_zero_length, kPianoAneStat_rule_surface_zero,
            kPianoAneStat_rule_surface_not_named, kPianoAneStat_rule_surface_limit, kPianoAneStat_rule_unknown_token,
            kPianoAneStat_rule_lock_unbalanced, kPianoAneStat_rule_lock_limit, kPianoAneStat_rule_bad_argument,
            kPianoAneStat_rule_io_error, kPianoAneStat_rule_lookup_failed,
        };
        ++fStats[index[rule]];
        return kReturnNotPermitted;
    }

    void markAbort(Request *r)
    {
        r->abortPending = true;
        ++fStats[r->abortTarget ? kPianoAneStat_async_aborted : kPianoAneStat_async_aborted_silent];
    }

    uint32_t refuseAsyncTarget()
    {
        ++fStats[kPianoAneStat_refused_async_target];
        return kReturnNotPermitted;
    }

    // An async target value (callback or refcon): a u64 at an offset that is a multiple of 4 in this client's kept
    // selector-0 inputs, or in this request's evidence (its inline snapshot; the CopyIn bytes it kept, which stay
    // while it is async pending), or one of the request's own async reference words after the wake port (the
    // caller's, as IOKit passed them).
    bool targetNamed(const Request *r, uint64_t value) const
    {
        const ClientEvidence *ce = r->clientEvidence;
        if (ce && !ce->dropped) {
            for (uint32_t i = 0; i < ce->count; ++i) {
                if (blobNamesAddress(ce->open[i], kClientOpenBytes, value)) return true;
            }
        }
        if (evidenceNamesAddress(r, value)) return true;
        for (uint32_t i = 1; i < r->asyncRefCount; ++i) {
            if (r->asyncRef[i] == value) return true;
        }
        return false;
    }

    bool evidenceNamesRange(Request *r, uint64_t a, uint64_t n) const
    {
        if (blobNamesRange(r->inlineBytes(), r->header.structIn, a, n)) return true;
        for (const Blob *b = r->evidence; b; b = b->next) {
            if (blobNamesRange(b->bytes(), b->size, a, n)) return true;
        }
        return false;
    }

    bool evidenceNamesAddress(const Request *r, uint64_t a) const
    {
        if (blobNamesAddress(r->inlineBytes(), r->header.structIn, a)) return true;
        for (const Blob *b = r->evidence; b; b = b->next) {
            if (blobNamesAddress(b->bytes(), b->size, a)) return true;
        }
        return false;
    }

    bool evidenceNamesSurface(Request *r, uint32_t id) const
    {
        if (blobNamesSurface(r->inlineBytes(), r->header.structIn, id)) return true;
        for (const Blob *b = r->evidence; b; b = b->next) {
            if (blobNamesSurface(b->bytes(), b->size, id)) return true;
        }
        return false;
    }

    // The last access to the caller ended: wake the caller waiting for it (callerBusy).
    void endCallerAccess(Request *r, Garbage &g)
    {
        if (r->accesses && !--r->accesses && r->callerWaiting) g.wakeCallers = true;
    }

    // A caller map that left its request: the waiting caller releases it before returning; without one (cancelled
    // earlier, or the request outlived its caller) the garbage releases it now.
    void retireCallerMap(Request *r, CallerMap *m, Garbage &g)
    {
        if (r->callerWaiting) {
            m->next = r->retired;
            r->retired = m;
        } else {
            m->next = g.callerMaps;
            g.callerMaps = m;
        }
    }

    // Caller-range mappings end with Complete (the request's access ends).
    void releaseMaps(Request *r, Garbage &g)
    {
        while (CallerMap *m = r->maps) {
            r->maps = m->next;
            --fCallerLive;
            retireCallerMap(r, m, g);
        }
    }

    // Everything the request holds of its caller: when it leaves the table (its evidence too).
    void releaseAccess(Request *r, Garbage &g)
    {
        releaseMaps(r, g);
        while (Blob *b = r->evidence) {
            r->evidence = b->next;
            b->next = g.blobs;
            g.blobs = b;
        }
        r->evidenceBytes = 0;
        r->evidenceCount = 0;
    }

    // The request leaves the table (its id is no longer known to the helper); the table's reference is dropped.
    void end(Request *r, Garbage &g)
    {
        for (Request *&slot : fSlots) {
            if (slot == r) {
                slot = nullptr;
                break;
            }
        }
        releaseAccess(r, g);
        r->cancelNotice = false;
        r->announce = false;
        r->state = State::Ended;
        unref(r, g);
    }

    void unref(Request *r, Garbage &g)
    {
        if (--r->refs) return;
        // Its type-0 signals, once, before whatever else this drain sends or releases (the reference signals at every
        // completion, before the result), and only before an outcome the client gets: a request the helper took (its
        // caller hears in the call), or an answered call whose failure message goes now (the helper's own final
        // message queued them already). A closed client's requests only release; an answered call that ends with no
        // message is counted (events_lost: no failure message was set, as when the helper died between the answer and
        // its SetAbortCompletion).
        if (r->events && !r->closed) {
            const bool sends = abortSends(r);
            if (r->answered ? sends : r->ran) g.signals = queueSignal(r->events->end, g.signals);
            if (r->answered && !sends && !r->notified) ++fStats[kPianoAneStat_events_lost];
        }
        if (r->asyncOwned) ++fStats[kPianoAneStat_async_released];
        r->callerWaiting = false;
        while (CallerMap *m = r->retired) {
            r->retired = m->next;
            m->next = g.callerMaps;
            g.callerMaps = m;
        }
        releaseAccess(r, g);
        r->next = g.requests;
        g.requests = r;
    }

    void retireSurfaceMap(SurfaceMap *m, Garbage &g)
    {
        m->live = false;
        --fSurfaceLive;
        unrefSurface(m, g);
    }

    void unrefSurface(SurfaceMap *m, Garbage &g)
    {
        if (--m->refs) return;
        for (const LockRecord &l : m->locks) {
            fLocksLive -= l.count;
            fStats[kPianoAneStat_surface_locks_undone] += l.count;
        }
        m->next = g.surfaceMaps;
        g.surfaceMaps = m;
    }

    void pushNotice(uint32_t kind, uint64_t requestId, uint64_t clientId)
    {
        if (fNoticeCount == kNoticeCapacity) {
            fNoticeHead = (fNoticeHead + 1) % kNoticeCapacity;
            --fNoticeCount;
            ++fStats[kPianoAneStat_notices_dropped];
        }
        fNotices[(fNoticeHead + fNoticeCount) % kNoticeCapacity] = Notice{kind, 0, requestId, clientId};
        ++fNoticeCount;
    }

    uint64_t gauge(unsigned index) const
    {
        switch (index) {
            case kPianoAneStat_in_flight: {
                uint64_t n = 0;
                for (const Request *r : fSlots) n += r && r->state != State::AsyncPending;
                return n;
            }
            case kPianoAneStat_async_pending: {
                uint64_t n = 0;
                for (const Request *r : fSlots) n += r && r->state == State::AsyncPending;
                return n;
            }
            case kPianoAneStat_events_waiting: {
                uint64_t n = 0;
                for (const Request *r : fSlots) n += r && r->state == State::EventWait;
                return n;
            }
            case kPianoAneStat_caller_maps_live: return fCallerLive;
            case kPianoAneStat_surface_maps_live: return fSurfaceLive;
            case kPianoAneStat_surface_locks_live: return fLocksLive;
            case kPianoAneStat_surface_maps_orphaned: {
                uint64_t n = 0;
                for (const SurfaceMap *m = fSurfaceMaps; m; m = m->next) n += m->orphaned;
                return n;
            }
            default: return fStats[index];
        }
    }

    Request *fSlots[kMaxInFlight];
    SurfaceMap *fSurfaceMaps;
    Notice fNotices[kNoticeCapacity];
    uint32_t fNoticeHead;
    uint32_t fNoticeCount;
    uint64_t fStats[kPianoAneStatCount];
    uint32_t fByReason[kPianoAneReasonCount];
    uint64_t fGeneration;
    uint64_t fNextRequestId;
    uint64_t fNextClientId;
    uint64_t fNextToken;
    uint64_t fLastDeadlineLogUs;
    uint64_t fDeadlineSuppressed;
    uint32_t fFirstSeen;
    uint32_t fCallerLive;
    uint32_t fSurfaceLive;
    uint32_t fSurfaceReserved;
    uint32_t fLocksLive;
    uint32_t fHelperOps;          // helper operations admitted and not yet ended (beginHelperOp)
    uint32_t fAneType;
    uint32_t fLastSelector;
    uint32_t fLastPath;
    uint32_t fLastReason;
    int32_t fHelperPid;
    bool fAttached;
    bool fDetaching;
    bool fReady;
    bool fEventsStopped;
};

} // namespace pianoane::transport
#endif
