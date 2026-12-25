#include <mach/vm_param.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/c++/OSData.h>
#include <pexpert/device_tree.h>
#include <pexpert/pexpert.h>
#include <sys/errno.h>
#include <sys/proc.h>
#include <sys/vnode.h>
#include "../drivers/PongPower/PongPlatformResources.h"
#include "QcomRpmh.h"
#include "SmmuBypass.h"
#include "qbt.h"
#include "qbt_geni.h"
#include "qbt_geni_regs.h"
#include "qbt_transport.h"

extern "C" IOReturn armcpu_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *);
extern "C" IOReturn armcpu_spi_mask(uint32_t, bool);
extern "C" int qbt_command(qbt *, uint16_t, const void *, unsigned, uint8_t, uint8_t *, size_t *);
extern "C" void proc_iterate(unsigned, int (*)(proc_t, void *), void *, int (*)(proc_t, void *), void *);
bool pong_macos_expand_boot_firmware(const uint8_t *, unsigned, uint8_t *, uint32_t);

namespace {
constexpr unsigned uartIrq = 32 + 0x24b;
constexpr unsigned uartStream = 0x483;
constexpr unsigned uartBaud = 3000000;
constexpr char ttyPath[] = "/dev/cu.BLTH";
constexpr unsigned btEnable = 81, swCtrl = 82, wlanEnable = 80, xoClock = 204;
constexpr uint32_t gpioOutput = 1u << 9;
constexpr uint32_t gccQupVote = 0x62010, gccQupRoot = 0x2e618;
constexpr uint32_t uartClockMask = (1u << 9) | 15;
constexpr size_t dmaBytes = QBT_GENI_TX_SIZE + QBT_GENI_RX_COUNT * QBT_GENI_RX_SIZE;

struct FirmwareEntry {
    char name[32];
    uint32_t offset, length;
};

struct Region {
    IOMemoryMap *mapping;
    volatile uint32_t *registers;

    bool open(uint64_t base, size_t bytes)
    {
        if (mapping) return true;
        auto memory = IODeviceMemory::withRange(base, bytes);
        if (!memory) return false;
        mapping = memory->map(kIOMapAnywhere | kIOMapInhibitCache);
        memory->release();
        if (mapping) registers = reinterpret_cast<volatile uint32_t *>(mapping->getVirtualAddress());
        return mapping != nullptr;
    }

    uint32_t read(unsigned offset) const
    {
        const auto value = registers[offset / 4];
        __asm__ volatile("dmb oshld" ::: "memory");
        return value;
    }

