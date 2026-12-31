// SPDX-License-Identifier: BSD-2-Clause-Patent
// piano's FastRPC forward driver (the NPU lane's stage S3, RESEARCH.md row S3): the IOKit service, its worker thread, the
// DSP's files and the state texts. The GLINK channel fastrpcglink-apps-dsp on PianoCdsp's edge, the DSP processes (one
// unsigned process per client) and the invoke machinery are PianoFastrpcProcess.cpp's, behind the IOUserClient of
// PianoFastrpcUserClient.cpp; the compute-cb@1 streams and the DSP's buffers are PianoFastrpcDma.cpp's.
//
// Where the DSP's files come from (the shell fastrpc_shell_unsigned_3 at every process start, the libc++ pair and the
// libraries through each process's reverse file service): dsp_a and dsp_b in place through DspVolume (ext4, EROFS or
// FAT), else the VFS library directories in order: piano-fastrpc-libdir, /private/var/piano/npu-dsp (PF_LIBDIR_STAGED,
// holding libpiano_npu_skel.so and any optional staged overrides), and /usr/local/lib/piano-dsp (PF_LIBDIR_APPS,
// application DSP libraries).
//
// Inert unless the boot arguments piano-cdsp=1 AND piano-fastrpc=1: the personality refuses to match and
// pf_start refuses again, so no SMMU stream is touched, no memory allocated and no channel opened without
// both. The CDSP loader owns the PAS regions. FastRPC starts after the CDSP edge is up.
//
// The DSP's memory (PianoFastrpcDma.cpp): a buffer is wired pages from anywhere in RAM behind one contiguous address of
// the bank's 32-bit space (FastrpcSmmu.h), and the DSP sees (bank << 32) | that address with bank = compute-cb@1's reg value 1. The
// buffers are uncached on the CPU (write-combined Normal non-cacheable memory), with a store barrier before a GLINK
// send. A user buffer takes no kernel address space; only an arena has a kernel view.
//
// piano-fastrpc-irq=1 (default) uses PianoCdsp's shared IPCC hook. The
// edge owner reads =0 at boot to keep the 20 ms poll for A/B measurement.
// Boot arguments: piano-fastrpc=1 (the gate), piano-fastrpc-delay=S (default 3), piano-fastrpc-stop=N,
// piano-fastrpc-trace=1 (verbose, default off), piano-fastrpc-libdir=PATH (the VFS directory the file service opens under, default
// /usr/lib/npu-dsp).
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <kern/thread.h>
#include <sys/errno.h>
#include <pexpert/pexpert.h>
#include <stdarg.h>
#include <string.h>
#include <PianoObserveSysctl.h>
extern "C" {
#include "DspVolume.h"      /* read-only ext4, EROFS and FAT reader for dsp_a / dsp_b */
#include "PianoCdspGlink.h"
#include "PianoFastrpcPlan.h"
#include "PianoFastrpcVfs.h"
}
#include "PianoFastrpcDma.h"    // the buffers, their budget and the stage-1 bank
#include "PianoFastrpcProcess.h"
#include "PianoFastrpcUserClient.h"
#include "tests/fastrpc_sysctl_text.h"  // the two sysctl texts' formatters (shared with the host tests)

static_assert(ENOENT == PF_FILE_ENOENT, "PianoFastrpcPlan.h: PF_FILE_ENOENT");

// NativeUfs (package/NativeUfs), imported: GPT lookup and 4 KiB reads of any LUN, read only.
extern "C" int native_ufs_part_find(const char *name, uint32_t *lun, uint64_t *first, uint64_t *blocks);
extern "C" int native_ufs_part_read(uint32_t lun, uint64_t lba, uint32_t blocks, void *dst);

class PianoFastrpc : public IOService {
    OSDeclareDefaultStructors(PianoFastrpc)
public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    IOReturn newUserClient(task_t owningTask, void *securityToken, UInt32 type, IOUserClient **handler) override;
};

