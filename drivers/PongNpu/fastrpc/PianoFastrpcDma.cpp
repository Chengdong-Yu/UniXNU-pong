// SPDX-License-Identifier: BSD-2-Clause-Patent
// The DSP's memory in the kernel (PianoFastrpcDma.h). One lock, gLock, covers the budget, the address spaces, every bank's
// table, its TLB maintenance, the banks' fault registers and the counters. It is a leaf: nothing here calls out while it is
// held. The host tests build this file against tests/dma_shim.h: IOKit's descriptors over fake scattered pages, and an SMMU
// model that walks what cleanTable() published.
#include "PianoFastrpcDma.h"
#include "FastrpcSmmu.h"
#ifndef PF_DMA_HOST_TEST
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <string.h>
#include <PianoRam.h>
#include <kern/cpu_data.h>
extern "C" vm_offset_t phystokv(uint64_t pa);
extern "C" bool pong_smmu_lease_lock(void);
extern "C" void pong_smmu_lease_unlock(void);
#endif

namespace {
#ifndef PF_DMA_HOST_TEST
constexpr uint64_t kSmmu = 0x15000000;      // the apps SMMU, as PianoSensors' (arm-smmu-500)
volatile uint8_t *gSmmuVa;                  // mapped once for the boot: a buffer's last reference can end after the worker

bool mapSmmu(uint64_t bytes) {
    IODeviceMemory *m = IODeviceMemory::withRange(kSmmu, bytes);
    if (!m) return false;
    IOMemoryMap *map = m->map(kIOMapAnywhere | kIOMapInhibitCache);
    m->release();
    gSmmuVa = map ? reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress()) : nullptr;
    return gSmmuVa != nullptr;
}

struct SmmuIo {
    uint32_t rd(uint32_t off) {return *reinterpret_cast<volatile uint32_t *>(gSmmuVa + off);}
    void wr(uint32_t off, uint32_t v) {
        // Gunyah traps these stores. Use a general register even for SCTLR = 0.
        __asm__ volatile("str %w0, [%1]" :: "r"(v), "r"(gSmmuVa + off) : "memory");
        __asm__ volatile("dsb sy" ::: "memory");
    }
    bool idle(uint32_t off) {
        for (unsigned us = 0; us < 100000; ++us) {
            if (!(rd(off) & 1u)) return true;
            IODelay(1);
        }
        return false;
    }
};

uintptr_t cacheLineBytes() {
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    return uintptr_t(4) << ((ctr >> 16) & 15);
}
void cacheBarrier() {__asm__ volatile("dsb sy" ::: "memory");}
void cacheLine(PfCacheOp op, uintptr_t at) {
    if (op == PfCacheOp::Clean) __asm__ volatile("dc cvac, %0" :: "r"(at) : "memory");
    else if (op == PfCacheOp::Invalidate) __asm__ volatile("dc ivac, %0" :: "r"(at) : "memory");
    else __asm__ volatile("dc civac, %0" :: "r"(at) : "memory");
}

