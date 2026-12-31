// SPDX-License-Identifier: BSD-2-Clause-Patent
// machdep.piano_ane_trace: the root-only binary snapshot of the method trace ring (version 2, tests/read_trace.py).
#include <IOKit/IOLib.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/sysctl.h>

#include "PianoAneTrace.h"

namespace pianoane {
// On the heap (native_kext_start): 47 KiB of __DATA found no hole in the k27 collection. Null: no trace, the driver runs on.
TraceRing *traceRing;

int readTraceSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *req)
{
    if (req->newptr || !kauth_cred_issuser(kauth_cred_get())) return EPERM;
    constexpr size_t bytes = sizeof(TraceSnapshot);
    if (!traceRing) return ENOMEM;
    if (!req->oldptr) return SYSCTL_OUT(req, nullptr, bytes);

    auto *snapshot = static_cast<TraceSnapshot *>(IOMallocZeroData(bytes));
    if (!snapshot) return ENOMEM;
    const int result = traceRing->snapshot(*snapshot) ? SYSCTL_OUT(req, snapshot, bytes) : EBUSY;
    IOFreeData(snapshot, bytes);
    return result;
}
} // namespace pianoane
