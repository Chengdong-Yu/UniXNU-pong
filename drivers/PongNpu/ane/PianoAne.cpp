// SPDX-License-Identifier: BSD-2-Clause-Patent
//
// PianoAne: the neural-engine IOKit interface (ANEDriver, H11ANEIn and their user clients) and the bounded transport to
// ONE root helper (PianoAneControl / PianoAneControlUserClient). docs/drivers/ane.md.
//
// Without a ready helper every call keeps the proof kext's reply (PianoAneAbi.h recordAndReply) and nothing is published
// in the device tree, so MobileGestalt answers "no neural engine". While a helper is ready every call that matches a
// method row is forwarded to it; the helper's access to a caller is bounded by PianoAneTransport.h (the kext's own
// snapshots decide what a caller named). The shared-event list in ProgramSendRequest is served in the caller's task.
#include <IOKit/IOBSD.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOMultiMemoryDescriptor.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <kern/clock.h>
#include <kern/task.h>
#include <kern/thread_call.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <mach/kmod.h>
#include <sys/errno.h>
#include <sys/kauth.h>
#include <sys/proc.h>
#include <sys/sysctl.h>

#include "PianoAneProperties.h"
#include "PianoAneTrace.h"
#include "PianoAneTransport.h"

SYSCTL_DECL(_machdep);

namespace pianoane {
extern TraceRing *traceRing;
int readTraceSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *);
} // namespace pianoane

using namespace pianoane;
using namespace pianoane::transport;

static_assert(static_cast<IOReturn>(kUnsupported) == kIOReturnUnsupported);
static_assert(static_cast<IOReturn>(kInternalError) == kIOReturnInternalError);
static_assert(kReturnNoMemory == static_cast<uint32_t>(kIOReturnNoMemory));
static_assert(kReturnBadArgument == static_cast<uint32_t>(kIOReturnBadArgument));
static_assert(kReturnExclusiveAccess == static_cast<uint32_t>(kIOReturnExclusiveAccess));
static_assert(kReturnUnsupported == static_cast<uint32_t>(kIOReturnUnsupported));
static_assert(kReturnTimeout == static_cast<uint32_t>(kIOReturnTimeout));
static_assert(kReturnNotAttached == static_cast<uint32_t>(kIOReturnNotAttached));
static_assert(kReturnNoSpace == static_cast<uint32_t>(kIOReturnNoSpace));
static_assert(kReturnNotPermitted == static_cast<uint32_t>(kIOReturnNotPermitted));
static_assert(kReturnAborted == static_cast<uint32_t>(kIOReturnAborted));
static_assert(kReturnNotFound == static_cast<uint32_t>(kIOReturnNotFound));
static_assert(kAsyncRefWords == kOSAsyncRef64Count);

// ---- IOSurface (com.apple.iokit.IOSurface). The reference kext calls lookupSurface as a member of the IOSurfaceRoot
// service instance with the caller's task and receives a retained surface (27.3 collection, report section 3). ----
class IOSurface;
class IOSurfaceRoot;
IOSurface *ioSurfaceLookup(IOSurfaceRoot *, uint32_t, task_t) __asm("__ZN13IOSurfaceRoot13lookupSurfaceEjP4task");
IOReturn ioSurfaceLock(IOSurface *, uint32_t, uint32_t *) __asm("__ZN9IOSurface11lockSurfaceEjPj");
IOReturn ioSurfaceUnlock(IOSurface *, uint32_t, uint32_t *) __asm("__ZN9IOSurface13unlockSurfaceEjPj");
IOReturn ioSurfaceDeviceLock(IOSurface *, uint32_t) __asm("__ZN9IOSurface17deviceLockSurfaceEj");
IOReturn ioSurfaceDeviceUnlock(IOSurface *, uint32_t) __asm("__ZN9IOSurface19deviceUnlockSurfaceEj");
IOMemoryDescriptor *ioSurfaceMemory(const IOSurface *) __asm("__ZNK9IOSurface19getMemoryDescriptorEv");
uint64_t ioSurfaceAllocSize(const IOSurface *) __asm("__ZNK9IOSurface12getAllocSizeEv");
uint64_t ioSurfaceWidth(const IOSurface *) __asm("__ZNK9IOSurface8getWidthEv");
uint64_t ioSurfaceHeight(const IOSurface *) __asm("__ZNK9IOSurface9getHeightEv");
uint64_t ioSurfaceBytesPerRow(const IOSurface *) __asm("__ZNK9IOSurface14getBytesPerRowEv");
uint64_t ioSurfaceBytesPerElement(const IOSurface *) __asm("__ZNK9IOSurface18getBytesPerElementEv");
uint64_t ioSurfaceBaseOffset(const IOSurface *) __asm("__ZNK9IOSurface13getBaseOffsetEv");
uint32_t ioSurfacePixelFormat(const IOSurface *) __asm("__ZNK9IOSurface14getPixelFormatEv");
uint32_t ioSurfacePlaneCount(const IOSurface *) __asm("__ZNK9IOSurface13getPlaneCountEv");

// The clients' shared events (docs/drivers/ane.md, shared events). retainFromTask resolves a port name in a task to a
// retained event (copyObjectForPortNameInTask, an IOSurfaceSharedEventReference, its event), or null. notifyListener
// adds a notification that retains the event, the listener and the target and calls back once, on IOSurface's event
// work loop and never in the registering thread, when the value is reached (there is no cancel); it returns
// kIOReturnNoMemory when it cannot. listener() makes an asynchronous listener (it waits for IOSurfaceRoot).
class IOSurfaceSharedEvent;
class IOSurfaceSharedEventListener;
using SharedEventCallback = void (*)(OSObject *, IOSurfaceSharedEvent *, uint64_t, uint64_t);
IOSurfaceSharedEvent *ioSharedEventRetainFromTask(task_t, uint32_t)
    __asm("__ZN20IOSurfaceSharedEvent14retainFromTaskEP4taskj");
IOReturn ioSharedEventNotify(IOSurfaceSharedEvent *, IOSurfaceSharedEventListener *, uint64_t, uint64_t, OSObject *,
                             SharedEventCallback)
    __asm("__ZN20IOSurfaceSharedEvent14notifyListenerEP28IOSurfaceSharedEventListeneryyP8OSObjectPFvS3_PS_yyE");
void ioSharedEventSignal(IOSurfaceSharedEvent *, uint64_t) __asm("__ZN20IOSurfaceSharedEvent15signalCompletedEy");
uint64_t ioSharedEventValue(const IOSurfaceSharedEvent *) __asm("__ZNK20IOSurfaceSharedEvent17getCompletedValueEv");
IOSurfaceSharedEventListener *ioSharedEventListener(thread_call_priority_t)
    __asm("__ZN28IOSurfaceSharedEventListener8listenerE22thread_call_priority_t");

namespace {

constexpr char kAccessEntitlement[] = "com.apple.ane.iokit-user-access";
constexpr uint32_t kHelperVersion = kPianoAneControlVersion;

// A caller-range mapping (MapCallerRange) and a surface mapping (MapSurface): what the core's handles point at.
struct CallerMapping {
    IOMemoryDescriptor *memory;   // prepared: the caller's pages stay wired while mapped
    IOMemoryMap *map;             // in the helper
};

struct SurfaceMapping {
    IOSurface *surface;           // retained by lookupSurface
    IOMemoryMap *map;             // in the helper
};

struct KextEnv {
    static void *alloc(size_t size) { return IOMallocZero(size); }
    static void release(void *pointer, size_t size) { IOFree(pointer, size); }
    static void sendAsync(const uint64_t *ref, uint64_t wakePort, uint64_t callback, uint64_t refcon, uint32_t result,
                          const uint64_t *args, uint32_t count);
    static void releaseAsync(const uint64_t *ref);
    static void armTimer(uint64_t deadlineUs);
    static void releaseClient(void *client) { static_cast<OSObject *>(client)->release(); }
    static void releaseCallerMap(void *handle)
    {
        auto *m = static_cast<CallerMapping *>(handle);
        if (m->map) m->map->release();
        if (m->memory) {
            m->memory->complete();
            m->memory->release();
        }
        IOFree(m, sizeof(*m));
    }
    static void undoSurfaceLock(void *handle, uint32_t kind, uint32_t options)
    {
        auto *m = static_cast<SurfaceMapping *>(handle);
        uint32_t seed = 0;
        if (kind == kPianoAneLockSurface) ioSurfaceUnlock(m->surface, options, &seed);
        else ioSurfaceDeviceUnlock(m->surface, options);
    }
    static void releaseSurfaceMap(void *handle)
    {
        auto *m = static_cast<SurfaceMapping *>(handle);
        if (m->map) m->map->release();
        if (m->surface) reinterpret_cast<OSObject *>(m->surface)->release();
        IOFree(m, sizeof(*m));
    }
    // The shared events, outside the lock: resolved in the user client's own task (the reference driver's task too).
    static uint32_t readEventList(void *client, uint64_t address, uint64_t length, uint8_t *block);
    static void *resolveEvent(void *client, uint32_t port);
    static uint64_t eventValue(void *event) { return ioSharedEventValue(static_cast<IOSurfaceSharedEvent *>(event)); }
    static void signalEvent(void *event, uint64_t value) { ioSharedEventSignal(static_cast<IOSurfaceSharedEvent *>(event), value); }
    static void releaseEvent(void *event) { reinterpret_cast<OSObject *>(event)->release(); }
};

using KextCore = Core<KextEnv>;
static_assert(__is_trivially_constructible(KextCore), "the core starts as zeroed memory");

struct Globals {
    IOLock *lock;                 // the core's lock: every KextCore method but the allocators and drain()
    IOLock *publishLock;          // serialises the registry rows and DeviceProperties (sleeps, allocates)
    KextCore *core;
    thread_call_t timer;          // async pending deadlines
    IOService *services[2];       // ANEDriver, H11ANEIn (DeviceProperties)
    IORegistryEntry *entry;       // /arm-io/ane0 when the kext created it
    IORegistryEntry *entryParent;
    IORegistryEntry *surfaceRoot; // IOSurfaceRoot, found once
    IOSurfaceSharedEventListener *listener;   // the wait notifications' listener: made on first use, released at stop
    PublishState publish;
    uint32_t publishedType;
    uint32_t forwardingHint;      // core->forwarding(), read without the lock to skip a pointless allocation
    char arch[kPianoAneArchBytes];
    char publishedArch[kPianoAneArchBytes];
    int callerEvent;              // the callers' wait event (wake all)
    int helperEvent;              // WaitRequest's wait event (wake all)
    int opsEvent;                 // a detaching helper's last operation ended (helperExit waits for it)
    struct sysctl_oid traceOid;
    struct sysctl_oid stateOid;
};
Globals gAne;

uint64_t nowUs()
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000;
}

