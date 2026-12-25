#include "PongMacBluetoothSerialABI.h"
#include <IOKit/IOCatalogue.h>
#include <IOKit/IOLib.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOPlatformExpert.h>
#include <kern/clock.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSNumber.h>
#include <mach/kmod.h>
#include <sys/errno.h>
#include <sys/ttycom.h>
#include "qbt_transport.h"

extern kmod_info_t g_kernel_kmod_info;
extern "C" void pong_bluetooth_serial_static_init() asm("__GLOBAL__sub_I_PongMacBluetoothSerial.cpp");

namespace {
constexpr unsigned Capacity = 8192;
constexpr UInt32 Acquired = 0x80000000u, Active = 0x40000000u;
constexpr UInt32 TxEnable = 0x20000000u, TxBusy = 0x10000000u, TxEvent = 0x08000000u;
constexpr UInt32 TxEmpty = 0x04000000u, TxFull = 0x00800000u;
constexpr UInt32 RxEmpty = TxEmpty >> 7, RxFull = TxFull >> 7, RxEvent = TxEvent >> 7;
constexpr UInt32 MutableState = TxEnable | TxEvent | (TxEnable >> 7) | RxEvent | TIOCM_DTR | TIOCM_RTS;
constexpr UInt32 ReadyLines = TIOCM_CAR | TIOCM_DSR;
constexpr UInt32 event(unsigned selector) { return (selector << 2) | 3; }
constexpr UInt32 StartPort = 5, FlushTx = 40, ValidData = 84;

struct Queue {
    uint8_t buffer[Capacity];
    unsigned head, used;

    unsigned push(const uint8_t *data, unsigned count)
    {
        count = IOMin(count, Capacity - used);
        const unsigned tail = (head + used) % Capacity;
        const unsigned first = IOMin(count, Capacity - tail);
        memcpy(buffer + tail, data, first);
        memcpy(buffer, data + first, count - first);
        used += count;
        return count;
    }

    unsigned pop(uint8_t *data, unsigned count)
    {
        count = IOMin(count, used);
        const unsigned first = IOMin(count, Capacity - head);
        memcpy(data, buffer + head, first);
        memcpy(data + first, buffer, count - first);
        head = (head + count) % Capacity;
        used -= count;
        return count;
    }

    void clear() { head = used = 0; }
};

struct {
    IOLock *lock;
    qbt_transport_ops ops;
    Queue rx, tx;
    UInt32 signals, rate, flow, latency;
    int boot;
    bool acquired, active;
} serial{};

class SerialLock {
public:
    SerialLock() { IOLockLock(serial.lock); }
    ~SerialLock() { IOLockUnlock(serial.lock); }
};

void notify() { IOLockWakeup(serial.lock, &serial, false); }
void wakeWorker() { serial.ops.wake(serial.ops.context); }

UInt32 portState()
{
    return serial.signals | (serial.acquired ? Acquired : 0) |
           (serial.active ? Active : 0) | (serial.boot == 0 ? ReadyLines : 0) |
           (!serial.tx.used ? TxEmpty : TxBusy) | (serial.tx.used == Capacity ? TxFull : 0) |
           (!serial.rx.used ? RxEmpty : RxEvent) | (serial.rx.used == Capacity ? RxFull : 0);
}

bool waitChange()
{
    return IOLockSleep(serial.lock, &serial, THREAD_INTERRUPTIBLE) == THREAD_AWAKENED;
}

bool addSerialPersonality()
{
    OSSharedPtr<OSDictionary> personality(IOService::serviceMatching("PongBluetoothSerial"), OSNoRetain);
    OSSharedPtr<OSArray> personalities(OSArray::withCapacity(1), OSNoRetain);
    OSSharedPtr<const OSSymbol> bundle(OSSymbol::withCStringNoCopy("com.apple.iokit.IOSerialFamily"), OSNoRetain);
    OSSharedPtr<const OSSymbol> driver(OSSymbol::withCStringNoCopy("IOSerialBSDClient"), OSNoRetain);
    OSSharedPtr<const OSSymbol> resource(OSSymbol::withCStringNoCopy("IOBSD"), OSNoRetain);
    OSSharedPtr<OSNumber> score(OSNumber::withNumber(1000, 32), OSNoRetain);
    return personality && personalities && bundle && driver && resource && score &&
           personality->setObject("CFBundleIdentifier", bundle.get()) &&
           personality->setObject("IOClass", driver.get()) &&
           personality->setObject("IOResourceMatch", resource.get()) &&
           personality->setObject("IOProbeScore", score.get()) &&
           personalities->setObject(personality.get()) && gIOCatalogue->addDrivers(personalities.get());
}
}

