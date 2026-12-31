/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * The PianoAne control ABI: the wire contract between the PianoAne kext and its ONE root helper
 * (docs/drivers/ane.md). Plain C, includable from user space and from the kext; every field little-endian
 * and fixed width; every size and offset asserted. Version 2 (the kext serves the clients' shared events).
 *
 * The helper opens the IOService of class PianoAneControl (root only, one at a time) and calls the selectors
 * below with IOConnectCallMethod. Scalars are uint64_t; structures are inline (<= 4096 bytes) or, for
 * larger CopyIn / CopyOut payloads, out of line (IOKit passes those as memory descriptors).
 */
#ifndef PIANO_ANE_CONTROL_H
#define PIANO_ANE_CONTROL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#define PIANO_ANE_STATIC_ASSERT(expr, msg) static_assert(expr, msg)
#else
#define PIANO_ANE_STATIC_ASSERT(expr, msg) _Static_assert(expr, msg)
#endif

#define kPianoAneControlVersion 2u
#define kPianoAneControlClass "PianoAneControl"

/* Limits (Hello reports the first three). */
#define kPianoAneMaxInFlight 64u               /* table slots shared by held, queued, dequeued, cancelled and pending */
/* A wait can use any free slot. Both names describe the same table capacity for existing source users. */
#define kPianoAneMaxHeld kPianoAneMaxInFlight
#define kPianoAneMaxHeldPerClient kPianoAneMaxInFlight
#define kPianoAneMaxCopyBytes (1u << 20)       /* CopyIn / CopyOut bytes per call */
#define kPianoAneMaxCallerMapBytes (1ull << 30) /* MapCallerRange length */
#define kPianoAneMaxAddressCopyBytes (64u << 10) /* CopyIn at a named address (no named range) */
#define kPianoAneEvidenceBudget (4u << 20)     /* CopyIn bytes a request keeps as evidence */
#define kPianoAneEvidenceMinCharge 64u        /* budget a kept CopyIn smaller than this is charged (memory bound) */
#define kPianoAneMaxSurfaceMaps 1024u          /* live surface mappings */
#define kPianoAneMaxSurfaceLocks 64u           /* distinct (kind, options) lock records per surface mapping */
#define kPianoAneMaxInline 0xc50u              /* inline struct input a forwarded call carries */
#define kPianoAneMaxScalarIn 4u
#define kPianoAneMaxAsyncArgs 16u
#define kPianoAneDefaultDeadlineMs 10000u      /* a call's deadline from enqueue (held for shared events: none until
                                                  its waits are reached, then from there) */
#define kPianoAneMaxDeadlineMs 600000u         /* ExtendDeadline cap (from enqueue, or from the async start) */
#define kPianoAneDefaultAsyncMs 60000u         /* async pending deadline when Complete gives 0; an answered call's
                                                  deadline from its waits reached until its Complete */
#define kPianoAneAsyncFinal 0xffffffffu        /* Complete's async deadline: the reply is final (no async pending) */
#define kPianoAneMaxWaitMs 60000u              /* WaitRequest timeout clamp */
#define kPianoAneArchBytes 16u                 /* SetReady architecture string, NUL included */
#define kPianoAneClientOpenBytes 0x88u         /* a client's selector-0 input kept as client evidence */
#define kPianoAneClientOpenSnapshots 64u       /* distinct selector-0 inputs kept per client (the most recent ones) */