// The line buffer stays under the frame guard (384): the longest message is the bring-up line with a
// 95-byte libdir, near 190 bytes. It sits on the invoke chain (the trace) and the listeners' chain alike.
void pf_say(const char *fmt, ...) {
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    IOLog("PianoFastrpc: %s\n", line);
}

namespace {
PfKnobs gKnobs = pf_knobs_default();
char gLibDir[96] = PF_LIBDIR_DEFAULT;

volatile int32_t gStage, gError;
volatile uint32_t gStarted, gStopRequested, gThreadRunning;
bool stopping() {return __atomic_load_n(&gStopRequested, __ATOMIC_ACQUIRE) != 0;}

void stage(int value) {
    gStage = value;
    __atomic_store_n(&gError, 0, __ATOMIC_RELAXED);
    pf_say("stage %d: %s", value, pf_stage_name(value));
}
// A failure that is still the same one is said once.
void fail(int stage_, int error) {
    if (gStage == -stage_ && gError == error) return;
    __atomic_store_n(&gError, error, __ATOMIC_RELAXED);
    gStage = -stage_;
    pf_say("FAILED at stage %d (%s): error %d", stage_, pf_stage_name(stage_), error);
}
bool beginStage(int stage_) {
    if (stopping() || !pf_stage_allowed(&gKnobs, stage_)) return false;
    pf_say("stage %d (%s): begin", stage_, pf_stage_name(stage_));
    IOSleep(20);
    return true;
}

// ---- Firmware files. Stock piano puts the CDSP user ELFs in dsp_a:/cdsp (ext4/EROFS). ----
struct DspPartition {
    uint32_t lun;
    uint64_t first, blocks, cached;
    DspVolume volume;
    uint8_t block[4096];
    bool probed;
};
const char *const kDspPartitions[] = {"dsp_a", "dsp_b"};
DspPartition *gDsp[sizeof kDspPartitions / sizeof kDspPartitions[0]];
IOLock *gDspLock;                   // the mounts and their block caches: every DSP process has a thread that reads files

int dspPartitionRead(void *context, uint64_t offset, void *to, size_t length) {
    DspPartition *p = static_cast<DspPartition *>(context);
    const uint64_t bytes = p->blocks * 4096;
    if (offset > bytes || length > bytes - offset) return EINVAL;
    uint8_t *out = static_cast<uint8_t *>(to);
    while (length) {
        const uint64_t lba = offset / 4096;
        const size_t within = (size_t)(offset % 4096);
        if (!within && length >= 4096) {
            const uint32_t n = length / 4096 > 256 ? 256 : (uint32_t)(length / 4096);
            if (!native_ufs_part_read(p->lun, p->first + lba, n, out)) return EIO;
            out += (size_t)n * 4096; offset += (uint64_t)n * 4096; length -= (size_t)n * 4096;
            continue;
        }
        if (p->cached != lba) {
            p->cached = UINT64_MAX;
            if (!native_ufs_part_read(p->lun, p->first + lba, 1, p->block)) return EIO;
            p->cached = lba;
        }
        const size_t take = 4096 - within < length ? 4096 - within : length;
        memcpy(out, p->block + within, take);
        out += take; offset += take; length -= take;
    }
    return 0;
}

DspPartition *mountDsp(unsigned slot) {
    if (gDsp[slot]) return gDsp[slot]->volume.kind ? gDsp[slot] : nullptr;
    DspPartition *p = static_cast<DspPartition *>(IOMallocType(DspPartition));
    if (!p) return nullptr;
    if (!native_ufs_part_find(kDspPartitions[slot], &p->lun, &p->first, &p->blocks)) {
        IOFreeType(p, DspPartition);
        return nullptr;  // NativeUfs may still be probing LUNs: retry on the next open
    }
    if (!p->blocks || p->blocks > UINT64_MAX / 4096 || p->first > UINT64_MAX - p->blocks) {
        p->probed = true;
        gDsp[slot] = p;
        return nullptr;
    }
    p->cached = UINT64_MAX;
    if (const int rc = dsp_volume_mount(&p->volume, p->blocks * 4096, dspPartitionRead, p)) {
        if (rc == DspVolReadError) {
            IOFreeType(p, DspPartition);
            return nullptr;
        }
        p->volume.kind = DspFsNone;
        p->probed = true;
        gDsp[slot] = p;
        pf_say("%s: LUN %u, %llu blocks of 4 KiB (unrecognised filesystem, rc=%d)",
               kDspPartitions[slot], p->lun, (unsigned long long)p->blocks, rc);
        return nullptr;
    }
    p->probed = true;
    gDsp[slot] = p;
    pf_say("%s: %s on LUN %u, %llu blocks of 4 KiB", kDspPartitions[slot],
           dsp_volume_kind_name(p->volume.kind), p->lun, (unsigned long long)p->blocks);
    return p;
}

struct DspFile {
    DspPartition *partition;
    DspVolumeFile vol;
    uint64_t size;
    char path[192];                 // VFS path only. No vnode survives an open or read.
};

bool openOnPartition(const char *relpath, DspFile &file) {
    bool found = false;
    IOLockLock(gDspLock);
    for (unsigned slot = 0; !found && slot < sizeof gDsp / sizeof gDsp[0]; ++slot) {
        DspPartition *p = mountDsp(slot);
        if (!p || dsp_volume_open(&p->volume, relpath, &file.vol)) continue;
        file.partition = p;
        file.size = file.vol.size;
        found = true;
    }
    IOLockUnlock(gDspLock);
    return found;
}

int openInDirectory(const char *base, DspFile &file) {
    const char *dirs[3];
    const unsigned count = pf_libdir_search(gLibDir, dirs);
    int rc = ENOENT;
    for (unsigned i = 0; i < count; ++i) {
        const int n = snprintf(file.path, sizeof file.path, "%s/%s", dirs[i], base);
        if (n < 0 || (size_t)n >= sizeof file.path) return ENAMETOOLONG;
        rc = pf_vfs_size(file.path, &file.size);
        if (rc != ENOENT) return rc;
    }
    return rc;
}
} // namespace

