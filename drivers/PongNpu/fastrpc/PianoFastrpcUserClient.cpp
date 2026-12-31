// SPDX-License-Identifier: BSD-2-Clause-Patent
// PianoFastrpcUserClient.cpp: the userland entry (the NPU lane's S3). The mainline ioctl semantics, selector per
// ioctl; the user memory of inline args is copied directly to/from payload slots through IOMemoryDescriptors of the calling task; a buffer is mapped
// with IOConnectMapMemory64(type = handle) through clientMemoryForType. Everything below runs on the caller's thread;
// the kernel side (PianoFastrpcProcess.cpp's pf_uc_*) has the locks and the client's DSP process.
// An invoke may append a wait option, optionally extended with a mask of indirectly accessed handles.
// A dspqueue signal wait can last as long as the queue lives: the owner's death or the client's close ends it.
#include "PianoFastrpcUserClient.h"
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOKitKeys.h>
#include <sys/errno.h>
#include <string.h>
#include "PianoFastrpcInline.h"
#include "PianoFastrpcDma.h"
#include "PianoFastrpcPlan.h"
#include "PianoFastrpcWire.h"

// One invoke's staging, on the heap: the arrays never sit on the 16 KiB kernel stack (the pad2 fastrpc-probe calculator
// overflowed it through methodInvoke's kern[32] + bounces[32] on top of the IOKit dispatch).
struct PfUcScratch {
    PfKernArg kern[32];
    PfWireArg wire[32];
};

// The method structures (selector order): Invoke, AllocDmaBuf, FreeDmaBuf, Mmap, Munmap, SetOption, GetInfo,
// MemMap, MemUnmap, EndProcess. Each selector reads its defined structure prefix; the invoke's trailer is its wait option.

struct PfUcArg {uint64_t ptr; uint64_t length; int32_t fd; uint32_t attr;};
struct PfUcInvokeIn {          // struct fastrpc_invoke + the args array, flattened
    uint32_t handle;
    uint32_t sc;
    uint32_t n;
    uint32_t pad;
    PfUcArg args[32];
};
struct PfUcInvokeOpt {         // right after the n args: present exactly when the structure's size includes it
    uint32_t timeoutMs;        // the wait's limit; 0: none (the answer, or the end of the client or of its DSP process, ends it)
    uint32_t flags;            // 0, or PF_INVOKE_INDIRECT with the following mask
    uint64_t indirect;
};
struct PfUcInvokeOut {int32_t retval; uint32_t pad;};
struct PfUcAllocIn {uint32_t size; uint32_t flags;};
struct PfUcImportIn {uint64_t address; uint64_t bytes;};
struct PfUcAllocOut {int32_t fd; uint32_t pad;};
struct PfUcFreeIn {int32_t fd; uint32_t pad;};
struct PfUcMmapIn {int32_t fd; uint32_t flags; uint64_t vaddrin; uint64_t size;};
struct PfUcMmapOut {int32_t fd; uint32_t pad; uint64_t vaddrout;};
struct PfUcMunmapIn {uint64_t vaddrout; uint64_t size;};
struct PfUcSimpleIn {uint32_t a, b;};
struct PfUcSimpleOut {int32_t rc; uint32_t value;};
struct PfUcMemMapIn {int32_t fd; uint32_t flags; uint64_t offset; uint64_t length;};
struct PfUcMemMapOut {int32_t rc; uint32_t dsp; uint64_t vaddrout;};   // dsp: the DSP's status when it refused
struct PfUcMemUnmapIn {int32_t fd; uint32_t pad; uint64_t vaddrout; uint64_t length;};

// The errnos a caller acts on (transport_ioconnect.c's krErr is the other half); the rest are kIOReturnError.
static IOReturn ioReturn(int rc) {
    switch (rc) {
    case 0: return kIOReturnSuccess;
    case ETIMEDOUT: return kIOReturnTimeout;
    case EBUSY: return kIOReturnBusy;
    case ENOMEM: return kIOReturnNoMemory;
    case ENOENT: return kIOReturnNotFound;
    case EPIPE: return kIOReturnNotReady;
    case ENOTCONN: return kIOReturnNotOpen;
    case ECONNRESET: return kIOReturnAborted;
    default: return kIOReturnError;
    }
}
static IOReturn reply(IOExternalMethodArguments *args, const void *out, size_t bytes, int rc) {
    if (args->structureOutput && args->structureOutputSize >= bytes) memcpy(args->structureOutput, out, bytes);
    return ioReturn(rc);
}
static IOReturn simpleReply(IOExternalMethodArguments *args, int rc, uint32_t value = 0) {
    const PfUcSimpleOut out = {-rc, value};
    return reply(args, &out, sizeof out, rc);
}