// The SMMU walks the tables without looking into the CPU's caches.
void cleanTable(const uint64_t *entries, uint64_t bytes) {
    const uintptr_t line = cacheLineBytes(), end = uintptr_t(entries) + bytes;
    __asm__ volatile("dsb sy" ::: "memory");
    for (uintptr_t at = uintptr_t(entries) & ~(line - 1); at < end; at += line)
        __asm__ volatile("dc civac, %0" :: "r"(at) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}
#endif

using fastrpcsmmu::kPage;
static_assert(kPage == PF_POOL_ALIGN);
constexpr uint64_t kRootBytes = fastrpcsmmu::kRootPages * kPage;
// The caller may already have unmapped its VA. The immutable SMMU leaves name the prepared physical pages.
// Use their permanent kernel aliases. Keep the CTR read, line operations and completing barrier on the same CPU,
// re-enabling preemption every 64 pages even for a multi-GiB import. No DMA or process lock is needed.
void maintainImport(IOBufferMemoryDescriptor *tables, uint64_t bytes, PfCacheOp op) {
    const auto *leaf = static_cast<const uint64_t *>(tables->getBytesNoCopy());
    const uint64_t pages = bytes / kPage;
    for (uint64_t page = 0; page < pages;) {
        disable_preemption();
        const uintptr_t line = cacheLineBytes();
        cacheBarrier();
        for (unsigned run = 0; run < 64 && page < pages; ++run, ++page) {
            const uintptr_t base = phystokv(leaf[page] & fastrpcsmmu::kOutMask);
            for (uintptr_t off = 0; off < kPage; off += line) cacheLine(op, base + off);
        }
        cacheBarrier();
        enable_preemption();
    }
}

constexpr uint64_t kSmmuBytes = 0x100000;
IOLock *gLock;
PfDmaBudget gBudget;
PfIova gSpace[PF_CLIENTS];                  // one 3.5 GiB 32-bit space per compute-cb bank
fastrpcsmmu::Bank gBanks[PF_CLIENTS];       // the SMMU state of each bank
uint64_t *gRoots[PF_CLIENTS];               // each bank walks its root table from the start on, so it is never freed
IOBufferMemoryDescriptor *gRootMem[PF_CLIENTS];
uint64_t gRootPa[PF_CLIENTS];               // each root table's physical address (off the start's stack frame)
unsigned gBanksUp;                          // banks installed and translating
PfDmaFacts gFacts;                          // the counters and the last fault; pf_dma_facts() fills in the rest

uint64_t pagePa(IOBufferMemoryDescriptor *memory, uint64_t offset, IOByteCount *run = nullptr) {
    return memory->getPhysicalSegment(offset, run, kIOMemoryMapperNone);
}
// Table pages: wired kernel memory, each page at any physical address (but it has one: entries are made from it unchecked).
IOBufferMemoryDescriptor *tablePages(uint32_t pages) {
    IOBufferMemoryDescriptor *memory = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, IOOptionBits(kIODirectionInOut), pages * kPage, kPage);
    if (!memory) return nullptr;
    for (uint32_t i = 0; i < pages; ++i) if (!pagePa(memory, i * kPage)) {memory->release(); return nullptr;}
    bzero(memory->getBytesNoCopy(), pages * kPage);
    return memory;
}

// gLock is held. The caller logs the fault once the lock is free.
fastrpcsmmu::Fault takeFaultLocked(unsigned bank) {
    SmmuIo io;
    const fastrpcsmmu::Fault f = fastrpcsmmu::takeFault(gBanks[bank], io);
    if (f.fsr) {
        ++gFacts.faults;
        gFacts.fsr = f.fsr;
        gFacts.fsynr0 = f.fsynr0;
        gFacts.fault_address = f.far;
    }
    return f;
}
void sayFault(const fastrpcsmmu::Fault &f) {
    if (f.fsr)
        IOLog("PianoFastrpc: SMMU fault: fsr %#x fsynr0 %#x address %#llx\n", f.fsr, f.fsynr0, (unsigned long long)f.far);
}

// Point the blocks of a buffer at its level-3 tables (null: at nothing). gLock is held.
void setBlocks(unsigned bank, uint64_t iova, uint32_t blocks, IOBufferMemoryDescriptor *tables) {
    uint64_t *const entry = fastrpcsmmu::blockEntry(gRoots[bank], iova);
    for (uint32_t i = 0; i < blocks; ++i) entry[i] = tables ? fastrpcsmmu::tableEntry(pagePa(tables, i * kPage)) : 0;
    cleanTable(entry, blocks * sizeof *entry);
}
uint64_t mapBlocks(unsigned bank, uint64_t bytes, IOBufferMemoryDescriptor *tables) {
    IOLockLock(gLock);
    const uint64_t iova = pf_iova_alloc(&gSpace[bank], bytes);
    if (iova) {
        setBlocks(bank, iova, pf_iova_blocks(bytes), tables);
        ++gFacts.maps;
    } else ++gFacts.no_address;
    IOLockUnlock(gLock);
    return iova;
}
// False when the SMMU did not confirm: a translation can be left, so the run stays taken.
bool unmapBlocks(unsigned bank, uint64_t iova, uint64_t bytes) {
    SmmuIo io;
    IOLockLock(gLock);
    setBlocks(bank, iova, pf_iova_blocks(bytes), nullptr);
    const bool synced = fastrpcsmmu::bankSync(gBanks[bank], io);
    if (synced) {
        pf_iova_free(&gSpace[bank], iova, bytes);
        ++gFacts.unmaps;
    }
    const fastrpcsmmu::Fault f = bank < gBanksUp ? takeFaultLocked(bank) : fastrpcsmmu::Fault{};
    IOLockUnlock(gLock);
    sayFault(f);
    return synced;
}