const char *pf_library_path() {return gLibDir;}

// The dsp_a table (the DSP's basenames served from the partition); everything else opens under the library
// directory (VFS), by basename. Read-only.
int pf_file_open(const char *path, void **file, uint64_t *size) {
    static const char *const names[] = {PF_DSPA_LIBCXX, PF_DSPA_LIBCXXABI, PF_DSPA_SHELL};
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    if (!*base || !strcmp(base, ".") || !strcmp(base, "..")) return EINVAL;
    DspFile *f = static_cast<DspFile *>(IOMallocType(DspFile));
    if (!f) return ENOMEM;
    bool found = false;
    for (const char *name : names) if (!strcmp(base, strrchr(name, '/') + 1)) found = openOnPartition(name, *f);
    const int rc = found ? 0 : openInDirectory(base, *f);
    if (rc) {IOFreeType(f, DspFile); return rc;}
    *file = f;
    *size = f->size;
    return 0;
}

int pf_file_read(void *file, uint64_t offset, void *to, uint32_t n) {
    DspFile &f = *static_cast<DspFile *>(file);
    if (!n) return 0;
    if (offset > f.size || n > f.size - offset) return EIO;
    if (!f.partition) return pf_vfs_read(f.path, offset, to, n);
    IOLockLock(gDspLock);
    const int rc = dsp_volume_read(&f.partition->volume, &f.vol, offset, to, n);
    IOLockUnlock(gDspLock);
    return rc ? EIO : 0;
}

void pf_file_close(void *file) {
    DspFile *f = static_cast<DspFile *>(file);
    IOFreeType(f, DspFile);
}