static_assert(offsetof(PfUcInvokeIn, args) == PF_INVOKE_HEADER_BYTES && sizeof(PfUcArg) == PF_INVOKE_ARG_BYTES &&
              offsetof(PfUcInvokeOpt, indirect) == 8 && sizeof(PfUcInvokeOpt) == 16 && sizeof(PfUcMemMapIn) == 24 && sizeof(PfUcMemMapOut) == 16 &&
              sizeof(PfUcMemUnmapIn) == 24 && sizeof(PfUcImportIn) == 16,
              "the user client's structures: the sizes cdsprpc_darwin.h mirrors");

// The invoke's input: the header, its n args, and the wait option only when the structure's size is exactly
// header + args + option (pf_invoke_option's rule: a caller that passes the whole fixed structure never meets
// that size).
static IOReturn parseInvoke(IOExternalMethodArguments *args, const PfUcInvokeIn *&in, PfUcInvokeOpt *opt, bool &wait) {
    constexpr size_t headerBytes = offsetof(PfUcInvokeIn, args);
    if (!args->structureInput || args->structureInputSize < headerBytes) return kIOReturnBadArgument;
    in = static_cast<const PfUcInvokeIn *>(args->structureInput);
    const int option = pf_invoke_option(args->structureInputSize, in->n,
                                        static_cast<const uint8_t *>(args->structureInput), &opt->timeoutMs, &opt->indirect);
    if (option < 0) return kIOReturnBadArgument;
    wait = option == 1;
    return kIOReturnSuccess;
}

// Each arg becomes a kern arg. A mapped buffer keeps its descriptor for the invoke's life, so its pages are nobody else's
// even when its handle is freed meanwhile. Inline addresses stay private to the calling thread.
static int stageInvoke(task_t task, PfClient *client, const PfUcInvokeIn *in, PfUcScratch *scratch) {
    int rc = 0;
    uint64_t inlineBytes = 0;
    const uint32_t inputs = (in->sc >> 16) & 0xffu;
    const uint32_t outputs = (in->sc >> 8) & 0xffu;
    if (inputs + outputs != in->n) return EINVAL;
    for (uint32_t i = 0; i < in->n; ++i) {
        const PfUcArg &arg = in->args[i];
        PfKernArg &kern = scratch->kern[i];
        kern.output = i >= inputs;
        if (arg.fd > 0) {
            if ((rc = pf_uc_buffer_pin(client, arg.fd, arg.length, &kern.dsp, &kern.memory))) break;
            kern.length = arg.length;
            continue;
        }
        if (arg.length > PF_PAYLOAD_ZONE_BYTES - inlineBytes) {rc = EINVAL; break;}
        inlineBytes += arg.length;
        kern.task = task;
        kern.user = arg.ptr;
        kern.length = arg.length;
    }
    return rc;
}

// The reply carries the transport status negated, or the DSP's raw status on success; the IOReturn is the transport's.
IOReturn PianoFastrpcUserClient::methodInvoke(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    const PfUcInvokeIn *in = nullptr;
    PfUcInvokeOpt opt = {};
    bool wait = false;
    const IOReturn parsed = parseInvoke(args, in, &opt, wait);
    if (parsed != kIOReturnSuccess) return parsed;
    PfUcScratch *scratch = static_cast<PfUcScratch *>(IOMallocType(PfUcScratch));
    if (!scratch) return kIOReturnNoMemory;
    PfUcInvokeOut out = {0, 0};
    int rc = stageInvoke(self->fTask, self->fClient, in, scratch);
    if (!rc)
        rc = pf_uc_invoke(self->fClient, in->handle, in->sc, scratch->kern, in->n, scratch->wire, &out.retval,
                          wait ? opt.timeoutMs : PF_UC_INVOKE_MS, opt.indirect);
    for (const PfKernArg &arg : scratch->kern) if (arg.memory) arg.memory->release();
    IOFreeType(scratch, PfUcScratch);
    if (rc) out.retval = -rc;
    return reply(args, &out, sizeof out, rc);
}