bool chargeBudget(uint64_t cost, uint64_t payload = 0) {
    IOLockLock(gLock);
    const bool charged = cost && pf_dma_budget_charge(&gBudget, cost);
    if (!charged) ++gFacts.failed;
    if (payload > PF_IOVA_BYTES) ++gFacts.no_address;
    IOLockUnlock(gLock);
    return charged;
}
void returnBudget(uint64_t bytes, bool failed) {
    IOLockLock(gLock);
    pf_dma_budget_return(&gBudget, bytes);
    if (failed) ++gFacts.failed;
    IOLockUnlock(gLock);
}

// Each root stays charged as long as a bank can still walk it, even after a failed install.
void releaseRoot(unsigned bank) {
    gRootMem[bank]->release();
    gRootMem[bank] = nullptr;
    gRoots[bank] = nullptr;
    returnBudget(kRootBytes, false);
}

// One try to take a free context bank and route the CB's streams to it: nullptr, else what failed, with the SMMU as it
// was found. Banks below index are already installed.
__attribute__((noinline)) const char *takeBank(unsigned index, uint64_t rootPa, const uint16_t *streams, unsigned nstreams,
                                               uint32_t *sctlr, uint32_t *actlr, bool *retained) {
    if (!pong_smmu_lease_lock()) return "SMMU lease lock unavailable";
    SmmuIo io;
    IOLockLock(gLock);
    fastrpcsmmu::Bank p = fastrpcsmmu::plan(io, kSmmuBytes, pianoram::gate().top, streams, nstreams, gBanks, index);
    gBanks[index] = p;                      // for the failure log's bank number; replaced below on success
    const char *error = fastrpcsmmu::install(p, rootPa, io);
    if (!error) {
        *sctlr = io.rd(p.cb() + fastrpcsmmu::kSctlr);
        *actlr = io.rd(p.cb() + fastrpcsmmu::kActlr);
    } else if (!p.error) {
        fastrpcsmmu::withdraw(p, rootPa, io);
        // A foreign stream may have taken this bank. Never reuse its still-live root on a retry.
        *retained = fastrpcsmmu::bankOurs(p, rootPa, io) && (io.rd(p.cb() + fastrpcsmmu::kSctlr) & fastrpcsmmu::kSctlrM);
    }
    IOLockUnlock(gLock);
    pong_smmu_lease_unlock();
    return error;
}
} // namespace

bool pf_dma_init(uint64_t ram) {
    for (unsigned b = 0; b < PF_CLIENTS; ++b) {
        gBanks[b] = {};
        gRoots[b] = nullptr;
        gRootMem[b] = nullptr;
        pf_iova_init(&gSpace[b]);
    }
    __atomic_store_n(&gBanksUp, 0u, __ATOMIC_RELEASE);
    gFacts = {};
    pf_dma_budget_init(&gBudget, ram);
    gLock = IOLockAlloc();                  // last: the state text can be read from here on
    return gLock != nullptr;
}

unsigned pf_dma_bank_count() {
    return __atomic_load_n(&gBanksUp, __ATOMIC_ACQUIRE);
}