uint64_t absoluteAtUs(uint64_t us)
{
    uint64_t abs = 0;
    nanoseconds_to_absolutetime(us > UINT64_MAX / 1000 ? UINT64_MAX : us * 1000, &abs);
    return abs;
}

void wake(Garbage &g)
{
    if (g.wakeCallers) IOLockWakeup(gAne.lock, &gAne.callerEvent, false);
    if (g.wakeHelper) IOLockWakeup(gAne.lock, &gAne.helperEvent, false);
    g.wakeCallers = g.wakeHelper = false;
}

// After a locked section: the timer for async deadlines, then the IOKit side of whatever left the tables. The timer is
// armed inside the locked step that computed its deadline (KextEnv::armTimer), so a pass that was preempted cannot
// replace an earlier deadline with the later one it computed before.
void settle(Garbage &g)
{
    if (g.rearmTimer) {
        g.rearmTimer = false;
        IOLockLock(gAne.lock);
        gAne.core->armDeadlines(nowUs(), g);
        wake(g);
        IOLockUnlock(gAne.lock);
    }
    KextCore::drain(g);
}

void asyncTimer(thread_call_param_t, thread_call_param_t)
{
    Garbage g;
    g.rearmTimer = true;
    settle(g);
}

void noteForwarding()
{
    __atomic_store_n(&gAne.forwardingHint, gAne.core->forwarding() ? 1u : 0u, __ATOMIC_RELAXED);
}

// ---- DeviceProperties (both services) and the registry rows (2.4) ----

OSDictionary *deviceProperties(bool ready, uint32_t type, const char *arch)
{
    auto *properties = OSDictionary::withCapacity(kPropertyCount);
    if (!properties) return nullptr;
    const auto put = [properties](PropertyKeys keys, const OSObject *value) {
        return value && properties->setObject(keys.full, value) && properties->setObject(keys.alias, value);
    };
    const bool ok = populateDeviceProperties(
        [&put](PropertyKeys keys, uint64_t number) {
            auto *value = OSNumber::withNumber(number, 64);
            const bool done = put(keys, value);
            if (value) value->release();
            return done;
        },
        [&put](PropertyKeys keys, const char *string) {
            auto *value = OSString::withCString(string);
            const bool done = put(keys, value);
            if (value) value->release();
            return done;
        },
        [&put](PropertyKeys keys, bool value) { return put(keys, value ? kOSBooleanTrue : kOSBooleanFalse); }, ready,
        type, arch);
    if (ok) return properties;
    properties->release();
    return nullptr;
}

bool setDeviceProperties(IOService *service, bool ready, uint32_t type, const char *arch)
{
    OSDictionary *properties = deviceProperties(ready, type, arch);
    const bool ok = properties && service->setProperty("DeviceProperties", properties);
    if (properties) properties->release();
    return ok;
}

// The device tree side of applyPublish (PianoAneProperties.h).
struct KextRegistry {
    IORegistryEntry *root;        // retained for this pass
    IORegistryEntry *treeEntry;   // /arm-io/ane0 from the device tree, retained, or null
    uint32_t type;
    const char *arch;
    const char *reason;

    IORegistryEntry *node(Node n) const { return n == Node::Root ? root : gAne.entry ? gAne.entry : treeEntry; }
    bool present(Node n, const char *key) const
    {
        IORegistryEntry *e = node(n);
        return e && e->getProperty(key);
    }
    bool hasEntry() const { return treeEntry; }
    bool createEntry()
    {
        IORegistryEntry *e = OSTypeAlloc(IORegistryEntry);
        if (!e) return false;
        if (!e->init()) {
            e->release();
            return false;
        }
        e->setName("ane0");
        gAne.entry = e;
        return true;
    }
    bool attachEntry()
    {
        IORegistryEntry *parent = IORegistryEntry::fromPath("/arm-io", gIODTPlane);
        if (!parent) return false;
        if (!gAne.entry->attachToParent(parent, gIODTPlane)) {
            parent->release();
            return false;
        }
        gAne.entryParent = parent;
        return true;
    }
    void detachEntry()
    {
        if (gAne.entryParent) {
            gAne.entry->detachFromParent(gAne.entryParent, gIODTPlane);
            gAne.entryParent->release();
            gAne.entryParent = nullptr;
        }
        gAne.entry->release();
        gAne.entry = nullptr;
    }
    bool set(Node n, const char *key, const uint8_t *bytes, uint32_t size)
    {
        IORegistryEntry *e = node(n);
        return e && e->setProperty(key, const_cast<uint8_t *>(bytes), size);
    }
    void remove(Node n, const char *key)
    {
        if (IORegistryEntry *e = node(n)) e->removeProperty(key);
    }
    void event(unsigned row, RowEvent e) const
    {
        const char *key = kPublishRows[row].key;
        const bool aneType = kPublishRows[row].value == Value::AneType;
        switch (e) {
            case RowEvent::Published:
                if (aneType) printf("PianoAne: %s published type=0x%x arch=%s\n", key, type, arch);
                else if (row == 0 || kPublishRows[row].node == Node::Root) printf("PianoAne: %s published\n", key);
                break;
            case RowEvent::Kept: printf("PianoAne: %s kept (already present)\n", key); break;
            case RowEvent::Removed:
                if (aneType) printf("PianoAne: %s removed (%s)\n", key, reason);
                else if (kPublishRows[row].node == Node::Root) printf("PianoAne: %s removed\n", key);
                break;
            case RowEvent::Failed: printf("PianoAne: %s FAILED to publish (%s)\n", key, nodeName(kPublishRows[row].node)); break;
        }
    }
};

// Brings the device tree rows and DeviceProperties to the core's current ready state. Serialised; the state is read
// inside, so the last caller publishes what is current (a SetReady racing the helper's exit cannot leave rows behind).
void syncPublish(const char *reason)
{
    IOLockLock(gAne.publishLock);
    IOLockLock(gAne.lock);
    const bool ready = gAne.core->ready() && gAne.core->forwarding();
    const uint32_t type = gAne.core->aneType();
    char arch[kPianoAneArchBytes];
    memcpy(arch, gAne.arch, sizeof arch);
    IOLockUnlock(gAne.lock);
    arch[sizeof arch - 1] = 0;

    KextRegistry reg{IORegistryEntry::fromPath("/", gIODTPlane), nullptr, type, arch, reason};
    if (!gAne.entry) reg.treeEntry = IORegistryEntry::fromPath("/arm-io/ane0", gIODTPlane);
    // Removal leaves DeviceProperties first; publishing sets them after the rows.
    if (!ready) {
        for (IOService *service : gAne.services) {
            if (service) setDeviceProperties(service, false, kBoardType, kArchitecture);
        }
    }
    if (reg.root) {
        // A second SetReady(1) with another engine class: the rows go and come back in order with the new value.
        if (ready && gAne.publish.published && type != gAne.publishedType) {
            reg.reason = "engine class changed";
            applyPublish(gAne.publish, false, 0, reg);
            if (!gAne.entry && !reg.treeEntry) reg.treeEntry = IORegistryEntry::fromPath("/arm-io/ane0", gIODTPlane);
        }
        applyPublish(gAne.publish, ready, type, reg);
    } else {
        printf("PianoAne: no device-tree root; rows not published\n");
    }
    if (ready) {
        for (IOService *service : gAne.services) {
            if (service) setDeviceProperties(service, true, type, arch);
        }
    }
    gAne.publishedType = ready ? type : 0;
    memcpy(gAne.publishedArch, ready ? arch : "", ready ? sizeof arch : 1);
    if (reg.treeEntry) reg.treeEntry->release();
    if (reg.root) reg.root->release();
    IOLockUnlock(gAne.publishLock);
}

IORegistryEntry *surfaceRoot()
{
    IORegistryEntry *root = __atomic_load_n(&gAne.surfaceRoot, __ATOMIC_ACQUIRE);
    if (root) return root;
    OSDictionary *matching = IOService::nameMatching("IOSurfaceRoot");
    IOService *service = matching ? IOService::copyMatchingService(matching) : nullptr;
    if (matching) matching->release();
    if (service && !service->metaCast("IOSurfaceRoot")) {
        service->release();
        service = nullptr;
    }
    if (!service) return nullptr;
    IORegistryEntry *expected = nullptr;
    if (!__atomic_compare_exchange_n(&gAne.surfaceRoot, &expected, service, false, __ATOMIC_ACQ_REL,
                                     __ATOMIC_ACQUIRE)) {
        service->release();
        return expected;
    }
    return service;
}

} // namespace

// ---- the services ----

class PianoAneService : public IOService {
    OSDeclareAbstractStructors(PianoAneService);
public:
    bool start(IOService *provider) override;
    IOReturn newUserClient(task_t task, void *security, UInt32 type, OSDictionary *properties,
                           IOUserClient **client) override;
protected:
    Service fKind;
};

class ANEDriver : public PianoAneService {
    OSDeclareDefaultStructors(ANEDriver);
};

class H11ANEIn : public PianoAneService {
    OSDeclareDefaultStructors(H11ANEIn);
};

// The regular path's user client (sandbox profiles aned.sb / aneuserd.sb allow this class name).
class H11ANEInUserClient : public IOUserClient {
    OSDeclareDefaultStructors(H11ANEInUserClient);
public:
    bool initWithTask(task_t task, void *security, UInt32 type, OSDictionary *properties) override;
    void free() override;
    IOService *getService() override { return getProvider(); }
    IOReturn clientClose() override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args, IOExternalMethodDispatch *, OSObject *,
                            void *) override;
    task_t task() const { return fTask; }
private:
    bool forward(uint32_t selector, IOExternalMethodArguments *args, Path path, TraceRecord *trace, IOReturn *status);
    task_t fTask;
    uint64_t fClientId;
    ClientEvidence *fEvidence;
    uint32_t fUsage;
    bool fClosed;
};

