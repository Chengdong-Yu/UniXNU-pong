/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Sheng's native-controller coherence model, restricted to Pong's actual
 * loader-owned RAM banks. No USB endpoint payload or protocol is implemented
 * here: the selected AppleUSBXDCI owns descriptors, requests and completions.
 */
#pragma once
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <mach/vm_param.h>
namespace PongUsbNative {
struct IdentityDma {
    static constexpr unsigned MaxTables=196;
    struct Table {IOBufferMemoryDescriptor *memory=nullptr;uint64_t physical=0,*words=nullptr;} tables[MaxTables];
    unsigned count=0,bank=0,pages=0,slot=0;
    bool installed=false;
    uint64_t mappedBytes=0;

    void releaseUnpublished() {
        while(count) {
            auto &table=tables[--count];
            table.memory->complete();
            table.memory->release();
            table={};
        }
        mappedBytes=0;
    }
    // Tables have boot lifetime. An uncertain hardware transition never
    // frees page tables that may still be the controller's active walk.
    Table *allocate() {
        if(count==MaxTables)return nullptr;
        auto *memory=IOBufferMemoryDescriptor::withOptions(
            IOOptionBits(kIODirectionInOut)|IOOptionBits(kIOMemoryHostPhysicallyContiguous),PAGE_SIZE,PAGE_SIZE);
        if(!memory)return nullptr;
        if(memory->prepare()!=kIOReturnSuccess){memory->release();return nullptr;}
        const uint64_t physical=memory->getPhysicalSegment(0,nullptr,kIOMemoryMapperNone);
        if(!physical||(physical&4095)||physical>=1ull<<40){memory->complete();memory->release();return nullptr;}
        auto *words=static_cast<uint64_t *>(memory->getBytesNoCopy());bzero(words,4096);
        Table *table=&tables[count++];*table={memory,physical,words};return table;
    }
    Table *child(Table *parent,unsigned index) {
        const uint64_t descriptor=parent->words[index];
        if(descriptor) {
            if((descriptor&3)!=3)return nullptr;
            return tableForDescriptor(descriptor);
        }
        auto *table=allocate();if(table)parent->words[index]=table->physical|3u;return table;
    }
    Table *tableForDescriptor(uint64_t descriptor) {
        const uint64_t physical=descriptor&0x000000fffffff000ull;
        for(unsigned index=0;index<count;++index)if(tables[index].physical==physical)return &tables[index];
        return nullptr;
    }
    bool mapsAddress(uint64_t address) {
        if(!installed || !address || address>=1ull<<36)return false;
        Table *table=&tables[0];
        for(unsigned shift=30;shift>=12;shift-=9) {
            const auto descriptor=table->words[(address>>shift)&511];
            if(shift==12)return (descriptor&3)==3;
            if((descriptor&3)==1)return true;
            if((descriptor&3)!=3 || !(table=tableForDescriptor(descriptor)))return false;
        }
        return false;
    }
    template <typename Range>
    bool make(const Range *ranges,unsigned rangeCount,uint64_t expectedBytes) {
        if(!rangeCount||count)return false;
        Table *root=allocate();if(!root)return false;
        constexpr uint64_t attributes=(1ull<<10)|(3ull<<8)|(1ull<<6);
        for(unsigned i=0;i<rangeCount;i++) {
            const auto range=ranges[i];
            if(!range.start||range.end<=range.start||((range.start|range.end)&4095)||range.end>1ull<<36)return false;
            for(unsigned j=0;j<i;j++)if(range.start<ranges[j].end&&ranges[j].start<range.end)return false;
            uint64_t address=range.start;
            while(address<range.end) {
                const unsigned l1=unsigned(address>>30);
                if(!(address&((1ull<<30)-1))&&range.end-address>=1ull<<30&&!root->words[l1]) {
                    root->words[l1]=address|attributes|1u;address+=1ull<<30;continue;
                }
                Table *middle=child(root,l1);if(!middle)return false;
                const unsigned l2=unsigned((address>>21)&511);
                if(!(address&((1ull<<21)-1))&&range.end-address>=1ull<<21&&!middle->words[l2]) {
                    middle->words[l2]=address|attributes|1u;address+=1ull<<21;continue;
                }
                Table *leaf=child(middle,l2);if(!leaf)return false;
                const unsigned l3=unsigned((address>>12)&511);
                if(leaf->words[l3])return false;
                leaf->words[l3]=address|attributes|3u;address+=4096;
            }
            mappedBytes+=range.end-range.start;
        }
        for(unsigned i=0;i<count;i++)for(uintptr_t at=reinterpret_cast<uintptr_t>(tables[i].words);
            at<reinterpret_cast<uintptr_t>(tables[i].words)+4096;at+=64)
            __asm__ volatile("dc cvac,%0"::"r"(at):"memory");
        __asm__ volatile("dsb sy":::"memory");return mappedBytes==expectedBytes;
    }
    bool install(Map &domain) {
        if(installed||!count||!mappedBytes||!domain.open(0x15000000,0x100000))return false;
        if(!pong_smmu_lease_lock())return false;
        struct Unlock {~Unlock(){pong_smmu_lease_unlock();}} unlock;
        // Reuse the exact-SID planner only after the real firmware queue
        // and event-buffer DMA have been halted. An active foreign context
        // or a masked stream is still a failure, never silently overwritten.
        auto read=[&](unsigned offset){return domain.r(offset);};
        auto write=[&](unsigned offset,uint32_t value){domain.w(offset,value);};
        auto plan=planUfsSmmu(0,tables[0].physical,4096,read,78,120);
        if(plan.error){IOLog("Pong native USB: exact SID0 plan refused: %s\n",plan.error);return false;}
        const char *error=configureUfsSmmu(plan,0,read,write);
        if(error){IOLog("Pong native USB: exact SID0 handoff refused: %s\n",error);return false;}
        bank=plan.bank;pages=plan.pages;slot=plan.slot;
        const unsigned cb=(pages+bank)*4096;
        if(domain.r(cb)!=0)return false;
        domain.w(0x1000+4*bank,(1u<<16)|(0xfu<<12)|(3u<<8));
        const uint32_t oas=(domain.r(0x28)>>4)&7u;
        domain.w(cb+0x10,oas|(7u<<15));
        domain.w(cb+0x30,28u|(1u<<8)|(1u<<10)|(3u<<12)|(1u<<23));
        domain.w(cb+0x20,uint32_t(tables[0].physical));domain.w(cb+0x24,uint32_t(tables[0].physical>>32));
        domain.w(cb+0x28,0);domain.w(cb+0x2c,0);domain.w(cb+0x38,0xff);domain.w(cb+0x3c,0);
        if(domain.r(cb+0x20)!=uint32_t(tables[0].physical)||domain.r(cb+0x24)!=uint32_t(tables[0].physical>>32)||
           domain.r(cb+0x38)!=0xff||domain.r(0x1000+4*bank)!=((1u<<16)|(0xfu<<12)|(3u<<8)))return false;
        domain.w(cb+0x610,0);domain.w(cb+0x7f0,0);
        unsigned retries=0;
        while(domain.r(cb+0x7f4)&1){if(++retries==10000)return false;IODelay(1);}
        domain.w(cb+0x58,domain.r(cb+0x58));
        const uint32_t control=1u|(1u<<1)|(1u<<2)|(1u<<5)|(1u<<12);
        domain.w(cb,control);
        const uint32_t observed=domain.r(cb),tcr2=domain.r(cb+0x10);
        // Same hardware-defined readback handling as upstream
        // ArmSmmu4KValidateContextReadback: ASIDPNE is a hint and may
        // clear on read. Only that written1 -> observed0 is accepted;
        // M, fault recording and every other requested control still match.
        const uint32_t asidpneClear=control&~observed&0x1000u;
        const uint32_t expectedTcr2=oas|(7u<<15);
        const uint32_t tbiSet=tcr2&~expectedTcr2&0x60u;
        installed=!((observed^control)&~asidpneClear)&&
            !((tcr2^expectedTcr2)&~tbiSet)&&
            domain.r(cb+0x30)==(28u|(1u<<8)|(1u<<10)|(3u<<12)|(1u<<23))&&
            domain.r(cb+0x20)==uint32_t(tables[0].physical)&&domain.r(cb+0x24)==uint32_t(tables[0].physical>>32)&&
            domain.r(cb+0x28)==0&&domain.r(cb+0x2c)==0&&domain.r(cb+0x38)==0xff&&domain.r(cb+0x3c)==0&&
            domain.r(0x1800+4*bank)==1&&domain.r(0x1000+4*bank)==((1u<<16)|(0xfu<<12)|(3u<<8))&&
            domain.r(0x800+4*slot)==0x80000000u&&domain.r(0xc00+4*slot)==bank;
        IOLog("Pong native USB: coherent SID0 bank=%u slot=%u tables=%u owned_RAM_MiB=%llu SCTLR=%x expected=%x TCR2=%x installed=%u\n",
            bank,slot,count,mappedBytes>>20,observed,control,tcr2,installed);
        return installed;
    }
};
}
