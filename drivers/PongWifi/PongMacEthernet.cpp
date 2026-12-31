#include <IOKit/IOCommandGate.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOUserClient.h>
#include <libkern/OSKextLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSMetaClass.h>
#include <sys/errno.h>

#define __PRIVATE_SPI__
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IOEthernetInterface.h>
#include <IOKit/network/IONetworkMedium.h>
#include <IOKit/network/IOOutputQueue.h>

static_assert(sizeof(IOEthernetController) == PONG_ETHERNET_CONTROLLER_SIZE);
static_assert(sizeof(IOEthernetInterface) == PONG_ETHERNET_INTERFACE_SIZE);

extern kmod_info_t g_kernel_kmod_info;
extern "C" void pong_ethernet_initialize(void) __asm__("__GLOBAL__sub_I_PongMacEthernet.cpp");
extern "C" void PongWifiNetStaticInit(void) __asm__("__GLOBAL__sub_I_PongWifiNet.cpp");
extern "C" IOReturn pong_macos_wifi_client(IOService *, task_t, void *, UInt32, IOUserClient **);
extern "C" int pong_macos_wifi_request(unsigned long, void *);
extern "C" int pong_macos_wifi_tx(mbuf_t);
extern "C" errno_t ifnet_set_link_quality(ifnet_t, int);

extern "C" bool PongWifiStationAddress(uint8_t address[6])
{
    auto chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
    auto identity = chosen ? OSDynamicCast(OSData, chosen->getProperty("unique-chip-id")) : nullptr;
    uint64_t seed = 0;
    if (identity && identity->getLength() == sizeof(seed))
        memcpy(&seed, identity->getBytesNoCopy(), sizeof(seed));
    OSSafeReleaseNULL(chosen);
    if (!seed) return false;

    uint64_t hash = 0xcbf29ce484222325ULL;
    for (unsigned index = 0; index < sizeof(seed); ++index)
        hash = (hash ^ uint8_t(seed >> (8 * index))) * 0x100000001b3ULL;
    for (unsigned index = 0; index < 6; ++index)
        address[index] = uint8_t(hash >> (8 * index));
    address[0] = (address[0] & 0xfe) | 0x02;
    return true;
}

class PongMacWifiInterface : public IOEthernetInterface {
    OSDeclareDefaultStructors(PongMacWifiInterface)

public:
    SInt32 performCommand(IONetworkController *controller, unsigned long command, void *arg0, void *arg1) override
    {
        if (command == 0x802869c8UL || command == 0xc02869c9UL)
            return pong_macos_wifi_request(command, arg1);
        return IOEthernetInterface::performCommand(controller, command, arg0, arg1);
    }

    IOReturn newUserClient(task_t task, void *security, UInt32 type, IOUserClient **out) override
    {
        if (type == 0) return pong_macos_wifi_client(this, task, security, type, out);
        return IOEthernetInterface::newUserClient(task, security, type, out);
    }

    IOReturn attachToDataLinkLayer(IOOptionBits options, void *parameter) override
    {
        setInterfaceSubType(IFNET_SUBFAMILY_WIFI);
        const auto result = IOEthernetInterface::attachToDataLinkLayer(options, parameter);
        if (result == kIOReturnSuccess) {
            char name[16];
            snprintf(name, sizeof(name), "%s%u", getNamePrefix(), getUnitNumber());
            setProperty("IOInterfaceName", name);
            IOLog("Pong Ethernet: native ifnet attached as %s\n", name);
        }
        return result;
    }
};

OSDefineMetaClassAndStructors(PongMacWifiInterface, IOEthernetInterface)

class PongMacEthernet : public IOEthernetController {
    OSDeclareDefaultStructors(PongMacEthernet)

    IONetworkInterface *interface = nullptr;
    const IONetworkMedium *medium = nullptr;
    IOEthernetAddress address{};
    bool enabled = false;
    bool associated = false;

    // IOEthernetInterface only auto-updates link quality for kIOMediumEthernet;
    // IEEE 802.11 controllers must report IFNET_LQM_THRESH_* explicitly so
    // State:/Network/Interface/en0/LinkQuality leaves -2 (off) and apsd/PersistentConnection
    // treats Wi-Fi as usable.
    static constexpr int kIfnetLqmOff = -2;
    static constexpr int kIfnetLqmGood = 100;