namespace {
// ---- the worker ----
bool waitForDsp() {
    for (unsigned waited = 0; !piano_cdsp_glink_up(); ++waited) {
        if (stopping()) return false;
        if (waited == 120) fail(PF_WAIT_DSP, ETIMEDOUT);     // and goes on: the tablet's sleep can stop the DSP for hours
        IOSleep(1000);
    }
    return !stopping();
}

void runWorker() {
    // The delay keeps the boot's console readable.
    for (unsigned s = 0; s < gKnobs.delay && !stopping(); ++s) IOSleep(1000);
    if (!beginStage(PF_WAIT_DSP)) return;
    stage(PF_WAIT_DSP);
    if (!waitForDsp()) return;
    pf_say("the CDSP's edge is up");

    if (!beginStage(PF_SMMU)) return;
    if (const int rc = pf_dma_start()) {fail(PF_SMMU, rc); return;}
    stage(PF_SMMU);

    if (!beginStage(PF_POOL)) return;
    if (const int rc = pf_process_start()) {fail(PF_POOL, rc); return;}
    stage(PF_POOL);

    // Once per start of the DSP: the tablet's sleep stops it, and a new start knows nothing of the old processes.
    if (beginStage(PF_CHANNEL)) while (waitForDsp()) {
        if (const int rc = pf_channel_open()) {
            fail(PF_CHANNEL, rc);
            IOSleep(1000);
        } else {
            stage(PF_CHANNEL);
            if (!beginStage(PF_SERVE)) break;
            stage(PF_SERVE);
            pf_channel_serve();
            if (stopping()) break;
            stage(PF_WAIT_DSP);
        }
        pf_channel_close();
    }
    pf_process_stop();
    if (gStage == PF_SERVE) stage(PF_STOPPED);
}

void workerThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "piano-fastrpc");
    runWorker();
    __atomic_store_n(&gThreadRunning, 0u, __ATOMIC_RELEASE);
}

void pf_start() {
    if (__atomic_exchange_n(&gStarted, 1u, __ATOMIC_ACQ_REL)) return;
    PE_parse_boot_argn("piano-fastrpc", &gKnobs.enabled, sizeof gKnobs.enabled);
    PE_parse_boot_argn("pong_fastrpc", &gKnobs.enabled, sizeof gKnobs.enabled);
    uint32_t cdsp = 1;  // defaults on; pong_cdsp=0 or piano-cdsp=0 turns it off
    PE_parse_boot_argn("piano-cdsp", &cdsp, sizeof cdsp);
    PE_parse_boot_argn("pong_cdsp", &cdsp, sizeof cdsp);
    if (cdsp != 1 || !pf_requested(&gKnobs)) {
        IOLog("PianoFastrpc: inert (piano-fastrpc=%u; no stream touched, no byte mapped, no channel opened)\n",
              gKnobs.enabled);
        return;
    }
    PE_parse_boot_argn("piano-fastrpc-delay", &gKnobs.delay, sizeof gKnobs.delay);
    PE_parse_boot_argn("piano-fastrpc-stop", &gKnobs.stop, sizeof gKnobs.stop);
    PE_parse_boot_argn("piano-fastrpc-trace", &gKnobs.trace, sizeof gKnobs.trace);
    PE_parse_boot_argn("piano-fastrpc-libdir", gLibDir, sizeof gLibDir - 1);
    pf_say("bring-up: delay %u s, stop before stage %u%s, trace %s, libdir %s", gKnobs.delay, gKnobs.stop,
           gKnobs.stop ? "" : " (none)", gKnobs.trace ? "on" : "off", gLibDir);
    gDspLock = IOLockAlloc();
    if (!gDspLock || !pf_dma_init(max_mem) || !pf_process_init(gKnobs.trace)) {fail(PF_WAIT_DSP, ENOMEM); return;}
    thread_t thread;
    __atomic_store_n(&gThreadRunning, 1u, __ATOMIC_RELEASE);
    if (kernel_thread_start(workerThread, nullptr, &thread) != KERN_SUCCESS) {
        __atomic_store_n(&gThreadRunning, 0u, __ATOMIC_RELEASE);
        fail(PF_WAIT_DSP, ENOMEM);
        return;
    }
    thread_deallocate(thread);
}