// The direct path (open types 1 and 4) under the class names the app sandbox allows (appsandbox-common.sb ane-client):
// H11ANEInDirectPathClient from H11ANEIn, H1xANELoadBalancerDirectPathClient from ANEDriver. Same behaviour.
class H11ANEInDirectPathClient : public H11ANEInUserClient {
    OSDeclareDefaultStructors(H11ANEInDirectPathClient);
};

class H1xANELoadBalancerDirectPathClient : public H11ANEInDirectPathClient {
    OSDeclareDefaultStructors(H1xANELoadBalancerDirectPathClient);
};

class PianoAneControl : public IOService {
    OSDeclareDefaultStructors(PianoAneControl);
public:
    bool start(IOService *provider) override;
    IOReturn newUserClient(task_t task, void *security, UInt32 type, OSDictionary *properties,
                           IOUserClient **client) override;
};

class PianoAneControlUserClient : public IOUserClient {
    OSDeclareDefaultStructors(PianoAneControlUserClient);
public:
    bool initWithTask(task_t task, void *security, UInt32 type, OSDictionary *properties) override;
    void free() override;
    IOReturn clientClose() override;
    IOReturn clientDied() override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args, IOExternalMethodDispatch *, OSObject *,
                            void *) override;
    // IOUserClient's protected statics, for KextEnv.
    static void sendTarget(const uint64_t *ref, uint64_t wakePort, uint64_t callback, uint64_t refcon, uint32_t result,
                           const uint64_t *args, uint32_t count)
    {
        OSAsyncReference64 reference;
        memcpy(reference, ref, sizeof reference);
        setAsyncReference64(reference, reinterpret_cast<mach_port_t>(static_cast<uintptr_t>(wakePort)), callback, refcon);
        io_user_reference_t values[transport::kMaxAsyncArgs];
        for (uint32_t i = 0; i < count; ++i) values[i] = args[i];
        sendAsyncResult64(reference, static_cast<IOReturn>(result), values, count);
    }
    void setGeneration(uint64_t generation, int32_t pid)
    {
        fGeneration = generation;
        fPid = pid;
    }
    void helperExit(const char *reason);
private:
    IOReturn hello(IOExternalMethodArguments *args);
    IOReturn setReady(IOExternalMethodArguments *args);
    IOReturn waitRequest(IOExternalMethodArguments *args);
    IOReturn complete(IOExternalMethodArguments *args);
    IOReturn setAbortCompletion(IOExternalMethodArguments *args);
    IOReturn asyncNotify(IOExternalMethodArguments *args);
    IOReturn extendDeadline(IOExternalMethodArguments *args);
    IOReturn copyIn(IOExternalMethodArguments *args);
    IOReturn copyOut(IOExternalMethodArguments *args);
    IOReturn mapCallerRange(IOExternalMethodArguments *args);
    IOReturn mapSurface(IOExternalMethodArguments *args);
    IOReturn unmap(IOExternalMethodArguments *args);
    IOReturn surfaceLock(IOExternalMethodArguments *args);
    IOReturn getStats(IOExternalMethodArguments *args);
    task_t fTask;
    uint64_t fGeneration;
    int32_t fPid;
    bool fExited;
    bool fRefused;                // Hello named another ABI version: every other selector refuses the connection
};

OSDefineMetaClassAndAbstractStructors(PianoAneService, IOService)
OSDefineMetaClassAndStructors(ANEDriver, PianoAneService)
OSDefineMetaClassAndStructors(H11ANEIn, PianoAneService)
OSDefineMetaClassAndStructors(H11ANEInUserClient, IOUserClient)
OSDefineMetaClassAndStructors(H11ANEInDirectPathClient, H11ANEInUserClient)
OSDefineMetaClassAndStructors(H1xANELoadBalancerDirectPathClient, H11ANEInDirectPathClient)
OSDefineMetaClassAndStructors(PianoAneControl, IOService)
OSDefineMetaClassAndStructors(PianoAneControlUserClient, IOUserClient)

void KextEnv::sendAsync(const uint64_t *ref, uint64_t wakePort, uint64_t callback, uint64_t refcon, uint32_t result,
                        const uint64_t *args, uint32_t count)
{
    PianoAneControlUserClient::sendTarget(ref, wakePort, callback, refcon, result, args, count);
}

// Under the core's lock (Core::armDeadlines): thread_call_enter_delayed takes only the thread-call group's spin lock and
// never blocks, and the timer callback takes the core's lock without holding any thread-call lock.
void KextEnv::armTimer(uint64_t deadlineUs)
{
    if (gAne.timer) thread_call_enter_delayed(gAne.timer, absoluteAtUs(deadlineUs));
}

void KextEnv::releaseAsync(const uint64_t *ref)
{
    OSAsyncReference64 reference;
    memcpy(reference, ref, sizeof reference);
    IOUserClient::releaseAsyncReference64(reference);
}

namespace {

IOReturn callerBytes(task_t task, uint64_t address, uint64_t length, void *buffer, bool write);
uint32_t armEvents(const Request *r);

// IOService::newUserClient's sequence for a chosen class.
template <class Client>
IOReturn openClient(IOService *service, task_t task, void *security, UInt32 type, OSDictionary *properties,
                    IOUserClient **handler)
{
    Client *client = OSTypeAlloc(Client);
    if (!client) return kIOReturnNoMemory;
    if (!client->initWithTask(task, security, type, properties)) {
        client->release();
        return kIOReturnBadArgument;
    }
    if (!client->attach(service)) {
        client->release();
        return kIOReturnUnsupported;
    }
    if (!client->start(service)) {
        client->detach(service);
        client->release();
        return kIOReturnUnsupported;
    }
    *handler = client;
    return kIOReturnSuccess;
}

bool userLockingOff(IOUserClient *client)
{
    // No default locking: a forwarded call and WaitRequest sleep, and a killed process must still close its client.
    return client->setProperty(kIOUserClientDefaultLockingKey, kOSBooleanFalse) &&
           client->setProperty(kIOUserClientDefaultLockingSetPropertiesKey, kOSBooleanFalse) &&
           client->setProperty(kIOUserClientDefaultLockingSingleThreadExternalMethodKey, kOSBooleanFalse);
}

} // namespace

bool PianoAneService::start(IOService *provider)
{
    if (!gAne.core || !IOService::start(provider)) return false;
    fKind = OSDynamicCast(ANEDriver, this) ? Service::Driver : Service::In;
    if (!setDeviceProperties(this, false, kBoardType, kArchitecture)) return false;
    IOLockLock(gAne.publishLock);
    IOService *&slot = gAne.services[fKind == Service::Driver ? 0 : 1];
    if (!slot) {
        retain();
        slot = this;
    }
    IOLockUnlock(gAne.publishLock);
    registerService();
    return true;
}

// 2.2: types 1 and 4 open the direct path on ANEDriver without the entitlement (measured on a real Mac); every other
// open needs it; ANEDriver declines type 6. The refusal codes are the hardware's.
IOReturn PianoAneService::newUserClient(task_t task, void *security, UInt32 type, OSDictionary *properties,
                                        IOUserClient **client)
{
    const bool entitled = task && IOTaskHasEntitlement(task, kAccessEntitlement);
    const OpenDecision decision = openDecision(fKind, type, entitled);
    IOReturn result = static_cast<IOReturn>(decision.status);
    if (result == kIOReturnSuccess) {
        switch (decision.clientClass) {
            case ClientClass::Regular:
                result = openClient<H11ANEInUserClient>(this, task, security, type, properties, client);
                break;
            case ClientClass::Direct:
                result = openClient<H11ANEInDirectPathClient>(this, task, security, type, properties, client);
                break;
            case ClientClass::LoadBalancerDirect:
                result = openClient<H1xANELoadBalancerDirectPathClient>(this, task, security, type, properties, client);
                break;
        }
    }
    IOLockLock(gAne.lock);
    gAne.core->countOpen(pathForUsage(type), result != kIOReturnSuccess);
    IOLockUnlock(gAne.lock);
    return result;
}

bool H11ANEInUserClient::initWithTask(task_t task, void *security, UInt32 type, OSDictionary *properties)
{
    if (!task || !gAne.core || !IOUserClient::initWithTask(task, security, type, properties)) return false;
    fEvidence = static_cast<ClientEvidence *>(IOMallocZero(sizeof(ClientEvidence)));
    if (!fEvidence) return false;
    task_reference(task);
    fTask = task;
    fUsage = type;
    IOLockLock(gAne.lock);
    fClientId = gAne.core->newClientId();
    IOLockUnlock(gAne.lock);
    // The open rule is checked in newUserClient with the hardware's status codes; IOKit's own entitlement refusal
    // would return kIOReturnNotPrivileged.
    return setProperty(kIOUserClientEntitlementsKey, kOSBooleanFalse) && userLockingOff(this);
}

void H11ANEInUserClient::free()
{
    if (fTask) task_deallocate(fTask);
    if (fEvidence) IOFree(fEvidence, sizeof(ClientEvidence));
    IOUserClient::free();
}

IOReturn H11ANEInUserClient::clientClose()
{
    Garbage g;
    IOLockLock(gAne.lock);
    if (!fClosed) {
        fClosed = true;
        gAne.core->clientClosed(fClientId, fEvidence, g);
        wake(g);
    }
    IOLockUnlock(gAne.lock);
    settle(g);
    if (!isInactive()) terminate();
    return kIOReturnSuccess;
}

