// SPDX-License-Identifier: BSD-2-Clause-Patent
#ifndef PIANO_ANE_TRACE_H
#define PIANO_ANE_TRACE_H

#include "PianoAneAbi.h"

namespace pianoane {

constexpr unsigned kTraceCapacity = 128;

// Version 2 of the little-endian machdep.piano_ane_trace snapshot (version 1 plus request id, client id, wait time
// and refusal reason; tests/read_trace.py decodes it).
constexpr uint32_t kTraceVersion = 2;

struct TraceRecord {
    uint64_t sequence;
    uint64_t structureIn;
    uint64_t structureOut;
    uint64_t requestId;      // 0: not forwarded
    uint64_t clientId;
    uint64_t waitUs;         // enqueue to the caller's return (forwarded calls)
    uint32_t selector;
    uint32_t usage;
    uint32_t scalarIn;
    uint32_t scalarOut;
    int32_t pid;
    uint32_t status;         // the final status the caller got
    uint32_t flags;
    uint32_t captured;
    uint32_t reason;         // PianoAneReason
    uint32_t reserved;
    char process[32];
    uint8_t prefix[kInputPrefix];
};
static_assert(offsetof(TraceRecord, requestId) == 24 && offsetof(TraceRecord, selector) == 48);
static_assert(offsetof(TraceRecord, reason) == 80 && offsetof(TraceRecord, process) == 88);
static_assert(offsetof(TraceRecord, prefix) == 120 && sizeof(TraceRecord) == 376);

struct TraceSnapshot {
    uint32_t version;
    uint32_t recordSize;
    uint32_t capacity;
    uint32_t count;
    uint64_t published;
    uint64_t dropped;
    uint64_t busyDrops;
    TraceRecord records[kTraceCapacity];
};
static_assert(offsetof(TraceSnapshot, records) == 40 && sizeof(TraceSnapshot) == 40 + 128 * 376);

class TraceRing {
public:
    void record(const TraceRecord &record)
    {
        if (!tryLock()) {
            __atomic_fetch_add(&fBusyDrops, uint64_t{1}, __ATOMIC_RELAXED);
            return;
        }
        auto &slot = fRecords[fPublished % kTraceCapacity];
        slot = record;
        slot.sequence = ++fPublished;
        unlock();
    }

    bool snapshot(TraceSnapshot &out)
    {
        if (!tryLock()) return false;
        out.version = kTraceVersion;
        out.recordSize = sizeof(TraceRecord);
        out.capacity = kTraceCapacity;
        out.published = fPublished;
        out.count = fPublished < kTraceCapacity ? static_cast<uint32_t>(fPublished) : kTraceCapacity;
        const uint64_t first = fPublished - out.count;
        for (uint32_t i = 0; i < out.count; ++i) {
            out.records[i] = fRecords[(first + i) % kTraceCapacity];
        }
        out.busyDrops = __atomic_load_n(&fBusyDrops, __ATOMIC_RELAXED);
        out.dropped = first + out.busyDrops;
        unlock();
        return true;
    }

private:
    bool tryLock()
    {
        // One attempt; a preempted reader or writer cannot hold up an external method.
        uint32_t expected = 0;
        return __atomic_compare_exchange_n(&fLock, &expected, 1, true, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
    }

    void unlock() { __atomic_store_n(&fLock, 0, __ATOMIC_RELEASE); }

    static_assert(__atomic_always_lock_free(sizeof(uint32_t), nullptr));
    static_assert(__atomic_always_lock_free(sizeof(uint64_t), nullptr));

    uint32_t fLock = 0;
    uint64_t fBusyDrops = 0;
    uint64_t fPublished = 0;
    TraceRecord fRecords[kTraceCapacity]{};
};

} // namespace pianoane
#endif
