// SPDX-License-Identifier: BSD-2-Clause-Patent
// Each CDSP compute-cb's streams through one stage-1 context bank of the apps SMMU: the bank, its stream matches and the
// 32-bit table that gives every DSP buffer one contiguous address over scattered pages, as Linux's per-bank IOMMU domain does
// (sm8750.dtsi compute-cb@1, drivers/misc/fastrpc.c). Portable: the host tests run it against a register model and walk the
// table as the SMMU would.
//
// After package/PianoVideo/VideoSmmu.h (BSD-2-Clause-Patent, UPSTREAM): its register words, the bank search from one below the
// top, the check of everything found right before the first write, translation off while the bank is programmed, every S2CR
// before any SMR, the bank off again when it is given up, and TLB maintenance with non-zero values (Gunyah traps this MMIO).
// What differs here:
//   - per-CB stream matches, and an entry that already covers only our streams is retargeted in place;
//   - ACTLR = 0x303, Linux's prefetch setting for qcom,fastrpc-compute-cb (arm-smmu-qcom.c);
//   - HUPCF, and a fault is cleared when it is read: one stray access must not stop the bank for every client;
//   - the table grows by whole 2 MiB blocks. A buffer owns the level-3 tables of its blocks, so mapping and unmapping write
//     level-2 entries only and no table is shared between two buffers.
#pragma once
#include <stdint.h>
#include "PianoFastrpcPlan.h"
#include "PianoFastrpcPool.h"

