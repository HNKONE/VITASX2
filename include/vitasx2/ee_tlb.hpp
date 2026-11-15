// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vitasx2/ee.hpp"
#include <array>
namespace vitasx2 {
// Explicit descriptor/probe lab. No bus translation, refill, Random or TLBWR.
class EeTlb {
public:
    struct Entry {u32 mask=0,hi=0,lo0=0,lo1=0;bool written=false;};
    struct Registers {u32 index=0,mask=0,hi=0,lo0=0,lo1=0,wired=0;};
    enum class Access { Read, Write, Fetch };
    enum class TranslationStatus { Mapped, Miss, Invalid, Modified, MultipleMatch, Unsupported };
    enum class Target { Physical, Scratchpad };
    struct Translation {
        TranslationStatus status=TranslationStatus::Miss;
        u32 physical=0,slot=0xffffffffu,page_size=0,contiguous_bytes=0;
        unsigned cache_mode=0;
        bool odd=false;
        Target target=Target::Physical;
        u32 scratch_offset=0;
    };
    bool read(unsigned reg,u32& value);
    bool write(unsigned reg,u32 value);
    bool write_indexed();
    bool read_indexed();
    // Native CPU readback preserves EntryLo0.S. The historical descriptor
    // lab keeps its pinned PCSX2 masks through read_indexed().
    bool read_indexed_native();
    void probe();
    // Read-only page resolver; caller owns segment rules, bus dispatch and
    // architectural exceptions. No address is usable unless status is Mapped.
    Translation translate(u32 address,Access access) const;
    // CPU profile additionally resolves defined SPR descriptors. The older
    // descriptor-inspection API and TLBP retain their established raw contract.
    Translation translate_native(u32 address,Access access) const;
    // Hardware fault update, distinct from an explicit guest MTC0 transfer.
    void fault_address(u32 address){registers_.hi=(address&0xffffe000u)|(registers_.hi&0xffu);}
    const Registers& registers() const {return registers_;}
    const std::array<Entry,48>& entries() const {return entries_;}
    u64 reads() const {return reads_;}
    u64 writes() const {return writes_;}
    u64 indexed_reads() const {return indexed_reads_;}
    u64 indexed_writes() const {return indexed_writes_;}
    u64 probes() const {return probes_;}
private:
    bool read_indexed_profile(bool native);
    Translation resolve(u32 address,Access access,bool native) const;
    static bool matches(const Entry& entry,u32 hi);
    u32* selected(unsigned reg);
    Registers registers_{};
    std::array<Entry,48> entries_{};
    u64 reads_=0,writes_=0,indexed_reads_=0,indexed_writes_=0,probes_=0;
};
} // namespace vitasx2