IOReturn H11ANEInUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                                            IOExternalMethodDispatch *, OSObject *, void *)
{
    const Path path = pathForUsage(fUsage);
    // The trace row lives on the heap (the frame limit); without one the reply is the same, untraced.
    auto *trace = static_cast<TraceRecord *>(IOMallocZero(sizeof(TraceRecord)));
    uint32_t flags = path == Path::Direct ? kDirect : 0;
    uint64_t structIn = 0, structOut = 0;
    if (args) {
        if (args->asyncWakePort) flags |= kAsync;
        if (args->structureInputDescriptor) flags |= kInputDescriptor;
        if (args->structureOutputDescriptor) flags |= kOutputDescriptor;
        structIn = args->structureInputDescriptor ? args->structureInputDescriptor->getLength() : args->structureInputSize;
        structOut = args->structureOutputDescriptor ? args->structureOutputDescriptor->getLength() : args->structureOutputSize;
    }
    if (trace) {
        trace->selector = selector;
        trace->usage = fUsage;
        trace->pid = proc_selfpid();
        proc_selfname(trace->process, sizeof(trace->process));
        trace->status = kUnsupported;
        trace->clientId = fClientId;
        trace->structureIn = structIn;
        trace->structureOut = structOut;
        if (args) {
            trace->scalarIn = args->scalarInputCount;
            trace->scalarOut = args->scalarOutputCount;
        }
    }
    IOReturn status = kIOReturnUnsupported;
    if (args) {
        const Call call{structIn, structOut, args->scalarInputCount, args->scalarOutputCount, flags,
                        args->structureInput, args->structureOutput};
        const Method *method = matchMethod(path, selector, call);
        if (method) flags |= kMatched;
        // The client's selector-0 input: client evidence for the async target rule (Addendum 2).
        if (method && selector == 0 && method->structureIn == kClientOpenBytes && args->structureInput &&
            !args->structureInputDescriptor) {
            IOLockLock(gAne.lock);
            gAne.core->noteClientOpen(fEvidence, static_cast<const uint8_t *>(args->structureInput));
            IOLockUnlock(gAne.lock);
        }
        const bool forwardable = method && !(flags & (kInputDescriptor | kOutputDescriptor)) &&
                                 __atomic_load_n(&gAne.forwardingHint, __ATOMIC_RELAXED);
        if (forwardable && trace && args->structureInput) {
            trace->captured = structIn < kInputPrefix ? static_cast<uint32_t>(structIn) : kInputPrefix;
            memcpy(trace->prefix, args->structureInput, trace->captured);
        }
        if (forwardable && forward(selector, args, path, trace, &status)) {
            flags |= kForwarded;
        } else {
            // 2.1: the proof kext's reply.
            const CallResult result = recordAndReply(path, selector, call, trace ? trace->prefix : nullptr);
            status = static_cast<IOReturn>(result.status);
            if (trace) trace->captured = result.captured;
            IOLockLock(gAne.lock);
            gAne.core->countDirectReply(!gAne.core->forwarding(), result.matched, result.status, selector, path);
            IOLockUnlock(gAne.lock);
        }
    }
    if (trace) {
        trace->flags = flags;
        trace->status = static_cast<uint32_t>(status);
        if (traceRing) traceRing->record(*trace);
        IOFree(trace, sizeof(TraceRecord));
    }
    return status;
}

// 2.5: one forwarded call. Returns false when the helper left before the call was queued (the caller then gets the
// no-helper reply, as if it had come a moment later).
bool H11ANEInUserClient::forward(uint32_t selector, IOExternalMethodArguments *args, Path path, TraceRecord *trace,
                                 IOReturn *status)
{
    Submission s{};
    s.clientId = fClientId;
    s.client = this;
    s.pid = proc_selfpid();
    s.openType = fUsage;
    char process[32] = {};
    proc_selfname(process, sizeof process);
    s.process = process;
    s.path = path;
    s.selector = selector;
    s.async = args->asyncWakePort != nullptr;
    s.scalarInCount = args->scalarInputCount;
    s.scalarIn = args->scalarInput;
    s.structIn = args->structureInput;
    s.structInSize = args->structureInputSize;
    s.structOutSize = args->structureOutputSize;
    s.scalarOutMax = args->scalarOutputCount;
    s.asyncRef = args->asyncReference;
    s.asyncRefCount = args->asyncReferenceCount;
    s.wakePort = reinterpret_cast<uintptr_t>(args->asyncWakePort);
    s.clientEvidence = fEvidence;
    retain();   // the request's reference (released when it is destroyed)
    Request *r = KextCore::prepare(s);
    if (!r) {
        release();
        *status = kIOReturnNoMemory;
        IOLockLock(gAne.lock);
        gAne.core->countRefusal(kPianoAneReason_no_memory, selector, path);
        IOLockUnlock(gAne.lock);
        return true;
    }
    // A list the kext cannot serve fails the call at once (the reference driver's statuses), never later.
    const uint32_t events = KextCore::loadEvents(r, KextEnv::readEventList);
    if (events != kReturnSuccess) {
        KextCore::discard(r);
        release();
        *status = static_cast<IOReturn>(events);
        IOLockLock(gAne.lock);
        gAne.core->countRefusal(kPianoAneReason_bad_events, selector, path);
        IOLockUnlock(gAne.lock);
        if (trace) trace->reason = kPianoAneReason_bad_events;
        return true;
    }
    Garbage g;
    Outcome outcome{};
    bool first = false;
    IOLockLock(gAne.lock);
    if (!gAne.core->forwarding()) {
        IOLockUnlock(gAne.lock);
        KextCore::discard(r);
        release();
        return false;
    }
    const bool queued = gAne.core->submit(r, nowUs(), fClosed, g, &outcome, &first);
    wake(g);
    bool answered = false;
    if (queued && gAne.core->registering(r)) {
        // Its wait notifications, outside the lock (IOSurface takes its own locks and its work loop's gate, under
        // which the callback takes ours); the caller's reference keeps the request and its events.
        const uint64_t id = r->id;
        IOLockUnlock(gAne.lock);
        const uint32_t armed = armEvents(r);
        IOLockLock(gAne.lock);
        answered = gAne.core->settleEvents(r, armed, nowUs(), g);
        wake(g);
        if (answered) {
            // The no-wait call returns at once, as on the hardware: success, no outputs; the reference is the kext's.
            outcome = Outcome{kReturnSuccess, kPianoAneReason_none, id, 0, true};
            args->structureOutputSize = 0;
            args->scalarOutputCount = 0;
        }
    }
    if (queued && !answered) {
        bool interrupted = false;
        while (gAne.core->callerCheck(r, nowUs(), interrupted, g) == Step::Wait) {
            // Held for its events the call has no time bound (as on the hardware): the sleep ends at a wake (its waits
            // reached: queue() wakes it to take up its deadline; the client's close, the helper's exit, the kext's
            // stop: each ends the request and wakes the callers) or at a signal to this thread (THREAD_INTERRUPTIBLE:
            // interrupted, callerCheck ends it with caller_abort).
            const uint64_t deadline = gAne.core->deadlineUs(r);
            const wait_result_t w =
                deadline == kNoDeadline
                    ? IOLockSleep(gAne.lock, &gAne.callerEvent, THREAD_INTERRUPTIBLE)
                    : IOLockSleepDeadline(gAne.lock, &gAne.callerEvent, absoluteAtUs(deadline + 1), THREAD_INTERRUPTIBLE);
            interrupted = w == THREAD_INTERRUPTED;
        }
        // An access to this task admitted before the request ended may still run: wait for it (bounded: the kext's own
        // VM / lookup call), so nothing reads or writes this caller's memory after it returned (review F1). Not
        // interruptible: returning early would let the access land in memory the caller reuses.
        while (gAne.core->callerBusy(r)) IOLockSleep(gAne.lock, &gAne.callerEvent, THREAD_UNINT);
        wake(g);
        uint32_t structOut = 0, scalarCount = 0;
        uint64_t scalar = 0;
        outcome = gAne.core->callerFinish(r, nowUs(), static_cast<uint8_t *>(args->structureOutput), &structOut, &scalar,
                                          &scalarCount, g);
        args->structureOutputSize = structOut;
        if (scalarCount && args->scalarOutput) args->scalarOutput[0] = scalar;
        args->scalarOutputCount = scalarCount;
    }
    uint64_t suppressed = 0;
    const bool deadlineLine = outcome.reason == kPianoAneReason_deadline && gAne.core->deadlineLine(nowUs(), &suppressed);
    IOLockUnlock(gAne.lock);
    settle(g);
    if (first) printf("PianoAne: first forwarded call path=%s sel=%u pid=%d\n", path == Path::Direct ? "direct" : "regular",
                      selector, proc_selfpid());
    if (deadlineLine) {
        printf("PianoAne: deadline request=%llu sel=%u pid=%d (%llu more suppressed)\n", outcome.requestId, selector,
               proc_selfpid(), suppressed);
    }
    if (trace) {
        trace->requestId = outcome.requestId;
        trace->waitUs = outcome.waitUs;
        trace->reason = outcome.reason;
    }
    *status = static_cast<IOReturn>(outcome.status);
    return true;
}

// ---- the control service ----

bool PianoAneControl::start(IOService *provider)
{
    if (!gAne.core || !IOService::start(provider)) return false;
    registerService();
    return true;
}

// Root only; one helper at a time (2.3).
IOReturn PianoAneControl::newUserClient(task_t task, void *security, UInt32 type, OSDictionary *properties,
                                        IOUserClient **client)
{
    if (!task || IOUserClient::clientHasPrivilege(task, kIOClientPrivilegeAdministrator) != kIOReturnSuccess) {
        return kIOReturnNotPrivileged;
    }
    const int32_t pid = proc_selfpid();
    IOLockLock(gAne.lock);
    const uint64_t generation = gAne.core->attachHelper(pid);
    IOLockUnlock(gAne.lock);
    if (!generation) return kIOReturnExclusiveAccess;
    IOUserClient *opened = nullptr;
    PianoAneControlUserClient *uc = OSTypeAlloc(PianoAneControlUserClient);
    IOReturn result = kIOReturnNoMemory;
    if (uc && uc->initWithTask(task, security, type, properties)) {
        uc->setGeneration(generation, pid);
        result = uc->attach(this) ? kIOReturnSuccess : kIOReturnUnsupported;
        if (result == kIOReturnSuccess && !uc->start(this)) {
            uc->detach(this);
            result = kIOReturnUnsupported;
        }
        if (result == kIOReturnSuccess) opened = uc;
    } else if (uc) {
        uc->setGeneration(generation, pid);
        result = kIOReturnBadArgument;
    }
    if (result != kIOReturnSuccess) {
        if (uc) {
            uc->helperExit("open failed");
            uc->release();
        } else {
            Garbage g;
            IOLockLock(gAne.lock);
            gAne.core->detachHelper(generation, g);
            wake(g);
            IOLockUnlock(gAne.lock);
            settle(g);
            IOLockLock(gAne.lock);
            gAne.core->helperGone();
            IOLockWakeup(gAne.lock, &gAne.opsEvent, false);
            noteForwarding();
            IOLockUnlock(gAne.lock);
        }
        return result;
    }
    IOLockLock(gAne.lock);
    noteForwarding();
    IOLockUnlock(gAne.lock);
    printf("PianoAne: helper attached pid=%d generation=%llu\n", pid, generation);
    *client = opened;
    return kIOReturnSuccess;
}