/*
 * Selectors and their arguments (scalars in order; "struct" = the structure input or output):
 *   0 Hello               in: helper ABI version            out: kext ABI version, max in-flight, max copy bytes,
 *                                                                max caller-map bytes
 *                         Another version is refused (kIOReturnUnsupported: IOKit then returns no outputs); every
 *                         other selector then refuses the connection (kIOReturnNotAttached).
 *   1 SetReady            in: ready 0/1, ane-type (u32, published as given); struct (ready=1): architecture,
 *                         <= 15 chars + NUL
 *   2 WaitRequest         in: timeout ms (0 = poll, clamped to 60000)   out struct: RequestHeader + inline bytes
 *                         (kPianoAneWaitBytes holds any record; a smaller buffer works for records that fit it, else
 *                         kIOReturnNoSpace and the record stays queued); kIOReturnTimeout when nothing came,
 *                         kIOReturnAborted on a signal. Notices first, then announcements (kPianoAneRequestAnnounce),
 *                         then the oldest queued call.
 *   3 Complete            in: request id, status, scalar-out count, scalar-out[0], async deadline ms;
 *                         struct: the call's struct output (exactly RequestHeader.structOut bytes, or none).
 *                         A successful Complete of an async call makes it async pending for the deadline (0 = 60 s,
 *                         capped at 600 s), unless the deadline is kPianoAneAsyncFinal: then the reply is final, the
 *                         async reference is released at once with no message (async_final) and the request ends.
 *   4 SetAbortCompletion  in: request id, result [, callback, refcon]; struct: u64 args[<= 16]. Without the callback
 *                         and refcon the abort only releases the reference (no message). Accepted for an async call
 *                         dequeued or async pending, and for an answered call (kPianoAneRequestAnswered) from its
 *                         announcement on: held, queued, dequeued or async pending.
 *   5 AsyncNotify         in: request id, result, final 0/1, callback, refcon; struct: u64 args[<= 16]
 *                         The callback and refcon are accepted only when EACH appears as a u64 at an offset that is a
 *                         multiple of 4 in the same client's selector-0 inputs, or in the request's own evidence or
 *                         async reference words; else kIOReturnNotPermitted (refused_async_target).
 *   6 ExtendDeadline      in: request id, extra ms          out: remaining ms
 *   7 CopyIn              in: request id, caller address, length   out struct: the bytes (inline or by descriptor;
 *                         capacity >= length, exactly length bytes returned)
 *   8 CopyOut             in: request id, caller address; struct: the bytes (inline or by descriptor)
 *   9 MapCallerRange      in: request id, caller address, length   out: helper address, length, token
 *  10 MapSurface          in: request id, surface id, flags (kPianoAneSurfaceWritable)
 *                         out: helper address, length, token; struct: PianoAneSurfaceInfo
 *  11 Unmap               in: token
 *  12 SurfaceLock         in: token, kind (kPianoAne*LockSurface), options, lock 1 / unlock 0   out: seed (kind 0)
 *  13 GetStats            out struct: PianoAneStats
 * A refused bound rule returns kIOReturnNotPermitted; an unknown or no longer active request id kIOReturnNotFound.
 */
enum PianoAneControlSelector {
    kPianoAneSelHello = 0,
    kPianoAneSelSetReady = 1,
    kPianoAneSelWaitRequest = 2,
    kPianoAneSelComplete = 3,
    kPianoAneSelSetAbortCompletion = 4,
    kPianoAneSelAsyncNotify = 5,
    kPianoAneSelExtendDeadline = 6,
    kPianoAneSelCopyIn = 7,
    kPianoAneSelCopyOut = 8,
    kPianoAneSelMapCallerRange = 9,
    kPianoAneSelMapSurface = 10,
    kPianoAneSelUnmap = 11,
    kPianoAneSelSurfaceLock = 12,
    kPianoAneSelGetStats = 13,
    kPianoAneSelCount = 14,
};

/* WaitRequest's kinds. */
enum PianoAneRequestKind {
    kPianoAneKindCall = 1,          /* a client call: the header is followed by structIn inline bytes */
    kPianoAneKindClientClosed = 2,  /* only clientId */
    kPianoAneKindCallCancelled = 3, /* only requestId and clientId: Complete it (accepted and ignored) */
};

/* RequestHeader.flags */
#define kPianoAneRequestAsync 1u    /* the call carries an async wake port (direct selector 2) */
#define kPianoAneRequestAnswered 2u /* the kext already answered the call (success, no outputs): a no-wait call that
                                       names shared events. It ends with exactly ONE message to the client: the
                                       helper's (Complete with status 0, no outputs and async ms not
                                       kPianoAneAsyncFinal, then AsyncNotify final, an error result too), or else the
                                       failure message the helper set as its abort completion at the announcement,
                                       which the kext sends when the call ends any other way (an error Complete, the
                                       helper's exit or death, a deadline, the kext's stop). A Complete with outputs
                                       or kPianoAneAsyncFinal is refused (kIOReturnBadArgument) and ends it the same
                                       way. The kext held it until its wait events were reached and signals its
                                       events itself (docs/drivers/ane.md, shared events). */
