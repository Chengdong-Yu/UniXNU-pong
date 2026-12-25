/* SPDX-License-Identifier: MIT */
#pragma once
#include <IOKit/IOLib.h>

#if !defined(XNU_TARGET_OS_OSX) || !XNU_TARGET_OS_OSX
extern "C" void pong_ramoops_diagnostic_write(const char *, int);
#endif

static inline void pong_adreno_log(const char *text, int length)
{
    IOLog("%.*s", length, text);
#if !defined(XNU_TARGET_OS_OSX) || !XNU_TARGET_OS_OSX
    pong_ramoops_diagnostic_write(text, length);
#endif
}