IOReturn PianoFastrpcUserClient::methodAlloc(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcAllocIn)) return kIOReturnBadArgument;
    const PfUcAllocIn *in = static_cast<const PfUcAllocIn *>(args->structureInput);
    PfUcAllocOut out = {-1, 0};
    const int rc = pf_uc_alloc_buffer(self->fClient, in->size, in->flags, &out.fd);
    return reply(args, &out, sizeof out, rc);
}

IOReturn PianoFastrpcUserClient::methodImport(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcImportIn)) return kIOReturnBadArgument;
    const PfUcImportIn *in = static_cast<const PfUcImportIn *>(args->structureInput);
    PfUcAllocOut out = {-1, 0};
    const int rc = pf_uc_import_buffer(self->fClient, self->fTask, in->address, in->bytes, &out.fd);
    return reply(args, &out, sizeof out, rc);
}

IOReturn PianoFastrpcUserClient::methodFree(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcFreeIn)) return kIOReturnBadArgument;
    const PfUcFreeIn *in = static_cast<const PfUcFreeIn *>(args->structureInput);
    return simpleReply(args, pf_uc_free_buffer(self->fClient, in->fd));
}

IOReturn PianoFastrpcUserClient::methodMmap(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcMmapIn)) return kIOReturnBadArgument;
    const PfUcMmapIn *in = static_cast<const PfUcMmapIn *>(args->structureInput);
    PfUcMmapOut out = {-1, 0, 0};
    const int rc = pf_uc_mmap(self->fClient, in->flags, in->vaddrin, in->size, &out.fd, &out.vaddrout);
    return reply(args, &out, sizeof out, rc);
}

IOReturn PianoFastrpcUserClient::methodMunmap(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcMunmapIn)) return kIOReturnBadArgument;
    const PfUcMunmapIn *in = static_cast<const PfUcMunmapIn *>(args->structureInput);
    return simpleReply(args, pf_uc_munmap(self->fClient, in->vaddrout, in->size));
}

IOReturn PianoFastrpcUserClient::methodSetOption(PianoFastrpcUserClient *, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcSimpleIn)) return kIOReturnBadArgument;
    const PfUcSimpleIn *in = static_cast<const PfUcSimpleIn *>(args->structureInput);
    return simpleReply(args, pf_uc_set_option(in->a, in->b));
}

IOReturn PianoFastrpcUserClient::methodGetInfo(PianoFastrpcUserClient *, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcSimpleIn)) return kIOReturnBadArgument;
    const PfUcSimpleIn *in = static_cast<const PfUcSimpleIn *>(args->structureInput);
    uint32_t value = 0;
    const int rc = pf_uc_get_info(in->a, &value);
    return simpleReply(args, rc, value);
}

// MEM_MAP / MEM_UNMAP (the mainline ioctl structures over a buffer handle). The reply carries rc, the
// transport's errno negated, and for the map the DSP's status when it refused; vaddrout is the DSP's address.
IOReturn PianoFastrpcUserClient::methodMemMap(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcMemMapIn)) return kIOReturnBadArgument;
    const PfUcMemMapIn *in = static_cast<const PfUcMemMapIn *>(args->structureInput);
    PfUcMemMapOut out = {0, 0, 0};
    int32_t dsp = 0;
    const int rc = pf_uc_memmap(self->fClient, in->fd, in->flags, in->offset, in->length, &out.vaddrout, &dsp);
    out.rc = -rc;
    out.dsp = (uint32_t)dsp;
    return reply(args, &out, sizeof out, rc);
}

IOReturn PianoFastrpcUserClient::methodMemUnmap(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    if (!args->structureInput || args->structureInputSize < sizeof(PfUcMemUnmapIn)) return kIOReturnBadArgument;
    const PfUcMemUnmapIn *in = static_cast<const PfUcMemUnmapIn *>(args->structureInput);
    int32_t dsp = 0;
    const int rc = pf_uc_memunmap(self->fClient, in->fd, in->vaddrout, &dsp);
    return simpleReply(args, rc, (uint32_t)dsp);
}

IOReturn PianoFastrpcUserClient::methodEndProcess(PianoFastrpcUserClient *self, void *, IOExternalMethodArguments *args) {
    return simpleReply(args, pf_uc_end_process(self->fClient));
}