    void updateLink()
    {
        const bool active = enabled && associated;
        setLinkStatus(kIONetworkLinkValid | (active ? kIONetworkLinkActive : 0),
                      active ? medium : nullptr,
                      active ? (1000ULL * 1000 * 1000) : 0);
        const ifnet_t ifp = bsdInterface();
        const int lqm = active ? kIfnetLqmGood : kIfnetLqmOff;
        const errno_t lqmErr = ifp ? ifnet_set_link_quality(ifp, lqm) : ENXIO;
        IOLog("Pong Ethernet: link %s (enabled=%d associated=%d ifflags=%#x lqm=%d err=%d)\n",
              active ? "active" : "down", enabled, associated, ifp ? ifnet_flags(ifp) : 0u, lqm, lqmErr);
    }

public:
    bool start(IOService *provider) override
    {
        if (!PongWifiStationAddress(address.bytes) || !IOEthernetController::start(provider)) return false;

        OSSharedPtr<OSDictionary> media(OSDictionary::withCapacity(1), OSNoRetain);
        OSSharedPtr<IONetworkMedium> automatic(IONetworkMedium::medium(IOMediumType(kIOMediumIEEE80211Auto), 1000ULL * 1000 * 1000), OSNoRetain);
        if (media && automatic && IONetworkMedium::addMedium(media.get(), automatic.get()) &&
            publishMediumDictionary(media.get())) {
            medium = IONetworkMedium::getMediumWithType(getMediumDictionary(), automatic->getType());
        }
        if (medium && setSelectedMedium(medium) && setProperty("IOBuiltin", true) &&
            setProperty("IOClassNameOverride", "IO80211Controller") &&
            attachInterface(&interface, false)) {
            if (!interface->setProperty("NativeSandboxGrantProcess", "airportd,wifid,configd,sharingd,wifivelocityd,wifip2pd,rapportd")) {
                detachInterface(interface);
                OSSafeReleaseNULL(interface);
                IOEthernetController::stop(provider);
                return false;
            }
            updateLink();
            interface->setProperty("IOBuiltin", true);
            interface->setProperty("IOPrimaryInterface", true);
            interface->setProperty("IO80211InterfaceRole", "Infrastructure");
            interface->registerService();
            return true;
        }
        IOEthernetController::stop(provider);
        return false;
    }

    void stop(IOService *provider) override
    {
        if (interface) {
            detachInterface(interface);
            OSSafeReleaseNULL(interface);
        }
        IOEthernetController::stop(provider);
    }

    UInt32 getFeatures() const override { return kIONetworkFeatureNoBSDWait; }

    IONetworkInterface *createInterface() override
    {
        auto made = OSTypeAlloc(PongMacWifiInterface);
        if (made && !made->init(this)) OSSafeReleaseNULL(made);
        return made;
    }

    IOReturn getHardwareAddress(IOEthernetAddress *out) override
    {
        if (!out) return kIOReturnBadArgument;
        *out = address;
        return kIOReturnSuccess;
    }

    IOReturn enable(IONetworkInterface *) override
    {
        enabled = true;
        IOLog("Pong Ethernet: interface enabled\n");
        updateLink();
        return kIOReturnSuccess;
    }

    IOReturn disable(IONetworkInterface *) override
    {
        enabled = false;
        IOLog("Pong Ethernet: interface disabled\n");
        updateLink();
        return kIOReturnSuccess;
    }

    IOReturn setPromiscuousMode(bool) override { return kIOReturnSuccess; }
    IOReturn setMulticastMode(bool) override { return kIOReturnSuccess; }
    IOReturn setMulticastList(IOEthernetAddress *, UInt32) override { return kIOReturnSuccess; }

    // No output queue: IONetworkInterface::if_output returns outputPacket()'s value directly as Darwin errno_t.
    // Never return kIOReturnOutputDropped (1 == EPERM), which aborts sockets/DHCP on transient backpressure.
    UInt32 outputPacket(mbuf_t packet, void *) override
    {
        return static_cast<UInt32>(pong_macos_wifi_tx(packet));
    }

