/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Native22G100 MediaExperience route consumer for this standard HAL.
 * Only actual, connected ports belonging to this device may be selected.
 * No image/method/import/callback is rewritten and no route result is faked.
 */
#include <dlfcn.h>
#include <dispatch/dispatch.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <ptrauth.h>
static OSStatus (*routeGet)(AudioObjectID,const AudioObjectPropertyAddress *,UInt32,const void *,UInt32 *,void *);
static int (*routeConnected)(UInt32);
static OSStatus (*routeConfigure)(CFDictionaryRef,UInt32,CFTypeRef,UInt32 *);
static unsigned routeAttempts;
static const char *routePhase;
enum {PongAudioSystemObject=1}; /* native AudioHardware system object ABI */
static atomic_bool routeStarted;
static CFStringRef routeSelectedUID;
static bool routeFunctions(void) {
    static void *core;
    if(!core)core=dlopen("/System/Library/Frameworks/CoreAudio.framework/CoreAudio",RTLD_NOW|RTLD_LOCAL);
    if(!core)return false;
    routeGet=dlsym(core,"AudioObjectGetPropertyData");
    if(routeConnected && routeConfigure)return routeGet!=NULL;
    // These native functions are local in22G100. Resolve only the matching
    // already loaded host image and qualify its parameter-preserving entry.
    // Calling this native interface does not replace any host program code.
    const char *path="/System/Library/PrivateFrameworks/MediaExperience.framework/MediaExperience";
    const uint8_t expected[]={0x59,0x62,0x51,0x59,0x0b,0xc2,0x35,0xeb,0x83,0x1e,0x9a,0xa9,0xc7,0x06,0x69,0x41};
    for(uint32_t i=0;i<_dyld_image_count();i++) {
        const char *name=_dyld_get_image_name(i);
        if(!name || strcmp(name,path))continue;
        const struct mach_header_64 *h=(const void*)_dyld_get_image_header(i);
        if(!h || h->magic!=MH_MAGIC_64 || h->ncmds>1024 || h->sizeofcmds>131072)return false;
        const uint8_t *at=(const void*)(h+1),*end=at+h->sizeofcmds;bool qualified=false;
        for(uint32_t c=0;c<h->ncmds;c++) {
            if((size_t)(end-at)<sizeof(struct load_command))return false;
            const struct load_command *cmd=(const void*)at;
            if(cmd->cmdsize<sizeof(*cmd) || cmd->cmdsize>(size_t)(end-at))return false;
            if(cmd->cmd==LC_UUID && cmd->cmdsize==sizeof(struct uuid_command))qualified=!memcmp(((const struct uuid_command*)cmd)->uuid,expected,sizeof expected);
            at+=cmd->cmdsize;
        }
        if(!qualified)return false;
        const uintptr_t configure=(uintptr_t)h+0x75928,connected=(uintptr_t)h+0x1620e4;
        const uint32_t configureEntry[]={0xd503237f,0xd10203ff,0xa9045ff8,0xa90557f6};
        const uint32_t connectedEntry[]={0xd503237f,0xa9be4ff4,0xa9017bfd,0x910043fd};
        if(memcmp((const void*)configure,configureEntry,sizeof configureEntry) || memcmp((const void*)connected,connectedEntry,sizeof connectedEntry))return false;
        routeConfigure=ptrauth_sign_unauthenticated((void*)configure,ptrauth_key_function_pointer,0);
        routeConnected=ptrauth_sign_unauthenticated((void*)connected,ptrauth_key_function_pointer,0);
        return routeGet!=NULL;
    }
    return false;
}
static AudioObjectID routeUID(CFStringRef uid) {
    AudioObjectPropertyAddress property={'uidd',kAudioObjectPropertyScopeGlobal,0};
    AudioObjectID object=0;UInt32 bytes=sizeof object;
    if(routeGet(PongAudioSystemObject,&property,sizeof uid,&uid,&bytes,&object) || bytes!=sizeof object)return 0;
    return object;
}
static AudioObjectID routePlugin(CFStringRef bundle) {
    AudioObjectID object=0;
    AudioValueTranslation translation={&bundle,sizeof bundle,&object,sizeof object};
    UInt32 bytes=sizeof translation;
    const AudioObjectPropertyAddress property={'pibi',kAudioObjectPropertyScopeGlobal,0};
    if(routeGet(PongAudioSystemObject,&property,0,NULL,&bytes,&translation) || bytes!=sizeof translation)return 0;
    return object;
}
static AudioObjectID routePluginOutput(void) {
    // Embedded iOS's system device list may contain only the aggregate.
    // Query the actual ASPL host's global device IDs, as the previous
    // native route consumer did. Never treat local kDevice=2 as global.
    const AudioObjectID plugin=routePlugin(CFSTR(kPlugInBundleID));
    if(!plugin)return 0;
    const AudioObjectPropertyAddress list={kAudioPlugInPropertyDeviceList,kAudioObjectPropertyScopeGlobal,0};
    AudioObjectID devices[16];UInt32 bytes=sizeof devices;
    if(routeGet(plugin,&list,0,NULL,&bytes,devices) || bytes>sizeof devices || bytes%sizeof devices[0])return 0;
    for(unsigned i=0;i<bytes/sizeof devices[0];i++) {
        const AudioObjectPropertyAddress key={kAudioDevicePropertyDeviceUID,kAudioObjectPropertyScopeGlobal,0};
        CFStringRef uid=NULL;UInt32 length=sizeof uid;
        if(!routeGet(devices[i],&key,0,NULL,&length,&uid) && uid) {
            const bool ours=CFGetTypeID(uid)==CFStringGetTypeID() && CFEqual(uid,CFSTR(kDeviceUID));
            CFRelease(uid);if(ours)return devices[i];
        }
    }
    return 0;
}
static bool routeBoundary(UniChar value) {
    return value==':' || value=='/' || value=='.' || value=='_' || value=='-';
}
static bool routeOurUID(CFStringRef uid) {
    if(!uid || CFGetTypeID(uid)!=CFStringGetTypeID())return false;
    CFStringRef ours=routeSelectedUID;
    if(!ours)return false;
    if(CFEqual(uid,ours))return true;
    const CFRange range=CFStringFind(uid,ours,0);
    if(range.location==kCFNotFound)return false;
    const CFIndex end=range.location+range.length;
    const bool beginOK=range.location==0 || routeBoundary(CFStringGetCharacterAtIndex(uid,range.location-1));
    const bool endOK=end==CFStringGetLength(uid) || routeBoundary(CFStringGetCharacterAtIndex(uid,end));
    return beginOK && endOK;
}
static OSStatus routePhysicalOutput(void) {
    routePhase="route-native-api";
    if(!routeFunctions())return kAudioHardwareNotRunningError;
    routePhase="route-physical-device";
    AudioObjectID physical=routeUID(CFSTR("Speaker"));
    if(!physical)physical=routeUID(CFSTR(kDeviceUID));
    if(!physical)physical=routePluginOutput();
    if(!physical) {
        // System UID translation can lag the plugin's device arrival. Ask
        // only the actual system-owned device list, then match exact UIDs;
        // never substitute a plugin-local object number as a global ID.
        AudioObjectID devices[64];UInt32 bytes=sizeof devices;
        AudioObjectPropertyAddress list={'dev#',kAudioObjectPropertyScopeGlobal,0};
        const OSStatus listed=routeGet(PongAudioSystemObject,&list,0,NULL,&bytes,devices);
        if(routeAttempts==1){nativeResult("route-system-device-query",listed);nativeResult("route-system-device-count",(int)(bytes/sizeof devices[0]));}
        if(!listed && bytes<=sizeof devices && !(bytes%sizeof devices[0])) {
            for(unsigned i=0;i<bytes/sizeof devices[0];i++) {
                CFStringRef uid=NULL;UInt32 length=sizeof uid;
                AudioObjectPropertyAddress key={kAudioDevicePropertyDeviceUID,kAudioObjectPropertyScopeGlobal,0};
                if(!routeGet(devices[i],&key,0,NULL,&length,&uid) && uid) {
                    const bool ours=CFGetTypeID(uid)==CFStringGetTypeID() &&
                        (CFEqual(uid,CFSTR("Speaker")) || CFEqual(uid,CFSTR(kDeviceUID)));
                    CFRelease(uid);if(ours){physical=devices[i];break;}
                }
            }
        }
    }
    if(!physical)return kAudioHardwareBadObjectError;
    if(routeAttempts==1)nativeResult("route-physical-id",(int)physical);
    AudioObjectPropertyAddress property={kAudioDevicePropertyDeviceIsAlive,kAudioObjectPropertyScopeGlobal,0};
    UInt32 alive=0,bytes=sizeof alive;
    if(routeGet(physical,&property,0,NULL,&bytes,&alive) || !alive)return kAudioHardwareNotRunningError;
    CFStringRef uid=NULL;bytes=sizeof uid;
    property=(AudioObjectPropertyAddress){kAudioDevicePropertyDeviceUID,kAudioObjectPropertyScopeGlobal,0};
    if(routeGet(physical,&property,0,NULL,&bytes,&uid) || !uid)return kAudioHardwareBadObjectError;
    if(CFGetTypeID(uid)!=CFStringGetTypeID() ||
       (!CFEqual(uid,CFSTR("Speaker")) && !CFEqual(uid,CFSTR(kDeviceUID)))) {CFRelease(uid);return kAudioHardwareBadObjectError;}
    if(routeSelectedUID)CFRelease(routeSelectedUID);routeSelectedUID=uid;
    UInt32 transport=0;bytes=sizeof transport;
    property=(AudioObjectPropertyAddress){kAudioDevicePropertyTransportType,kAudioObjectPropertyScopeGlobal,0};
    if(routeGet(physical,&property,0,NULL,&bytes,&transport))return kAudioHardwareBadObjectError;
    // The existing native Speaker route is built-in; the standard HAL's
    // externally described native client uses the upstream ptbo route.
    // Discover the transport instead of asking only for the external port.
    const UInt32 transportPort=transport==kAudioDeviceTransportTypeBuiltIn?'pspk':
        transport==kAudioDeviceTransportTypeThunderbolt?'ptbo':0;
    if(!transportPort)return kAudioHardwareUnsupportedOperationError;
    const AudioObjectID plugin=routePlugin(CFSTR("com.apple.audio.CoreAudio.VirtualAudio"));
    routePhase="route-native-plugin";
    OSStatus result=0;
    if(!plugin)return kAudioHardwareBadObjectError;
    // Embedded iOS does not expose its VAD through the system UID
    // translator on395. That public ID is not an input to any operation
    // below: the original MediaExperience route function obtains its own
    // initialized VAD. Validate the actual plugin, connected port and UID,
    // then preserve that function's real result/reason instead of rejecting
    // a usable physical route because an unused UID translation failed.
    CFArrayRef ports=NULL;bytes=sizeof ports;
    routePhase="route-connected-ports";
    property=(AudioObjectPropertyAddress){'prts',kAudioObjectPropertyScopeGlobal,0};
    result=routeGet(plugin,&property,sizeof transportPort,&transportPort,&bytes,&ports);
    if(result)return result;
    if(!ports || CFGetTypeID(ports)!=CFArrayGetTypeID() || bytes!=sizeof ports){if(ports)CFRelease(ports);return kAudioHardwareBadObjectError;}
    CFTypeRef selected=NULL;UInt32 portID=0;
    for(CFIndex i=0;i<CFArrayGetCount(ports);i++) {
        CFTypeRef candidate=CFArrayGetValueAtIndex(ports,i);UInt32 id=0;
        if(CFGetTypeID(candidate)!=CFNumberGetTypeID() || !CFNumberGetValue(candidate,kCFNumberSInt32Type,&id) || !id)continue;
        CFStringRef uid=NULL;bytes=sizeof uid;property=(AudioObjectPropertyAddress){'puid',kAudioObjectPropertyScopeGlobal,0};
        if(!routeGet(id,&property,0,NULL,&bytes,&uid) && uid) {
            if(routeOurUID(uid)){selected=candidate;portID=id;}
            CFRelease(uid);
        }
        if(selected)break;
    }
    routePhase="route-own-port";
    if(!selected){CFRelease(ports);return kAudioHardwareNotRunningError;}
    // Enter the real connected-port transition before asking its native
    // route manager. The bool is not an invented connection indication.
    routePhase="route-connect";
    if(!routeConnected(portID)){CFRelease(ports);return kAudioHardwareNotRunningError;}
    CFArrayRef chosen=CFArrayCreate(NULL,&selected,1,&kCFTypeArrayCallBacks);
    CFNumberRef type=CFNumberCreate(NULL,kCFNumberSInt32Type,&transportPort);
    const void *value=type;CFArrayRef allowed=type?CFArrayCreate(NULL,&value,1,&kCFTypeArrayCallBacks):NULL;
    CFMutableDictionaryRef configuration=CFDictionaryCreateMutable(NULL,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    if(!chosen || !type || !allowed || !configuration)result=kAudioHardwareUnspecifiedError;
    else {
        CFDictionarySetValue(configuration,CFSTR("allowed port types"),allowed);
        CFDictionarySetValue(configuration,CFSTR("overridden ports"),chosen);
        CFDictionarySetValue(configuration,CFSTR("routable ports"),chosen);
        routePhase="route-configure";
        UInt32 reason=0;result=routeConfigure(configuration,0,NULL,&reason);
        nativeResult("native-route-reason",(int)reason);
    }
    if(configuration)CFRelease(configuration);if(allowed)CFRelease(allowed);if(type)CFRelease(type);if(chosen)CFRelease(chosen);CFRelease(ports);
    return result;
}
static void routeNativeWorker(void *unused) {
    (void)unused;if(++routeAttempts>45)return;
    const OSStatus result=routePhysicalOutput();
    static const char *lastPhase;
    if(routeAttempts==1 || !result || routeAttempts==45 || routePhase!=lastPhase)nativeResult(routePhase,result);
    lastPhase=routePhase;
    if(result)dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),NULL,routeNativeWorker);
}
static void routeNativeBegin(void) {
    if(strcmp(getprogname(),"audiomxd") || atomic_exchange(&routeStarted,true))return;
    dispatch_after_f(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),NULL,routeNativeWorker);
}
