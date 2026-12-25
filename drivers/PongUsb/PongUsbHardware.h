/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Board-owned resource mappings shared by the native USB controller path.
 */
#pragma once
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
namespace PongUsbNative {
struct Map {
    IOMemoryMap *map=nullptr;
    volatile uint32_t *p=nullptr;
    uint64_t physicalBase=0;size_t mappedBytes=0;
    IOOptionBits cacheMode=0;
    bool open(uint64_t physical,size_t bytes,IOOptionBits cache=kIOMapInhibitCache) {
        if(map)return p&&physicalBase==physical&&mappedBytes==bytes&&cacheMode==cache;
        OSSharedPtr<IODeviceMemory> memory(IODeviceMemory::withRange(physical,bytes), OSNoRetain);
        map=memory?memory->map(kIOMapAnywhere|cache):nullptr;
        p=map?reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress()):nullptr;
        if(p){physicalBase=physical;mappedBytes=bytes;cacheMode=cache;}
        return p;
    }
    uint32_t r(unsigned offset) const {const uint32_t value=p[offset/4];__asm__ volatile("dmb oshld":::"memory");return value;}
    void w(unsigned offset,uint32_t value){p[offset/4]=value;__asm__ volatile("dsb oshst":::"memory");}
};
}