bool PianoAneControlUserClient::initWithTask(task_t task, void *security, UInt32 type, OSDictionary *properties)
{
    if (!task || !IOUserClient::initWithTask(task, security, type, properties)) return false;
    task_reference(task);
    fTask = task;
    return setProperty(kIOUserClientEntitlementsKey, kOSBooleanFalse) && userLockingOff(this);
}

void PianoAneControlUserClient::free()
{
    if (fTask) task_deallocate(fTask);
    IOUserClient::free();
}

// The helper's exit (2.3), in the contract's order: ready cleared and the rows removed; every waiting caller woken with
// its refusal; async completions aborted and their references released; surface locks undone; mappings released; then
// the next helper may attach.
static void finishDetach(const char *reason, Garbage &g)
{
    syncPublish(reason);
    IOLockLock(gAne.lock);
    gAne.core->sweepDetached(g);
    wake(g);
    IOLockUnlock(gAne.lock);
    KextCore::drain(g);
    // The connection's operations still running (each admitted before the detach began) end first, their side effects
    // included; only then may the next helper attach. They are bounded (VM and IOSurface calls, a woken WaitRequest).
    IOLockLock(gAne.lock);
    while (!gAne.core->helperGone()) IOLockSleep(gAne.lock, &gAne.opsEvent, THREAD_UNINT);
    IOLockWakeup(gAne.lock, &gAne.opsEvent, false);
    IOLockUnlock(gAne.lock);
}

void PianoAneControlUserClient::helperExit(const char *reason)
{
    IOLockLock(gAne.lock);
    const bool mine = !fExited && gAne.core->beginDetach(fGeneration);
    fExited = true;
    noteForwarding();
    IOLockUnlock(gAne.lock);
    if (!mine) return;
    Garbage g;
    finishDetach(reason, g);
    printf("PianoAne: helper detached pid=%d reason=%s\n", fPid, reason);
}

IOReturn PianoAneControlUserClient::clientDied()
{
    helperExit("died");
    return IOUserClient::clientDied();
}

IOReturn PianoAneControlUserClient::clientClose()
{
    helperExit("closed");
    if (!isInactive()) terminate();
    return kIOReturnSuccess;
}

namespace {

// Bytes of the caller's memory through a prepared descriptor of its task.
IOReturn callerBytes(task_t task, uint64_t address, uint64_t length, void *buffer, bool write)
{
    IOMemoryDescriptor *md = IOMemoryDescriptor::withAddressRange(address, length, write ? kIODirectionIn : kIODirectionOut,
                                                                  task);
    if (!md) return kIOReturnNoMemory;
    IOReturn result = md->prepare();
    if (result == kIOReturnSuccess) {
        const IOByteCount done = write ? md->writeBytes(0, buffer, length) : md->readBytes(0, buffer, length);
        if (done != length) result = kIOReturnVMError;
        md->complete();
    }
    md->release();
    return result;
}

// The page of the caller and of the helper: 16 KiB for a 64-bit process, whatever the kernel's own is (k27 0216). The
// parts of a mapping start and end on it, or they could not lie next to each other in the helper.
constexpr uint64_t kProcessPage = PAGE_MAX_SIZE;

// A private, zero-filled page holding only `bytes` of the caller's memory at `offset` (an edge page, review F2).
IOMemoryDescriptor *edgePage(task_t task, uint64_t address, uint64_t bytes, uint64_t offset, IOReturn *result)
{
    IOBufferMemoryDescriptor *page = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, static_cast<IOOptionBits>(kIODirectionOut) | static_cast<IOOptionBits>(kIOMemoryKernelUserShared),
        kProcessPage, PAGE_SIZE);
    if (!page) {
        *result = kIOReturnNoMemory;
        return nullptr;
    }
    auto *data = static_cast<uint8_t *>(page->getBytesNoCopy());
    bzero(data, kProcessPage);
    *result = callerBytes(task, address, bytes, data + offset, false);
    if (*result != kIOReturnSuccess) {
        page->release();
        return nullptr;
    }
    return page;
}

// What MapCallerRange maps, prepared (review F2): the caller's pages wholly inside the named range directly (wired
// while mapped), a partly covered first or last page as an edge page, so the helper reads no byte outside the range
// but zeros. *offset: the range's start within the mapping.
IOMemoryDescriptor *callerMapMemory(task_t task, uint64_t address, uint64_t length, uint64_t *offset, IOReturn *result)
{
    MapSplit split;
    if (!splitCallerMap(address, length, kProcessPage, split)) {
        *result = kIOReturnBadArgument;
        return nullptr;
    }
    *offset = split.headOffset;
    *result = kIOReturnSuccess;
    IOMemoryDescriptor *parts[3] = {};
    uint32_t count = 0;
    if (split.headBytes) parts[count++] = edgePage(task, address, split.headBytes, split.headOffset, result);
    if (*result == kIOReturnSuccess && split.middleBytes) {
        parts[count] = IOMemoryDescriptor::withAddressRange(split.middleAddress, split.middleBytes, kIODirectionOut, task);
        if (!parts[count++]) *result = kIOReturnNoMemory;
    }
    if (*result == kIOReturnSuccess && split.tailBytes) {
        parts[count++] = edgePage(task, split.tailAddress, split.tailBytes, 0, result);
    }
    IOMemoryDescriptor *memory = nullptr;
    if (*result == kIOReturnSuccess && count == 1) {
        memory = parts[0];
        parts[0] = nullptr;
    } else if (*result == kIOReturnSuccess) {
        memory = IOMultiMemoryDescriptor::withDescriptors(parts, count, kIODirectionOut, false);   // retains the parts
        if (!memory) *result = kIOReturnNoMemory;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (parts[i]) parts[i]->release();
    }
    if (memory) {
        *result = memory->prepare();
        if (*result != kIOReturnSuccess) {
            memory->release();
            memory = nullptr;
        }
    }
    return memory;
}

IOReturn descriptorBytes(IOMemoryDescriptor *md, void *buffer, uint64_t length, bool write)
{
    IOReturn result = md->prepare();
    if (result != kIOReturnSuccess) return result;
    const IOByteCount done = write ? md->writeBytes(0, buffer, length) : md->readBytes(0, buffer, length);
    md->complete();
    return done == length ? kIOReturnSuccess : kIOReturnVMError;
}

task_t callerTask(void *client) { return static_cast<H11ANEInUserClient *>(client)->task(); }

// ---- shared events (docs/drivers/ane.md) ----

OSObject *asObject(IOSurfaceSharedEventListener *listener) { return reinterpret_cast<OSObject *>(listener); }

// Under the lock: installs made when there is no listener yet (else it is released after the lock) and returns the
// listener retained, or null once the kext stopped.
IOSurfaceSharedEventListener *takeListener(IOSurfaceSharedEventListener *made)
{
    IOLockLock(gAne.lock);
    const bool stopped = gAne.core->eventsStopped();
    if (made && !stopped && !gAne.listener) {
        gAne.listener = made;
        made = nullptr;
    }
    IOSurfaceSharedEventListener *listener = stopped ? nullptr : gAne.listener;
    if (listener) asObject(listener)->retain();
    IOLockUnlock(gAne.lock);
    if (made) asObject(made)->release();
    return listener;
}

// The kext's one listener, made on first use outside the lock (listener() may wait for IOSurfaceRoot), retained.
IOSurfaceSharedEventListener *retainListener()
{
    if (IOSurfaceSharedEventListener *listener = takeListener(nullptr)) return listener;
    IOSurfaceSharedEventListener *made = ioSharedEventListener(THREAD_CALL_PRIORITY_KERNEL);
    return made ? takeListener(made) : nullptr;
}

// A wait's notification (IOSurface's event work loop): the request is found by its id; a request that ended or went on
// meanwhile is not, and nothing changes. After the kext stopped nothing is looked at.
void eventFired(OSObject *, IOSurfaceSharedEvent *event, uint64_t value, uint64_t requestId)
{
    if (!gAne.core) return;
    Garbage g;
    IOLockLock(gAne.lock);
    if (!gAne.core->eventsStopped()) gAne.core->eventReached(requestId, event, value, nowUs(), g);
    wake(g);
    IOLockUnlock(gAne.lock);
    settle(g);
}

// The request's wait notifications, outside the lock, its id as their context: the first failure.
uint32_t armEvents(const Request *r)
{
    IOSurfaceSharedEventListener *listener = nullptr;
    const uint32_t result = KextCore::armWaits(r, [&listener](uint64_t id, void *event, uint64_t value) -> uint32_t {
        if (!listener && !(listener = retainListener())) return kReturnNoMemory;
        return static_cast<uint32_t>(
            ioSharedEventNotify(static_cast<IOSurfaceSharedEvent *>(event), listener, value, id, nullptr, eventFired));
    });
    if (listener) asObject(listener)->release();
    return result;
}

} // namespace

void *KextEnv::resolveEvent(void *client, uint32_t port)
{
    return ioSharedEventRetainFromTask(callerTask(client), port);
}

uint32_t KextEnv::readEventList(void *client, uint64_t address, uint64_t length, uint8_t *block)
{
    return static_cast<uint32_t>(callerBytes(callerTask(client), address, length, block, false));
}

namespace {

bool scalars(const IOExternalMethodArguments *args, uint32_t in, uint32_t out)
{
    return args->scalarInputCount == in && args->scalarOutputCount >= out;
}

// u64 args from an inline structure (any alignment).
bool asyncArgs(const IOExternalMethodArguments *args, uint64_t *out, uint32_t *count)
{
    const uint32_t size = args->structureInputSize;
    if (args->structureInputDescriptor || size % 8 || size > transport::kMaxAsyncArgs * 8) return false;
    if (size) memcpy(out, args->structureInput, size);
    *count = size / 8;
    return true;
}

} // namespace

