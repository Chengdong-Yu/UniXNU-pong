// SPDX-License-Identifier: BSD-2-Clause-Patent
// Own AudioServerPlugIn hotplug boundary. Native clients and their images
// remain untouched; a missing kernel provider is an empty device list.
#pragma once
#include <dispatch/dispatch.h>

static IONotificationPortRef gDiscoveryPort;
static io_iterator_t gDiscoveryIterator;
static dispatch_queue_t gDiscoveryQueue;

static void nativeProviderArrived(void *unused,io_iterator_t iterator) {
    const bool initializing=unused!=NULL;
    io_service_t service;
    bool arrived=false;
    while((service=IOIteratorNext(iterator))) {
        arrived=true;IOObjectRelease(service);
    }
    if(!arrived)return;
    pthread_mutex_lock(&gLock);
    const bool was=atomic_load_explicit(&gDevicePublished,memory_order_relaxed);
    const bool connected=was || connectService()==0;
    if(connected)atomic_store_explicit(&gDevicePublished,true,memory_order_release);
    AudioServerPlugInHostRef host=gHost;
    pthread_mutex_unlock(&gLock);
    if(was || !connected || !host || initializing)return;
    // Host callbacks can synchronously query properties. Never call them
    // with the connection lock held or before publishing the mapped state.
    const AudioObjectPropertyAddress changed[]={
        {kAudioPlugInPropertyDeviceList,kAudioObjectPropertyScopeGlobal,0},
        {kAudioObjectPropertyOwnedObjects,kAudioObjectPropertyScopeGlobal,0},
    };
    host->PropertiesChanged(host,kPlugIn,2,changed);
    nativeResult("native-provider-arrived",0);
#if !PONG_AUDIO_MACOS
    routeNativeBegin();
#endif
}

static kern_return_t nativeDiscoveryBegin(void) {
    if(gDiscoveryPort)return KERN_SUCCESS;
    CFMutableDictionaryRef match=speakerMatching();
    if(!match)return kIOReturnNoMemory;
    gDiscoveryQueue=dispatch_queue_create("org.unixnu.pong.native-audio.discovery",DISPATCH_QUEUE_SERIAL);
    gDiscoveryPort=IONotificationPortCreate(kIOMainPortDefault);
    if(!gDiscoveryQueue || !gDiscoveryPort) {
        CFRelease(match);
        if(gDiscoveryQueue){dispatch_release(gDiscoveryQueue);gDiscoveryQueue=NULL;}
        if(gDiscoveryPort){IONotificationPortDestroy(gDiscoveryPort);gDiscoveryPort=NULL;}
        return kIOReturnNoMemory;
    }
    IONotificationPortSetDispatchQueue(gDiscoveryPort,gDiscoveryQueue);
    const kern_return_t result=IOServiceAddMatchingNotification(gDiscoveryPort,
        kIOFirstMatchNotification,match,nativeProviderArrived,NULL,&gDiscoveryIterator);
    if(result) {
        IONotificationPortDestroy(gDiscoveryPort);gDiscoveryPort=NULL;
        dispatch_release(gDiscoveryQueue);gDiscoveryQueue=NULL;return result;
    }
    // Drain the initial set to arm the native matching notification. The
    // synchronous Initialize attempt already owns any current connection;
    // if the provider arrived between it and registration, consume it here.
    nativeProviderArrived((void *)1,gDiscoveryIterator);
    return KERN_SUCCESS;
}