int pf_dma_start() {
    using namespace fastrpcsmmu;
    for (unsigned b = 0; b < PF_CLIENTS; ++b) {
        const bool reserved = chargeBudget(kRootBytes);
        IOBufferMemoryDescriptor *root = reserved ? tablePages(kRootPages) : nullptr;
        if (!root) {
            if (reserved) returnBudget(kRootBytes, true);
            for (unsigned k = 0; k < b; ++k) releaseRoot(k);
            return -12;
        }
        gRootMem[b] = root;
        uint64_t pa[kRootPages];
        for (unsigned i = 0; i < kRootPages; ++i) pa[i] = pagePa(root, i * kPage);
        gRootPa[b] = pa[0];
        gRoots[b] = static_cast<uint64_t *>(root->getBytesNoCopy());
        initRoot(gRoots[b], pa);
        cleanTable(gRoots[b], kRootPages * kPage);
    }
    if (!mapSmmu(kSmmuBytes)) {
        for (unsigned b = 0; b < PF_CLIENTS; ++b) releaseRoot(b);
        return -12;
    }
    unsigned installed = 0;
    int failed = 0;
    for (unsigned b = 0; b < PF_CLIENTS && !failed; ++b) {
        const PfComputeCb *const cb = pf_compute_cb(b);
        uint16_t streams[PF_CB_STREAMS];
        const unsigned nstreams = pf_compute_cb_streams(cb, streams);
        uint32_t sctlr = 0, actlr = 0;
        const char *error = nullptr;
        bool retained = false;
        // Several kexts program this SMMU in the same second and share no lock: a lost race is planned again.
        for (unsigned attempt = 0; attempt < 5; ++attempt) {
            if (attempt) IOSleep(50);
            error = takeBank(b, gRootPa[b], streams, nstreams, &sctlr, &actlr, &retained);
            if (!error) break;
            IOLog("PianoFastrpc: SMMU: cb %u bank %d: %s\n", cb->reg, (int)gBanks[b].bank, error);
            if (retained) break;
        }
        if (!error) {
            IOLog("PianoFastrpc: SMMU: cb %u streams %u translate through bank %u (table %#llx, SCTLR %#x, ACTLR %#x)\n",
                  cb->reg, nstreams, gBanks[b].bank, (unsigned long long)gRootPa[b], sctlr, actlr);
            ++installed;
            continue;
        }
        if (installed && gBanks[b].exhausted) {
            IOLog("PianoFastrpc: SMMU: keeping %u compute banks after resource exhaustion\n", installed);
            break;
        }
        failed = -16;
        for (unsigned k = 0; k < installed; ++k) {
            SmmuIo io;
            if (pong_smmu_lease_lock()) {
                IOLockLock(gLock);
                withdraw(gBanks[k], gRootPa[k], io);
                IOLockUnlock(gLock);
                pong_smmu_lease_unlock();
            }
        }
    }
    if (installed < PF_CLIENTS) {
        // A bank a foreign stream still uses stays on over its root: keep that table, release the rest.
        SmmuIo io;
        for (unsigned b = failed ? 0 : installed; b < PF_CLIENTS; ++b) {
            bool on = false;
            if (gRoots[b] && gBanks[b].bank != ~0u) {
                IOLockLock(gLock);
                on = fastrpcsmmu::bankOurs(gBanks[b], gRootPa[b], io) && (io.rd(gBanks[b].cb() + kSctlr) & kSctlrM);
                IOLockUnlock(gLock);
            }
            if (on) continue;
            releaseRoot(b);
        }
        if (failed) return failed;
    }
    IOLockLock(gLock);
    __atomic_store_n(&gBanksUp, installed, __ATOMIC_RELEASE);
    gFacts.translating = 1;
    IOLockUnlock(gLock);
    return 0;
}

void pf_dma_check_fault() {
    fastrpcsmmu::Fault f{};
    IOLockLock(gLock);
    if (gFacts.translating)
        for (unsigned b = 0; b < gBanksUp; ++b) {
            const fastrpcsmmu::Fault seen = takeFaultLocked(b);
            if (seen.fsr) f = seen;
        }
    IOLockUnlock(gLock);
    sayFault(f);
}