#define kPianoAneRequestAnnounce 4u /* with Answered: the announcement of an answered call, once, before the call itself
                                       can be delivered or lost (header and inline bytes; its state does not change).
                                       No work: set its abort completion (the failure message) now. The call comes
                                       later without this flag. */

/* RequestHeader.path */
#define kPianoAnePathRegular 0u
#define kPianoAnePathDirect 1u

/* WaitRequest's struct output: this header, then structIn inline bytes (kind 1). */
typedef struct PianoAneRequestHeader {
    uint32_t size;          /* sizeof(PianoAneRequestHeader) */
    uint32_t kind;          /* PianoAneRequestKind */
    uint64_t requestId;     /* never reused in a boot */
    uint64_t clientId;      /* unique per user client */
    int32_t pid;
    uint32_t openType;
    char process[32];       /* NUL-terminated */
    uint32_t path;          /* kPianoAnePath* */
    uint32_t selector;
    uint32_t flags;         /* kPianoAneRequest* */
    uint32_t scalarInCount;
    uint64_t scalarIn[kPianoAneMaxScalarIn];
    uint32_t structIn;      /* inline bytes that follow (kind 1) */
    uint32_t structOut;     /* the caller's struct output size: Complete gives exactly this many or none */
    uint32_t scalarOutMax;  /* the caller's scalar output capacity */
    uint32_t remainingMs;   /* until the call's deadline */
    uint32_t inlineBytes;   /* bytes after the header in this WaitRequest output */
    uint32_t reserved;
} PianoAneRequestHeader;

PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, size) == 0, "RequestHeader.size");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, kind) == 4, "RequestHeader.kind");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, requestId) == 8, "RequestHeader.requestId");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, clientId) == 16, "RequestHeader.clientId");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, pid) == 24, "RequestHeader.pid");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, openType) == 28, "RequestHeader.openType");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, process) == 32, "RequestHeader.process");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, path) == 64, "RequestHeader.path");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, selector) == 68, "RequestHeader.selector");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, flags) == 72, "RequestHeader.flags");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, scalarInCount) == 76, "RequestHeader.scalarInCount");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, scalarIn) == 80, "RequestHeader.scalarIn");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, structIn) == 112, "RequestHeader.structIn");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, structOut) == 116, "RequestHeader.structOut");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, scalarOutMax) == 120, "RequestHeader.scalarOutMax");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, remainingMs) == 124, "RequestHeader.remainingMs");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneRequestHeader, inlineBytes) == 128, "RequestHeader.inlineBytes");
PIANO_ANE_STATIC_ASSERT(sizeof(PianoAneRequestHeader) == 136, "RequestHeader size");

/* WaitRequest needs an output buffer of at least this size (the header plus the largest inline input). */
#define kPianoAneWaitBytes (136u + kPianoAneMaxInline)
PIANO_ANE_STATIC_ASSERT(kPianoAneWaitBytes <= 4096, "WaitRequest output stays inline");

/* MapSurface's struct output. */
typedef struct PianoAneSurfaceInfo {
    uint64_t allocationSize;
    uint64_t width;
    uint64_t height;
    uint64_t bytesPerRow;
    uint64_t bytesPerElement;
    uint64_t baseOffset;
    uint32_t pixelFormat;
    uint32_t planeCount;
} PianoAneSurfaceInfo;
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneSurfaceInfo, baseOffset) == 40, "SurfaceInfo.baseOffset");
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneSurfaceInfo, pixelFormat) == 48, "SurfaceInfo.pixelFormat");
PIANO_ANE_STATIC_ASSERT(sizeof(PianoAneSurfaceInfo) == 56, "SurfaceInfo size");

/* MapSurface flags, SurfaceLock kinds */
#define kPianoAneSurfaceWritable 1u
#define kPianoAneLockSurface 0u       /* IOSurface::lockSurface / unlockSurface */
#define kPianoAneDeviceLockSurface 1u /* IOSurface::deviceLockSurface / deviceUnlockSurface */

