// SPDX-License-Identifier: BSD-2-Clause-Patent
// AudioServerPlugIn properties/lifecycle adapted from UniXNU-sheng
// hal/ShengAudioPlugIn.c, revision1108068537d5396edb2c63b2f8c6f5b97b0a4bbc.
// Uses selected native IOAudio2 status/PCM/control messages. The native
// kernel owns clocks, gain, DSP DMA and route lifecycle; no native process
// image, method, symbol import or event callback is replaced. Capture is
// absent until the real kernel endpoint qualifies.
#include <CoreAudio/AudioServerPlugIn.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach_time.h>
#include <mach/mach.h>
#include <math.h>
#include <stddef.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <os/log.h>
#include <stdio.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#if PONG_AUDIO_MACOS
#include "../ShengAudioAbi.h"
static ShengAudioControl *gControl;
#else
#define SHENG_AUDIO_RATE 48000u
#define SHENG_AUDIO_PERIOD_FRAMES 480u
#define SHENG_AUDIO_RING_FRAMES 16384u
#endif

enum {kPlugIn = kAudioObjectPlugInObject, kDevice = 2, kOutStream = 3, kInStream = 4, kVolume = 5};
#define kPlugInBundleID "org.unixnu.pong.native-audio"
#define kDeviceUID "PongNativeSpeaker"
#define kModelUID "PongNativeAudioModel"
static const Float64 kRate = SHENG_AUDIO_RATE;
// The time stamp period. It must exceed the safety offset plus an IO cycle, or the audio server never runs IO (i543: 8192, no writes).
static const UInt32 kZeroPeriod = SHENG_AUDIO_RING_FRAMES;
// The time stamps start at the frame IO started on, as in Apple's sample driver, not on a grid from boot: the audio server took the first
// stamp, up to a period old, for the start, and wrote that much late (least write-ahead -734 frames with a 16384 period, i539; about
// -9700 with 65536, i540 to i542). Sample times stay those of the shared timeline. Playback is smooth this way (i544); i545 went back to
// the grid with a 32768 period and SimpleIIR, and both directions stuttered.
static uint64_t gZeroOrigin, gZeroSeed;

static AudioServerPlugInHostRef gHost;
static pthread_mutex_t gLock = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint gRefs = 1;
static io_connect_t gConnect;
static atomic_bool gDevicePublished;
static int16_t *gOut;
static UInt32 gIoUsers;
static UInt32 gOutputActive = 1;
static Float32 gVolume = 13.0f / 16.0f;
static Float64 gHostTicksPerFrame;
static uint64_t gOrigin;
#if !PONG_AUDIO_MACOS
struct NativeStatus {volatile uint64_t frames, host, seed, inputEnd, outputEnd;};
static struct NativeStatus *gStatus;
#endif

// Bounded records of this driver's own connection/error lifecycle. Native
// client code and its logging configuration are untouched. No PCM or user
// content is recorded; this remains usable when paired USB logs are absent.
static void nativeResult(const char *operation, int result) {
    char line[160];const int length=snprintf(line,sizeof line,"%llu %s result=%#x\n",(unsigned long long)mach_absolute_time(),operation,result);
    if(length<=0 || (size_t)length>=sizeof line)return;
    os_log_error(OS_LOG_DEFAULT,"PongNativeAudio: %{public}s result=%#x",operation,result);
    const int fd=open("/private/var/mobile/Library/Logs/PongNativeAudio.log",O_WRONLY|O_CREAT|O_APPEND|O_NOFOLLOW,0600);
    if(fd<0)return;
    struct stat metadata;
    if(!fstat(fd,&metadata) && S_ISREG(metadata.st_mode) && metadata.st_uid==geteuid() && metadata.st_size<32768)
        (void)write(fd,line,(size_t)length);
    close(fd);
}

