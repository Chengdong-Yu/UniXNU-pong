/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Same Pong-captured PWF2 inputs, loaded after the native root filesystem.
 * Firmware never depends on audio, another board's inputs, or host services.
 */
#include <IOKit/IOLib.h>
#include <sys/param.h>
#include <sys/vnode.h>
#include <sys/uio.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/errno.h>

extern "C" vnode_t rootvnode;
namespace {
constexpr const char *path="/pong/firmware/qca6490.pwf";
constexpr uint64_t maximum=64u*1024u*1024u;
struct Entry {char name[32];uint32_t offset,bytes;};
struct Cached {char name[32];uint8_t *data;size_t bytes;};
Entry *entries;unsigned count;uint64_t packBytes;vnode_t pack;
Cached cached[12];unsigned cacheCount;
int read(uint64_t offset,void *data,size_t bytes) {
    if(!pack || bytes>INT_MAX || offset>packBytes || bytes>packBytes-offset)return EINVAL;
    auto ctx=vfs_context_kernel();int residual=int(bytes);
    int rc=vn_rdwr(UIO_READ,pack,reinterpret_cast<caddr_t>(data),int(bytes),off_t(offset),
        UIO_SYSSPACE,IO_NOAUTH,vfs_context_ucred(ctx),&residual,vfs_context_proc(ctx));
    return rc?rc:residual?EIO:0;
}
}
extern "C" bool pong_wifi_firmware_ready(void) {
    if(pack)return true;
    if(!__atomic_load_n(&rootvnode,__ATOMIC_ACQUIRE))return false;
    vnode_t node=NULLVP;auto ctx=vfs_context_kernel();
    if(vnode_open(path,FREAD|O_NOFOLLOW,0,0,&node,ctx))return false;
    struct vnode_attr attributes;VATTR_INIT(&attributes);
    VATTR_WANTED(&attributes,va_data_size);VATTR_WANTED(&attributes,va_uid);
    VATTR_WANTED(&attributes,va_mode);
    int rc=vnode_getattr(node,&attributes,ctx);
    if(rc || !VATTR_IS_SUPPORTED(&attributes,va_data_size) ||
       !VATTR_IS_SUPPORTED(&attributes,va_uid) || !VATTR_IS_SUPPORTED(&attributes,va_mode) ||
       vnode_vtype(node)!=VREG || attributes.va_uid || (attributes.va_mode&022) ||
       attributes.va_data_size<8 || attributes.va_data_size>maximum) {
        vnode_close(node,FREAD,ctx);return false;
    }
    pack=node;packBytes=attributes.va_data_size;
    uint32_t header[2]={};rc=read(0,header,sizeof(header));
    if(rc || header[0]!=0x32465750 || !header[1] || header[1]>1024 ||
       header[1]>(packBytes-sizeof(header))/sizeof(Entry))goto fail;
    count=header[1];entries=static_cast<Entry *>(IOMallocData(count*sizeof(Entry)));
    if(!entries)goto fail;
    rc=read(8,entries,count*sizeof(Entry));if(rc)goto fail;
    for(unsigned i=0;i<count;i++)if(!memchr(entries[i].name,0,sizeof(entries[i].name)) ||
       !entries[i].bytes || entries[i].offset%4096 || entries[i].offset<8+count*sizeof(Entry) ||
       entries[i].offset>packBytes || entries[i].bytes>packBytes-entries[i].offset)goto fail;
    IOLog("PongWifi: Pong PWF2 directory ready from native OS, entries=%u; payloads loaded on demand\n",count);
    return true;
fail:
    if(entries)IOFreeData(entries,count*sizeof(Entry));entries=nullptr;count=0;
    vnode_close(pack,FREAD,ctx);pack=NULLVP;packBytes=0;return false;
}
extern "C" int pong_wifi_firmware_get(const char *name,const uint8_t **data,size_t *bytes) {
    if(!name || !data || !bytes || !pack || strnlen(name,32)>=32)return EINVAL;
    for(unsigned i=0;i<cacheCount;i++)if(!strcmp(cached[i].name,name)) {
        *data=cached[i].data;*bytes=cached[i].bytes;return 0;
    }
    if(cacheCount==sizeof(cached)/sizeof(cached[0]))return ENOSPC;
    for(unsigned i=0;i<count;i++)if(!strcmp(entries[i].name,name)) {
        const auto &entry=entries[i];auto payload=static_cast<uint8_t *>(IOMallocData(entry.bytes));
        if(!payload)return ENOMEM;
        int rc=read(entry.offset,payload,entry.bytes);
        if(rc){IOFreeData(payload,entry.bytes);return rc;}
        auto &slot=cached[cacheCount++];strlcpy(slot.name,name,sizeof(slot.name));
        slot.data=payload;slot.bytes=entry.bytes;*data=payload;*bytes=entry.bytes;
        IOLog("PongWifi: actual Pong firmware %s bytes=%u loaded from OS\n",name,entry.bytes);return 0;
    }
    return ENOENT;
}