const IOExternalMethodDispatch PianoFastrpcUserClient::sMethods[PF_UC_METHOD_COUNT] = {
    {reinterpret_cast<IOExternalMethodAction>(&methodInvoke), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcInvokeOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodAlloc), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcAllocOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodFree), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodMmap), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcMmapOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodMunmap), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodSetOption), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodGetInfo), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {nullptr, 0, 0, 0, 0},   // 7: reserved (externalMethod answers kIOReturnUnsupported before the table)
    {reinterpret_cast<IOExternalMethodAction>(&methodMemMap), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcMemMapOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodMemUnmap), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodEndProcess), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcSimpleOut)},
    {reinterpret_cast<IOExternalMethodAction>(&methodImport), 0, kIOUCVariableStructureSize, 0, sizeof(PfUcAllocOut)},
};

PianoFastrpcUserClient *PianoFastrpcUserClient::withTask(task_t task) {
    PianoFastrpcUserClient *client = OSTypeAlloc(PianoFastrpcUserClient);
    if (!client || !client->initWithTask(task, nullptr, 0, nullptr)) {
        if (client) client->release();
        return nullptr;
    }
    return client;
}

bool PianoFastrpcUserClient::initWithTask(task_t owningTask, void *securityToken, UInt32 type) {
    // The inherited four-argument initializer calls this overload virtually.
    if (!IOUserClient::initWithTask(owningTask, securityToken, type)) return false;
    // No IOKit default locking (XNU turns it on unless this is false: is_io_service_open_extended reads it after
    // newUserClient). Under it every external method runs under the client's read lock and IOConnectMapMemory64
    // and the client's death take its write lock, so the wait form (a dspqueue receive thread parked for the
    // queue's life) held the reader forever: pad2 12-19 RAM boot 3, the probe's main thread sat in
    // is_io_connect_map_memory_into_task -> lck_rw_lock_exclusive behind the parked wait_signal, and SIGKILL never
    // ended the process. This client serialises itself: pf_uc_* takes the client's own lock, never across a wait.
    setProperty(kIOUserClientDefaultLockingKey, kOSBooleanFalse);
    fTask = owningTask;
    fClient = pf_uc_open();
    return fClient != nullptr;
}

// The owner closed the connection or died (XNU calls this after a dying task's threads are gone). Its DSP process ends with
// it, and with that everything it left there: modules, queues, registered buffers, power votes.
IOReturn PianoFastrpcUserClient::clientClose() {
    pf_uc_close(fClient);
    terminate();
    return kIOReturnSuccess;
}
bool PianoFastrpcUserClient::start(IOService *provider) {return IOUserClient::start(provider);}
void PianoFastrpcUserClient::stop(IOService *provider) {IOUserClient::stop(provider);}
void PianoFastrpcUserClient::free() {
    if (fClient) pf_uc_destroy(fClient);
    fClient = nullptr;
    IOUserClient::free();
}

IOReturn PianoFastrpcUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *arguments,
                                                IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) {
    static_assert(sizeof sMethods / sizeof sMethods[0] == PF_UC_METHOD_COUNT, "one table entry per selector");
    const IOExternalMethodDispatch *method = pf_uc_dispatch_entry(sMethods, PF_UC_METHOD_COUNT, selector);
    if (!method || !method->function) return kIOReturnUnsupported;
    const uint32_t replyBytes = method->checkStructureOutputSize;
    if (!arguments->structureOutput || arguments->structureOutputSize < replyBytes) return kIOReturnBadArgument;
    arguments->structureOutputSize = replyBytes;
    return IOUserClient::externalMethod(selector, arguments, const_cast<IOExternalMethodDispatch *>(method),
                                        target ? target : this, reference);
}

// Return the owning DMA descriptor so CPU mappings keep the pages wired until unmapped.
IOReturn PianoFastrpcUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) {
    IOMemoryDescriptor *const descriptor = pf_uc_buffer_memory(fClient, (int32_t)type);
    if (!descriptor) return kIOReturnBadArgument;
    // Do not create a write-combined alias of the caller's cached pages.
    if (options) *options = static_cast<PfBufferMemory *>(descriptor)->isImport() ? kIOMapDefaultCache : kIOMapWriteCombineCache;
    *memory = descriptor;
    return kIOReturnSuccess;
}

OSDefineMetaClassAndStructors(PianoFastrpcUserClient, IOUserClient)
