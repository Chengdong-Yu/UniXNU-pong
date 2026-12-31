// SPDX-License-Identifier: BSD-2-Clause-Patent
// Copyright (c) 2026, Leo Zhang. All rights reserved.
#pragma once
#include "PianoFastrpcUser.h"
#include <sys/errno.h>

// Caller-owned scratch. Only a mapped buffer's descriptor goes into the message. For an inline
// scalar the DSP can reach only its slot in the wired, kernel-view arena, never the task's pages.
struct PfKernArg {
    task_t task;
    uint64_t user, length;
    uint64_t dsp;
    IOMemoryDescriptor *memory;
    uint8_t output;

    // The CPU transfers exactly one scalar. No user mapping survives a transfer, even for an
    // unbounded queue wait. In requires writable pages. A short input must never be published.
    int transfer(void *slot) const {
        const IODirection direction = output ? kIODirectionIn : kIODirectionOut;
        IOMemoryDescriptor *const md = IOMemoryDescriptor::withAddressRange(user, length, direction, task);
        if (!md) return EIO;
        IOReturn rc = md->prepare(direction);
        if (rc == kIOReturnSuccess) {
            const IOByteCount count = output ? md->writeBytes(0, slot, length) : md->readBytes(0, slot, length);
            md->complete(direction);
            if (count != length) rc = EIO;
        }
        md->release();
        return rc == kIOReturnSuccess ? 0 : rc == kIOReturnTimeout ? ETIMEDOUT : EIO;
    }
};