PfDmaFacts pf_dma_facts() {
    if (!gLock) return {};
    pf_dma_check_fault();
    IOLockLock(gLock);
    PfDmaFacts facts = gFacts;
    facts.bytes = gBudget.used;
    facts.high = gBudget.high_water;
    facts.limit = gBudget.limit;
    uint64_t blocks = 0;
    for (unsigned b = 0; b < PF_CLIENTS; ++b) blocks += gSpace[b].used;
    facts.blocks = (unsigned)blocks;
    facts.bank = gBanksUp ? gBanks[0].bank : 0;
    facts.banks = gBanksUp;
    IOLockUnlock(gLock);
    return facts;
}

OSDefineMetaClassAndStructors(PfBufferMemory, IOBufferMemoryDescriptor)

PfBufferMemory *PfBufferMemory::make(uint64_t requested, bool kernelView, unsigned bank) {
    const uint64_t bytes = pf_dma_allocation_bytes(requested);
    if (bank >= pf_dma_bank_count()) return nullptr;
    const uint64_t cost = pf_dma_buffer_bytes(bytes, false);
    if (!chargeBudget(cost, bytes)) return nullptr;
    PfBufferMemory *memory = new PfBufferMemory;
    if (memory) {
        memory->bank = bank;
        if (memory->initDma(bytes, kernelView)) return memory;
        memory->release();
    }
    returnBudget(cost, true);
    return nullptr;
}

// The VM's own zero-filled, write-combined pages, as PianoA830 takes its user buffers: prepare() wires them wherever they
// are. Without a kernel view the buffer costs no kernel address space.
bool PfBufferMemory::initDma(uint64_t bytes, bool kernelView) {
    if (!initWithPhysicalMask(kernelView ? kernel_task : nullptr,
                              IOOptionBits(kIODirectionInOut) | IOOptionBits(kIOMemoryPageable) |
                              IOOptionBits(kIOMapWriteCombineCache),
                              bytes, PF_POOL_ALIGN, 0)) return false;
    if (prepare() != kIOReturnSuccess) return false;
    wired = true;
    const uint32_t blocks = pf_iova_blocks(bytes);
    tables = tablePages(blocks);
    if (!tables) return false;
    uint64_t *const leaf = static_cast<uint64_t *>(tables->getBytesNoCopy());
    for (uint64_t offset = 0; offset < bytes;) {
        IOByteCount run = 0;
        uint64_t pa = pagePa(this, offset, &run);
        if (!pa || (pa & (kPage - 1)) || run < kPage) return false;
        for (; run >= kPage && offset < bytes; run -= kPage) {
            leaf[offset / kPage] = fastrpcsmmu::pageEntry(pa);
            pa += kPage;
            offset += kPage;
        }
    }
    cleanTable(leaf, blocks * kPage);
    iova = mapBlocks(bank, bytes, tables);
    if (!iova) return false;
    payload = bytes;                        // from here on free() returns the charge
    return true;
}

PfBufferMemory *PfBufferMemory::import(task_t task, uint64_t address, uint64_t bytes, unsigned bank) {
    if (!bytes || (bytes & (kPage - 1)) || !address || (address & (kPage - 1)) || bytes > PF_IOVA_BYTES ||
        bank >= pf_dma_bank_count()) return nullptr;
    const uint64_t cost = pf_dma_buffer_bytes(bytes, true);
    if (!chargeBudget(cost, bytes)) return nullptr;
    PfBufferMemory *memory = new PfBufferMemory;
    if (memory) {
        memory->bank = bank;
        if (memory->initImport(task, address, bytes)) return memory;
        memory->release();
    }
    returnBudget(cost, true);
    return nullptr;
}

