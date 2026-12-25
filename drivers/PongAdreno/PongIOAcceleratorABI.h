/* SPDX-License-Identifier: MIT */
#pragma once
#include <IOKit/IOService.h>
/* Both original families add no fields or operational overrides to IOService.
 * The macOS parent is IOGraphicsFamily's IOAccelerator, as in Sheng 26C5035r. */
#if defined(XNU_TARGET_OS_OSX) && XNU_TARGET_OS_OSX
class IOAccelerator:public IOService {
    OSDeclareAbstractStructors(IOAccelerator)
};
#define PONG_ACCELERATOR_BASE IOAccelerator
#else
class IOAcceleratorES:public IOService {
    OSDeclareAbstractStructors(IOAcceleratorES)
};
#define PONG_ACCELERATOR_BASE IOAcceleratorES
#endif
static_assert(sizeof(IOService)==136 && sizeof(PONG_ACCELERATOR_BASE)==136,"matching original accelerator parent extent");
