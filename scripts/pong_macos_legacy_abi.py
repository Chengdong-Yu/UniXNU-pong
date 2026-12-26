# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Legacy framebuffer declaration generator from Sheng c8f92b2 (macOS path)."""
import struct


def require(value, why):
    if not value:
        raise ValueError(why)


def discriminator(name):
    """clang ptrauth_string_discriminator: SipHash-2-4 with the fixed key, modulo 0xffff, plus one."""
    mask = (1 << 64) - 1
    rotl = lambda x, b: ((x << b) | (x >> (64 - b))) & mask  # noqa: E731
    key = bytes([0xb5, 0xd4, 0xc9, 0xeb, 0x79, 0x10, 0x4a, 0x79, 0x6f, 0xec, 0x8b, 0x1b, 0x42, 0x87, 0x81, 0xd4])
    k0, k1 = struct.unpack('<2Q', key)
    v = [0x736f6d6570736575 ^ k0, 0x646f72616e646f6d ^ k1, 0x6c7967656e657261 ^ k0, 0x7465646279746573 ^ k1]

    def rounds(n):
        for _ in range(n):
            v[0] = (v[0] + v[1]) & mask; v[1] = rotl(v[1], 13) ^ v[0]; v[0] = rotl(v[0], 32)
            v[2] = (v[2] + v[3]) & mask; v[3] = rotl(v[3], 16) ^ v[2]
            v[0] = (v[0] + v[3]) & mask; v[3] = rotl(v[3], 21) ^ v[0]
            v[2] = (v[2] + v[1]) & mask; v[1] = rotl(v[1], 17) ^ v[2]; v[2] = rotl(v[2], 32)
    data = name.encode()
    full = len(data) & ~7
    for i in range(0, full, 8):
        m = struct.unpack_from('<Q', data, i)[0]
        v[3] ^= m; rounds(2); v[0] ^= m
    b = len(data) << 56 & mask
    for i, c in enumerate(data[full:]):
        b |= c << (8 * i)
    v[3] ^= b; rounds(2); v[0] ^= b; v[2] ^= 0xff; rounds(4)
    return (v[0] ^ v[1] ^ v[2] ^ v[3]) % 0xffff + 1


