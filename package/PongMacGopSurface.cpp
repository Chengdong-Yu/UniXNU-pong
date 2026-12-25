// SPDX-License-Identifier: BSD-2-Clause-Patent
// From Sheng c8f92b2. Bound copies by the live IOSurface memory descriptor.
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
extern "C" IOMemoryDescriptor *native_legacy_surface_descriptor(OSObject *);
extern "C" OSObject *native_legacy_surface_create(OSObject *,void *,OSDictionary *);
extern "C" IOReturn native_legacy_surface_allocate(OSObject *);
extern "C" uint64_t native_legacy_surface_width(OSObject *),native_legacy_surface_height(OSObject *);
extern "C" uint64_t native_legacy_surface_stride(OSObject *);
extern "C" uint32_t native_legacy_surface_format(OSObject *),native_legacy_surface_planes(OSObject *);
extern "C" uint64_t pong_surface_plane_base(OSObject *,unsigned);
extern "C" uint64_t pong_surface_plane_stride(OSObject *,unsigned);
extern "C" uint16_t pong_surface_plane_element(OSObject *,unsigned);
extern "C" OSObject *native_legacy_default_surface_create(OSObject *root,uint32_t width,uint32_t height) {
    if(!root || !width || !height || width>16384 || height>16384)return nullptr;
    const uint64_t stride=(uint64_t(width)*4+127)&~uint64_t(127);
    const uint64_t bytes=(stride*height+4095)&~uint64_t(4095);
    OSDictionary *properties=OSDictionary::withCapacity(6);
    if(!properties)return nullptr;
    const char *keys[]={"IOSurfaceWidth","IOSurfaceHeight","IOSurfaceBytesPerRow",
                        "IOSurfaceBytesPerElement","IOSurfacePixelFormat","IOSurfaceAllocSize"};
    const uint64_t values[]={width,height,stride,4,0x42475241,bytes};
    bool valid=true;
    for(unsigned i=0;i<6 && valid;++i) {
        OSNumber *number=OSNumber::withNumber(values[i],64);
        valid=number && properties->setObject(keys[i],number);
        if(number)number->release();
    }
    OSObject *surface=valid?native_legacy_surface_create(root,nullptr,properties):nullptr;
    properties->release();
    if(!surface){printf("Pong GOP: default surface factory failed\n");return nullptr;}
    IOReturn status=native_legacy_surface_allocate(surface);
    IOMemoryDescriptor *memory=native_legacy_surface_descriptor(surface);
    valid=status==kIOReturnSuccess && memory && memory->getLength()>=bytes &&
          native_legacy_surface_width(surface)==width && native_legacy_surface_height(surface)==height &&
          native_legacy_surface_stride(surface)==stride && native_legacy_surface_format(surface)==0x42475241 &&
          native_legacy_surface_planes(surface)==0;
    printf("Pong GOP: default surface %p status 0x%x valid %u %ux%u stride %llu bytes %llu\n",
           surface,status,valid,width,height,stride,bytes);
    if(!valid){surface->release();return nullptr;}
    return surface;
}
extern "C" uint64_t native_legacy_surface_allocation(OSObject *surface) {
    IOMemoryDescriptor *memory=native_legacy_surface_descriptor(surface);return memory?memory->getLength():0;
}

extern "C" bool pong_macos_wide_surface_layout(OSObject *surface,uint32_t width,uint32_t height,
                                             uint64_t *offset,uint64_t *stride,uint64_t *length)
{
    if (!surface || !width || !height || !offset || !stride || !length) return false;
    *offset=0;
    *length=native_legacy_surface_allocation(surface);
    const bool planarXr = native_legacy_surface_format(surface)==0x26773461;
    if (planarXr) {
        if (native_legacy_surface_planes(surface)!=1) return false;
        *offset=pong_surface_plane_base(surface,0);
        *stride=pong_surface_plane_stride(surface,0);
        if (pong_surface_plane_element(surface,0)!=8) return false;
    } else {
        *stride=native_legacy_surface_stride(surface);
    }
    const bool valid = !((*offset|*stride)&7) && *offset<*length && *stride>=uint64_t(width)*8 &&
        *stride<=(*length-*offset)/height;
    static bool observedPlane;
    if (valid && planarXr && !__atomic_exchange_n(&observedPlane, true, __ATOMIC_RELAXED)) {
        printf("Pong GOP: %ux%u &w4a XR10 plane offset=%llu stride=%llu bytes=%llu\n", width, height,
               (unsigned long long)*offset, (unsigned long long)*stride, (unsigned long long)*length);
    }
    return valid;
}
