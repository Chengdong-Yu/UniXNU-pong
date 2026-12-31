// SPDX-License-Identifier: BSD-2-Clause-Patent
// The user client's surface (the NPU lane's S3): the mainline ioctl semantics as external methods. One selector
// per ioctl; the structures carry the same fields (the dma-buf fd is a buffer handle of the client, see
// PianoFastrpcUser.h). clientMemoryForType(handle) maps a buffer into the caller (rpcmem's mmap).
// An invoke may carry the wait option (cdsprpc_darwin.h's PfDspInvokeOpt, after its args): it then waits as long as that
// says, without a limit when it says 0. No lock is held while any invoke waits.
#ifndef PIANO_FASTRPC_USERCLIENT_H
#define PIANO_FASTRPC_USERCLIENT_H
#include <IOKit/IOUserClient.h>
#include "PianoFastrpcUser.h"

class PianoFastrpcUserClient : public IOUserClient {
    OSDeclareDefaultStructors(PianoFastrpcUserClient)
public:
    static PianoFastrpcUserClient *withTask(task_t task);
    using IOUserClient::initWithTask;
    bool initWithTask(task_t owningTask, void *securityToken, UInt32 type) override;
    IOReturn clientClose() override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;
    IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *arguments, IOExternalMethodDispatch *dispatch,
                            OSObject *target, void *reference) override;

private:
    task_t fTask;
    PfClient *fClient = nullptr;     // its buffers and its DSP process
    static const IOExternalMethodDispatch sMethods[PF_UC_METHOD_COUNT];
    static IOReturn methodInvoke(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodAlloc(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodImport(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodFree(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodMmap(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodMunmap(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodSetOption(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodGetInfo(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodMemMap(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodMemUnmap(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
    static IOReturn methodEndProcess(PianoFastrpcUserClient *self, void *ref, IOExternalMethodArguments *args);
};

#endif
