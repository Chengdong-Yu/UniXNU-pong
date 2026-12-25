/* SPDX-License-Identifier: MIT */
/* Guest-specific stock Metal discovery over Pong's real IOAcceleratorES provider.
 * The OS loads this bundle and registers the returned native device.
 * No manual catalog mutation or iOS17 QuartzCore offsets.
 */
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <initializer_list>
#include <mach/mach.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include "PongMetalAbi.h"
#include "NativeBridgeMetalFrontend.h"
#include "NativeAdrenoABI.h"
#include "SharedShaderCache.h"

@interface _MTLDevice : NSObject
@end
@interface PongAdrenoMetalDevice : _MTLDevice
- (id)initWithAcceleratorPort:(unsigned)port;
@end

namespace {
using Open=kern_return_t(*)(unsigned,mach_port_t,unsigned,unsigned *);
using Close=kern_return_t(*)(unsigned);
using Call=kern_return_t(*)(unsigned,unsigned,const void *,size_t,void *,size_t *);
using Property=CFTypeRef(*)(unsigned,CFStringRef,CFAllocatorRef,unsigned);
using Registry=kern_return_t(*)(unsigned,uint64_t *);
static id device;
static void *iokit;
}
static void report(const char *phase,int status)
{
    char line[256];snprintf(line,sizeof(line),"Pong Metal: %s status=0x%x\n",phase,status);
    (void)write(2,line,strlen(line));
    size_t count=CTL_MAXNAME;int mib[CTL_MAXNAME];
    if(!sysctlnametomib("kern.pong_diagnostic",mib,&count))
        (void)sysctl(mib,(u_int)count,NULL,NULL,line,strlen(line));
}
#include "PongMetalScanout.h"
#include "PongQuartzCore18.h"
#include "PrimeShaders.h"
namespace {
static void missing(const char *type,const char *selector)
{
    static unsigned count;
    if(__atomic_fetch_add(&count,1,__ATOMIC_RELAXED)>=12)return;
    char text[192];snprintf(text,sizeof(text),"missing %.70s %.90s",type,selector);
    report(text,-1);
}
static bool propertyTrue(Property read,unsigned port,CFStringRef key)
{
    CFTypeRef value=read(port,key,kCFAllocatorDefault,0);
    bool yes=value && CFGetTypeID(value)==CFBooleanGetTypeID() && CFBooleanGetValue((CFBooleanRef)value);
    if(value)CFRelease(value);
    return yes;
}
static bool query(Call call,unsigned connection,unsigned selector,void *output,size_t bytes)
{
    size_t size=bytes;
    kern_return_t result=call(connection,selector,NULL,0,output,&size);
    if(result || size!=bytes){report("native ABI query refused",result?result:-1);return false;}
    return true;
}
static bool backend(unsigned port,uint64_t *registryID)
{
    char version[64]={};size_t length=sizeof(version);
    if(sysctlbyname("kern.osversion",version,&length,NULL,0) || strcmp(version,
#if PONG_GUEST_DARWIN24 || PONG_GUEST_22H374
#if PONG_GUEST_22G100
        "22G100"
#else
        "22H374"
#endif
#else
        "20G81"
#endif
        )) {
        report("guest build differs from compiled Metal ABI",-1);return false;
    }
    if(!PongMetalDeviceAbiAvailable(objc_getClass("_MTLDevice"))) {
        report("guest _MTLDevice ABI unavailable",-1);return false;
    }
    if(!iokit)iokit=dlopen("/System/Library/Frameworks/IOKit.framework/IOKit",RTLD_NOW|RTLD_LOCAL);
    if(!iokit)return false;
    auto open=(Open)dlsym(iokit,"IOServiceOpen");auto close=(Close)dlsym(iokit,"IOServiceClose");
    auto call=(Call)dlsym(iokit,"IOConnectCallStructMethod");
    auto read=(Property)dlsym(iokit,"IORegistryEntryCreateCFProperty");
    auto registry=(Registry)dlsym(iokit,"IORegistryEntryGetRegistryEntryID");
    if(!open || !close || !call || !read || !registry)return false;
    /* CPReady is published only after real completed init fences. Enabled
     * requests this entry; it does not claim runtime/renderer qualification.
     * Runtime ABI and the hardware below must independently agree.
     */
    if(!propertyTrue(read,port,CFSTR("PongAdrenoCPReady")) ||
       !propertyTrue(read,port,CFSTR(
#if PONG_GUEST_DARWIN24 || PONG_GUEST_22H374
#if PONG_GUEST_22G100
       "PongMetal22G100Enabled"
#else
       "PongMetal22H374Enabled"
#endif
#else
       "PongMetal20G81Enabled"
#endif
       ))) {
        report("CP unavailable or Metal disabled; CPU display remains available",-1);return false;
    }
    unsigned connection=0;kern_return_t result=open(port,mach_task_self(),0x4147,&connection);
    if(result){report("native connection refused",result);return false;}
    NativeAdrenoAbiParams params={};NativeAdrenoAbiDeviceInfo info={};
    NativeAdrenoAbiStatus status={};NativeAdrenoAbiTimestamp time={};
    bool ready=query(call,connection,NativeAdrenoMethodQuery,&params,sizeof(params)) &&
        query(call,connection,NativeAdrenoMethodGetDeviceInfo,&info,sizeof(info)) &&
        query(call,connection,NativeAdrenoMethodGetStatus,&status,sizeof(status)) &&
        query(call,connection,NativeAdrenoMethodGetTimestamp,&time,sizeof(time));
    result=close(connection);
    if(result){report("native connection close failed",result);return false;}
    if(!ready || params.abi_version!=NativeAdrenoAbiVersion || params.input_bits<31 ||
       params.input_bits>48 || params.output_bits<32 || params.output_bits>48 ||
       info.chip_id!=0x07030002 || info.gmem_bytes!=0x200000 ||
       !info.va_size || (info.va_start&4095) || (info.va_size&4095) ||
       info.va_start>UINT64_MAX-info.va_size || status.faults || !time.ticks) {
        report("Pong hardware/ABI prerequisites failed",-1);return false;
    }
    return registry(port,registryID)==KERN_SUCCESS && *registryID;
}
static id openDevice(unsigned port)
{
    uint64_t registryID=0;if(!backend(port,&registryID))return nil;
    // DYLD injection does not load the executable through NSBundle. Locate
    // its sibling with dladdr as upstream does, independent of bundle lookup.
    Dl_info location={};
    if(!dladdr((const void *)&openDevice,&location) || !location.dli_fname)return nil;
    NSString *loader=[[@(location.dli_fname) stringByDeletingLastPathComponent]
        stringByAppendingPathComponent:@"libvulkan_freedreno.dylib"];
    if(access(loader.fileSystemRepresentation,R_OK)){report("Turnip library absent",-1);return nil;}
    NSString *process=[NSProcessInfo processInfo].processName;
    NSMutableArray<NSString *> *candidates=[NSMutableArray new];
    // Share immutable versioned entries for the same Unix user; container
    // caches remain available when the native sandbox denies the shared path.
    const std::string shared=sharedShaderCacheDirectory();
    if(!shared.empty())[candidates addObject:@(shared.c_str())];
    if(const struct passwd *user=getpwuid(getuid());user && user->pw_dir && user->pw_dir[0])
        [candidates addObject:[@(user->pw_dir) stringByAppendingPathComponent:
            [NSString stringWithFormat:@"Library/Caches/com.apple.%@/PongMetal",process]]];
    for(int key:{_CS_DARWIN_USER_CACHE_DIR,_CS_DARWIN_USER_TEMP_DIR}) {
        char path[1024]={};
        if(confstr(key,path,sizeof(path)) && path[0]) {
            NSString *parent=@(path);
            if(key==_CS_DARWIN_USER_CACHE_DIR)parent=[parent stringByAppendingPathComponent:@"com.apple.metal"];
            [candidates addObject:[parent stringByAppendingPathComponent:@"m2v"]];
        }
    }
    NSString *base=[NSSearchPathForDirectoriesInDomains(NSCachesDirectory,NSUserDomainMask,YES) firstObject];
    if(base)[candidates addObject:[[base stringByAppendingPathComponent:@"PongMetal"] stringByAppendingPathComponent:process]];
    // Role accounts such as _iconservices may have neither a writable home
    // nor a directory-helper cache after a clean Data installation. A disk
    // cache is optional state, not a prerequisite for publishing real Metal.
    // Use a private native cache under the temporary root only when every usual cache
    // parent is unavailable; never use another account's shader entries.
    bool writableCache=false;
    for(NSString *cache in candidates) {
        NSError *error=nil;
        if([[NSFileManager defaultManager] createDirectoryAtPath:cache withIntermediateDirectories:YES attributes:nil error:&error] &&
           !access(cache.fileSystemRepresentation,W_OK)){writableCache=true;break;}
    }
    if(!writableCache) {
        char temporary[128];snprintf(temporary,sizeof temporary,"/private/var/tmp/PongMetal-cache-%u",(unsigned)getuid());
        if(!mkdir(temporary,0700) || errno==EEXIST) {
            struct stat metadata{};
            if(!lstat(temporary,&metadata) && S_ISDIR(metadata.st_mode) && metadata.st_uid==getuid() && !(metadata.st_mode&0077)) {
                [candidates addObject:@(temporary)];
                writableCache=true;
                report("private account shader cache selected; native home cache absent",0);
            }
        }
    }
    // main 461a842: let Turnip choose GMEM/sysmem for each attachment/pass.
    // Pong's BR/BV scheduling still requires concurrent binning disabled.
    // Use real A730 tile memory where Turnip's attachment/geometry rules
    // permit it. The matching memory-side swap and bounded tile stores are
    // required for imported BGRA surfaces. Keep BV/BR concurrent binning off.
    // WebKit composites imported/padded tiles and resolves. Use the official
    // SYSMEM baseline there; the matching Turnip transient-attachment rule
    // still chooses real GMEM where a lazy attachment fits. This changes
    // GPU render mode, not Metal discovery or CPU rendering fallback.
    const char *name=getprogname();
    const bool browser=name&&(!strcmp(name,"MobileSafari")||!strncmp(name,"com.apple.WebKit.",17));
    // Match Sheng's pass autotuner instead of forcing every small UI pass
    // through GMEM load/store. A730 keeps sequential BR/BV scheduling.
    const char *renderFlags=browser?"sysmem,nocb":"nocb";
    if(browser) {
      // Restore the browser's qualified immediate encoding path. Preserve
      // requested sample counts and native resolve instead of rewriting
      // WebKit's multisample tile textures as ordinary single-sample images.
      // Other UI clients retain reusable asynchronous encoding/GMEM policy.
      setenv("PONG_METAL_ENCODE_SYNC","1",1);
      setenv("NATIVE_METAL_SINGLE_SAMPLE","0",1);
    }
    {char args[1024]={};size_t size=sizeof args;
     if(!sysctlbyname("kern.bootargs",args,&size,nullptr,0)) {
      if(strstr(args,"pong_gpu_trace=1")){setenv("SHENG_GPU_TRACE","1",1);setenv("SHENG_DIAG","1",1);}
      if(strstr(args,"pong_gpu_pixels=1"))setenv("SHENG_GPU_PIXELS","1",1);
      if(strstr(args,"pong_gpu_gmem=0"))renderFlags="sysmem,nocb";
      if(strstr(args,"pong_gpu_gmem=1"))renderFlags="gmem,nocb";
     }}
    setenv("TU_DEBUG",renderFlags,1);
    // Turnip's compiler executes inside the caller. Follow current upstream
    // without spawning a lower-class compiler relay on adequately sized
    // native threads; the runtime retains its small-stack fallback.
    setenv("METAL2VULKAN_COMPILE_ON_ASKING_THREAD","1",1);
    // Current upstream's owned render-lowering worker, submit and persistent
    // pipeline-record paths. Explicit process overrides remain possible.
    setenv("NATIVE_METAL_FLOW","7",0);
    setenv("MESA_LOG","file,syslog",0);
    char driverLog[160]={};mkdir("/private/var/tmp/PongMetal",0755);
    snprintf(driverLog,sizeof driverLog,"/private/var/tmp/PongMetal/mesa-%s-%d.log",getprogname(),getpid());
    setenv("MESA_LOG_FILE",driverLog,0);
    // Pong implements NativeAdreno directly, not Sheng's AGX selector tunnel.
    setenv("TU_DARWIN_SERVICE","NativeAdrenoGpuPublished",1);
    setenv("TU_DARWIN_OPEN_TYPE","0x4147",1);
    // Independent process VMs no longer share small fixed VA leases. Follow
    // upstream's age/pressure-driven spare image reuse; live DMA ownership
    // is unchanged and allocation failures reclaim genuinely idle backing.
    // Follow upstream's reuse age, pressure notification and allocation-fail
    // reclaim. Former8/64/96MiB name quotas forced large retired BOs to be
    // unwired and prepared again despite each client now owning its VM.
    // Live Metal queues publish their current aggregate priority. Keep an
    // explicit user override, but never force a process-wide permanent boost.
    setenv("CA_DISABLE_FRAMEBUFFER_COMPRESSION","1",1);
    pongQuartzCore18DisplayPolicy();
    CFPreferencesSetAppValue(CFSTR("CAEnableDeepFramebuffer"),kCFBooleanFalse,kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("CAEnableFramebufferCompression"),kCFBooleanFalse,kCFPreferencesCurrentApplication);
    CFPreferencesSetAppValue(CFSTR("CAEnableIOSurfaceCompression"),kCFBooleanFalse,kCFPreferencesCurrentApplication);
    id result=nil;
    for(NSString *cache in candidates) {
        NSError *error=nil;
        if(![[NSFileManager defaultManager] createDirectoryAtPath:cache withIntermediateDirectories:YES attributes:nil error:&error] ||
           access(cache.fileSystemRepresentation,W_OK))continue;
        @try {
            result=native_bridge_metal_open(loader.fileSystemRepresentation,cache.fileSystemRepresentation,registryID,missing);
        } @catch(NSException *exception) {
            NSLog(@"Pong Metal: device initialization failed: %@",exception);return nil;
        }
        if(result) {
            if(!strcmp(getprogname(),"backboardd")) {
                // Only a published native device, on a detached background
                // thread after UI startup; defer while real rendering is active.
                struct PrimeContext {id<MTLDevice> device;std::string cache;};
                auto *context=new PrimeContext{(id<MTLDevice>)result,cache.fileSystemRepresentation};
                pthread_attr_t attr;pthread_attr_init(&attr);
                pthread_attr_setdetachstate(&attr,PTHREAD_CREATE_DETACHED);
                pthread_attr_setstacksize(&attr,8u<<20);pthread_t thread;
                int started=pthread_create(&thread,&attr,[](void *arg)->void * {
                    auto *context=static_cast<PrimeContext *>(arg);
                    prime::run(context->device,context->cache,90,std::string());
                    delete context;return nullptr;
                },context);
                pthread_attr_destroy(&attr);if(started)delete context;
            }
            break;
        }
    }
    if(!result && !writableCache) {
        // The upstream runtime supports a disk-cache failure as an optional
        // cache miss. Actual Vulkan creation and rendering still must work.
        setenv("METAL2VULKAN_SHADER_CACHE_OPTIONAL","1",1);
        const char *fallback=candidates.count?[candidates[0] fileSystemRepresentation]:"/private/var/tmp/PongMetal-unavailable";
        @try {result=native_bridge_metal_open(loader.fileSystemRepresentation,fallback,registryID,missing);}
        @catch(NSException *exception) {NSLog(@"Pong Metal: optional cache device initialization failed: %@",exception);}
    }
    report(result?"real Vulkan-backed device created":"runtime refused device",result?0:-1);
    return result;
}

static bool selectedClient()
{
    const char *process=getprogname();
    if(!process || !*process)return false;
    // Sheng uses publish/clients seed files to enable real device discovery.
    // The root-owned client seed is the single publication policy. A second
    // compiled list used to silently reject the wallpaper processes.
    // The extension view is the same root-owned seed under a system-readable
    // path. Sandboxed poster/widget clients cannot necessarily read /var/pong.
    for(const char *directory:{"/System/Library/Extensions","/private/var/pong"}) {
        char marker[256],clients[256];
        snprintf(marker,sizeof(marker),"%s/PongAdrenoMetal.publish",directory);
        snprintf(clients,sizeof(clients),"%s/PongAdrenoMetal.clients",directory);
        struct stat st={};
        if(lstat(marker,&st) || !S_ISREG(st.st_mode) || st.st_uid || (st.st_mode&022))continue;
        FILE *file=fopen(marker,"r");if(!file)continue;
        const bool publish=fgetc(file)=='1';fclose(file);if(!publish)return false;
        if(lstat(clients,&st) || !S_ISREG(st.st_mode) || st.st_uid || (st.st_mode&022))continue;
        file=fopen(clients,"r");if(!file)continue;
        char line[80];bool selected=false;
        while(fgets(line,sizeof(line),file)) {
            line[strcspn(line,"\r\n")]=0;
            if(!strcmp(line,process)
#if PONG_GUEST_DARWIN24 || PONG_GUEST_22H374
                || !strcmp(line,"*")
#endif
            ){selected=true;break;}
        }
        fclose(file);return selected;
    }
    return false;
}
static void startPresentation(id candidate,unsigned port)
{
    if(strcmp(getprogname(),"backboardd"))return;
    using Ref=kern_return_t(*)(unsigned);
    auto retain=(Ref)dlsym(iokit,"IOObjectRetain"),release=(Ref)dlsym(iokit,"IOObjectRelease");
    if(!retain || !release || retain(port))return;
    // Leave the stock catalog's construction lock before creating the
    // presenter. Its actual client retains the device and scanout backing.
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{
        pongscanout::start(iokit,port,(id<MTLDevice>)candidate);release(port);
    });
    // Completion and timing evidence now lives in the bounded frame file.
    // Do not emit repeated whole telemetry tables into the boot console.
}
}
@implementation PongAdrenoMetalDevice
- (id)initWithAcceleratorPort:(unsigned)port
{
    self=[super init];if(!self || !port || !selectedClient())return nil;
    @synchronized([PongAdrenoMetalDevice class]) {
        if(!device) {
            device=openDevice(port);
            if(device){report("real device returned to matching stock discovery",0);startPresentation(device,port);}
        }
        return device;
    }
}
@end

