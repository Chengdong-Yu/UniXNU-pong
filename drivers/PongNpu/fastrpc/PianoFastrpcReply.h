// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <stdint.h>
#include <sys/errno.h>

// The answer to one message. One lock protects routing, completion and the transition into sleep, so a reply that
// arrives while the message is still being sent is not lost.
struct PfReply {
    uint64_t context;
    int32_t value;
    bool done;

    bool complete(uint64_t ctx, int32_t result) {
        if (!ctx || ctx != context || done) return false;
        value = result;
        done = true;
        return true;
    }

    // ended() names the errno that ends the wait without an answer, 0 for none. sleep() drops and reacquires the lock and
    // reports deadline expiry. A reply published before reacquisition wins even on timeout.
    template<class Ended, class Sleep>
    int wait(Ended ended, Sleep sleep) const {
        bool expired = false;
        while (!done) {
            if (const int why = ended()) return why;
            if (expired) return ETIMEDOUT;
            expired = sleep();
        }
        return 0;
    }
};

// A client's own wait sleeps in slices and interruptibly: a thread_abort (the owner's process exits, or its thread is
// terminated) interrupts it, a signal's safe abort does not. A slice that timed out or was interrupted ends the wait when
// the owner is gone (Step 78 review P1: the wait slept THREAD_UNINT, so a process with a dspqueue could not exit until the
// DSP happened to answer). Each slice ends at the earlier of the slice and the caller's own deadline.
enum PfSliceWake {PF_SLICE_WOKEN, PF_SLICE_TIMED_OUT, PF_SLICE_INTERRUPTED};
static inline bool pf_wait_slice_ends(PfSliceWake wake, bool ownerGone) {
    return wake != PF_SLICE_WOKEN && ownerGone;
}
static inline uint64_t pf_wait_slice_deadline(uint64_t slice, bool finite, uint64_t deadline) {
    return finite && deadline < slice ? deadline : slice;
}

struct PfInvokeTimes {
    uint64_t samples, last, minimum, maximum;

    void record(uint64_t ns) {
        last = ns / 1000;
        if (!samples || last < minimum) minimum = last;
        if (last > maximum) maximum = last;
        ++samples;
    }
};