IOReturn PianoAneControlUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                                                   IOExternalMethodDispatch *, OSObject *, void *)
{
    if (!args) return kIOReturnBadArgument;
    // Admitted for this connection's generation and counted until the method (its settle included) returned: the
    // helper's exit waits for it, and the core checks the generation again in every state change (review F3).
    IOLockLock(gAne.lock);
    const bool admitted = gAne.core->beginHelperOp(fGeneration);
    IOLockUnlock(gAne.lock);
    if (!admitted) return kIOReturnNotAttached;
    IOReturn result = kIOReturnNotAttached;
    const bool refused = selector != kPianoAneSelHello && __atomic_load_n(&fRefused, __ATOMIC_RELAXED);
    if (!refused) switch (selector) {
        case kPianoAneSelHello: result = hello(args); break;
        case kPianoAneSelSetReady: result = setReady(args); break;
        case kPianoAneSelWaitRequest: result = waitRequest(args); break;
        case kPianoAneSelComplete: result = complete(args); break;
        case kPianoAneSelSetAbortCompletion: result = setAbortCompletion(args); break;
        case kPianoAneSelAsyncNotify: result = asyncNotify(args); break;
        case kPianoAneSelExtendDeadline: result = extendDeadline(args); break;
        case kPianoAneSelCopyIn: result = copyIn(args); break;
        case kPianoAneSelCopyOut: result = copyOut(args); break;
        case kPianoAneSelMapCallerRange: result = mapCallerRange(args); break;
        case kPianoAneSelMapSurface: result = mapSurface(args); break;
        case kPianoAneSelUnmap: result = unmap(args); break;
        case kPianoAneSelSurfaceLock: result = surfaceLock(args); break;
        case kPianoAneSelGetStats: result = getStats(args); break;
        default: result = kIOReturnBadArgument; break;
    }
    IOLockLock(gAne.lock);
    if (gAne.core->endHelperOp()) IOLockWakeup(gAne.lock, &gAne.opsEvent, false);
    IOLockUnlock(gAne.lock);
    return result;
}

IOReturn PianoAneControlUserClient::hello(IOExternalMethodArguments *args)
{
    if (!scalars(args, 1, 4)) return kIOReturnBadArgument;
    if (args->scalarInput[0] != kHelperVersion) {
        // No interface is kept in two versions: a peer of another one is refused here and at every later selector.
        __atomic_store_n(&fRefused, true, __ATOMIC_RELAXED);
        printf("PianoAne: helper pid=%d speaks ABI %llu, kext %u: refused\n", fPid, args->scalarInput[0], kHelperVersion);
        return kIOReturnUnsupported;
    }
    args->scalarOutput[0] = kPianoAneControlVersion;
    args->scalarOutput[1] = kMaxInFlight;
    args->scalarOutput[2] = kMaxCopy;
    args->scalarOutput[3] = kMaxCallerMap;
    args->scalarOutputCount = 4;
    return kIOReturnSuccess;
}

IOReturn PianoAneControlUserClient::setReady(IOExternalMethodArguments *args)
{
    if (!scalars(args, 2, 0) || args->scalarInput[0] > 1 || args->scalarInput[1] > UINT32_MAX ||
        args->structureInputDescriptor) {
        return kIOReturnBadArgument;
    }
    const bool ready = args->scalarInput[0];
    char arch[kPianoAneArchBytes] = {};
    const uint32_t size = args->structureInputSize;
    if (ready && size) {
        if (size > sizeof arch || !memchr(args->structureInput, 0, size)) return kIOReturnBadArgument;
        memcpy(arch, args->structureInput, size);
    }
    if (!arch[0]) memcpy(arch, kArchitecture, sizeof kArchitecture);
    IOLockLock(gAne.lock);
    const bool helper = gAne.core->isHelper(fGeneration);
    if (helper) {
        gAne.core->setReady(ready, static_cast<uint32_t>(args->scalarInput[1]));
        if (ready) memcpy(gAne.arch, arch, sizeof arch);
        noteForwarding();
    }
    IOLockUnlock(gAne.lock);
    if (!helper) return kIOReturnNotAttached;
    syncPublish(ready ? "helper ready" : "helper unready");
    return kIOReturnSuccess;
}

IOReturn PianoAneControlUserClient::waitRequest(IOExternalMethodArguments *args)
{
    if (!scalars(args, 1, 0) || args->structureOutputDescriptor || !args->structureOutput) return kIOReturnBadArgument;
    // Any buffer that holds the next record (the header, plus a call's inline bytes); kPianoAneWaitBytes holds any.
    const uint32_t capacity = args->structureOutputSize;
    if (capacity < sizeof(PianoAneRequestHeader)) return kIOReturnNoSpace;
    const uint64_t timeoutMs = args->scalarInput[0] > kPianoAneMaxWaitMs ? kPianoAneMaxWaitMs : args->scalarInput[0];
    const uint64_t deadline = nowUs() + timeoutMs * kUsPerMs;
    auto *out = static_cast<uint8_t *>(args->structureOutput);
    PianoAneRequestHeader header;
    Request *pinned = nullptr;
    IOReturn result = kIOReturnSuccess;
    IOLockLock(gAne.lock);
    gAne.core->countWait();
    for (;;) {
        if (!gAne.core->isHelper(fGeneration)) {
            result = kIOReturnNotAttached;
            break;
        }
        bool noSpace = false;
        if (gAne.core->takeNext(fGeneration, nowUs(), header, &pinned, capacity, &noSpace)) break;
        if (noSpace) {
            result = kIOReturnNoSpace;   // the record stays queued
            break;
        }
        if (nowUs() >= deadline) {
            result = kIOReturnTimeout;
            break;
        }
        // Abort-safe: a signal (the helper's ^C) ends the wait; a caller never waits on the helper's sleep.
        if (IOLockSleepDeadline(gAne.lock, &gAne.helperEvent, absoluteAtUs(deadline + 1), THREAD_ABORTSAFE) ==
            THREAD_INTERRUPTED) {
            result = kIOReturnAborted;
            break;
        }
    }
    uint32_t size = 0;
    if (result == kIOReturnSuccess) {
        memcpy(out, &header, sizeof header);
        size = sizeof header;
        if (pinned && header.inlineBytes) {
            memcpy(out + size, pinned->inlineBytes(), header.inlineBytes);
            size += header.inlineBytes;
        }
    }
    Garbage g;
    if (pinned) gAne.core->unpin(pinned, g);
    IOLockUnlock(gAne.lock);
    settle(g);
    args->structureOutputSize = size;
    return result;
}

IOReturn PianoAneControlUserClient::complete(IOExternalMethodArguments *args)
{
    if (!scalars(args, 5, 0) || args->structureInputDescriptor || args->scalarInput[1] > UINT32_MAX) {
        return kIOReturnBadArgument;
    }
    const uint64_t *in = args->scalarInput;
    Garbage g;
    IOLockLock(gAne.lock);
    const uint32_t result = gAne.core->complete(fGeneration, in[0], static_cast<uint32_t>(in[1]), in[2], in[3], in[4],
                                                args->structureInput, args->structureInputSize, nowUs(), g);
    wake(g);
    IOLockUnlock(gAne.lock);
    settle(g);
    return static_cast<IOReturn>(result);
}

IOReturn PianoAneControlUserClient::setAbortCompletion(IOExternalMethodArguments *args)
{
    const uint32_t n = args->scalarInputCount;
    if ((n != 2 && n != 4) || args->scalarInput[1] > UINT32_MAX) return kIOReturnBadArgument;
    uint64_t values[transport::kMaxAsyncArgs];
    uint32_t count = 0;
    if (!asyncArgs(args, values, &count)) return kIOReturnBadArgument;
    const uint64_t *in = args->scalarInput;
    IOLockLock(gAne.lock);
    const uint32_t result = gAne.core->setAbortCompletion(fGeneration, in[0], static_cast<uint32_t>(in[1]), n == 4,
                                                          n == 4 ? in[2] : 0, n == 4 ? in[3] : 0, values, count);
    IOLockUnlock(gAne.lock);
    return static_cast<IOReturn>(result);
}

IOReturn PianoAneControlUserClient::asyncNotify(IOExternalMethodArguments *args)
{
    if (!scalars(args, 5, 0) || args->scalarInput[1] > UINT32_MAX || args->scalarInput[2] > 1) return kIOReturnBadArgument;
    struct Scratch {
        Notify notify;
        uint64_t values[transport::kMaxAsyncArgs];
    };
    auto *scratch = static_cast<Scratch *>(IOMallocZero(sizeof(Scratch)));
    if (!scratch) return kIOReturnNoMemory;
    uint32_t count = 0;
    IOReturn result = kIOReturnBadArgument;
    if (asyncArgs(args, scratch->values, &count)) {
        const uint64_t *in = args->scalarInput;
        Garbage g;
        IOLockLock(gAne.lock);
        result = static_cast<IOReturn>(gAne.core->prepareNotify(fGeneration, in[0], static_cast<uint32_t>(in[1]), in[2],
                                                                in[3], in[4], scratch->values, count, scratch->notify,
                                                                g));
        IOLockUnlock(gAne.lock);
        if (result == kIOReturnSuccess) {
            const Notify &n = scratch->notify;
            KextCore::signalBeforeSend(scratch->notify);   // a final message's type-0 signals precede it
            KextEnv::sendAsync(n.ref, n.wakePort, n.callback, n.refcon, n.result, n.args, n.count);
            IOLockLock(gAne.lock);
            gAne.core->finishNotify(scratch->notify, g);
            IOLockUnlock(gAne.lock);
        }
        settle(g);
    }
    IOFree(scratch, sizeof(Scratch));
    return result;
}

IOReturn PianoAneControlUserClient::extendDeadline(IOExternalMethodArguments *args)
{
    if (!scalars(args, 2, 1)) return kIOReturnBadArgument;
    uint64_t remaining = 0;
    Garbage g;
    IOLockLock(gAne.lock);
    const uint32_t result = gAne.core->extendDeadline(fGeneration, args->scalarInput[0], args->scalarInput[1], nowUs(),
                                                      &remaining, g);
    IOLockUnlock(gAne.lock);
    settle(g);
    args->scalarOutput[0] = remaining;
    args->scalarOutputCount = 1;
    return static_cast<IOReturn>(result);
}