static OSStatus nativeCall(uint32_t selector, const uint64_t *in, uint32_t count) {
    return gConnect ? IOConnectCallScalarMethod(gConnect, selector, in, count, NULL, NULL) : kAudioHardwareNotRunningError;
}
static CFMutableDictionaryRef speakerMatching(void) {
#if PONG_AUDIO_MACOS
    return IOServiceMatching(SHENG_AUDIO_CLASS);
#else
    CFMutableDictionaryRef match = IOServiceMatching("IOAudio2Device");
    const void *key=CFSTR("device UID"), *value=CFSTR("Speaker");
    CFDictionaryRef properties=CFDictionaryCreate(NULL,&key,&value,1,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if (!match || !properties) {if(match)CFRelease(match);if(properties)CFRelease(properties);return NULL;}
    CFDictionarySetValue(match,CFSTR("IOPropertyMatch"),properties);CFRelease(properties);
    return match;
#endif
}
static int connectService(void) {
#if PONG_AUDIO_MACOS
    if (gControl) return 0;
    const uint32_t outputType=ShengAudioMemoryOutput;
#else
    if (gStatus) return 0;
    const uint32_t outputType=0x10000001;
#endif
    CFMutableDictionaryRef match=speakerMatching();
    if(!match)return -1;
    io_service_t service=IOServiceGetMatchingService(kIOMainPortDefault,match);
    if (!service) {nativeResult("provider-unavailable",kIOReturnNotFound);fputs("PongNativeAudio: native Speaker provider unavailable\n",stderr);return -1;}
    kern_return_t r=IOServiceOpen(service,mach_task_self(),0,&gConnect);IOObjectRelease(service);
    if (r) {nativeResult("native-open",r);fprintf(stderr,"PongNativeAudio: native Speaker open failed=%#x\n",r);return -1;}
    mach_vm_address_t status=0,ring=0;mach_vm_size_t statusSize=0,ringSize=0;
    r=IOConnectMapMemory64(gConnect,0,mach_task_self(),&status,&statusSize,kIOMapAnywhere);
    if (!r)r=IOConnectMapMemory64(gConnect,outputType,mach_task_self(),&ring,&ringSize,kIOMapAnywhere);
#if PONG_AUDIO_MACOS
    ShengAudioControl *mapped=(void *)(uintptr_t)status;
    const bool valid=statusSize>=sizeof(*mapped) && mapped->magic==SHENG_AUDIO_MAGIC &&
        mapped->version==SHENG_AUDIO_VERSION && mapped->ring_frames==SHENG_AUDIO_RING_FRAMES &&
        mapped->out_channels==SHENG_AUDIO_OUT_CHANNELS && mapped->rate==SHENG_AUDIO_RATE &&
        mapped->out_anchor_host && mapped->ticks_per_frame_q32 &&
        (__atomic_load_n(&mapped->state,__ATOMIC_ACQUIRE)&ShengAudioOutputReady);
#else
    const bool valid=statusSize>=sizeof(struct NativeStatus);
#endif
    if (r || !valid || ringSize<SHENG_AUDIO_RING_FRAMES*4) {
        nativeResult("native-map",r?r:kIOReturnBadArgument);
        fprintf(stderr,"PongNativeAudio: native mappings failed=%#x status=%llu ring=%llu\n",r,(unsigned long long)statusSize,(unsigned long long)ringSize);
        if(ring)IOConnectUnmapMemory64(gConnect,outputType,mach_task_self(),ring);
        if(status)IOConnectUnmapMemory64(gConnect,0,mach_task_self(),status);
        IOServiceClose(gConnect);gConnect=0;return -1;
    }
#if PONG_AUDIO_MACOS
    gHostTicksPerFrame=(Float64)mapped->ticks_per_frame_q32/4294967296.0;
    gOrigin=mapped->out_anchor_host;
    gVolume=(Float32)__atomic_load_n(&mapped->out_gain_q16,__ATOMIC_ACQUIRE)/65536.0f;
    gOut=(void *)(uintptr_t)ring;
    gControl=mapped;
    return 0;
#else
    struct NativeStatus *mapped=(void *)(uintptr_t)status;
    mach_timebase_info_data_t tb;mach_timebase_info(&tb);
    gHostTicksPerFrame=1e9/SHENG_AUDIO_RATE*tb.denom/tb.numer;
    // Native provider's continuous timeline is initialized before service
    // publication. The original native open performs Sheng's host-clock
    // handoff; this plug-in never rewrites another image or method.
    const uint64_t host=mapped->host,frames=mapped->frames;
    const uint64_t elapsed=(uint64_t)((Float64)frames*gHostTicksPerFrame);
    if(!host || host<elapsed) {
        // Both mappings belong to this failed open and must be retired
        // before closing it. No published timeline points at these pages.
        IOConnectUnmapMemory64(gConnect,outputType,mach_task_self(),ring);
        IOConnectUnmapMemory64(gConnect,0,mach_task_self(),status);
        IOServiceClose(gConnect);gConnect=0;return -1;
    }
    gStatus=mapped;gOut=(void *)(uintptr_t)ring;gOrigin=host-elapsed;return 0;
#endif
}
// ---- Helpers ---------------------------------------------------------------------------------------------------------------------
static AudioStreamBasicDescription format(UInt32 channels) {
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = kRate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagsNativeEndian | kAudioFormatFlagIsPacked;
    f.mBytesPerPacket = 4 * channels; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4 * channels;
    f.mChannelsPerFrame = channels; f.mBitsPerChannel = 32;
    return f;
}
#define REPLY(type, value) do { if (inDataSize < sizeof(type)) return kAudioHardwareBadPropertySizeError; *(type *)outData = (value); *outDataSize = sizeof(type); return 0; } while (0)
#define REPLY_STR(text) REPLY(CFStringRef, CFSTR(text))
static UInt32 latencyFrames(void) {
#if PONG_AUDIO_MACOS
    return gControl ? gControl->lead_frames : SHENG_AUDIO_PERIOD_FRAMES;
#else
    return 480u;
#endif
}

// ---- IUnknown --------------------------------------------------------------------------------------------------------------------
static HRESULT QueryInterface(void *self, REFIID uuid, LPVOID *out);
static ULONG AddRef(void *self) {(void)self; return atomic_fetch_add(&gRefs, 1) + 1;}
static ULONG Release(void *self) {(void)self; UInt32 r = atomic_load(&gRefs); if (r) r = atomic_fetch_sub(&gRefs, 1) - 1; return r;}

#if !PONG_AUDIO_MACOS
#include "PongNativeRoute.h"
#endif
#include "PongNativeDiscovery.h"

static OSStatus Initialize(AudioServerPlugInDriverRef d, AudioServerPlugInHostRef host) {
    (void)d;if(!host)return kAudioHardwareIllegalOperationError;
    pthread_mutex_lock(&gLock);gHost=host;
    const int result=connectService();
    if(!result)atomic_store_explicit(&gDevicePublished,true,memory_order_release);
    pthread_mutex_unlock(&gLock);
    const kern_return_t watching=nativeDiscoveryBegin();
    if(watching && result)return kAudioHardwareNotRunningError;
    if(watching)nativeResult("native-discovery-watch",watching);
    // A valid plugin with zero devices is a native hotplug state. The
    // arrival callback announces a device only after real open/mappings.
    nativeResult(result?"initialize-waiting-for-provider":"initialize-connected",0);
#if !PONG_AUDIO_MACOS
    if(atomic_load_explicit(&gDevicePublished,memory_order_acquire))routeNativeBegin();
#endif
    return 0;
}
static OSStatus CreateDevice(AudioServerPlugInDriverRef d, CFDictionaryRef desc, const AudioServerPlugInClientInfo *c, AudioObjectID *o) {(void)d; (void)desc; (void)c; (void)o; return kAudioHardwareUnsupportedOperationError;}
static OSStatus DestroyDevice(AudioServerPlugInDriverRef d, AudioObjectID o) {(void)d; (void)o; return kAudioHardwareUnsupportedOperationError;}
static OSStatus AddDeviceClient(AudioServerPlugInDriverRef d, AudioObjectID o, const AudioServerPlugInClientInfo *c) {(void)d; (void)o; (void)c; return 0;}
static OSStatus RemoveDeviceClient(AudioServerPlugInDriverRef d, AudioObjectID o, const AudioServerPlugInClientInfo *c) {(void)d; (void)o; (void)c; return 0;}
static OSStatus PerformDeviceConfigurationChange(AudioServerPlugInDriverRef d, AudioObjectID o, UInt64 a, void *i) {(void)d; (void)o; (void)a; (void)i; return 0;}
static OSStatus AbortDeviceConfigurationChange(AudioServerPlugInDriverRef d, AudioObjectID o, UInt64 a, void *i) {(void)d; (void)o; (void)a; (void)i; return 0;}

// ---- Properties ------------------------------------------------------------------------------------------------------------------
static Boolean HasProperty(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a);
static OSStatus GetPropertyDataSize(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a,
                                    UInt32 qs, const void *q, UInt32 *size);
static OSStatus GetPropertyData(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a, UInt32 qs,
                                const void *q, UInt32 inDataSize, UInt32 *outDataSize, void *outData);

static OSStatus IsPropertySettable(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a, Boolean *out) {
    (void)d; (void)pid;
    *out = (o == kVolume && (a->mSelector == kAudioLevelControlPropertyScalarValue || a->mSelector == kAudioLevelControlPropertyDecibelValue)) ||
           ((o == kOutStream || o == kInStream) && (a->mSelector == kAudioStreamPropertyVirtualFormat || a->mSelector == kAudioStreamPropertyPhysicalFormat ||
                                                     a->mSelector == kAudioStreamPropertyIsActive)) ||
           (o == kDevice && a->mSelector == kAudioDevicePropertyNominalSampleRate);
    return HasProperty(d, o, pid, a) ? 0 : kAudioHardwareUnknownPropertyError;
}

// Standard upstream volume properties select the kernel scalar control.
// PCM gain and mute are applied only by the kernel stream owner.
static const Float32 kMinDb = -36.0f;
static Float32 toDb(Float32 scalar) {const Float32 r = 1.0f - (scalar < 0 ? 0 : scalar > 1 ? 1 : scalar); return kMinDb * r * r;}
static Float32 toScalar(Float32 db) {return db <= kMinDb ? 0.0f : db >= 0 ? 1.0f : 1.0f - sqrtf(db / kMinDb);}

static OSStatus setProperty(AudioObjectID o, const AudioObjectPropertyAddress *a, UInt32 size, const void *data) {
    if (o == kVolume && size >= sizeof(Float32)) {
        Float32 v = *(const Float32 *)data;
        if (a->mSelector == kAudioLevelControlPropertyDecibelValue) v = toScalar(v);
        else if (a->mSelector != kAudioLevelControlPropertyScalarValue) return kAudioHardwareUnknownPropertyError;
        const Float32 selected = v < 0 ? 0 : v > 1 ? 1 : v;
        if(connectService())return kAudioHardwareNotRunningError;
#if PONG_AUDIO_MACOS
        __atomic_store_n(&gControl->out_gain_q16,(uint32_t)lrintf(selected*65536.0f),__ATOMIC_RELEASE);
        gVolume=selected;
#else
        uint64_t controls[2]={1,(uint64_t)lrintf(selected*16.0f)},reply=0;uint32_t replies=1;
        const OSStatus result=IOConnectCallScalarMethod(gConnect,2,controls,2,&reply,&replies);
        if(result)return result;
        gVolume=(Float32)reply/16.0f;
#endif
        AudioObjectPropertyAddress changed[2] = {{kAudioLevelControlPropertyScalarValue, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain},
                                                 {kAudioLevelControlPropertyDecibelValue, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain}};
        gHost->PropertiesChanged(gHost, kVolume, 2, changed);
        return 0;
    }
    if ((o == kOutStream || o == kInStream) && (a->mSelector == kAudioStreamPropertyVirtualFormat || a->mSelector == kAudioStreamPropertyPhysicalFormat)) {
        const AudioStreamBasicDescription *f = data;
        return size >= sizeof *f && f->mSampleRate == kRate && f->mChannelsPerFrame == (o == kOutStream ? 2u : 1u) ? 0 : kAudioDeviceUnsupportedFormatError;
    }
    if (o == kDevice && a->mSelector == kAudioDevicePropertyNominalSampleRate)
        return size >= sizeof(Float64) && *(const Float64 *)data == kRate ? 0 : kAudioDeviceUnsupportedFormatError;
    if (o == kOutStream && a->mSelector == kAudioStreamPropertyIsActive) {
        if(size<sizeof(UInt32))return kAudioHardwareBadPropertySizeError;
        const uint64_t active[2]={1,*(const UInt32 *)data!=0};
        if(connectService())return kAudioHardwareNotRunningError;
#if PONG_AUDIO_MACOS
        __atomic_store_n(&gControl->out_muted,!active[1],__ATOMIC_RELEASE);
        gOutputActive=(UInt32)active[1];
        return 0;
#else
        const OSStatus result=nativeCall(6,active,2);
        if(!result)gOutputActive=(UInt32)active[1];
        return result;
#endif
    }
    return kAudioHardwareUnknownPropertyError;
}

static OSStatus SetPropertyData(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a, UInt32 qs,
                                const void *q, UInt32 size, const void *data) {
    (void)d; (void)pid; (void)qs; (void)q;
    const OSStatus r = setProperty(o, a, size, data);
    return r;
}

static Boolean HasProperty(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a) {
    UInt32 size = 0;
    return GetPropertyDataSize(d, o, pid, a, 0, NULL, &size) == 0;
}

static OSStatus GetPropertyDataSize(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a,
                                    UInt32 qs, const void *q, UInt32 *size) {
    UInt8 scratch[1024];
    UInt32 written = 0;
    OSStatus r = GetPropertyData(d, o, pid, a, qs, q, sizeof scratch, &written, scratch);
    if (r == 0) *size = written;
    return r;
}

static UInt32 objects(AudioObjectID o, AudioObjectPropertyScope scope, AudioObjectID *list) {
    UInt32 n = 0;
    if (o == kPlugIn && atomic_load_explicit(&gDevicePublished,memory_order_acquire)) list[n++] = kDevice;
    else if (o == kDevice) {
        if (scope != kAudioObjectPropertyScopeInput) list[n++] = kOutStream;
        if (scope != kAudioObjectPropertyScopeInput) list[n++] = kVolume;
    }
    return n;
}

static OSStatus propertyData(AudioObjectID o, const AudioObjectPropertyAddress *a, UInt32 qs, const void *q, UInt32 inDataSize,
                             UInt32 *outDataSize, void *outData) {
    if(o==kInStream || (o!=kPlugIn && !atomic_load_explicit(&gDevicePublished,memory_order_acquire)))return kAudioHardwareBadObjectError;
    const AudioObjectPropertySelector s = a->mSelector;
    // Lists every object answers, empty here: custom properties ('cust'), and on the plug-in its boxes and clock devices. The audio
    // server's device manager reads them for each new device and drops a device whose answer is an unknown-property error (i525).
    if (o <= kVolume && (s == kAudioObjectPropertyCustomPropertyInfoList || ((s == kAudioPlugInPropertyBoxList ||
        s == kAudioPlugInPropertyClockDeviceList) && o == kPlugIn) || ((s == 'taps') && (o == kOutStream || o == kInStream)))) {
        *outDataSize = 0;
        return 0;
    }
    switch (o) {
    case kPlugIn:
        switch (s) {
        case kAudioObjectPropertyBaseClass: REPLY(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: REPLY(AudioClassID, kAudioPlugInClassID);
        case kAudioObjectPropertyOwner: REPLY(AudioObjectID, kAudioObjectUnknown);
        case kAudioObjectPropertyManufacturer: REPLY_STR("UniXNU");
        case kAudioObjectPropertyOwnedObjects:
        case kAudioPlugInPropertyDeviceList: {
            if (!atomic_load_explicit(&gDevicePublished,memory_order_acquire) || inDataSize < sizeof(AudioObjectID)) {*outDataSize = 0; return 0;}
            ((AudioObjectID *)outData)[0] = kDevice; *outDataSize = sizeof(AudioObjectID); return 0;
        }
        case kAudioPlugInPropertyTranslateUIDToDevice: {
            CFStringRef uid = qs >= sizeof(CFStringRef) ? *(const CFStringRef *)q : NULL;
            REPLY(AudioObjectID, atomic_load_explicit(&gDevicePublished,memory_order_acquire) && uid && CFStringCompare(uid, CFSTR(kDeviceUID), 0) == kCFCompareEqualTo ? kDevice : kAudioObjectUnknown);
        }
        case kAudioPlugInPropertyResourceBundle: REPLY_STR("");
        default: return kAudioHardwareUnknownPropertyError;
        }
    case kDevice:
        switch (s) {
        case kAudioObjectPropertyBaseClass: REPLY(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: REPLY(AudioClassID, kAudioDeviceClassID);
        case kAudioObjectPropertyOwner: REPLY(AudioObjectID, kPlugIn);
        case kAudioObjectPropertyName: REPLY_STR("Speaker");
        case kAudioObjectPropertyManufacturer: REPLY_STR("UniXNU");
        case kAudioDevicePropertyDeviceUID: REPLY_STR(kDeviceUID);
        case kAudioDevicePropertyModelUID: REPLY_STR(kModelUID);
        case kAudioObjectPropertyModelName: REPLY_STR("Speaker");
        case kAudioObjectPropertySerialNumber: REPLY_STR("");
        case kAudioObjectPropertyFirmwareVersion: REPLY_STR("1.0");
        case kAudioObjectPropertyIdentify: REPLY(UInt32, 0);
        // Private device properties the audio server reads for each new device (i526: 'accs' and 'auto' were its last unanswered ones).
        case 'accs': REPLY(UInt32, 0);
        case 'auto': REPLY(UInt32, 0);
        // Selected22G100 ASDAudioDevice reads these as four-byte booleans:
        // siso -> supportsIsolatedIO, drte -> wantsDisplayRouting. Pong's
        // native PCM ring has neither an Exclaves-isolated IO endpoint nor
        // an external display audio route. Report those real limitations
        // instead of dropping the device on UnknownProperty.
        case 'siso': REPLY(UInt32, 0);
        case 'drte': REPLY(UInt32, 0);
        case kAudioObjectPropertyElementName: REPLY_STR("");
        case kAudioDevicePropertyConfigurationApplication: REPLY_STR("com.apple.Preferences");
        // Thunderbolt: the audio server's routing layer makes a device of this transport a driver device with one output and one input
        // port of its own. Built-in devices are only used through Apple's port descriptions, and a USB device must carry a USB location
        // ('lcID') that the HAL does not take from a plug-in (i529).
        case kAudioDevicePropertyTransportType: REPLY(UInt32, kAudioDeviceTransportTypeThunderbolt);
        case kAudioDevicePropertyRelatedDevices: REPLY(AudioObjectID, kDevice);
        case kAudioDevicePropertyClockDomain: REPLY(UInt32, 0);
        case kAudioDevicePropertyDeviceIsAlive: REPLY(UInt32, 1);
        case kAudioDevicePropertyDeviceIsRunning: REPLY(UInt32, gIoUsers > 0);
        case kAudioDevicePropertyDeviceCanBeDefaultDevice: REPLY(UInt32, a->mScope != kAudioObjectPropertyScopeInput);
        case kAudioDevicePropertyDeviceCanBeDefaultSystemDevice: REPLY(UInt32, 1);
        case kAudioDevicePropertyLatency: REPLY(UInt32, latencyFrames());
        // The service takes a period lead_frames before it plays (its own queue and the DSP's); the service measures and publishes it, so
        // the audio server writes each frame at least that early.
        case kAudioDevicePropertySafetyOffset: REPLY(UInt32, latencyFrames() + 2 * SHENG_AUDIO_PERIOD_FRAMES);
        case kAudioDevicePropertyNominalSampleRate: REPLY(Float64, kRate);
        case kAudioDevicePropertyAvailableNominalSampleRates: REPLY(AudioValueRange, ((AudioValueRange){kRate, kRate}));
        case kAudioDevicePropertyIsHidden: REPLY(UInt32, 0);
        case kAudioDevicePropertyZeroTimeStampPeriod: REPLY(UInt32, kZeroPeriod);
        case kAudioDevicePropertyClockIsStable: REPLY(UInt32, 1);
        // Raw: the zero time stamps are exact (one host clock), so smoothing only delays the audio server's view of them.
        case kAudioDevicePropertyClockAlgorithm: REPLY(UInt32, kAudioDeviceClockAlgorithmRaw);
        case kAudioDevicePropertyPreferredChannelsForStereo: {
            if (inDataSize < 2 * sizeof(UInt32)) return kAudioHardwareBadPropertySizeError;
            ((UInt32 *)outData)[0] = 1; ((UInt32 *)outData)[1] = a->mScope == kAudioObjectPropertyScopeInput ? 1 : 2;
            *outDataSize = 2 * sizeof(UInt32); return 0;
        }
        case kAudioDevicePropertyPreferredChannelLayout: {
            const UInt32 channels = a->mScope == kAudioObjectPropertyScopeInput ? 1 : 2;
            const UInt32 bytes = (UInt32)(offsetof(AudioChannelLayout, mChannelDescriptions) + channels * sizeof(AudioChannelDescription));
            if (inDataSize < bytes) return kAudioHardwareBadPropertySizeError;
            AudioChannelLayout *l = outData;
            memset(l, 0, bytes);
            l->mChannelLayoutTag = kAudioChannelLayoutTag_UseChannelDescriptions;
            l->mNumberChannelDescriptions = channels;
            l->mChannelDescriptions[0].mChannelLabel = channels == 1 ? kAudioChannelLabel_Mono : kAudioChannelLabel_Left;
            if (channels == 2) l->mChannelDescriptions[1].mChannelLabel = kAudioChannelLabel_Right;
            *outDataSize = bytes; return 0;
        }
        case kAudioObjectPropertyOwnedObjects:
        case kAudioDevicePropertyStreams:
        case kAudioObjectPropertyControlList: {
            AudioObjectID list[3];
            UInt32 n = objects(kDevice, a->mScope, list), out = 0;
            for (UInt32 i = 0; i < n; ++i) {
                if (s == kAudioDevicePropertyStreams && list[i] == kVolume) continue;
                if (s == kAudioObjectPropertyControlList && list[i] != kVolume) continue;
                if ((out + 1) * sizeof(AudioObjectID) > inDataSize) break;
                ((AudioObjectID *)outData)[out++] = list[i];
            }
            *outDataSize = out * (UInt32)sizeof(AudioObjectID); return 0;
        }
        default: return kAudioHardwareUnknownPropertyError;
        }
    case kOutStream:
    case kInStream: {
        const UInt32 channels = o == kOutStream ? 2 : 1;
        switch (s) {
        case kAudioObjectPropertyBaseClass: REPLY(AudioClassID, kAudioObjectClassID);
        case kAudioObjectPropertyClass: REPLY(AudioClassID, kAudioStreamClassID);
        case kAudioObjectPropertyOwner: REPLY(AudioObjectID, kDevice);
        case kAudioObjectPropertyName: if (o == kOutStream) REPLY_STR("Speaker"); REPLY_STR("Microphone");
        case kAudioObjectPropertyOwnedObjects: *outDataSize = 0; return 0;
        case kAudioStreamPropertyIsActive: REPLY(UInt32, gOutputActive);
        case kAudioStreamPropertyDirection: REPLY(UInt32, o == kInStream);
        case kAudioStreamPropertyTerminalType: REPLY(UInt32, o == kOutStream ? kAudioStreamTerminalTypeSpeaker : kAudioStreamTerminalTypeMicrophone);
        case kAudioStreamPropertyStartingChannel: REPLY(UInt32, 1);
        case kAudioStreamPropertyLatency: REPLY(UInt32, 0);
        case kAudioStreamPropertyVirtualFormat:
        case kAudioStreamPropertyPhysicalFormat: REPLY(AudioStreamBasicDescription, format(channels));
        case kAudioStreamPropertyAvailableVirtualFormats:
        case kAudioStreamPropertyAvailablePhysicalFormats: {
            AudioStreamRangedDescription r = {format(channels), {kRate, kRate}};
            REPLY(AudioStreamRangedDescription, r);
        }
        default: return kAudioHardwareUnknownPropertyError;
        }
    }
    case kVolume:
        switch (s) {
        case kAudioObjectPropertyBaseClass: REPLY(AudioClassID, kAudioLevelControlClassID);
        case kAudioObjectPropertyClass: REPLY(AudioClassID, kAudioVolumeControlClassID);
        case kAudioObjectPropertyOwner: REPLY(AudioObjectID, kDevice);
        case kAudioObjectPropertyOwnedObjects: *outDataSize = 0; return 0;
        case kAudioControlPropertyScope: REPLY(AudioObjectPropertyScope, kAudioObjectPropertyScopeOutput);
        case kAudioControlPropertyElement: REPLY(AudioObjectPropertyElement, kAudioObjectPropertyElementMain);
        case kAudioLevelControlPropertyScalarValue: REPLY(Float32, gVolume);
        case kAudioLevelControlPropertyDecibelValue: REPLY(Float32, toDb(gVolume));
        case kAudioLevelControlPropertyDecibelRange: REPLY(AudioValueRange, ((AudioValueRange){kMinDb, 0.0}));
        case kAudioLevelControlPropertyConvertScalarToDecibels:
            if (inDataSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
            *(Float32 *)outData = toDb(*(Float32 *)outData); *outDataSize = sizeof(Float32); return 0;
        case kAudioLevelControlPropertyConvertDecibelsToScalar:
            if (inDataSize < sizeof(Float32)) return kAudioHardwareBadPropertySizeError;
            *(Float32 *)outData = toScalar(*(Float32 *)outData); *outDataSize = sizeof(Float32); return 0;
        default: return kAudioHardwareUnknownPropertyError;
        }
    default:
        return kAudioHardwareBadObjectError;
    }
}

static OSStatus GetPropertyData(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t pid, const AudioObjectPropertyAddress *a,
 UInt32 qs,const void *q,UInt32 size,UInt32 *written,void *data) {
 (void)d;(void)pid;
 const OSStatus result=propertyData(o,a,qs,q,size,written,data);
 if(result) {
  // Record each rejected standard-interface property once. A native client
  // dropping this device must leave its actual request/error identifiable;
  // unknown properties continue to return their genuine error.
  static _Atomic uint64_t seen[64];static atomic_uint count;
  const uint64_t key=(uint64_t)o<<56 ^ (uint64_t)a->mSelector<<24 ^ a->mScope;
  unsigned used=atomic_load(&count);bool noted=false;
  for(unsigned i=0;i<used && i<64;i++)noted|=atomic_load(&seen[i])==key;
  if(!noted && used<64) {
   used=atomic_fetch_add(&count,1);
   if(used<64) {atomic_store(&seen[used],key);char operation[96];
    snprintf(operation,sizeof operation,"property object=%u selector=%08x scope=%08x element=%u",o,a->mSelector,a->mScope,a->mElement);
    nativeResult(operation,result);
   }
  }
 }
 return result;
}
static OSStatus StartIO(AudioServerPlugInDriverRef d,AudioObjectID o,UInt32 client) {
 (void)d;(void)client;if(o!=kDevice)return kAudioHardwareBadObjectError;
 pthread_mutex_lock(&gLock);OSStatus result=0;
 if(!gIoUsers){
  if(connectService())result=kAudioHardwareNotRunningError;
  else {result=nativeCall(0,NULL,0);nativeResult("native-start",result);if(!result){
   const uint64_t now=mach_absolute_time();
   gZeroOrigin=now>gOrigin?(uint64_t)((now-gOrigin)/gHostTicksPerFrame):0;
   gZeroSeed++;
  }}
 }
 if(!result)gIoUsers++;pthread_mutex_unlock(&gLock);return result;
}
static OSStatus StopIO(AudioServerPlugInDriverRef d,AudioObjectID o,UInt32 client) {
 (void)d;(void)client;if(o!=kDevice)return kAudioHardwareBadObjectError;
 pthread_mutex_lock(&gLock);OSStatus result=0;if(gIoUsers && --gIoUsers==0)result=nativeCall(1,NULL,0);
 pthread_mutex_unlock(&gLock);return result;
}
static OSStatus GetZeroTimeStamp(AudioServerPlugInDriverRef d,AudioObjectID o,UInt32 client,Float64 *sample,UInt64 *host,UInt64 *seed) {
 (void)d;(void)o;(void)client;if(!gOut)return kAudioHardwareNotRunningError;
 const uint64_t now=mach_absolute_time();const Float64 period=gHostTicksPerFrame*SHENG_AUDIO_RING_FRAMES;
 const uint64_t origin=gOrigin+(uint64_t)(gZeroOrigin*gHostTicksPerFrame);
 const uint64_t wraps=now>origin?(uint64_t)((now-origin)/period):0;
 *sample=(Float64)(gZeroOrigin+wraps*SHENG_AUDIO_RING_FRAMES);*host=gOrigin+(uint64_t)(*sample*gHostTicksPerFrame);*seed=1+gZeroSeed;return 0;
}
static OSStatus WillDoIOOperation(AudioServerPlugInDriverRef d,AudioObjectID o,UInt32 client,UInt32 op,Boolean *will,Boolean *inPlace) {
 (void)d;(void)o;(void)client;*will=op==kAudioServerPlugInIOOperationWriteMix;*inPlace=true;return 0;
}
static OSStatus BeginIOOperation(AudioServerPlugInDriverRef d,AudioObjectID o,UInt32 client,UInt32 op,UInt32 frames,const AudioServerPlugInIOCycleInfo *info) {
 (void)d;(void)o;(void)client;(void)op;(void)frames;(void)info;return 0;
}
static OSStatus DoIOOperation(AudioServerPlugInDriverRef d,AudioObjectID o,AudioObjectID stream,UInt32 client,UInt32 op,UInt32 frames,
 const AudioServerPlugInIOCycleInfo *info,void *main,void *secondary) {
 (void)d;(void)o;(void)client;(void)secondary;
 if(op!=kAudioServerPlugInIOOperationWriteMix || stream!=kOutStream)return kAudioHardwareUnsupportedOperationError;
 if(!gOut || !main || !info || frames>SHENG_AUDIO_RING_FRAMES || !isfinite(info->mOutputTime.mSampleTime) || info->mOutputTime.mSampleTime<0 || info->mOutputTime.mSampleTime>=0x1p64)return kAudioHardwareBadObjectError;
 if(!gOutputActive)return 0;
 uint64_t at=(uint64_t)info->mOutputTime.mSampleTime;const Float32 *src=main;
 for(UInt32 i=0;i<frames;i++,at++)for(UInt32 ch=0;ch<2;ch++){
  const Float32 value=src[2*i+ch];const Float32 scaled=isfinite(value)?value*32767.0f:0.0f;
  gOut[2*(at%SHENG_AUDIO_RING_FRAMES)+ch]=(int16_t)(scaled>32767?32767:scaled< -32768?-32768:scaled);
 }
#if !PONG_AUDIO_MACOS
 __atomic_store_n(&gStatus->outputEnd,at,__ATOMIC_RELEASE);
#endif
 return 0;
}
static OSStatus EndIOOperation(AudioServerPlugInDriverRef d, AudioObjectID o, UInt32 client, UInt32 op, UInt32 frames, const AudioServerPlugInIOCycleInfo *info) {
    (void)d; (void)o; (void)client; (void)op; (void)frames; (void)info; return 0;
}

#if PONG_AUDIO_MACOS
static AudioServerPlugInDriverInterface gInterface;
static pthread_once_t gInterfaceOnce=PTHREAD_ONCE_INIT;

static void initializeInterface(void) {
    gInterface.QueryInterface=QueryInterface;
    gInterface.AddRef=AddRef;
    gInterface.Release=Release;
    gInterface.Initialize=Initialize;
    gInterface.CreateDevice=CreateDevice;
    gInterface.DestroyDevice=DestroyDevice;
    gInterface.AddDeviceClient=AddDeviceClient;
    gInterface.RemoveDeviceClient=RemoveDeviceClient;
    gInterface.PerformDeviceConfigurationChange=PerformDeviceConfigurationChange;
    gInterface.AbortDeviceConfigurationChange=AbortDeviceConfigurationChange;
    gInterface.HasProperty=HasProperty;
    gInterface.IsPropertySettable=IsPropertySettable;
    gInterface.GetPropertyDataSize=GetPropertyDataSize;
    gInterface.GetPropertyData=GetPropertyData;
    gInterface.SetPropertyData=SetPropertyData;
    gInterface.StartIO=StartIO;
    gInterface.StopIO=StopIO;
    gInterface.GetZeroTimeStamp=GetZeroTimeStamp;
    gInterface.WillDoIOOperation=WillDoIOOperation;
    gInterface.BeginIOOperation=BeginIOOperation;
    gInterface.DoIOOperation=DoIOOperation;
    gInterface.EndIOOperation=EndIOOperation;
}
#else
static AudioServerPlugInDriverInterface gInterface = {
    NULL, QueryInterface, AddRef, Release, Initialize, CreateDevice, DestroyDevice, AddDeviceClient, RemoveDeviceClient,
    PerformDeviceConfigurationChange, AbortDeviceConfigurationChange, HasProperty, IsPropertySettable, GetPropertyDataSize,
    GetPropertyData, SetPropertyData, StartIO, StopIO, GetZeroTimeStamp, WillDoIOOperation, BeginIOOperation, DoIOOperation, EndIOOperation};
#endif
static AudioServerPlugInDriverInterface *gInterfacePtr = &gInterface;

static HRESULT QueryInterface(void *self, REFIID uuid, LPVOID *out) {
    CFUUIDRef requested = CFUUIDCreateFromUUIDBytes(NULL, uuid);
    HRESULT r = E_NOINTERFACE;
    if (CFEqual(requested, IUnknownUUID) || CFEqual(requested, kAudioServerPlugInDriverInterfaceUUID)) {
        AddRef(self);
        *out = &gInterfacePtr;
        r = S_OK;
    }
    CFRelease(requested);
    return r;
}

__attribute__((visibility("default"))) void *PongNativeAudio_Create(CFAllocatorRef allocator, CFUUIDRef type) {
    (void)allocator;
    if (!CFEqual(type, kAudioServerPlugInTypeUUID)) return NULL;
#if PONG_AUDIO_MACOS
    pthread_once(&gInterfaceOnce,initializeInterface);
#endif
    nativeResult("factory",0);
    if (!gHostTicksPerFrame) {
        mach_timebase_info_data_t tb;
        mach_timebase_info(&tb);
        gHostTicksPerFrame = 1e9 / kRate * tb.denom / tb.numer;
    }
    return &gInterfacePtr;
}