// ---- the state texts ----
// Appends what FORMAT writes. Each block of facts has a frame of its own under the kext's 384-byte limit.
struct StateText {
    char *const at;
    const size_t capacity;
    size_t used;
    char *end() {return at + used;}
    size_t room() const {return capacity - used;}
    void add(int written) {used += written < 0 ? 0 : (size_t)written < room() ? (size_t)written : room() - 1;}
};
__attribute__((noinline)) void statusHeader(StateText &text) {
    const PfStatusFacts f = {gKnobs.enabled, (int)gStage, __atomic_load_n(&gError, __ATOMIC_RELAXED), pf_process_serving()};
    text.add(pf_state_header_text(text.end(), text.room(), &f));
}
__attribute__((noinline)) void processStatus(StateText &text) {
    PfProcessFacts *facts = static_cast<PfProcessFacts *>(IOMallocType(PfProcessFacts));
    if (!facts) return;
    pf_process_facts(facts);
    text.add(pf_process_state_text(text.end(), text.room(), facts));
    text.add(pf_serve_state_text(text.end(), text.room(), &facts->serve));
    IOFreeType(facts, PfProcessFacts);
}
__attribute__((noinline)) void shellStatus(StateText &text) {
    if (!gDspLock) return;
    void *file = nullptr;
    uint64_t bytes = 0;
    const int rc = pf_file_open(PF_DSPA_SHELL, &file, &bytes);
    if (!rc) pf_file_close(file);
    text.add(pf_shell_state_text(text.end(), text.room(), rc, bytes));
}
__attribute__((noinline)) void transportStatus(StateText &text) {
    PianoCdspGlinkStats edge{};
    piano_cdsp_glink_stats(&edge);
    text.add(pf_transport_state_text(text.end(), text.room(), edge.requested, edge.armed, edge.irq_wakes, edge.poll_fallbacks));
}
__attribute__((noinline)) void memoryStatus(StateText &text) {
    const PfDmaFacts facts = pf_dma_facts();
    text.add(pf_dma_state_text(text.end(), text.room(), &facts));
}

// machdep.piano_fastrpc_state (root only).
int sysctlFastrpcState(struct sysctl_oid *, void *, int, struct sysctl_req *req) {
    return pianoobserve::readOnly(req, [](pianoobserve::Text &t) {
        static_assert(PF_STATE_TEXT_BYTES <= 65536 && PF_PROCESSES_TEXT_BYTES <= 65536);   // readOnly's own buffer
        StateText text = {t.data, PF_STATE_TEXT_BYTES, 0};
        statusHeader(text);
        shellStatus(text);
        processStatus(text);
        transportStatus(text);
        memoryStatus(text);
        t.used = text.used;
    });
}
// machdep.piano_fastrpc_processes (root only): a line per DSP process, empty without one.
int sysctlFastrpcProcesses(struct sysctl_oid *, void *, int, struct sysctl_req *req) {
    return pianoobserve::readOnly(req, [](pianoobserve::Text &t) {
        StateText text = {t.data, PF_PROCESSES_TEXT_BYTES, 0};
        PfProcessLine line;
        for (uint32_t id = 0; pf_process_line(id, &line); id = line.id)
            text.add(pf_process_line_text(text.end(), text.room(), &line));
        t.used = text.used;
    });
}

// machdep.piano_fastrpc_ready: the state's header facts, world readable and state only - one line,
// "stage=<int> (<stage name>) up=<0|1> error=<int>". No pool addresses, no sizes, no file names, no other
// processes' counters: the full state above stays root-only. The read path allocates nothing (the bounded
// line is the reader's stack; the state's text keeps the heap path).
int sysctlFastrpcReady(struct sysctl_oid *, void *, int, struct sysctl_req *req) {
    return pianoobserve::readPublic<128>(req, [](pianoobserve::Text &t) {
        char line[96];
        pf_ready_text(line, sizeof line, (int)gStage, __atomic_load_n(&gError, __ATOMIC_RELAXED),
                      pf_process_serving());
        t.add("%s", line);
    });
}
} // namespace