IOReturn PianoAneControlUserClient::copyIn(IOExternalMethodArguments *args)
{
    if (!scalars(args, 3, 0)) return kIOReturnBadArgument;
    const uint64_t length = args->scalarInput[2];
    IOMemoryDescriptor *outMd = args->structureOutputDescriptor;
    // The output holds at least the bytes asked for; it returns exactly them (its size is set to the length).
    if (outMd ? outMd->getLength() < length : (args->structureOutputSize < length || !args->structureOutput)) {
        return kIOReturnBadArgument;
    }
    // The helper's side first (its output descriptor wired, the snapshot allocated): the caller waits for the access
    // below (review F1), which is then only the read of its own memory and a copy into wired or in-band memory.
    const bool sized = length && length <= kMaxCopy;   // otherwise beginAccess refuses it (zero_length, too_long)
    Blob *blob = sized ? KextCore::newBlob(length) : nullptr;
    if (sized && !blob) return kIOReturnNoMemory;
    IOReturn result = outMd && sized ? outMd->prepare() : kIOReturnSuccess;
    if (result != kIOReturnSuccess) {
        KextCore::freeBlob(blob);
        return result;
    }
    Access a;
    IOLockLock(gAne.lock);
    const uint32_t rule = gAne.core->beginAccess(fGeneration, Op::CopyIn, args->scalarInput[0], args->scalarInput[1],
                                                 length, a);
    IOLockUnlock(gAne.lock);
    if (rule || !blob) {
        if (outMd && sized) outMd->complete();
        KextCore::freeBlob(blob);
        if (!rule) {
            Garbage g;
            IOLockLock(gAne.lock);
            gAne.core->endAccess(a, g);
            wake(g);
            IOLockUnlock(gAne.lock);
            settle(g);
            return kIOReturnBadArgument;
        }
        return static_cast<IOReturn>(rule);
    }
    result = callerBytes(callerTask(a.client), a.address, length, blob->bytes(), false);
    if (result == kIOReturnSuccess) {
        if (!outMd) memcpy(args->structureOutput, blob->bytes(), length);
        else if (outMd->writeBytes(0, blob->bytes(), length) != length) result = kIOReturnVMError;
    }
    if (result == kIOReturnSuccess) {
        if (outMd) args->structureOutputDescriptorSize = static_cast<uint32_t>(length);
        else args->structureOutputSize = static_cast<uint32_t>(length);
    }
    Garbage g;
    IOLockLock(gAne.lock);
    gAne.core->endCopyIn(a, blob, result == kIOReturnSuccess, g);
    wake(g);
    IOLockUnlock(gAne.lock);
    if (outMd) outMd->complete();
    settle(g);
    return result;
}

IOReturn PianoAneControlUserClient::copyOut(IOExternalMethodArguments *args)
{
    if (!scalars(args, 2, 0)) return kIOReturnBadArgument;
    IOMemoryDescriptor *inMd = args->structureInputDescriptor;
    const uint64_t length = inMd ? inMd->getLength() : args->structureInputSize;
    // The helper's bytes first (a descriptor read into a bounce buffer before the access): the caller waits for the
    // access below (review F1), which is then only the write into its own memory.
    void *bounce = nullptr;
    const void *bytes = args->structureInput;
    if (inMd && length && length <= kMaxCopy) {   // longer or empty: beginAccess refuses it (too_long, zero_length)
        bounce = IOMallocData(length);
        if (!bounce) return kIOReturnNoMemory;
        const IOReturn read = descriptorBytes(inMd, bounce, length, false);
        if (read != kIOReturnSuccess) {
            IOFreeData(bounce, length);
            return read;
        }
        bytes = bounce;
    }
    Access a;
    IOLockLock(gAne.lock);
    const uint32_t rule = gAne.core->beginAccess(fGeneration, Op::CopyOut, args->scalarInput[0], args->scalarInput[1],
                                                 length, a);
    IOLockUnlock(gAne.lock);
    IOReturn result = static_cast<IOReturn>(rule);
    if (!rule) {
        result = bytes ? callerBytes(callerTask(a.client), a.address, length, const_cast<void *>(bytes), true)
                       : kIOReturnBadArgument;
    }
    if (bounce) IOFreeData(bounce, length);
    if (rule) return result;
    Garbage g;
    IOLockLock(gAne.lock);
    gAne.core->endCopyOut(a, result == kIOReturnSuccess, g);
    wake(g);
    IOLockUnlock(gAne.lock);
    settle(g);
    return result;
}

IOReturn PianoAneControlUserClient::mapCallerRange(IOExternalMethodArguments *args)
{
    if (!scalars(args, 3, 3)) return kIOReturnBadArgument;
    Access a;
    IOLockLock(gAne.lock);
    const uint32_t rule = gAne.core->beginAccess(fGeneration, Op::MapCaller, args->scalarInput[0], args->scalarInput[1],
                                                 args->scalarInput[2], a);
    IOLockUnlock(gAne.lock);
    if (rule) return static_cast<IOReturn>(rule);
    // Read-only, in the helper: the caller's pages wholly inside the range (wired while mapped) and edge pages.
    auto *mapping = static_cast<CallerMapping *>(IOMallocZero(sizeof(CallerMapping)));
    CallerMap *m = KextCore::newCallerMap();
    IOReturn result = mapping && m ? kIOReturnSuccess : kIOReturnNoMemory;
    uint64_t offset = 0;
    if (result == kIOReturnSuccess) {
        mapping->memory = callerMapMemory(callerTask(a.client), a.address, a.length, &offset, &result);
    }
    if (result == kIOReturnSuccess) {
        mapping->map = mapping->memory->createMappingInTask(fTask, 0, kIOMapAnywhere | kIOMapReadOnly);
        if (!mapping->map) result = kIOReturnVMError;
    }
    if (m && result == kIOReturnSuccess) {
        m->handle = mapping;
        m->address = mapping->map->getAddress() + offset;
        m->length = a.length;
    } else if (mapping) {
        KextEnv::releaseCallerMap(mapping);
    }
    uint64_t token = 0, address = 0, length = 0;
    Garbage g;
    IOLockLock(gAne.lock);
    const uint32_t ended = gAne.core->endMapCaller(a, m, &token, g);
    if (ended == kReturnSuccess) {
        address = m->address;
        length = m->length;
    }
    wake(g);
    IOLockUnlock(gAne.lock);
    settle(g);
    if (ended != kReturnSuccess) return result == kIOReturnSuccess ? static_cast<IOReturn>(ended) : result;
    args->scalarOutput[0] = address;
    args->scalarOutput[1] = length;
    args->scalarOutput[2] = token;
    args->scalarOutputCount = 3;
    return kIOReturnSuccess;
}

IOReturn PianoAneControlUserClient::mapSurface(IOExternalMethodArguments *args)
{
    if (!scalars(args, 3, 3) || args->structureOutputDescriptor || args->structureOutputSize < sizeof(PianoAneSurfaceInfo) ||
        !args->structureOutput) {
        return kIOReturnBadArgument;
    }
    const bool writable = args->scalarInput[2] & kPianoAneSurfaceWritable;
    Access a;
    IOLockLock(gAne.lock);
    const uint32_t rule = gAne.core->beginAccess(fGeneration, Op::MapSurface, args->scalarInput[0], args->scalarInput[1],
                                                 0, a);
    IOLockUnlock(gAne.lock);
    if (rule) return static_cast<IOReturn>(rule);
    auto *mapping = static_cast<SurfaceMapping *>(IOMallocZero(sizeof(SurfaceMapping)));
    SurfaceMap *m = KextCore::newSurfaceMap();
    IORegistryEntry *root = mapping && m ? surfaceRoot() : nullptr;
    PianoAneSurfaceInfo info{};
    if (root) mapping->surface = ioSurfaceLookup(reinterpret_cast<IOSurfaceRoot *>(root), a.surfaceId, callerTask(a.client));
    IOMemoryDescriptor *memory = mapping && mapping->surface ? ioSurfaceMemory(mapping->surface) : nullptr;
    if (memory) {
        mapping->map = memory->createMappingInTask(fTask, 0, kIOMapAnywhere | (writable ? 0 : kIOMapReadOnly));
        const IOSurface *s = mapping->surface;
        info = PianoAneSurfaceInfo{ioSurfaceAllocSize(s), ioSurfaceWidth(s), ioSurfaceHeight(s), ioSurfaceBytesPerRow(s),
                                   ioSurfaceBytesPerElement(s), ioSurfaceBaseOffset(s), ioSurfacePixelFormat(s),
                                   ioSurfacePlaneCount(s)};
    }
    uint64_t address = 0, length = 0;
    if (m && mapping && mapping->map) {
        m->handle = mapping;
        address = mapping->map->getAddress();
        length = mapping->map->getLength();
    } else if (mapping) {
        KextEnv::releaseSurfaceMap(mapping);
    }
    uint64_t token = 0;
    Garbage g;
    IOLockLock(gAne.lock);
    const uint32_t ended = gAne.core->endMapSurface(a, m, &token, g);
    wake(g);
    IOLockUnlock(gAne.lock);
    settle(g);
    if (ended != kReturnSuccess) return static_cast<IOReturn>(ended);
    args->scalarOutput[0] = address;
    args->scalarOutput[1] = length;
    args->scalarOutput[2] = token;
    args->scalarOutputCount = 3;
    memcpy(args->structureOutput, &info, sizeof info);
    args->structureOutputSize = sizeof info;
    return kIOReturnSuccess;
}

IOReturn PianoAneControlUserClient::unmap(IOExternalMethodArguments *args)
{
    if (!scalars(args, 1, 0)) return kIOReturnBadArgument;
    Garbage g;
    IOLockLock(gAne.lock);
    const uint32_t result = gAne.core->unmap(fGeneration, args->scalarInput[0], g);
    IOLockUnlock(gAne.lock);
    settle(g);
    return static_cast<IOReturn>(result);
}

IOReturn PianoAneControlUserClient::surfaceLock(IOExternalMethodArguments *args)
{
    if (!scalars(args, 4, 0) || args->scalarInput[1] > UINT32_MAX || args->scalarInput[2] > UINT32_MAX ||
        args->scalarInput[3] > 1) {
        return kIOReturnBadArgument;
    }
    const uint32_t kind = static_cast<uint32_t>(args->scalarInput[1]), options = static_cast<uint32_t>(args->scalarInput[2]);
    const bool lock = args->scalarInput[3];
    LockAccess a;
    IOLockLock(gAne.lock);
    const uint32_t rule = gAne.core->beginLock(fGeneration, args->scalarInput[0], kind, options, lock, a);
    IOLockUnlock(gAne.lock);
    if (rule) return static_cast<IOReturn>(rule);
    IOSurface *surface = static_cast<SurfaceMapping *>(a.handle)->surface;
    uint32_t seed = 0;
    IOReturn result;
    if (kind == kPianoAneLockSurface) {
        result = lock ? ioSurfaceLock(surface, options, &seed) : ioSurfaceUnlock(surface, options, &seed);
    } else {
        result = lock ? ioSurfaceDeviceLock(surface, options) : ioSurfaceDeviceUnlock(surface, options);
    }
    Garbage g;
    IOLockLock(gAne.lock);
    gAne.core->endLock(a, result == kIOReturnSuccess, g);
    IOLockUnlock(gAne.lock);
    settle(g);
    if (args->scalarOutputCount >= 1) {
        args->scalarOutput[0] = seed;
        args->scalarOutputCount = 1;
    }
    return result;
}