volatile uint32_t qbt_transport_activity[4];

class PongBluetoothSerial final : public IOSerialStreamSync {
    OSDeclareDefaultStructors(PongBluetoothSerial);

public:
    bool attach(IOService *provider) override { return IOService::attach(provider); }

    IOReturn acquirePort(bool sleep) override
    {
        SerialLock lock;
        while (serial.acquired) {
            if (!sleep) return kIOReturnExclusiveAccess;
            if (!waitChange()) return kIOReturnAborted;
        }
        serial.acquired = true;
        __atomic_add_fetch(&qbt_transport_activity[2], 1, __ATOMIC_RELAXED);
        if (serial.boot != 0) {
            const int error = serial.ops.power(serial.ops.context, true);
            if (!error) {
                serial.boot = EINPROGRESS;
                __atomic_add_fetch(&qbt_transport_activity[0], 1, __ATOMIC_RELAXED);
                uint64_t deadline;
                clock_interval_to_deadline(30, NSEC_PER_SEC, &deadline);
                while (serial.boot == EINPROGRESS)
                    if (IOLockSleepDeadline(serial.lock, &serial, deadline, THREAD_INTERRUPTIBLE) != THREAD_AWAKENED)
                        break;
            }
            if (error || serial.boot != 0) {
                serial.acquired = false;
                notify();
                return kIOReturnNotReady;
            }
        }
        notify();
        return kIOReturnSuccess;
    }

    IOReturn releasePort() override
    {
        SerialLock lock;
        if (!serial.acquired) return kIOReturnNotOpen;
        serial.acquired = serial.active = false;
        serial.signals = 0;
        serial.rx.clear();
        serial.tx.clear();
        notify();
        wakeWorker();
        return kIOReturnSuccess;
    }

    IOReturn setState(UInt32 state, UInt32 mask) override
    {
        SerialLock lock;
        mask &= MutableState;
        serial.signals = (serial.signals & ~mask) | (state & mask);
        notify();
        return kIOReturnSuccess;
    }

    UInt32 getState() override
    {
        SerialLock lock;
        return portState();
    }

    IOReturn watchState(UInt32 *state, UInt32 mask) override
    {
        SerialLock lock;
        while (serial.acquired && serial.boot == 0) {
            const UInt32 current = portState();
            if ((~(current ^ *state) & mask) != 0) {
                *state = current;
                return kIOReturnSuccess;
            }
            if (!waitChange()) return kIOReturnAborted;
        }
        return kIOReturnNotOpen;
    }

    UInt32 nextEvent() override
    {
        SerialLock lock;
        return serial.rx.used ? ValidData : 0;
    }

    IOReturn executeEvent(UInt32 selector, UInt32 data) override
    {
        SerialLock lock;
        switch (selector) {
        case StartPort:
            if (data && (!serial.acquired || serial.boot)) return kIOReturnNotReady;
            serial.active = data != 0;
            wakeWorker();
            break;
        case FlushTx: serial.tx.clear(); break;
        case event(11): serial.rx.clear(); wakeWorker(); break;
        case event(12):
            if (!data) return kIOReturnBadArgument;
            serial.rate = data;
            __atomic_add_fetch(&qbt_transport_activity[3], 1, __ATOMIC_RELAXED);
            break;
        case event(14): if (data != 16) return kIOReturnUnsupported; break;
        case event(16): if (data != 1) return kIOReturnUnsupported; break;
        case event(60): if (data != 2) return kIOReturnUnsupported; break;
        case event(19): serial.latency = data; break;
        case event(20): serial.flow = data; break;
        case event(28):
        case (59u << 2) | 1:
        case (58u << 2) | 1:
        case (57u << 2) | 1:
            break;
        case (62u << 2) | 1:
            if (data) return kIOReturnUnsupported;
            break;
        default: return kIOReturnUnsupported;
        }
        notify();
        return kIOReturnSuccess;
    }

    IOReturn requestEvent(UInt32 selector, UInt32 *data) override
    {
        SerialLock lock;
        switch (selector) {
        case StartPort: *data = serial.active; break;
        case event(2):
        case event(3): *data = Capacity; break;
        case event(8): *data = Capacity - serial.tx.used; break;
        case event(9): *data = serial.rx.used; break;
        case event(12):
        case event(13): *data = serial.rate; break;
        case event(14):
        case event(15): *data = 16; break;
        case event(16):
        case event(17): *data = 1; break;
        case event(19): *data = serial.latency; break;
        case event(20): *data = serial.flow; break;
        case event(60):
        case event(61): *data = 2; break;
        default: return kIOReturnUnsupported;
        }
        return kIOReturnSuccess;
    }

