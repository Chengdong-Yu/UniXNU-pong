// SPDX-License-Identifier: BSD-2-Clause-Patent
// Late source storage registration follows Sheng's SourceStorage path.
#include <IOKit/IOService.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/storage/IOBlockStorageDevice.h>
#include <libkern/OSKextLib.h>
#include <mach/kmod.h>

extern kmod_info_t g_kernel_kmod_info;
extern "C" void source_storage_base_init(void) __asm__("__GLOBAL__sub_I_IOBlockStorageDevice.cpp");
extern "C" void source_storage_ufs_init(void) __asm__("__GLOBAL__sub_I_NativeUfs.cpp");
extern "C" void source_storage_transport_init(void) __asm__("__GLOBAL__sub_I_PongUfsTransport.cpp");
extern "C" void source_storage_ram_init(void) __asm__("__GLOBAL__sub_I_NativeRamBlock.cpp");
#if defined(PONG_MACOS_ISC) && PONG_MACOS_ISC
extern "C" void source_storage_isc_init(void) __asm__("__GLOBAL__sub_I_PongIscDisk.cpp");
#endif
extern "C" bool native_source_root_policies_load(void);
extern "C" IOService *native_ufs_source_create(void);

static const OSMetaClass *storageParent;

extern "C" const OSMetaClass *native_source_storage_parent(void)
{
  if (!storageParent) panic("PongStorage: source subclass initialized before IOStorageFamily");
  return storageParent;
}

static void startDisk(IOService *disk, IOService *provider, const char *medium)
{
  if (!provider || !disk) panic("PongStorage: %s service or provider is missing", medium);
  if (!disk->init()) panic("PongStorage: %s init failed", medium);
  if (!disk->attach(provider)) panic("PongStorage: %s attach failed", medium);
  if (!disk->start(provider)) panic("PongStorage: %s startup failed", medium);
  // The service's original reference owns the boot-lifetime storage instance.
}

extern "C" void native_source_storage_start(void)
{
  static bool tried;
  if (tried) return;
  tried = true;

  OSReturn status = OSKextLoadKextWithIdentifier("com.apple.iokit.IOStorageFamily");
  if (status != kOSReturnSuccess) panic("PongStorage: IOStorageFamily load failed 0x%x", status);
  OSSharedPtr<const OSSymbol> className(OSSymbol::withCStringNoCopy("IOBlockStorageDevice"), OSNoRetain);
  storageParent = className ? OSMetaClass::getMetaClassWithName(className.get()) : nullptr;
  if (!storageParent || storageParent->getClassSize() != sizeof(IOBlockStorageDevice) ||
      storageParent->getSuperClass() != &IOService::gMetaClass)
    panic("PongStorage: original IOBlockStorageDevice layout does not match the public headers");
  if (!native_source_root_policies_load()) panic("PongStorage: signed root handoff rejected");
  status = OSKextLoadKextWithIdentifier("com.apple.filesystems.apfs");
  if (status != kOSReturnSuccess) panic("PongStorage: APFS load failed 0x%x", status);

  void *registration = OSMetaClass::preModLoad(g_kernel_kmod_info.name);
  if (!registration) panic("PongStorage: cannot begin subclass registration");
  source_storage_base_init();
  source_storage_ufs_init();
  source_storage_transport_init();
  source_storage_ram_init();
#if defined(PONG_MACOS_ISC) && PONG_MACOS_ISC
  source_storage_isc_init();
#endif
  if (OSMetaClass::postModLoad(registration) != kOSReturnSuccess)
    panic("PongStorage: cannot register source storage subclasses");

  OSSharedPtr<OSDictionary> matching(IOService::nameMatching("ufshc"), OSNoRetain);
  OSSharedPtr<IOService> ufs(matching ? IOService::waitForMatchingService(matching.get(), 5000000000ULL) : nullptr,
                            OSNoRetain);
  startDisk(native_ufs_source_create(), ufs.get(), "SM8475 UFS");

  OSSharedPtr<IORegistryEntry> map(IORegistryEntry::fromPath("/chosen/memory-map", gIODTPlane), OSNoRetain);
  if (!map || (!map->getProperty("PackedRAMDisk") && !map->getProperty("RAMDisk")))
    panic("PongStorage: missing actual Data seed handoff");
  matching = OSSharedPtr<OSDictionary>(IOService::serviceMatching("IOPlatformExpertDevice"), OSNoRetain);
  OSSharedPtr<IOService> platform(
      matching ? IOService::waitForMatchingService(matching.get(), 5000000000ULL) : nullptr, OSNoRetain);
#if defined(PONG_MACOS_ISC) && PONG_MACOS_ISC
  startDisk(OSDynamicCast(IOService, OSMetaClass::allocClassWithName("PongIscDisk")), platform.get(), "iSC");
#endif
  startDisk(OSDynamicCast(IOService, OSMetaClass::allocClassWithName("NativeRamBlock")), platform.get(), "Data seed");
}