// The caller's range, pinned in its task: kIOMemoryPersistent keeps the VM object alive while the caller unmaps its VA.
// The pages are wired (prepare) until free(); the IOBufferMemoryDescriptor base keeps a 4 KiB stub only so its own
// free() has an initialized object, and the imported pages are exposed through the overrides below.
bool PfBufferMemory::initImport(task_t task, uint64_t address, uint64_t bytes) {
    if (!task) return false;
    IOMemoryDescriptor *source = IOMemoryDescriptor::withAddressRange(
        address, bytes, static_cast<IOOptionBits>(kIODirectionInOut) | static_cast<IOOptionBits>(kIOMemoryMapperNone) |
                             static_cast<IOOptionBits>(kIOMemoryPersistent), task);
    if (!source) return false;
    if (source->getLength() != bytes || source->prepare(kIODirectionInOut) != kIOReturnSuccess) {
        source->release();
        return false;
    }
    if (!initWithPhysicalMask(nullptr, IOOptionBits(kIODirectionInOut),
                              kPage, PF_POOL_ALIGN, 0)) {
        source->complete(kIODirectionInOut);
        source->release();
        return false;
    }
    const uint32_t blocks = pf_iova_blocks(bytes);
    tables = tablePages(blocks);
    bool ok = tables != nullptr;
    if (ok) {
        uint64_t *const leaf = static_cast<uint64_t *>(tables->getBytesNoCopy());
        for (uint64_t offset = 0; offset < bytes;) {
            IOByteCount run = 0;
            uint64_t pa = source->getPhysicalSegment(offset, &run, kIOMemoryMapperNone);
            if (!pa || (pa & (kPage - 1)) || run < kPage) {ok = false; break;}
            for (; run >= kPage && offset < bytes; run -= kPage) {
                // phystokv requires a linear mapping, including on the late completion path.
                if (!pianoram::linearMapped(pa)) {ok = false; break;}
                leaf[offset / kPage] = fastrpcsmmu::pageEntry(pa);
                pa += kPage;
                offset += kPage;
            }
            if (!ok) break;
        }
        if (ok) {
            cleanTable(leaf, blocks * kPage);
            maintainImport(tables, bytes, PfCacheOp::Clean);
        }
    }
    if (ok) iova = mapBlocks(bank, bytes, tables);
    if (!ok || !iova) {
        if (tables) {tables->release(); tables = nullptr;}
        source->complete(kIODirectionInOut);
        source->release();
        iova = 0;
        return false;
    }
    imported = source;                      // retained and prepared; free() completes it after the SMMU fence
    payload = bytes;
    return true;
}

void PfBufferMemory::cleanForDsp() {
    if (imported) maintainImport(tables, payload, PfCacheOp::Clean);
}
void PfBufferMemory::invalidateForCpu() {
    if (imported) maintainImport(tables, payload, PfCacheOp::Invalidate);
}

IOByteCount PfBufferMemory::getLength() const {
    return imported ? payload : IOBufferMemoryDescriptor::getLength();
}
addr64_t PfBufferMemory::getPhysicalSegment(IOByteCount offset, IOByteCount *length, IOOptionBits options) {
    if (!imported) return IOBufferMemoryDescriptor::getPhysicalSegment(offset, length, options);
    if (offset >= payload) return 0;
    return imported->getPhysicalSegment(offset, length, options);
}
vm_size_t PfBufferMemory::getCapacity() const {
    return imported ? payload : IOBufferMemoryDescriptor::getCapacity();
}
void *PfBufferMemory::getBytesNoCopy() {
    return imported ? nullptr : IOBufferMemoryDescriptor::getBytesNoCopy();
}

void PfBufferMemory::free() {
    // The translation goes first, and only once the SMMU confirmed it is gone may a caller's pages be unwired and
    // released (imported) or the driver's pages completed. An unconfirmed unmap keeps everything wired.
    if (iova && !unmapBlocks(bank, iova, payload)) {
        IOLog("PianoFastrpc: buffer at %#llx (bank %u): the SMMU did not confirm the unmap, memory retained\n",
              (unsigned long long)iova, bank);
        pf_dma_unconfirmed();
        return;
    }
    const uint64_t cost = pf_dma_buffer_bytes(payload, imported != nullptr);
    if (imported) {
        // A previous reply already returned ownership. Keep any subsequent CPU stores on this final invalidate.
        maintainImport(tables, payload, PfCacheOp::CleanInvalidate);
        imported->complete(kIODirectionInOut);
        imported->release();
        imported = nullptr;
    }
    if (wired) complete();
    if (tables) tables->release();
    IOBufferMemoryDescriptor::free();
    if (cost) returnBudget(cost, false);
}