IOService *PianoFastrpc::probe(IOService *provider, SInt32 *score) {
    uint32_t enabled = 1, cdsp = 1;  // both default on (S47+); piano-fastrpc=0 or piano-cdsp=0 turns them off
    PE_parse_boot_argn("piano-fastrpc", &enabled, sizeof enabled);
    PE_parse_boot_argn("piano-cdsp", &cdsp, sizeof cdsp);
    if (enabled != 1 || cdsp != 1 || !OSDynamicCast(IOPlatformExpertDevice, provider)) return nullptr;
    return IOService::probe(provider, score);
}

bool PianoFastrpc::start(IOService *provider) {
    if (!IOService::start(provider)) return false;
    PE_parse_boot_argn("piano-fastrpc", &gKnobs.enabled, sizeof gKnobs.enabled);
    setProperty("piano-fastrpc", gKnobs.enabled, 32);
    pf_start();
    static struct sysctl_oid stateOid, processesOid, readyOid;
    pianoobserve::registerReadOnly(stateOid, "piano_fastrpc_state", 0, sysctlFastrpcState);
    pianoobserve::registerReadOnly(processesOid, "piano_fastrpc_processes", 0, sysctlFastrpcProcesses);
    pianoobserve::registerReadOnlyPublic(readyOid, "piano_fastrpc_ready", 0, sysctlFastrpcReady);
    registerService();
    return true;
}

void PianoFastrpc::stop(IOService *provider) {
    pf_say("provider stop");
    __atomic_store_n(&gStopRequested, 1u, __ATOMIC_RELEASE);
    pf_process_request_stop();
    while (__atomic_load_n(&gThreadRunning, __ATOMIC_ACQUIRE)) IOSleep(10);
    IOService::stop(provider);
}

// The client's DSP process is made at its first call that needs one.
IOReturn PianoFastrpc::newUserClient(task_t owningTask, void *securityToken, UInt32 type, IOUserClient **handler) {
    if (!pf_process_serving()) return kIOReturnNotReady;
    PianoFastrpcUserClient *client = PianoFastrpcUserClient::withTask(owningTask);
    if (!client) return kIOReturnNoMemory;
    if (!client->attach(this)) {client->release(); return kIOReturnError;}
    if (!client->start(this)) {client->detach(this); client->release(); return kIOReturnError;}
    *handler = client;
    return kIOReturnSuccess;
}

OSDefineMetaClassAndStructors(PianoFastrpc, IOService)

extern "C" void pong_macos_fastrpc_start(void) {
    uint32_t en = 1, cdsp = 1;
    PE_parse_boot_argn("piano-fastrpc", &en, sizeof en);
    PE_parse_boot_argn("pong_fastrpc", &en, sizeof en);
    PE_parse_boot_argn("piano-cdsp", &cdsp, sizeof cdsp);
    PE_parse_boot_argn("pong_cdsp", &cdsp, sizeof cdsp);
    if (en != 1 || cdsp != 1) {
        IOLog("PongFastrpc: disabled by boot-arg (fastrpc=%u cdsp=%u)\n", en, cdsp);
        return;
    }
    static PianoFastrpc *sSvc = nullptr;
    if (sSvc) return;
    auto *svc = new PianoFastrpc;
    if (!svc || !svc->init()) {
        OSSafeReleaseNULL(svc);
        IOLog("PongFastrpc: init failed\n");
        return;
    }
    IOService *root = IOService::getPlatform();
    if (!root || !svc->attach(root) || !svc->start(root)) {
        if (root) svc->detach(root);
        svc->release();
        IOLog("PongFastrpc: attach/start failed\n");
        return;
    }
    sSvc = svc;
    IOLog("PongFastrpc: service registered (PianoFastrpc ABI, SM8475 compute-cb1..8)\n");
}