def header_for(abi, fixture_name):
    BASE = abi['base_slots']
    slots = [(int(t, 16), int(d, 16)) for t, d in abi['slots']]
    D, R, N = abi['display'], abi['request'], abi['notify']
    PROTOTYPES = abi['prototypes']
    by_slot = {slot: name for name, slot in abi['methods'].items()}
    PURE_TARGET = int(abi['pure_target'], 16) if 'pure_target' in abi else slots[214][0]
    pure = {i for i, (t, _) in enumerate(slots) if t == PURE_TARGET}
    renames = []
    for base, (name, suffix) in abi['names'].items():
        prefix = '_ZNK' if PROTOTYPES.get(base, '').rstrip().endswith(' const') else '_ZN'
        mangled = f'{prefix}25IOMobileFramebufferLegacy{len(name)}{name}{suffix}'
        slot = abi['methods'].get(base) or int(base[len('opaque'):])
        require(discriminator(mangled) == slots[slot][1], f'Reviewed name {name} has the diversity of slot {slot}')
        renames.append(f'#define {base} {name}\n')
    leaves = ' '.join(f'LEAF({i})' for i in abi['leaves'])
    PROTECTION_DEFINE = '#define NATIVE_LEGACY_PROTECTION_BITS 1\n' if 'protectionBits' in abi['methods'] else ''
    # The macOS family's swap request and notification fields (gen-board-abi.py); the iPadOS header has none of them.
    MACOS_CONSTANTS = ('#define NATIVE_LEGACY_MACOS 1\n'
        f"static constexpr unsigned kLegacyCurrentSwap={D['current']};\n"
        f"static constexpr unsigned kRequestDropReasons={R.get('drop_reasons', 0)},kRequestSwapInfoA={R.get('swap_info_a', 0)},kRequestSwapInfoB={R.get('swap_info_b', 0)};\n"
        f"static constexpr unsigned kLegacySwapInfoTime={D.get('swap_info_time', 0)},kLegacySwapInfoHeld={D.get('swap_info_held', 0)};\n"
        f"static constexpr unsigned kNotifyAsyncReference={N.get('async_reference', 0)},kNotifyMask={N.get('mask', 0)},kNotifyLastTime={N.get('last_time', 0)};\n"
        )
    header = f'''// SPDX-License-Identifier: BSD-2-Clause-Patent
    // Opaque ABI storage for macOS 27.3, generated from {fixture_name}. Each original slot is declared
    // under a name whose pointer-authentication discriminator is the original slot's diversity (the names below), so original
    // callers authenticate the owned subclass's entries. Only qualified base prototypes may be called from source.
    #pragma once
    #include <IOKit/IOService.h>
    #include <libkern/libkern.h>
    extern "C" OSObject *native_legacy_default_surface_create(OSObject *,uint32_t,uint32_t);
    struct OriginalLegacySwapRequest;
    struct OriginalLegacyStateRequest {{uint32_t skipRequested,requested,skipPowered,powered;uint8_t changed;uint8_t pad[11];}};
    static constexpr unsigned kLegacyVsyncClients={D['vsync_clients']};
    static constexpr unsigned kRequestRect0={R['rect0']},kRequestRect1={R['rect1']},kRequestMasks={R['masks']},kRequestOptions={R['options']},kRequestDims={R['dims']},kRequestSurfaces={R['surfaces']},kRequestNext={R['next']};
    #define NATIVE_LEGACY_LEAVES(LEAF) {leaves}
    #define NATIVE_LEGACY_DEFAULT_SURFACE 1
    #define NATIVE_LEGACY_CLEAR_SWAP_QUEUE 1
    {PROTECTION_DEFINE}{MACOS_CONSTANTS}static constexpr unsigned kLegacyDefaultSurface={D['default_surface']};
    {''.join(renames)}class IOMobileFramebufferLegacy : public IOService {{
     OSDeclareAbstractStructors(IOMobileFramebufferLegacy)
     unsigned char originalPrivate[{abi['instance_size']}-sizeof(IOService)];
    public:
     bool installDefaultSurface(uint32_t width,uint32_t height) {{
      auto self=reinterpret_cast<unsigned char *>(this);
      OSObject *root=nullptr,*surface=nullptr;
      memcpy(&surface,self+kLegacyDefaultSurface,sizeof(surface));
      if(surface)return true;
      memcpy(&root,self+{D['surface_root']},sizeof(root));
      if(!root)return false;
      surface=native_legacy_default_surface_create(root,width,height);
      if(!surface)return false;
      // Transfer the factory reference to the family; its stop path releases this field.
      memcpy(self+kLegacyDefaultSurface,&surface,sizeof(surface));
      return true;
     }}
     void installBootDimensions(uint32_t width,uint32_t height) {{
      memcpy(reinterpret_cast<unsigned char *>(this)+{D['width']},&width,4);memcpy(reinterpret_cast<unsigned char *>(this)+{D['height']},&height,4);
     }}
     const OriginalLegacySwapRequest *pendingSwapRequest() const {{
      const OriginalLegacySwapRequest *request=nullptr;
      memcpy(&request,reinterpret_cast<const unsigned char *>(this)+{D['head']},sizeof(request));return request;
     }}
     const OriginalLegacySwapRequest *queuedAfter(const OriginalLegacySwapRequest *request) const {{
      if(!request)return nullptr;
      const OriginalLegacySwapRequest *next=nullptr;
      memcpy(&next,reinterpret_cast<const unsigned char *>(request)+kRequestNext,sizeof(next));return next;
     }}
     // Tail queue: head {D['head']}, tail pointer {D['tail']}, each request's next {R['next']} and previous-link {R['prev']}; the head moves
     // to the current-swap slot {D['current']} for the original completion body.
     bool activateOnlyPendingSwap(const OriginalLegacySwapRequest *request) {{
      auto self=reinterpret_cast<unsigned char *>(this);
      const void *current=nullptr,*head=nullptr,*tail=nullptr;
      memcpy(&current,self+{D['current']},8);memcpy(&head,self+{D['head']},8);memcpy(&tail,self+{D['tail']},8);
      if(!request || current || !head)return false;
      // IOMFB swap_enqueue (0xac30e58) can prepend urgent/priority swaps ([req+1748]==1 or
      // swap_type not in {{0,2,9,12,13}}) ahead of an already-latched request in 0x2008.
      // Verify request is still linked in 0x2008 and TAILQ_REMOVE it into current (0x2000),
      // matching IOMFB's own unlink in slot 434 (0xac31b70..0xac31bbc).
      unsigned char *expectedPrev=self+{D['head']};
      const void *node=head;
      unsigned hops=0;
      while(node && node!=request && hops<256u) {{
       auto *nb=const_cast<unsigned char *>(reinterpret_cast<const unsigned char *>(node));
       expectedPrev=nb+{R['next']};
       memcpy(&node,nb+{R['next']},8);
       ++hops;
      }}
      if(node!=request)return false;
      auto bytes=reinterpret_cast<const unsigned char *>(request);
      const void *next=nullptr,*previous=nullptr;
      memcpy(&next,bytes+{R['next']},8);memcpy(&previous,bytes+{R['prev']},8);
      if(previous!=expectedPrev)return false;
      if(next) {{
       memcpy(const_cast<unsigned char *>(reinterpret_cast<const unsigned char *>(next))+{R['prev']},&previous,8);
      }} else if(tail!=bytes+{R['next']}) {{
       return false;
      }} else {{
       memcpy(self+{D['tail']},&previous,8);
      }}
      memcpy(expectedPrev,&next,8);
      memcpy(self+{D['current']},&request,8);
      return true;
     }}
     void free() override;
     bool init(OSDictionary *properties=nullptr) override;
     IOReturn setProperties(OSObject *) override;
     void systemWillShutdown(IOOptionBits) override;
     IOService *probe(IOService *,SInt32 *) override;
     bool start(IOService *) override;
     void stop(IOService *) override;
     IOWorkLoop *getWorkLoop() const override;
     IOReturn newUserClient(task_t,void *,UInt32,IOUserClient **) override;
     IOReturn setPowerState(unsigned long,IOService *) override;
    '''
    for i in range(BASE, len(slots)):
        if i in by_slot:
            header += f' virtual {PROTOTYPES[by_slot[i]]};\n'
        elif i in pure:
            header += f' virtual __attribute__((noreturn)) void opaque{i}()=0;\n'
        else:
            header += f' virtual __attribute__((deprecated("Unclassified ABI: never call from source"))) void opaque{i}();\n'
    header += f'}};\nstatic_assert(sizeof(IOMobileFramebufferLegacy)=={abi["instance_size"]},"Actual original instance extent");\n'
    return header
