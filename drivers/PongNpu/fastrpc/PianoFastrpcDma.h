// SPDX-License-Identifier: BSD-2-Clause-Patent
// The DSP's memory in the kernel: one stage-1 context bank per client compute-cb (FastrpcSmmu.h) and the buffers behind them.
#pragma once
#include <stdint.h>
enum class PfCacheOp {Clean, Invalidate, CleanInvalidate};
#ifdef PF_DMA_HOST_TEST
#include "tests/dma_shim.h"
#else
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOMemoryDescriptor.h>
#endif
#include "PianoFastrpcPool.h"
#include "PianoFastrpcPlan.h"
#include "tests/fastrpc_sysctl_text.h"   // PfDmaFacts and its text (shared with the host tests)

// Before the first thread that uses any of this. ram: the managed memory, for the budget.
bool pf_dma_init(uint64_t ram);
// Install a contiguous prefix of compute banks. Resource exhaustion after the first leaves that prefix usable.
int pf_dma_start();
// Published once at start. Safe to query under the process lock.
unsigned pf_dma_bank_count();
// Log and clear what the banks recorded: the first access the DSP made outside its buffers since the last look. A transport
// error, an unmap and a read of the state look.
void pf_dma_check_fault();
PfDmaFacts pf_dma_facts();
// The driver's: the SMMU did not confirm that a buffer's translation is gone. No lock is held.
void pf_dma_unconfirmed();

// One DSP buffer: its wired pages (or a caller's imported, wired pages), its level-3 tables, its address and its budget
// charge. The table slot, every invoke that uses the buffer and every CPU mapping hold a reference, so all four go back
// together at the last one. bank is the compute-cb index (0..PF_CLIENTS-1); dsp() is (cb reg << 32) | iova.
class PfBufferMemory : public IOBufferMemoryDescriptor {
    OSDeclareDefaultStructors(PfBufferMemory)
    IOBufferMemoryDescriptor *tables = nullptr;
    IOMemoryDescriptor *imported = nullptr;   // retained and prepared; complete()d only after the SMMU fence
    uint64_t payload = 0;                  // mapped bytes only, excluding tables and any import stub
    bool wired = false;
    bool initDma(uint64_t bytes, bool kernelView);
    bool initImport(task_t task, uint64_t address, uint64_t bytes);
public:
    uint64_t iova = 0;
    unsigned bank = 0;
    uint64_t bytes() const {return payload;}
    uint64_t dsp() const {return pf_dsp_addr(pf_compute_cb(bank)->reg, iova);}
    // The driver's own zero-filled write-combined pages in bank (default 0: compute-cb@1).
    static PfBufferMemory *make(uint64_t requested, bool kernelView = false, unsigned bank = 0);
    // Zero-copy import of a caller's already-mapped, page-aligned range: the pages are pinned (prepared) here and stay
    // wired until unmap is confirmed; complete() and release() follow the SMMU fence. The caller may unmap its VA
    // meanwhile (kIOMemoryPersistent), as PianoA830's BoImport does. The imported pages belong to the caller: this
    // buffer is their single owner in the budget charge (charged once, returned once on free; kept on an unconfirmed
    // unmap) and never frees them itself.
    static PfBufferMemory *import(task_t task, uint64_t address, uint64_t bytes, unsigned bank = 0);
    // Full-page ownership transfers. The DSP may write even a nominal input. WC allocations need only dmaBarrier().
    bool isImport() const {return imported != nullptr;}
    void cleanForDsp();
    void invalidateForCpu();
    // Imported pages are read from the source descriptor; an imported buffer has no kernel view of its own.
    IOByteCount getLength() const override;
    addr64_t getPhysicalSegment(IOByteCount offset, IOByteCount *length, IOOptionBits options = 0) override;
    vm_size_t getCapacity() const override;
    void *getBytesNoCopy() override;
    void free() override;
};