namespace fastrpcsmmu {

constexpr uint32_t kScr0 = 0x000, kIdr0 = 0x020, kIdr1 = 0x024, kIdr2 = 0x028, kTlbiAllNsnh = 0x068, kTlbGsync = 0x070, kTlbGstatus = 0x074;
constexpr uint32_t smrOffset(unsigned n) {return 0x800 + 4 * n;}
constexpr uint32_t s2crOffset(unsigned n) {return 0xc00 + 4 * n;}
constexpr uint32_t cbarOffset(unsigned n) {return 0x1000 + 4 * n;}
constexpr uint32_t cba2rOffset(unsigned n) {return 0x1800 + 4 * n;}
constexpr uint32_t kSctlr = 0x000, kActlr = 0x004, kResume = 0x008, kTcr2 = 0x010, kTtbr0Lo = 0x020, kTtbr0Hi = 0x024,
                   kTtbr1Lo = 0x028, kTtbr1Hi = 0x02c, kTcr = 0x030, kContextIdr = 0x034, kMair0 = 0x038, kMair1 = 0x03c,
                   kFsr = 0x058, kFarLo = 0x060, kFarHi = 0x064, kFsynr0 = 0x068, kTlbiAll = 0x618, kTlbSync = 0x7f0,
                   kTlbStatus = 0x7f4;
constexpr uint32_t kValid = 1u << 31, kS2crRoute = 0x300ffu;        // SMR.VALID; S2CR's type and bank
constexpr uint32_t kExtendedIds = 1u << 3;                          // sCR0.EXIDENABLE: another stream-match layout
constexpr uint32_t kSctlrM = 1u << 0;
constexpr uint32_t kSctlrHupcf = 1u << 8;                           // go on serving accesses while a fault is recorded
constexpr uint32_t kSctlrOn = kSctlrM | 1u << 1 | 1u << 2 | 1u << 5 | kSctlrHupcf | 1u << 12;   // M TRE AFE CFRE HUPCF ASIDPNE
// ASIDPNE reads back 0 on this SMMU. HUPCF is optional in the architecture: without it takeFault() still ends the block.
constexpr uint32_t kSctlrRequired = kSctlrOn & ~(kSctlrHupcf | 1u << 12);
constexpr uint32_t kActlrCompute = 3u << 8 | 1u << 1 | 1u << 0;     // deep prefetch, CPRE, CMTLB
constexpr uint32_t kCbarStage1 = 1u << 16 | 0xfu << 12 | 3u << 8;   // stage 1, stage 2 bypass
constexpr uint32_t kTcrWord = 32u | 1u << 23;                       // T0SZ 32, non-cacheable walks, 4 KiB, EPD1
constexpr uint32_t kTcr2Fields = 0x0003801fu;
constexpr uint32_t tcr2For(unsigned pasize) {return pasize | 7u << 15;}   // SEP 7: SEP 0 faults addresses with bit 31 set
constexpr uint32_t kMair0Word = 0x44;                               // attribute 0: Normal non-cacheable
constexpr uint32_t kFsrFaults = 0xc00001feu, kFsrStalled = 1u << 30;
constexpr unsigned kPaBits[6] = {32, 36, 40, 42, 44, 48};
constexpr unsigned kMaxStreams = PF_CB_STREAMS;                      // a compute CB's routed stream IDs (expanded from DT)
constexpr unsigned kStreams = 4;
constexpr uint16_t kStream[kStreams] = {PF_STREAM_PRIMARY, PF_STREAM_ALT1, PF_STREAM_ALT2, PF_STREAM_ALT2 | PF_STREAM_ALT2_MASK};

// ---- the table ----
// The 32-bit input space: one level-1 page (512 entries of 1 GiB, TTBR0) and a level-2 page per GiB (0..3), two pages per
// 1 GiB. Each bank owns its root pages; a buffer owns the level-3 pages of its 2 MiB blocks. blockEntry(root, iova)
// is root[0..511] level 1 and root[512 + (iova >> 21)] for the level-2 entry of the 2 MiB block at iova (page 1+g holds
// the entries of GiB g). PF_IOVA_BYTES spans 3.5 GiB; all four level-2 pages stay allocated so any 32-bit iova indexes.
constexpr uint64_t kPage = 4096, kOutMask = 0x0000fffffffff000ull;
constexpr unsigned kL1Entries = 4;
constexpr unsigned kRootPages = 1 + kL1Entries;
constexpr uint64_t tableEntry(uint64_t pa) {return (pa & kOutMask) | 3;}
// nG, AF, outer shareable, read-write, attribute 0, executable (the PD runs code from these pages): io-pgtable-arm.c's word for
// a non-coherent read-write page. nG ties the TLB entry to our ASID; a global one could answer another bank's lookup.
constexpr uint64_t pageEntry(uint64_t pa) {return (pa & kOutMask) | 1ull << 11 | 1ull << 10 | 2ull << 8 | 1ull << 6 | 3;}

inline void initRoot(uint64_t *root, const uint64_t pa[kRootPages])
{
    for (unsigned i = 0; i < kRootPages * 512; ++i) root[i] = 0;
    for (unsigned g = 0; g < kL1Entries; ++g) root[g] = tableEntry(pa[1 + g]);
}
// The level-2 entry of the 2 MiB block at iova.
inline uint64_t *blockEntry(uint64_t *root, uint64_t iova) {return root + 512 + (iova >> 21);}

// The address the SMMU translates iova to, 0 when it faults. Table(pa) gives the CPU's view of a table page.
template <class Table>
uint64_t walk(uint64_t rootPa, uint64_t iova, Table table)
{
    if (iova >> 32) return 0;
    const unsigned index[3] = {unsigned(iova >> 30), unsigned(iova >> 21) & 511u, unsigned(iova >> 12) & 511u};
    uint64_t at = rootPa;
    for (unsigned level = 0; level < 3; ++level) {
        const uint64_t *page = table(at);
        if (!page || (page[index[level]] & 3) != 3) return 0;
        at = page[index[level]] & kOutMask;
        if (level == 2 && page[index[2]] != pageEntry(at)) return 0;
    }
    return at | (iova & 0xfff);
}

// ---- the bank ----
// The words of a free bank that another driver changes when it takes it. SCTLR is last: a recheck reads it right before our
// first write.
constexpr unsigned kFoundWords = 12;
constexpr uint32_t kFoundBankWords[kFoundWords - 2] = {kTcr2, kTcr, kTtbr0Lo, kTtbr0Hi, kTtbr1Lo, kTtbr1Hi, kContextIdr, kMair0,
                                                      kMair1, kSctlr};
struct Bank {
    unsigned groups = 0, pages = 0, banks = 0, bank = ~0u, pasize = 0;
    unsigned nstreams = 0;
    uint16_t stream[kMaxStreams] = {};                      // the CB's stream IDs this bank translates for
    unsigned group[kMaxStreams] = {};
    uint32_t match[kMaxStreams] = {};                       // the SMR each stream uses
    uint32_t smr[kMaxStreams] = {}, s2cr[kMaxStreams] = {}; // the group's words as plan() found them
    uint32_t words[kFoundWords] = {};                       // the bank's
    uint8_t existing[kMaxStreams] = {};
    bool exhausted = false;
    const char *error = nullptr;
    uint32_t cb() const {return (pages + bank) * 4096;}
    uint32_t foundWord(unsigned i) const
    {
        return i == 0 ? cbarOffset(bank) : i == 1 ? cba2rOffset(bank) : cb() + kFoundBankWords[i - 2];
    }
    bool ours(unsigned g) const
    {
        for (unsigned k = 0; k < nstreams; ++k) if (group[k] == g) return true;
        return false;
    }
    bool inStreams(uint32_t sid) const
    {
        for (unsigned k = 0; k < nstreams; ++k) if (stream[k] == sid) return true;
        return false;
    }
};

inline bool covers(uint32_t smr, uint16_t sid)
{
    return (smr & kValid) && ((smr ^ sid) & 0x7fffu & ~((smr >> 16) & 0x7fffu)) == 0;
}
// True when every stream ID the SMR covers is one of the CB's streams (so the group can be retargeted in place).
inline bool onlyOurs(uint32_t smr, const uint16_t *streams, unsigned nstreams)
{
    const uint32_t mask = (smr >> 16) & 0x7fffu, id = (smr & 0x7fffu) & ~mask;
    uint32_t sub = 0;
    for (;;) {
        const uint16_t sid = (uint16_t)(id | sub);
        bool mine = false;
        for (unsigned k = 0; k < nstreams; ++k) mine |= streams[k] == sid;
        if (!mine) return false;
        if (sub == mask) break;
        sub = (sub - mask) & mask;
    }
    return true;
}

inline void mark(uint64_t *set, unsigned n) {set[(n & 127u) / 64] |= 1ull << (n % 64);}
inline bool marked(const uint64_t *set, unsigned n) {return (set[(n & 127u) / 64] >> (n % 64)) & 1u;}

// Io: uint32_t rd(offset), void wr(offset, value), bool idle(offset) (waits until bit 0 reads 0, bounded).
// The banks that translate, and the ASIDs they hold.
template <class Io>
void activeBanks(const Bank &p, Io &io, uint64_t *active, uint64_t *asid)
{
    for (unsigned b = 0; b < p.banks; ++b) {
        const uint32_t cb = (p.pages + b) * 4096;
        if (!(io.rd(cb + kSctlr) & kSctlrM)) continue;
        mark(active, b);
        if (!((io.rd(cbarOffset(b)) >> 16) & 3u)) continue;      // stage 2 has no ASID
        mark(asid, (io.rd(cb + kTtbr0Hi) >> 16) & 0xffu);
        mark(asid, (io.rd(cb + kTtbr1Hi) >> 16) & 0xffu);
    }
}

// Never retarget a stream already installed for another client, even when its SMR is an exact match.
// Scan every valid SMR below, including those of earlier banks.
template <class Io>
__attribute__((noinline)) Bank plan(Io &io, uint64_t window, uint64_t dramTop, const uint16_t *streams,
          unsigned nstreams, const Bank *installed = nullptr, unsigned count = 0)
{
    Bank p;
    if (!streams || !nstreams || nstreams > kMaxStreams) {p.error = "no compute streams for the bank"; return p;}
    for (unsigned k = 0; k < nstreams; ++k) p.stream[k] = streams[k];
    p.nstreams = nstreams;
    for (unsigned b = 0; b < count; ++b)
        for (unsigned k = 0; k < nstreams; ++k)
            if (installed[b].inStreams(streams[k])) {p.error = "compute stream already assigned"; return p;}
    const uint32_t idr0 = io.rd(kIdr0), idr1 = io.rd(kIdr1), idr2 = io.rd(kIdr2);
    if (!(idr0 & 1u << 30) || !(idr2 & 1u << 12)) {p.error = "no stage 1 with 4 KiB AArch64 tables"; return p;}
    p.groups = idr0 & 0xffu;
    if (p.groups > 128) p.groups = 128;      // Qualcomm: groups above 128 do not behave architecturally
    p.banks = idr1 & 0xffu;
    p.pages = 1u << (((idr1 >> 28) & 7u) + 1);
    if ((idr1 >> 31) || !p.groups || p.banks < 2 || p.banks > 128 || uint64_t(p.pages + p.banks) * 4096 > window) {
        p.error = "unsupported SMMU geometry";
        return p;
    }
    if (io.rd(kScr0) & kExtendedIds) {p.error = "extended stream IDs change the stream-match layout"; return p;}
    const unsigned oas = (idr2 >> 4) & 0xfu;
    p.pasize = oas > 5 ? 5 : oas;
    if (!dramTop || (dramTop - 1) >> kPaBits[p.pasize]) {p.error = "the SMMU's output does not reach all DRAM"; return p;}

    uint64_t taken[2] = {}, asid[2] = {};    // banks a stream translates through; ASIDs an active bank holds
    uint8_t seen[kMaxStreams] = {};
    for (unsigned g = 0; g < p.groups; ++g) {
        const uint32_t smr = io.rd(smrOffset(g));
        if (!(smr & kValid)) continue;
        const uint32_t s2cr = io.rd(s2crOffset(g));
        if (!((s2cr >> 16) & 3u)) mark(taken, s2cr & 0xffu);
        for (unsigned k = 0; k < nstreams; ++k) {
            if (!covers(smr, p.stream[k])) continue;
            if (seen[k]++) {p.error = "a compute stream matches several stream-match groups"; return p;}
            if (!onlyOurs(smr, p.stream, nstreams)) {p.error = "a compute stream sits in a wider stream-match group"; return p;}
            p.group[k] = g;
            p.match[k] = p.smr[k] = smr;
            p.s2cr[k] = s2cr;
            p.existing[k] = 1;
        }
    }
    unsigned next = 0;
    for (unsigned k = 0; k < nstreams; ++k) {
        if (p.existing[k]) continue;
        for (; next < p.groups; ++next) {
            if (!((p.smr[k] = io.rd(smrOffset(next))) & kValid)) break;
        }
        if (next == p.groups) {p.exhausted = true; p.error = "no free stream-match group"; return p;}
        p.s2cr[k] = io.rd(s2crOffset(next));
        p.group[k] = next++;
        p.match[k] = kValid | p.stream[k];
    }
    activeBanks(p, io, taken, asid);
    for (unsigned b = p.banks - 1; b-- > 0;) {                   // banks - 2 down to 0; our ASID is the bank's number
        if (marked(taken, b) || marked(asid, b)) continue;
        p.bank = b;
        for (unsigned i = 0; i < kFoundWords; ++i) p.words[i] = io.rd(p.foundWord(i));
        if (p.words[kFoundWords - 1] & kSctlrM) continue;        // taken since the scan
        return p;
    }
    p.exhausted = true;
    p.error = "no free context bank";
    return p;
}

template <class Io>
bool bankSync(const Bank &p, Io &io)
{
    io.wr(p.cb() + kTlbiAll, 0xffffffffu);
    io.wr(p.cb() + kTlbSync, 0xffffffffu);
    return io.idle(p.cb() + kTlbStatus);
}
template <class Io>
bool globalSync(Io &io)
{
    io.wr(kTlbiAllNsnh, 0xffffffffu);
    io.wr(kTlbGsync, 0xffffffffu);
    return io.idle(kTlbGstatus);
}

// No lock spans the kexts that program this SMMU, and several start in the same second, so another one may pick the bank or a
// group that plan() found free. Three checks make a lost race a new plan: the groups and the bank right before each is first
// written, and all of it once more when our words are in.
template <class Io>
const char *foreignConflict(const Bank &p, Io &io)
{
    for (unsigned g = 0; g < p.groups; ++g) {
        const uint32_t smr = io.rd(smrOffset(g));
        if (!(smr & kValid) || p.ours(g)) continue;
        for (unsigned k = 0; k < p.nstreams; ++k)
            if (covers(smr, p.stream[k])) return "another driver routed a compute stream";
        if ((io.rd(s2crOffset(g)) & kS2crRoute) == p.bank) return "another driver's stream uses the bank";
    }
    return nullptr;
}
template <class Io>
const char *groupsChanged(const Bank &p, Io &io)
{
    if (const char *lost = foreignConflict(p, io)) return lost;
    for (unsigned k = 0; k < p.nstreams; ++k)
        if (io.rd(smrOffset(p.group[k])) != p.smr[k] || io.rd(s2crOffset(p.group[k])) != p.s2cr[k])
            return "another driver took a stream-match group";
    return nullptr;
}
template <class Io>
const char *bankChanged(const Bank &p, Io &io)
{
    uint64_t active[2] = {}, asid[2] = {};
    activeBanks(p, io, active, asid);
    if (marked(asid, p.bank)) return "another bank holds our ASID";
    for (unsigned i = 0; i < kFoundWords; ++i)
        if (io.rd(p.foundWord(i)) != p.words[i]) return "another driver took the bank";
    return nullptr;
}
template <class Io>
bool bankOurs(const Bank &p, uint64_t rootPa, Io &io)
{
    return io.rd(p.cb() + kTtbr0Lo) == uint32_t(rootPa) && (io.rd(p.cb() + kTtbr0Hi) & 0xffffu) == uint32_t(rootPa >> 32);
}
template <class Io>
bool routeOurs(const Bank &p, unsigned k, Io &io)
{
    return io.rd(smrOffset(p.group[k])) == p.match[k] && (io.rd(s2crOffset(p.group[k])) & kS2crRoute) == p.bank;
}
template <class Io>
bool foreignRoute(const Bank &p, Io &io)
{
    for (unsigned g = 0; g < p.groups; ++g)
        if (!p.ours(g) && (io.rd(smrOffset(g)) & kValid) && (io.rd(s2crOffset(g)) & kS2crRoute) == p.bank) return true;
    return false;
}
template <class Io>
const char *owned(const Bank &p, uint64_t rootPa, Io &io)
{
    if (!bankOurs(p, rootPa, io) || !(io.rd(p.cb() + kSctlr) & kSctlrM)) return "another driver took the bank";
    for (unsigned k = 0; k < p.nstreams; ++k)
        if (!routeOurs(p, k, io)) return "another driver took a stream-match group";
    return foreignConflict(p, io);
}

// Give back what is ours after a failed install(): the routes as found, then the bank off. A bank that a foreign stream uses
// or that holds another driver's table stays on: with translation off that stream would reach physical memory untranslated.
template <class Io>
void withdraw(const Bank &p, uint64_t rootPa, Io &io)
{
    for (unsigned k = 0; k < p.nstreams; ++k) {
        if (!routeOurs(p, k, io)) continue;
        if (p.existing[k]) io.wr(s2crOffset(p.group[k]), p.s2cr[k]);
        else io.wr(smrOffset(p.group[k]), p.match[k] & ~kValid);
    }
    if (!bankOurs(p, rootPa, io) || foreignRoute(p, io)) return;
    globalSync(io);
    io.wr(p.cb() + kSctlr, 0);
    bankSync(p, io);
}

struct Fault {uint32_t fsr = 0, fsynr0 = 0; uint64_t far = 0;};
// The bank's recorded fault (fsr 0: none), read and cleared as Linux's arm_smmu_context_fault() does. While it is recorded, an
// SMMU without HUPCF terminates every later access through the bank.
template <class Io>
Fault takeFault(const Bank &p, Io &io)
{
    const uint32_t cb = p.cb();
    Fault f;
    f.fsr = io.rd(cb + kFsr) & kFsrFaults;
    if (!f.fsr) return f;
    f.fsynr0 = io.rd(cb + kFsynr0);
    f.far = io.rd(cb + kFarLo) | uint64_t(io.rd(cb + kFarHi)) << 32;
    io.wr(cb + kFsr, f.fsr);
    if (f.fsr & kFsrStalled) io.wr(cb + kResume, 1);
    return f;
}

// Program the bank over the root table, then route the streams to it. nullptr on success, else what failed. PD code must not
// run on the streams yet: a retargeted entry changes translation at once.
template <class Io>
__attribute__((noinline)) const char *install(const Bank &p, uint64_t rootPa, Io &io)
{
    if (p.error) return p.error;
    if (!rootPa || (rootPa & 0xfff) || rootPa >> kPaBits[p.pasize]) return "the table is outside the SMMU's reach";
    const uint32_t cb = p.cb(), asid = uint32_t(p.bank) << 16;
    const struct {uint32_t off, word, mask;} words[] = {
        {cba2rOffset(p.bank), 1, ~0u}, {cbarOffset(p.bank), kCbarStage1, ~0u},
        {cb + kTcr2, tcr2For(p.pasize), kTcr2Fields}, {cb + kTcr, kTcrWord, ~0u},
        {cb + kTtbr0Lo, uint32_t(rootPa), ~0u}, {cb + kTtbr0Hi, uint32_t(rootPa >> 32) | asid, ~0u},
        {cb + kTtbr1Lo, 0, ~0u}, {cb + kTtbr1Hi, asid, ~0u}, {cb + kContextIdr, 0, 0},
        {cb + kMair0, kMair0Word, ~0u}, {cb + kMair1, 0, ~0u}, {cb + kActlr, kActlrCompute, 0},
    };
    if (const char *lost = groupsChanged(p, io)) return lost;
    if (const char *lost = bankChanged(p, io)) return lost;
    io.wr(cb + kSctlr, 0);
    if (io.rd(cb + kSctlr) & kSctlrM) return "the bank's translation did not stop";
    for (const auto &w : words) io.wr(w.off, w.word);
    takeFault(p, io);
    if (!bankSync(p, io)) return "the bank's TLB sync did not finish";
    io.wr(cb + kSctlr, kSctlrOn);
    if ((io.rd(cb + kSctlr) ^ kSctlrOn) & kSctlrRequired) return "the bank's SCTLR does not read back";
    for (const auto &w : words)
        if ((io.rd(w.off) ^ w.word) & w.mask) return "a bank register does not read back";
    if (const char *lost = groupsChanged(p, io)) return lost;
    for (unsigned k = 0; k < p.nstreams; ++k) io.wr(s2crOffset(p.group[k]), p.bank);
    for (unsigned k = 0; k < p.nstreams; ++k)
        if ((io.rd(s2crOffset(p.group[k])) & kS2crRoute) != p.bank) return "a stream's S2CR does not read back";
    for (unsigned k = 0; k < p.nstreams; ++k)
        if (!p.existing[k]) io.wr(smrOffset(p.group[k]), p.match[k]);
    if (!globalSync(io)) return "the global TLB sync did not finish";
    return owned(p, rootPa, io);
}

}  // namespace fastrpcsmmu