/* Caller-visible refusal reasons (trace rows, Stats, piano_ane_state). */
#define PIANO_ANE_REASONS(X) \
    X(none) X(no_helper) X(unmatched) X(queue_full) X(deadline) X(helper_died) X(caller_abort) X(bad_complete) \
    X(no_memory) X(bad_events)

/* Bound-rule refusals of the helper's primitives (Stats, piano_ane_state). */
#define PIANO_ANE_RULES(X) \
    X(not_in_flight) X(not_named) X(too_long) X(overflow) X(zero_length) X(surface_zero) X(surface_not_named) \
    X(surface_limit) X(unknown_token) X(lock_unbalanced) X(lock_limit) X(bad_argument) X(io_error) X(lookup_failed)

/* Counters (Stats.values in this order). */
#define PIANO_ANE_STATS(X) \
    X(opens_regular) X(opens_direct) X(opens_refused) X(calls_total) X(calls_no_helper) X(calls_forwarded) \
    X(calls_completed) X(refused_no_helper) X(refused_unmatched) X(refused_queue_full) X(refused_deadline) \
    X(refused_helper_died) X(refused_caller_abort) X(refused_bad_complete) X(refused_no_memory) \
    X(completes_ignored) X(completes_refused) X(notices_dropped) X(async_pending_total) X(async_sent) \
    X(async_aborted) X(async_released) X(async_dropped) X(copyin_calls) X(copyin_bytes) X(copyout_calls) \
    X(copyout_bytes) X(evidence_not_kept) X(caller_maps_total) X(surface_maps_total) X(surface_locks_total) \
    X(surface_locks_undone) X(rule_not_in_flight) X(rule_not_named) X(rule_too_long) X(rule_overflow) \
    X(rule_zero_length) X(rule_surface_zero) X(rule_surface_not_named) X(rule_surface_limit) \
    X(rule_unknown_token) X(rule_lock_unbalanced) X(rule_lock_limit) X(rule_bad_argument) X(rule_io_error) \
    X(rule_lookup_failed) X(refused_async_target) X(async_aborted_silent) X(client_opens_kept) X(async_final) \
    X(helper_attaches) X(helper_detaches) X(helper_waits) X(max_wait_us) X(in_flight) \
    X(async_pending) X(caller_maps_live) X(surface_maps_live) X(surface_maps_orphaned) X(surface_locks_live) \
    X(refused_bad_events) X(events_requests) X(events_answered) X(events_announced) X(events_waits) \
    X(events_waits_reached) X(events_signalled) X(events_callbacks_stale) X(events_lost) X(events_waiting)

#define PIANO_ANE_ENUM_REASON(name) kPianoAneReason_##name,
enum PianoAneReason { PIANO_ANE_REASONS(PIANO_ANE_ENUM_REASON) kPianoAneReasonCount };
#undef PIANO_ANE_ENUM_REASON
#define PIANO_ANE_ENUM_RULE(name) kPianoAneRule_##name,
enum PianoAneRule { PIANO_ANE_RULES(PIANO_ANE_ENUM_RULE) kPianoAneRuleCount };
#undef PIANO_ANE_ENUM_RULE
#define PIANO_ANE_ENUM_STAT(name) kPianoAneStat_##name,
enum PianoAneStat { PIANO_ANE_STATS(PIANO_ANE_ENUM_STAT) kPianoAneStatCount };
#undef PIANO_ANE_ENUM_STAT

/* GetStats' struct output. */
typedef struct PianoAneStats {
    uint32_t version;   /* kPianoAneControlVersion */
    uint32_t count;     /* kPianoAneStatCount */
    uint64_t values[kPianoAneStatCount];
} PianoAneStats;
PIANO_ANE_STATIC_ASSERT(offsetof(PianoAneStats, values) == 8, "Stats.values");
PIANO_ANE_STATIC_ASSERT(sizeof(PianoAneStats) == 8 + 8 * kPianoAneStatCount, "Stats size");
PIANO_ANE_STATIC_ASSERT(sizeof(PianoAneStats) <= 4096, "Stats stays inline");

#endif /* PIANO_ANE_CONTROL_H */