    void write(unsigned offset, uint32_t value) const
    {
        registers[offset / 4] = value;
        __asm__ volatile("dsb oshst" ::: "memory");
    }
};

struct {
    Region gcc, wrapper, uart, tlmm, smmu, commandDb;
    IOBufferMemoryDescriptor *dma;
    uint64_t dmaAddress;
    IOService *identity;
    qbt *core;
    qbt_geni engine;
    const uint8_t *firmwareData;
    unsigned firmwareCount;
    unsigned samples;
    uint32_t pending, request;
    bool irqAttached, clocked, uartReady, asserted, railsReady, powered, active;
    const char *stage;
    uint8_t address[6];
} radio;

uint64_t now(void *)
{
    uint64_t ns;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns;
}

void wake(void *)
{
    __atomic_store_n(&radio.pending, 1, __ATOMIC_RELEASE);
    thread_wakeup(&radio.pending);
}

void waitUntil(void *, uint64_t deadline)
{
    if (__atomic_exchange_n(&radio.pending, 0, __ATOMIC_ACQ_REL)) return;
    if (deadline == UINT64_MAX) {
        assert_wait(&radio.pending, THREAD_UNINT);
    } else {
        uint64_t absolute;
        nanoseconds_to_absolutetime(deadline, &absolute);
        assert_wait_deadline(&radio.pending, THREAD_UNINT, absolute);
    }
    if (__atomic_exchange_n(&radio.pending, 0, __ATOMIC_ACQ_REL))
        clear_wait(current_thread(), THREAD_AWAKENED);
    else
        thread_block(THREAD_CONTINUE_NULL);
}

bool waitRegister(const Region &region, unsigned offset, uint32_t mask, uint32_t value)
{
    for (unsigned attempt = 0; attempt < 2000; ++attempt) {
        if ((region.read(offset) & mask) == value) return true;
        IODelay(1);
    }
    return false;
}

void gpio(unsigned pin, uint32_t config, int output = -1)
{
    const unsigned offset = pin * 0x1000;
    const uint32_t old = radio.tlmm.read(offset);
    config |= old & ~0x3ffu;
    if (old & (1u << 11)) config |= 1u << 12;
    if (output >= 0) radio.tlmm.write(offset + 4, output ? 2 : 0);
    radio.tlmm.write(offset, config);
    if (output >= 0) radio.tlmm.write(offset + 4, output ? 2 : 0);
}

unsigned gpioValue(unsigned pin) { return radio.tlmm.read(pin * 0x1000 + 4) & 1; }
void barrier(void *) { __asm__ volatile("dsb sy" ::: "memory"); }

bool powerRails()
{
    if (radio.railsReady) return true;
    constexpr size_t bytes = 0x20000;
    if (!radio.commandDb.open(0x80860000, bytes)) return false;
    auto copy = static_cast<uint8_t *>(IOMallocData(bytes));
    if (!copy) return false;
    for (unsigned offset = 0; offset < bytes; offset += sizeof(uint32_t)) {
        const uint32_t value = radio.commandDb.read(offset);
        memcpy(copy + offset, &value, sizeof(value));
    }
    constexpr struct {const char *name; unsigned mv;} supplies[] = {
        {"smpb10", 1800}, {"smpb11", 966}, {"smpc1", 1900},
        {"smpb12", 1350}, {"ldoe7", 2800}, {"smpe3", 2200},
    };
    QcomRpmhResource resource{};
    bool ready = true;
    for (const auto &supply : supplies) {
        if (qcom_cmd_db_find(copy, bytes, supply.name, &resource) ||
            !pong_rpmh_vote(resource.address + 8, 7) ||
            !pong_rpmh_vote(resource.address, supply.mv) ||
            !pong_rpmh_vote(resource.address + 4, 1)) {
            IOLog("Pong Bluetooth: RPMh request failed for %s\n", supply.name);
            ready = false;
            break;
        }
    }
    radio.railsReady = ready && !qcom_cmd_db_find(copy, bytes, "xo.lvl", &resource) &&
        pong_rpmh_vote(resource.address, 3);
    IOFreeData(copy, bytes);
    return radio.railsReady;
}

int enableController()
{
    if (!pong_wcn_xo_lock()) return -ENOMEM;
    gpio(btEnable, gpioOutput | 1, 0);
    IOSleep(50);
    if (!gpioValue(wlanEnable)) IOSleep(100);
    gpio(xoClock, gpioOutput, 1);
    IODelay(200);
    gpio(btEnable, gpioOutput | 1, 1);
    radio.asserted = true;
    IOSleep(5);
    gpio(xoClock, gpioOutput, 0);
    pong_wcn_xo_unlock();
    IOSleep(60);
    IOLog("Pong Bluetooth: BT_EN=%u SW_CTRL=%u WLAN_EN=%u\n",
          gpioValue(btEnable), gpioValue(swCtrl), gpioValue(wlanEnable));
    return gpioValue(btEnable) && gpioValue(swCtrl) ? 0 : -ENXIO;
}

unsigned setClockSource(unsigned baud)
{
    unsigned numerator, denominator, source;
    if (baud == 115200) {
        numerator = 384;
        denominator = 15625;
        source = 7372800;
    } else if (baud == uartBaud) {
        numerator = radio.samples == 16 ? 4 : 8;
        denominator = 25;
        source = radio.samples * uartBaud;
    } else {
        return 0;
    }
    radio.gcc.write(gccQupRoot + 8, numerator);
    radio.gcc.write(gccQupRoot + 12, ~(denominator - numerator) & 0xffffu);
    radio.gcc.write(gccQupRoot + 16, ~denominator & 0xffffu);
    const unsigned cfg = (radio.gcc.read(gccQupRoot + 4) & ~0x371fu) | (2u << 12) | (6u << 8) | 1u;
    radio.gcc.write(gccQupRoot + 4, cfg);
    radio.gcc.write(gccQupRoot, radio.gcc.read(gccQupRoot) | 1);
    return waitRegister(radio.gcc, gccQupRoot, 1, 0) ? source : 0;
}

bool startClocks()
{
    radio.gcc.write(0x62018, radio.gcc.read(0x62018) | 1);
    const uint64_t deadline = now(nullptr) + 100000000;
    while (!(radio.gcc.read(0) & (1u << 31)) && now(nullptr) < deadline) IOSleep(1);
    if (!(radio.gcc.read(0) & (1u << 31)) || !setClockSource(115200)) {
        IOLog("Pong Bluetooth: GPLL0/SE5 root unavailable PLL=%#x CMD=%#x CFG=%#x\n",
              radio.gcc.read(0), radio.gcc.read(gccQupRoot), radio.gcc.read(gccQupRoot + 4));
        return false;
    }
    radio.gcc.write(gccQupVote, radio.gcc.read(gccQupVote) | uartClockMask);
    constexpr unsigned branches[] = {0x2e004, 0x2e008, 0x2e610};
    for (unsigned branch : branches) {
        for (unsigned attempt = 0; ; ++attempt) {
            const uint32_t state = radio.gcc.read(branch);
            if (!(state & (1u << 31)) || ((state >> 28) & 7) == 2 ||
                (branch != 0x2e610 && (state & 2))) break;
            if (attempt == 100) {
                IOLog("Pong Bluetooth: branch %#x did not start, CBCR=%#x vote=%#x\n",
                      branch, state, radio.gcc.read(gccQupVote));
                return false;
            }
            IOSleep(1);
        }
    }
    radio.clocked = true;
    return true;
}

int setRate(unsigned baud)
{
    const unsigned source = setClockSource(baud);
    if (!source) return -ETIMEDOUT;
    return qbt_geni_set_rate(&radio.engine, baud, source, radio.samples);
}

uint32_t regionRead(void *region, unsigned offset) { return static_cast<Region *>(region)->read(offset); }
void regionWrite(void *region, unsigned offset, uint32_t value) { static_cast<Region *>(region)->write(offset, value); }

bool mapDma()
{
    if (radio.dmaAddress) return true;
    if (!radio.smmu.open(0x15000000, 0xd0000)) return false;
    if (!radio.dma) {
        const IOOptionBits options = IOOptionBits(kIODirectionInOut) |
            IOOptionBits(kIOMemoryPhysicallyContiguous) | IOOptionBits(kIOMemoryMapperNone);
        radio.dma = IOBufferMemoryDescriptor::inTaskWithOptions(kernel_task, options, dmaBytes, PAGE_SIZE);
    }
    if (!radio.dma) return false;
    IOByteCount length = 0;
    const uint64_t address = radio.dma->getPhysicalSegment(0, &length, kIOMemoryMapperNone);
    if (!address || length < dmaBytes || !pong_smmu_lease_lock()) return false;
    const smmu_io io{&radio.smmu, regionRead, regionWrite};
    const smmu_plan plan = smmu_plan_bypass(&io, uartStream, address, dmaBytes);
    const char *error = smmu_configure_bypass(&io, &plan, uartStream);
    pong_smmu_lease_unlock();
    if (error) {
        IOLog("Pong Bluetooth: QUP2 SID %#x slot=%u bank=%u: %s\n", uartStream, plan.slot, plan.bank, error);
        return false;
    }
    radio.dmaAddress = address;
    IOLog("Pong Bluetooth: QUP2 SID %#x slot=%u bank=%u\n", uartStream, plan.slot, plan.bank);
    return true;
}

void syncDma(void *, const qbt_dma_buffer *buffer, size_t bytes, bool device, bool tx)
{
    if (bytes && (device || !tx)) {
        uint64_t ctr;
        __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
        const size_t line = 4u << ((ctr >> 16) & 15);
        const uintptr_t start = reinterpret_cast<uintptr_t>(buffer->bytes);
        for (uintptr_t addr = start & ~(line - 1); addr < start + bytes; addr += line) {
            if (tx) __asm__ volatile("dc cvac, %0" :: "r"(addr) : "memory");
            else if (device) __asm__ volatile("dc civac, %0" :: "r"(addr) : "memory");
            else __asm__ volatile("dc ivac, %0" :: "r"(addr) : "memory");
        }
    }
    barrier(nullptr);
}

void maskIrq(void *, bool masked)
{
    if (radio.irqAttached) (void)armcpu_spi_mask(uartIrq, masked);
}
void interrupt(void *) { qbt_geni_irq(&radio.engine); }
size_t received(void *, const uint8_t *data, size_t bytes) { return qbt_receive(radio.core, data, bytes); }

bool stopUart()
{
    maskIrq(nullptr, true);
    radio.uart.write(G_IRQ_EN, 0);
    if (radio.uart.read(G_STATUS) & (G_M_ACTIVE | G_S_ACTIVE)) {
        radio.uart.write(G_M_CTRL, G_ABORT);
        radio.uart.write(G_S_CTRL, G_ABORT);
        if (!waitRegister(radio.uart, G_STATUS, G_M_ACTIVE | G_S_ACTIVE, 0)) return false;
    }
    if (radio.uart.read(0xe40) & 3) {
        radio.uart.write(0xc58, 1);
        radio.uart.write(G_RX_RESET, 1);
        if (!waitRegister(radio.uart, 0xe40, 3, 0)) return false;
    }
    radio.engine.state = QBT_GENI_OFF;
    return true;
}

int prepareUart()
{
    const unsigned version = radio.wrapper.read(4);
    const unsigned firmware = radio.uart.read(G_FW_REV);
    radio.samples = version >= 0x20050000 ? 16 : 32;
    IOLog("Pong Bluetooth: GENI wrapper=%#x firmware=%#x oversampling=%u\n", version, firmware, radio.samples);
    if (!version || ((firmware >> 8) & 255) != 2) return -ENXIO;
    radio.uartReady = true;
    if (!stopUart()) return -EBUSY;
    auto memory = static_cast<uint8_t *>(radio.dma->getBytesNoCopy());
    qbt_dma_buffer tx{memory, radio.dmaAddress, QBT_GENI_TX_SIZE};
    qbt_dma_buffer rx[QBT_GENI_RX_COUNT];
    for (unsigned index = 0; index < QBT_GENI_RX_COUNT; ++index) {
        const size_t offset = QBT_GENI_TX_SIZE + index * QBT_GENI_RX_SIZE;
        rx[index] = {memory + offset, radio.dmaAddress + offset, QBT_GENI_RX_SIZE};
    }
    const qbt_geni_ops ops{&radio.uart, regionRead, regionWrite, barrier, syncDma, now, maskIrq, wake, received};
    int error = qbt_geni_prepare(&radio.engine, &ops, &tx, rx);
    if (!error) error = setRate(115200);
    if (!error && !radio.irqAttached) {
        if (armcpu_spi_attach(uartIrq, false, interrupt, nullptr, nullptr, nullptr)) return -EIO;
        radio.irqAttached = true;
        maskIrq(nullptr, true);
    }
    return error;
}

void pump(void *)
{
    if (qbt_geni_service(&radio.engine)) wake(nullptr);
    if (radio.engine.state == QBT_GENI_FAILED) qbt_fail(radio.core, radio.engine.error);
}

int quiesce()
{
    const uint64_t deadline = now(nullptr) + 40000000;
    do {
        const int error = qbt_geni_quiesce(&radio.engine);
        if (error != -EINPROGRESS && error != -EBUSY) return error;
        pump(nullptr);
        const uint64_t next = qbt_geni_deadline(&radio.engine);
        if (radio.engine.state == QBT_GENI_STOPPED) return 0;
        waitUntil(nullptr, IOMin(next, IOMin(deadline, now(nullptr) + 1000000)));
    } while (now(nullptr) < deadline);
    return -ETIMEDOUT;
}

int changeRate(void *, uint32_t baud)
{
    int error = quiesce();
    if (!error) error = setRate(baud);
    if (!error) error = qbt_geni_resume(&radio.engine);
    return error;
}

size_t send(void *, const uint8_t *data, size_t bytes) { return qbt_geni_write(&radio.engine, data, bytes); }
bool drained(void *) { return qbt_geni_drained(&radio.engine); }
int flow(void *, bool enabled) { qbt_geni_set_flow(&radio.engine, enabled); return 0; }
int clockVote(void *, bool enabled) { return enabled ? 0 : -EOPNOTSUPP; }
void *allocate(void *, size_t bytes) { return IOMallocData(bytes); }
void release(void *, void *data, size_t bytes) { IOFreeData(data, bytes); }
size_t receiveNative(void *, const uint8_t *data, size_t bytes) { return qbt_transport_receive(data, static_cast<uint32_t>(bytes)); }
void log(void *, int, const char *line) { IOLog("Pong Bluetooth: %s\n", line); }
void firmwarePut(void *, const uint8_t *, size_t) {}

unsigned validateFirmware(const uint8_t *bytes, uint32_t length)
{
    if (length < 8 || memcmp(bytes, "PBT1", 4)) return 0;
    uint32_t count;
    memcpy(&count, bytes + 4, sizeof(count));
    if (!count || count > 128 || count > (length - 8) / sizeof(FirmwareEntry)) return 0;
    const auto directory = reinterpret_cast<const FirmwareEntry *>(bytes + 8);
    size_t end = 8 + count * sizeof(FirmwareEntry);
    for (unsigned index = 0; index < count; ++index) {
        const auto &entry = directory[index];
        if (!entry.name[0] || !memchr(entry.name, 0, sizeof(entry.name)) ||
            entry.offset != end || !entry.length || entry.length > length - end) return 0;
        end += entry.length;
    }
    return end == length ? count : 0;
}

bool findFirmware()
{
    if (radio.firmwareData) return true;
    constexpr unsigned limit = 2 * 1024 * 1024;
    DTEntry node;
    const void *property;
    unsigned length;
    if (SecureDTLookupEntry(nullptr, "/chosen/boot-payload", &node) != kSuccess ||
        SecureDTGetProperty(node, "pong-bluetooth", &property, &length) != kSuccess ||
        length <= 8 || length > limit || memcmp(property, "PBTZ", 4)) return false;
    const auto packed = static_cast<const uint8_t *>(property);
    uint32_t rawLength;
    memcpy(&rawLength, packed + 4, sizeof(rawLength));
    if (rawLength < 8 || rawLength > limit) return false;
    auto bytes = static_cast<uint8_t *>(IOMallocData(rawLength));
    if (!bytes) return false;
    const unsigned count = pong_macos_expand_boot_firmware(packed + 8, length - 8, bytes, rawLength) ?
        validateFirmware(bytes, rawLength) : 0;
    if (!count) {
        IOFreeData(bytes, rawLength);
        return false;
    }
    radio.firmwareData = bytes;
    radio.firmwareCount = count;
    IOLog("Pong Bluetooth: loaded %u HSP firmware files from the boot device tree\n", count);
    return true;
}

int firmware(void *, const char *name, const uint8_t **data, size_t *bytes)
{
    if (strncmp(name, "qca/", 4)) return -ENOENT;
    name += 4;
    if (!strncmp(name, "wcnhpnv", 7)) name += 3;
    char boardName[32];
    if (const char *suffix = strchr(name, '.')) {
        if (!strcmp(suffix, ".b301") || !strcmp(suffix, ".b302")) {
            snprintf(boardName, sizeof(boardName), "%.*s.%s", int(suffix - name), name, suffix + 2);
            name = boardName;
        }
    }
    const auto directory = reinterpret_cast<const FirmwareEntry *>(radio.firmwareData + 8);
    for (unsigned index = 0; index < radio.firmwareCount; ++index) {
        const auto &entry = directory[index];
        if (!strcmp(entry.name, name)) {
            *data = radio.firmwareData + entry.offset;
            *bytes = entry.length;
            IOLog("Pong Bluetooth: board firmware %s, %lu bytes\n", name, (unsigned long)*bytes);
            return 0;
        }
    }
    return -ENOENT;
}

bool installationAddress()
{
    OSSharedPtr<IORegistryEntry> chosen(IORegistryEntry::fromPath("/chosen", gIODTPlane), OSNoRetain);
    auto id = chosen ? OSDynamicCast(OSData, chosen->getProperty("unique-chip-id")) : nullptr;
    if (!id || id->getLength() < 8) return false;
    const uint8_t *seed = static_cast<const uint8_t *>(id->getBytesNoCopy());
    uint64_t hash = 0xcbf29ce484222325ULL;
    for (const char value : "unixnu-bluetooth") {
        if (value) hash = (hash ^ uint8_t(value)) * 0x100000001b3ULL;
    }
    bool nonzero = false;
    for (unsigned index = 0; index < id->getLength(); ++index) {
        nonzero |= seed[index] != 0;
        hash = (hash ^ seed[index]) * 0x100000001b3ULL;
    }
    if (!nonzero) return false;
    for (unsigned index = 0; index < sizeof(radio.address); ++index) radio.address[index] = uint8_t(hash >> (index * 8));
    radio.address[0] = (radio.address[0] & 0xfe) | 2;
    return true;
}

bool publish()
{
    OSSharedPtr<IORegistryEntry> chosen(IORegistryEntry::fromPath("/chosen", gIODTPlane), OSNoRetain);
    OSSharedPtr<IORegistryEntry> node(IORegistryEntry::fromPath("/arm-io/bluetooth", gIODTPlane), OSNoRetain);
    const unsigned encoding = 1;
    if (!chosen || !node || !node->setProperty("local-mac-address", radio.address, sizeof(radio.address)) ||
        !chosen->setProperty("mac-address-bluetooth0", radio.address, sizeof(radio.address))) return false;
    if (radio.identity) return true;
    OSSharedPtr<IOService> service(OSTypeAlloc(IOService), OSNoRetain);
    OSSharedPtr<OSData> encodingData(OSData::withBytes(&encoding, sizeof(encoding)), OSNoRetain);
    OSSharedPtr<OSData> speedData(OSData::withBytes(&uartBaud, sizeof(uartBaud)), OSNoRetain);
    auto provider = IOService::getPlatform();
    if (!service || !provider || !encodingData || !speedData || !service->init()) return false;
    service->setName("bluetooth");
    if (!service->setProperty("device_type", "bluetooth") ||
        !service->setProperty("transport-encoding", encodingData.get()) ||
        !service->setProperty("transport-speed", speedData.get()) ||
        !service->setProperty("local-mac-address", radio.address, sizeof(radio.address)) ||
        !service->attach(provider)) return false;
    radio.identity = service.detach();
    radio.identity->registerService();
    return true;
}

int startController()
{
    if (radio.powered) return 0;
    radio.stage = "firmware handoff";
    if (!findFirmware()) return -ENOENT;
    radio.stage = "board resources";
    if (!radio.gcc.open(0x100000, 0xa0000) || !radio.tlmm.open(0xf100000, 0xd0000) ||
        !radio.wrapper.open(0x8c0000, 0x2000) || !radio.uart.open(0x894000, 0x4000) ||
        !installationAddress()) return -ENXIO;
    radio.stage = "shared power";
    if (!powerRails()) return -EIO;
    radio.stage = "QUP2 clock";
    if (!radio.clocked && !startClocks()) return -EIO;
    radio.stage = "QUP2 DMA";
    if (!mapDma()) return -EIO;
    radio.stage = "GENI UART setup";
    int error = prepareUart();
    if (error) return error;
    gpio(swCtrl, 0);
    gpio(76, 0); gpio(77, 1); gpio(78, 3); gpio(79, 1);
    radio.stage = "BT_EN and SW_CTRL";
    error = enableController();
    if (error) return error;
    gpio(76, 4); gpio(77, 5); gpio(78, 7); gpio(79, 5);
    radio.stage = "HSP boot";
    error = qbt_geni_start(&radio.engine);
    if (!error) error = qbt_boot(radio.core, uartBaud, radio.address);
    if (error) return error;
    radio.stage = "native identity";
    if (!publish()) return -EIO;
    radio.powered = true;
    return 0;
}

void stopController()
{
    if (radio.powered) {
        qbt_set_service(radio.core, false);
        (void)qbt_shutdown(radio.core);
        (void)quiesce();
    }
    radio.active = radio.powered = false;
    if (radio.asserted) {
        gpio(btEnable, gpioOutput | 1, 0);
        radio.asserted = false;
    }
    if (radio.uartReady && !stopUart())
        IOLog("Pong Bluetooth: GENI did not retire, DMA retained\n");
}

void result(bool enabled, int error)
{
    qbt_info info{};
    qbt_get_info(radio.core, &info);
    if (error) {
        IOLog("Pong Bluetooth FAIL: %s error=%d product=%#x soc=%#x rom=%#x tx=%llu rx=%llu irq=%llu status=%#x/%#x/%#x/%#x\n",
              radio.stage, error, info.product, info.soc, info.rom, radio.engine.stats.tx_bytes,
              radio.engine.stats.rx_bytes, radio.engine.stats.interrupts, radio.engine.fault_irq[0],
              radio.engine.fault_irq[1], radio.engine.fault_irq[2], radio.engine.fault_irq[3]);
        stopController();
    } else if (enabled) {
        IOLog("Pong Bluetooth PASS: HSP controller and H4 ready, ROM=%#x firmware=%s\n", info.rom, info.firmware);
    }
    qbt_transport_power_result(enabled, error < 0 ? -error : error, info.firmware, info.baud);
}

int requestPower(void *, bool enabled)
{
    uint32_t empty = 0;
    if (!__atomic_compare_exchange_n(&radio.request, &empty, enabled ? 1 : 2, false,
                                      __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return EBUSY;
    wake(nullptr);
    return 0;
}

int hciStatus(uint16_t opcode, const uint8_t *parameters, unsigned size)
{
    uint8_t status = 0xff;
    size_t length = sizeof(status);
    const int error = qbt_command(radio.core, opcode, parameters, size, 0, &status, &length);
    if (error) return error;
    return length == 1 ? status : -EIO;
}

void probePassiveScan()
{
    const uint8_t eventMask[] = {0xff, 0xff, 0xfb, 0xff, 0x07, 0xf8, 0xbf, 0x3d};
    const uint8_t leMask[] = {0x1f, 0x10, 0, 0, 0, 0, 0, 0};
    const uint8_t parameters[] = {0, 0, 1, 0, 0x60, 0, 0x30, 0};
    const uint8_t enable[] = {1, 0, 0, 0, 0, 0};
    const uint8_t disable[] = {0, 0, 0, 0, 0, 0};
    qbt_stats before{}, after{};
    qbt_get_stats(radio.core, &before);
    qbt_set_service(radio.core, true);
    const int events = hciStatus(0x0c01, eventMask, sizeof(eventMask));
    const int le = events ? -ECANCELED : hciStatus(0x2001, leMask, sizeof(leMask));
    const int settings = le ? -ECANCELED : hciStatus(0x2041, parameters, sizeof(parameters));
    const int scan = settings ? -ECANCELED : hciStatus(0x2042, enable, sizeof(enable));
    int stop = -ECANCELED;
    if (!scan) {
        const uint64_t end = now(nullptr) + 1500000000;
        while (now(nullptr) < end) {
            pump(nullptr);
            qbt_step(radio.core);
            const uint64_t next = IOMin(qbt_deadline(radio.core), qbt_geni_deadline(&radio.engine));
            waitUntil(nullptr, IOMin(end, next ? next : now(nullptr) + 1000000));
        }
        stop = hciStatus(0x2042, disable, sizeof(disable));
    }
    qbt_get_stats(radio.core, &after);
    qbt_set_service(radio.core, false);
    const auto reports = after.discovery.le_extended_reports - before.discovery.le_extended_reports;
    IOLog("Pong Bluetooth scan probe %s: event=%d LE=%d parameters=%d scan=%d stop=%d reports=%u\n",
          !scan && !stop && reports ? "PASS" : "FAIL", events, le, settings, scan, stop, reports);
}

int pathStatus(const char *path)
{
    vnode_t vnode = nullptr;
    const int error = vnode_lookup(path, 0, &vnode, vfs_context_kernel());
    if (!error) vnode_put(vnode);
    return error;
}

int nativeBluetoothProcess(proc_t process, void *context)
{
    auto *pids = static_cast<int *>(context);
    const int pid = proc_pid(process);
    char name[32] = {};
    proc_name(pid, name, sizeof(name));
    if (!strcmp(name, "bluetoothd")) pids[0] = pid;
    if (!strcmp(name, "BlueTool")) pids[1] = pid;
    return 0;
}

void worker(void *, wait_result_t)
{
    thread_set_thread_name(current_thread(), "pong-bluetooth");
    OSSharedPtr<OSDictionary> matching(IOService::resourceMatching("IOBSD"), OSNoRetain);
    OSSharedPtr<IOService> ready(matching ? IOService::waitForMatchingService(matching.get(), 60000000000ULL) :
                                          nullptr, OSNoRetain);
    if (!ready)
        IOLog("Pong Bluetooth WARN: IOBSD resource unavailable before transport init\n");
    const qbt_platform platform{nullptr, allocate, release, now, send, drained, changeRate, flow,
                               clockVote, pump, waitUntil, receiveNative, firmware, firmwarePut, log, nullptr};
    const qbt_transport_ops transport{nullptr, wake, requestPower};
    radio.core = qbt_create(&platform);
    if (!radio.core || qbt_transport_init(&transport)) {
        IOLog("Pong Bluetooth FAIL: H4 transport initialization\n");
        return;
    }
    int startup = startController();
    unsigned scanProbe = 0;
    PE_parse_boot_argn("pong_bluetooth_scan_probe", &scanProbe, sizeof(scanProbe));
    if (!startup && scanProbe == 1) {
        probePassiveScan();
        stopController();
        startup = startController();
    }
    {
        qbt_info info{};
        qbt_get_info(radio.core, &info);
        qbt_transport_boot_result(startup < 0 ? -startup : startup, info.firmware, info.baud);
    }
    result(true, startup);
    unsigned checks = 0;
    uint64_t checkAt = now(nullptr) + 30000000000ULL;
    uint64_t closeAt = 0;
    unsigned discoveryReports = 0;
    qbt_discovery_stats previousDiscovery{};
    for (;;) {
        const uint32_t request = __atomic_exchange_n(&radio.request, 0, __ATOMIC_ACQ_REL);
        if (request) closeAt = 0;
        if (request == 1) result(true, startController());
        if (request == 2) {
            stopController();
            result(false, 0);
        }
        if (checks < 3 && now(nullptr) >= checkAt) {
            int pids[2] = {};
            proc_iterate(1u | 4u, nativeBluetoothProcess, pids, nullptr, nullptr);
            IOLog("Pong Bluetooth: BLTH devfs=%d bluetoothd pid=%d BlueTool pid=%d serial opens=%u rate requests=%u\n",
                  pathStatus(ttyPath), pids[0], pids[1],
                  __atomic_load_n(&qbt_transport_activity[2], __ATOMIC_RELAXED),
                  __atomic_load_n(&qbt_transport_activity[3], __ATOMIC_RELAXED));
            ++checks;
            checkAt = now(nullptr) + 30000000000ULL;
        }
        uint64_t deadline = UINT64_MAX;
        if (radio.powered) {
            pump(nullptr);
            const bool active = qbt_transport_active();
            if (active != radio.active) {
                qbt_set_service(radio.core, active);
                radio.active = active;
                closeAt = active ? 0 : now(nullptr) + 500000000;
                IOLog("Pong Bluetooth: native H4 client %s\n", active ? "connected" : "closed");
            }
            if (active) {
                uint8_t bytes[1024];
                const unsigned count = qbt_transport_tx_take(bytes, static_cast<uint32_t>(IOMin(sizeof(bytes),
                    qbt_transmit_capacity(radio.core))));
                if (count && qbt_transmit(radio.core, bytes, count)) qbt_fail(radio.core, -EIO);
            }
            qbt_step(radio.core);
            if (active && discoveryReports < 24) {
                qbt_stats stats{};
                qbt_get_stats(radio.core, &stats);
                const auto &discovery = stats.discovery;
                if (memcmp(&previousDiscovery, &discovery, sizeof(discovery))) {
                    IOLog("Pong Bluetooth: HCI discovery classic=%u LE=%u extended=%u\n",
                          discovery.inquiry_results, discovery.le_reports, discovery.le_extended_reports);
                    previousDiscovery = discovery;
                    ++discoveryReports;
                }
            }
            qbt_info info{};
            qbt_get_info(radio.core, &info);
            if (info.error) {
                radio.stage = "H4 session";
                result(false, info.error);
                closeAt = 0;
            } else if (closeAt && now(nullptr) >= closeAt) {
                stopController();
                result(false, 0);
                closeAt = 0;
            } else {
                deadline = IOMin(qbt_deadline(radio.core), qbt_geni_deadline(&radio.engine));
                if (!deadline) continue;
                if (active && qbt_transmit_capacity(radio.core) && qbt_transport_tx_pending()) continue;
                if (closeAt) deadline = IOMin(deadline, closeAt);
            }
        }
        if (checks < 3) deadline = IOMin(deadline, checkAt);
        waitUntil(nullptr, deadline);
    }
}
}

extern "C" void pong_macos_bluetooth_start(void)
{
    unsigned enabled = 0;
    PE_parse_boot_argn("pong_bluetooth", &enabled, sizeof(enabled));
    if (enabled != 1) return;
    static bool started;
    if (__atomic_exchange_n(&started, true, __ATOMIC_ACQ_REL)) return;
    thread_t thread = nullptr;
    if (kernel_thread_start(worker, nullptr, &thread) == KERN_SUCCESS) thread_deallocate(thread);
    else IOLog("Pong Bluetooth FAIL: worker allocation\n");
}