    IOReturn enqueueEvent(UInt32 selector, UInt32 data, bool) override
    {
        return executeEvent(selector, data);
    }

    IOReturn dequeueEvent(UInt32 *selector, UInt32 *data, bool sleep) override
    {
        SerialLock lock;
        while (sleep && serial.active && !serial.rx.used)
            if (!waitChange()) return kIOReturnAborted;
        *selector = serial.rx.used ? ValidData | 1 : 0;
        uint8_t byte = 0;
        if (serial.rx.pop(&byte, 1)) {
            notify();
            wakeWorker();
        }
        *data = byte;
        return kIOReturnSuccess;
    }

    IOReturn enqueueData(UInt8 *buffer, UInt32 size, UInt32 *count, bool sleep) override
    {
        SerialLock lock;
        *count = 0;
        while (serial.active && serial.boot == 0) {
            const unsigned copied = serial.tx.push(buffer + *count, size - *count);
            if (copied) {
                *count += copied;
                notify();
                wakeWorker();
            }
            if (!sleep || *count == size) return kIOReturnSuccess;
            if (!waitChange()) return kIOReturnAborted;
        }
        return kIOReturnNotOpen;
    }

    IOReturn dequeueData(UInt8 *buffer, UInt32 size, UInt32 *count, UInt32 minimum) override
    {
        SerialLock lock;
        *count = 0;
        while (serial.active && serial.boot == 0) {
            const unsigned copied = serial.rx.pop(buffer + *count, size - *count);
            if (copied) {
                *count += copied;
                notify();
                wakeWorker();
            }
            if (*count >= IOMin(minimum, size)) return kIOReturnSuccess;
            if (!waitChange()) return kIOReturnAborted;
        }
        return kIOReturnNotOpen;
    }
};

OSDefineMetaClassAndStructors(PongBluetoothSerial, IOSerialStreamSync)

bool pong_bluetooth_publish_serial(IOService *provider)
{
    static bool registered;
    static PongBluetoothSerial *port;
    if (port) return true;
    if (!registered) {
        if (OSKextLoadKextWithIdentifier("com.apple.iokit.IOSerialFamily") != kOSReturnSuccess) return false;
        OSSharedPtr<const OSSymbol> name(OSSymbol::withCStringNoCopy("IOSerialStreamSync"), OSNoRetain);
        const auto *parent = name ? OSMetaClass::getMetaClassWithName(name.get()) : nullptr;
        if (!parent || parent->getClassSize() != sizeof(IOSerialStreamSync)) return false;
        void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
        if (!registration) return false;
        pong_bluetooth_serial_static_init();
        if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess) return false;
        if (!addSerialPersonality()) return false;
        registered = true;
    }
    OSSharedPtr<PongBluetoothSerial> service(OSTypeAlloc(PongBluetoothSerial), OSNoRetain);
    if (!service || !service->IOService::init() ||
        !service->setProperty("IOTTYBaseName", "BLTH") ||
        !service->setProperty("IOSerialBSDClientType", "IORS232SerialStream") ||
        !service->attach(provider)) return false;
    service->setName("bluetooth-uart");
    port = service.detach();
    port->registerService();
    IOLog("Pong Bluetooth: native IOSerialStreamSync published for BLTH\n");
    return true;
}

int qbt_transport_init(const qbt_transport_ops *ops)
{
    if (!ops || !ops->wake || !ops->power) return EINVAL;
    serial.lock = IOLockAlloc();
    if (!serial.lock) return ENOMEM;
    serial.ops = *ops;
    serial.boot = EINPROGRESS;
    return 0;
}

void qbt_transport_power_result(bool enabled, int error, const char *, uint32_t baud)
{
    SerialLock lock;
    serial.boot = error ? error : enabled ? 0 : ENETDOWN;
    if (!serial.boot) serial.rate = baud * 2;
    else {
        serial.active = false;
        serial.rx.clear();
        serial.tx.clear();
    }
    notify();
}

uint32_t qbt_transport_receive(const uint8_t *data, uint32_t count)
{
    SerialLock lock;
    if (!serial.active || serial.boot != 0) return count;
    const auto copied = serial.rx.push(data, count);
    if (copied) notify();
    return copied;
}

uint32_t qbt_transport_tx_take(uint8_t *data, uint32_t maximum)
{
    SerialLock lock;
    if (!serial.active || serial.boot != 0) return 0;
    const auto copied = serial.tx.pop(data, maximum);
    if (copied) notify();
    return copied;
}

uint32_t qbt_transport_tx_pending()
{
    SerialLock lock;
    return serial.tx.used;
}

bool qbt_transport_active()
{
    SerialLock lock;
    return serial.active && serial.boot == 0;
}