IOReturn PianoAneControlUserClient::getStats(IOExternalMethodArguments *args)
{
    if (args->structureOutputDescriptor || args->structureOutputSize < sizeof(PianoAneStats) || !args->structureOutput) {
        return kIOReturnBadArgument;
    }
    auto *stats = static_cast<PianoAneStats *>(IOMallocZeroData(sizeof(PianoAneStats)));
    if (!stats) return kIOReturnNoMemory;
    IOLockLock(gAne.lock);
    gAne.core->stats(*stats);
    IOLockUnlock(gAne.lock);
    memcpy(args->structureOutput, stats, sizeof(PianoAneStats));
    args->structureOutputSize = sizeof(PianoAneStats);
    IOFreeData(stats, sizeof(PianoAneStats));
    return kIOReturnSuccess;
}

// ---- machdep.piano_ane_state: text, one key=value per line, root only (2.7) ----

namespace {

constexpr size_t kStateBytes = 12288;

struct StateText {
    char *buffer;
    size_t used;
    void line(const char *format, ...) __printflike(2, 3)
    {
        if (used >= kStateBytes) return;
        va_list ap;
        va_start(ap, format);
        const int n = vsnprintf(buffer + used, kStateBytes - used, format, ap);
        va_end(ap);
        if (n > 0) used += static_cast<size_t>(n) < kStateBytes - used ? static_cast<size_t>(n) : kStateBytes - used - 1;
    }
};

struct StateSnapshot {
    PianoAneStats stats;
    uint32_t byReason[kPianoAneReasonCount];
    uint64_t generation;
    int32_t helperPid;
    uint32_t aneType;
    uint32_t lastSelector, lastPath, lastReason;
    uint32_t helperOps;
    bool attached, detaching, forwarding, ready;
};

void formatState(StateText &t, const StateSnapshot &s, const PublishState &publish, uint32_t publishedType,
                 const char *publishedArch, bool entryOwned)
{
#define PIANO_ANE_NAME(name) #name,
    static const char *const statNames[] = {PIANO_ANE_STATS(PIANO_ANE_NAME)};
    static const char *const reasonNames[] = {PIANO_ANE_REASONS(PIANO_ANE_NAME)};
#undef PIANO_ANE_NAME
    t.line("version=%u\n", kPianoAneControlVersion);
    t.line("helper_attached=%d\nhelper_pid=%d\nhelper_generation=%llu\nforwarding=%d\nready=%d\nane_type=0x%x\n",
           s.attached, s.helperPid, s.generation, s.forwarding, s.ready, s.aneType);
    t.line("helper_detaching=%d\nhelper_ops=%u\n", s.detaching, s.helperOps);
    t.line("published_ane_type=0x%x\npublished_arch=%s\n", publishedType, publishedArch);
    for (unsigned i = 0; i < kPianoAneStatCount; ++i) t.line("%s=%llu\n", statNames[i], s.stats.values[i]);
    for (unsigned i = 1; i < kPianoAneReasonCount; ++i) t.line("refusals_%s=%u\n", reasonNames[i], s.byReason[i]);
    t.line("last_refusal_selector=%u\nlast_refusal_path=%s\nlast_refusal_reason=%s\n", s.lastSelector,
           s.lastPath == kPianoAnePathDirect ? "direct" : "regular",
           s.lastReason < kPianoAneReasonCount ? reasonNames[s.lastReason] : "?");
    unsigned platformRow = kPublishRowCount;
    for (unsigned i = 0; i < kPublishRowCount; ++i) {
        if (!strcmp(kPublishRows[i].key, "platform-name")) platformRow = i;
    }
    t.line("platform_name_added=%d\n", platformRow < kPublishRowCount && (publish.published & (1u << platformRow)) ? 1 : 0);
    t.line("ane_entry_created=%d\n", entryOwned);
    for (unsigned i = 0; i < kPublishRowCount; ++i) {
        const PublishRow &row = kPublishRows[i];
        t.line("publish_row_%u=node=%s key=%s bytes=%u policy=%s published=%s preexisting=%s\n", i, nodeName(row.node),
               row.key, row.size, policyName(row.policy), publish.published & (1u << i) ? "yes" : "no",
               publish.preexisting & (1u << i) ? "yes" : "no");
    }
}

int readStateSysctl(struct sysctl_oid *, void *, int, struct sysctl_req *req)
{
    if (req->newptr || !kauth_cred_issuser(kauth_cred_get())) return EPERM;
    auto *snapshot = static_cast<StateSnapshot *>(IOMallocZero(sizeof(StateSnapshot)));
    char *buffer = static_cast<char *>(IOMallocZeroData(kStateBytes));
    if (!snapshot || !buffer) {
        if (snapshot) IOFree(snapshot, sizeof(StateSnapshot));
        if (buffer) IOFreeData(buffer, kStateBytes);
        return ENOMEM;
    }
    IOLockLock(gAne.publishLock);
    const PublishState publish = gAne.publish;
    const uint32_t publishedType = gAne.publishedType;
    char arch[kPianoAneArchBytes];
    memcpy(arch, gAne.publishedArch, sizeof arch);
    arch[sizeof arch - 1] = 0;
    const bool entryOwned = gAne.entry;
    IOLockUnlock(gAne.publishLock);
    IOLockLock(gAne.lock);
    KextCore &core = *gAne.core;
    core.stats(snapshot->stats);
    for (unsigned i = 0; i < kPianoAneReasonCount; ++i) snapshot->byReason[i] = core.refusalsByReason(i);
    snapshot->generation = core.generation();
    snapshot->helperPid = core.helperPid();
    snapshot->aneType = core.aneType();
    snapshot->lastSelector = core.lastRefusalSelector();
    snapshot->lastPath = core.lastRefusalPath();
    snapshot->lastReason = core.lastRefusalReason();
    snapshot->attached = core.helperAttached();
    snapshot->detaching = core.helperDetaching();
    snapshot->helperOps = core.helperOps();
    snapshot->forwarding = core.forwarding();
    snapshot->ready = core.ready();
    IOLockUnlock(gAne.lock);
    StateText text{buffer, 0};
    formatState(text, *snapshot, publish, publishedType, arch, entryOwned);
    const int result = SYSCTL_OUT(req, buffer, text.used + 1);
    IOFree(snapshot, sizeof(StateSnapshot));
    IOFreeData(buffer, kStateBytes);
    return result;
}

void registerOid(struct sysctl_oid &oid, const char *name, int kind, int (*handler)(struct sysctl_oid *, void *, int,
                                                                                   struct sysctl_req *),
                 const char *format, const char *description)
{
    // Assigned at run time: the arm64e pointers are signed.
    oid.oid_parent = &sysctl__machdep_children;
    oid.oid_number = OID_AUTO;
    oid.oid_kind = static_cast<int>(static_cast<unsigned>(kind) | CTLFLAG_RD | CTLFLAG_LOCKED | CTLFLAG_OID2);
    oid.oid_name = name;
    oid.oid_handler = handler;
    oid.oid_fmt = format;
    oid.oid_descr = description;
    oid.oid_version = SYSCTL_OID_VERSION;
    sysctl_register_oid(&oid);
}

} // namespace

extern "C" kern_return_t piano_ane_start(kmod_info_t *, void *)
{
    gAne.lock = IOLockAlloc();
    gAne.publishLock = IOLockAlloc();
    gAne.core = static_cast<KextCore *>(IOMallocZero(sizeof(KextCore)));
    gAne.timer = thread_call_allocate_with_options(asyncTimer, nullptr, THREAD_CALL_PRIORITY_KERNEL, THREAD_CALL_OPTIONS_ONCE);
    if (!gAne.lock || !gAne.publishLock || !gAne.core || !gAne.timer) {
        // The services refuse to start without the core (no ANE presented, as without this kext).
        printf("PianoAne: no memory for the transport\n");
        if (gAne.core) IOFree(gAne.core, sizeof(KextCore));
        gAne.core = nullptr;
        return KERN_SUCCESS;
    }
    traceRing = static_cast<TraceRing *>(IOMallocZeroData(sizeof(TraceRing)));   // its initial state is all zero
    registerOid(gAne.traceOid, "piano_ane_trace", CTLTYPE_OPAQUE, readTraceSysctl, "S,PianoAneTrace",
                "Root-only PianoAne method trace");
    registerOid(gAne.stateOid, "piano_ane_state", CTLTYPE_STRING, readStateSysctl, "A", "Root-only PianoAne state");
    return KERN_SUCCESS;
}

extern "C" kern_return_t piano_ane_stop(kmod_info_t *, void *)
{
    if (!gAne.core) return KERN_SUCCESS;
    // Retire the timer under the same lock as armDeadlines. A callback may already be between eventReached
    // and settle. IOSurface retains its listener for outstanding notifications, which now find a stopped core.
    Garbage g;
    IOLockLock(gAne.lock);
    const bool mine = gAne.core->beginStop(g);
    noteForwarding();
    IOSurfaceSharedEventListener *listener = gAne.listener;
    gAne.listener = nullptr;
    thread_call_t timer = gAne.timer;
    gAne.timer = nullptr;
    wake(g);
    IOLockUnlock(gAne.lock);
    if (mine) {
        finishDetach("kext stop", g);
    } else {
        KextCore::drain(g);
        // A racing helper close may already own the sweep.
        IOLockLock(gAne.lock);
        while (gAne.core->helperDetaching()) IOLockSleep(gAne.lock, &gAne.opsEvent, THREAD_UNINT);
        IOLockUnlock(gAne.lock);
    }
    if (listener) asObject(listener)->release();
    sysctl_unregister_oid(&gAne.traceOid);
    sysctl_unregister_oid(&gAne.stateOid);
    if (timer) {
        thread_call_cancel_wait(timer);
        thread_call_free(timer);
    }
    return KERN_SUCCESS;
}
