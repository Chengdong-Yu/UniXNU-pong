// SPDX-License-Identifier: BSD-2-Clause-Patent
// The DSP processes: one per client, as the Linux driver and Qualcomm's library do it. A client's first call that needs
// the DSP makes its process (the shell with INIT_CREATE, then its listener); the client's close, its death or
// PF_UC_SEL_END_PROCESS ends it (INIT_RELEASE). A process that died is replaced at the client's next open.
// PianoFastrpcUser.h is the clients' side of this unit, and this header the driver's (PianoFastrpc.cpp's worker).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "PianoFastrpcUser.h"
#include "tests/fastrpc_sysctl_text.h"

// ---- the worker's calls, in this order ----
bool pf_process_init(bool trace);
// The driver's own message memory. The compute bank must translate already. 0 or an errno.
int pf_process_start();
// Opens the channel. 0 or an errno.
int pf_channel_open();
// Clients are served until the channel is lost or the driver stops. This thread finishes the processes whose end the DSP
// did not confirm in time.
void pf_channel_serve();
// Before the channel is opened again, or at the driver's end.
void pf_channel_close();
// Any thread: no new process, every call ends, pf_channel_serve returns.
void pf_process_request_stop();
// The worker's last call: ends the processes that are left while the channel is still open.
void pf_process_stop();

// Clients are accepted.
bool pf_process_serving();
void pf_process_facts(PfProcessFacts *facts);
// The live process after id (0: the first). False when there is none.
bool pf_process_line(uint32_t after, PfProcessLine *line);

// ---- what PianoFastrpc.cpp gives this unit ----
void pf_say(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *pf_library_path();
// The DSP's files by base name, read only: dsp_a / dsp_b, then the library directory. Any thread.
int pf_file_open(const char *path, void **file, uint64_t *size);
int pf_file_read(void *file, uint64_t offset, void *to, uint32_t bytes);
void pf_file_close(void *file);
