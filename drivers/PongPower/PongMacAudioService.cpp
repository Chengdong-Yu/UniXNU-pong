#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOUserClient.h>
#include <mach/kmod.h>
#include <sys/errno.h>

#include "ShengAudioAbi.h"
#include "ShengAudioClient.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" void proc_selfname(char *, int);
extern "C" IOBufferMemoryDescriptor *sheng_audio_memory(uint32_t);
extern "C" int sheng_audio_request(uint32_t);
extern "C" void pong_audio_describe_codec(IOService *);
extern "C" void pong_mac_audio_static_init() __asm__("__GLOBAL__sub_I_PongMacAudioService.cpp");
extern "C" {
volatile int32_t native_audio_service[8];
}

class PongAudio : public IOService {
    OSDeclareDefaultStructors(PongAudio)
    IOLock *requestLock = nullptr;
    ShengAudioUsers users = {};
public:
    bool initLock()
    {
        if (!requestLock) requestLock = IOLockAlloc();
        return requestLock != nullptr;
    }
    void free() override
    {
        if (requestLock) { IOLockFree(requestLock); requestLock = nullptr; }
        IOService::free();
    }
    IOReturn request(ShengAudioClient &client, uint32_t selector)
    {
        if (!requestLock) return kIOReturnNotReady;
        IOLockLock(requestLock);
        const int result = sheng_audio_client_request(&users, &client, selector, sheng_audio_request);
        IOLockUnlock(requestLock);
        return result ? kIOReturnNotReady : kIOReturnSuccess;
    }
    void closeClient(ShengAudioClient &client)
    {
        if (!requestLock) return;
        IOLockLock(requestLock);
        sheng_audio_client_close(&users, &client, sheng_audio_request);
        IOLockUnlock(requestLock);
    }
};
OSDefineMetaClassAndStructors(PongAudio, IOService)

class PongMacAudioUserClient : public IOUserClient {
    OSDeclareDefaultStructors(PongMacAudioUserClient)
    PongAudio *audio = nullptr;
    ShengAudioClient client = {};

public:
    bool initWithTask(task_t task, void *security, UInt32 type, OSDictionary *properties) override
    {
        char name[17]{};
        proc_selfname(name, sizeof(name));
        const bool allowed = (strcmp(name, "coreaudiod") == 0 || strcmp(name, "com.apple.audio.") == 0 || strcmp(name, "Core Audio Drive") == 0) && type == 0;
        return allowed && IOUserClient::initWithTask(task, security, type, properties);
    }

    bool start(IOService *provider) override
    {
        audio = OSDynamicCast(PongAudio, provider);
        if (!audio || !IOUserClient::start(provider)) { audio = nullptr; return false; }
        native_audio_service[1] = native_audio_service[1] + 1;
        return true;
    }

    void stop(IOService *provider) override
    {
        if (audio) {
            audio->closeClient(client);
            audio = nullptr;
        }
        IOUserClient::stop(provider);
    }

    IOReturn clientClose() override
    {
        if (audio) audio->closeClient(client);
        native_audio_service[2] = native_audio_service[2] + 1;
        terminate();
        return kIOReturnSuccess;
    }

    IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) override
    {
        if (!audio || type > ShengAudioMemoryInput)
            return kIOReturnUnsupported;
        auto *descriptor = sheng_audio_memory(type);
        if (!descriptor) return kIOReturnNotReady;
        *options = 0;
        *memory = descriptor;
        native_audio_service[5] = native_audio_service[5] + 1;
        return kIOReturnSuccess;
    }

    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args, IOExternalMethodDispatch *,
                            OSObject *, void *) override
    {
        if (!audio || !args) return kIOReturnBadArgument;
        if (selector == ShengAudioSetHostClock) return kIOReturnUnsupported;
        if (selector > ShengAudioStopInput || args->scalarInputCount || args->scalarOutputCount ||
            args->structureInputSize || args->structureInputDescriptor ||
            args->structureOutputSize || args->structureOutputDescriptor)
            return kIOReturnBadArgument;
        native_audio_service[3] = native_audio_service[3] + 1;
        const IOReturn result = audio->request(client, selector);
        if (result != kIOReturnSuccess) native_audio_service[4] = native_audio_service[4] + 1;
        return result;
    }
};
OSDefineMetaClassAndStructors(PongMacAudioUserClient, IOUserClient)

extern "C" bool pong_audio_service_classes_ready(void)
{
    void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!registration) return false;
    pong_mac_audio_static_init();
    return OSMetaClass::postModLoad(registration) == kOSReturnSuccess;
}

extern "C" void sheng_audio_service_start(void)
{
    auto *platform = IOService::getPlatform();
    OSSharedPtr<PongAudio> service(OSTypeAlloc(PongAudio), OSNoRetain);
    native_audio_service[0] = -ENXIO;
    if (!platform || !service || !service->init() || !service->initLock() ||
        !service->setProperty("IOUserClientClass", "PongMacAudioUserClient") ||
        !service->setProperty("NativeSandboxGrantProcess", "coreaudiod,com.apple.audio.Core-Audio-Driver-Service.helper") ||
        !service->attach(platform)) return;
    if (!service->start(platform)) {
        service->detach(platform);
        return;
    }
    pong_audio_describe_codec(service.get());
    native_audio_service[0] = 1;
    service->registerService();
}