    void setAssociated(bool up)
    {
        auto gate = getCommandGate();
        if (!gate) return;
        gate->runAction([](OSObject *owner, void *value, void *, void *, void *) -> IOReturn {
            auto controller = static_cast<PongMacEthernet *>(owner);
            controller->associated = *static_cast<const bool *>(value);
            controller->updateLink();
            return kIOReturnSuccess;
        }, &up);
    }

    ifnet_t bsdInterface() const { return interface ? interface->getIfnet() : nullptr; }

    bool receive(mbuf_t packet)
    {
        const ifnet_t ifp = bsdInterface();
        if (ifp) {
            const uint32_t len = static_cast<uint32_t>(mbuf_pkthdr_len(packet));
            mbuf_pkthdr_setrcvif(packet, ifp);
            const UInt32 accepted = interface->inputPacket(packet, 0, 0, nullptr);
            if (accepted) {
                ifnet_stat_increment_in(ifp, 1, len, 0);
            } else {
                static unsigned refused;
                if (refused++ < 8)
                    IOLog("Pong Ethernet: inputPacket refused frame len=%u flags=%#x\n",
                          unsigned(mbuf_pkthdr_len(packet)), ifnet_flags(ifp));
                mbuf_freem(packet);
            }
            return accepted != 0;
        }
        mbuf_freem(packet);
        return false;
    }
};

OSDefineMetaClassAndStructors(PongMacEthernet, IOEthernetController)

static PongMacEthernet *controller;

extern "C" bool pong_macos_network_start(void)
{
    const auto loaded = OSKextLoadKextWithIdentifier("com.apple.iokit.IONetworkingFamily");
    if (loaded != kOSReturnSuccess && loaded != kOSKextReturnStartStopError) {
        IOLog("Pong Ethernet SKIP: original IONetworkingFamily load returned %#x\n", loaded);
        return false;
    }
    OSSharedPtr<const OSSymbol> controllerName(OSSymbol::withCStringNoCopy("IOEthernetController"), OSNoRetain);
    OSSharedPtr<const OSSymbol> interfaceName(OSSymbol::withCStringNoCopy("IOEthernetInterface"), OSNoRetain);
    const auto controllerClass = controllerName ? OSMetaClass::getMetaClassWithName(controllerName.get()) : nullptr;
    const auto interfaceClass = interfaceName ? OSMetaClass::getMetaClassWithName(interfaceName.get()) : nullptr;
    if (!controllerClass || controllerClass->getClassSize() != PONG_ETHERNET_CONTROLLER_SIZE ||
        !interfaceClass || interfaceClass->getClassSize() != PONG_ETHERNET_INTERFACE_SIZE) {
        IOLog("Pong Ethernet SKIP: original networking metaclasses unavailable\n");
        return false;
    }

    auto registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
    if (!registration) return false;
    pong_ethernet_initialize();
    PongWifiNetStaticInit();
    if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess) {
        IOLog("Pong Ethernet FAIL: network subclass registration\n");
        return false;
    }

    auto parent = IOService::getResourceService();
    auto device = OSTypeAlloc(PongMacEthernet);
    if (!parent || !device || !device->init(nullptr) || !device->attach(parent)) {
        OSSafeReleaseNULL(device);
        IOLog("Pong Ethernet FAIL: controller attach\n");
        return false;
    }
    if (!device->start(parent)) {
        device->detach(parent);
        device->release();
        IOLog("Pong Ethernet FAIL: controller start\n");
        return false;
    }

    __atomic_store_n(&controller, device, __ATOMIC_RELEASE);
    device->registerService();
    IOLog("Pong Ethernet PASS: native controller registered, awaiting QCA6490 association\n");
    return true;
}

extern "C" ifnet_t pong_macos_wifi_ifnet(void)
{
    auto device = __atomic_load_n(&controller, __ATOMIC_ACQUIRE);
    return device ? device->bsdInterface() : nullptr;
}

extern "C" void pong_macos_wifi_link(bool up)
{
    auto device = __atomic_load_n(&controller, __ATOMIC_ACQUIRE);
    if (device) device->setAssociated(up);
}

extern "C" bool pong_macos_wifi_input(mbuf_t packet)
{
    auto device = __atomic_load_n(&controller, __ATOMIC_ACQUIRE);
    if (device) return device->receive(packet);
    mbuf_freem(packet);
    return false;
}
