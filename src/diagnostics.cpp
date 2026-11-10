// SPDX-License-Identifier: GPL-3.0-or-later
#include "vitasx2/diagnostics.hpp"
#include "vitasx2/elf.hpp"

#include <cstdio>
#include <initializer_list>

namespace vitasx2 {
namespace {
constexpr u32 base = 0x00100000;
constexpr u32 brk = 0x0000000d;
u32 imm(unsigned op, unsigned rs, unsigned rt, int value) {
    return (op << 26) | (rs << 21) | (rt << 16) | u16(value);
}
u32 reg(unsigned fn, unsigned rs, unsigned rt, unsigned rd, unsigned shift = 0) {
    return (rs << 21) | (rt << 16) | (rd << 11) | (shift << 6) | fn;
}
void program(Cpu& cpu, std::initializer_list<u32> words) {
    cpu.reset(base);
    u32 at = base;
    for (u32 word : words) { cpu.write(at, 4, word); at += 4; }
}
void put16(std::vector<u8>& v, std::size_t p, u16 x) { v[p] = u8(x); v[p + 1] = u8(x >> 8); }
void put32(std::vector<u8>& v, std::size_t p, u32 x) {
    for (unsigned i = 0; i < 4; ++i) v[p + i] = u8(x >> (8 * i));
}
std::vector<u8> test_elf() {
    std::vector<u8> v(0x108, 0);
    v[0] = 0x7f; v[1] = 'E'; v[2] = 'L'; v[3] = 'F'; v[4] = v[5] = v[6] = 1;
    put16(v, 16, 2); put16(v, 18, 8); put32(v, 20, 1);
    put32(v, 24, base); put32(v, 28, 52);
    put16(v, 40, 52); put16(v, 42, 32); put16(v, 44, 1);
    put32(v, 52, 1); put32(v, 56, 0x100); put32(v, 60, base);
    put32(v, 68, 8); put32(v, 72, 16); put32(v, 76, 5); put32(v, 80, 4);
    put32(v, 0x100, imm(9, 0, 2, 42)); put32(v, 0x104, brk);
    return v;
}
} // namespace

bool self_tests(Cpu& c, Emit emit, void* context) {
    c.clear_rom();
    unsigned total = 0, passed = 0;
    auto check = [&](const char* name, bool ok) {
        ++total;
        if (ok) ++passed;
        char line[160];
        std::snprintf(line, sizeof(line), "%s %02u %s", ok ? "PASS" : "FAIL", total, name);
        emit(context, line);
    };
    if (!c.ready()) { emit(context, "FAIL: could not allocate EE RAM"); return false; }

    program(c, {imm(9, 1, 2, 1), brk});
    c.GPR.r[1].UD[0] = 0x7fffffff;
    c.GPR.r[2].UD[1] = 0x1122334455667788ULL;
    check("ADDIU wrap/sign + upper 64 bits", c.run(16) == Stop::Break
        && c.GPR.r[2].UD[0] == 0xffffffff80000000ULL && c.GPR.r[2].UD[1] == 0x1122334455667788ULL);

    program(c, {imm(0x19, 1, 2, 1), brk}); c.GPR.r[1].UD[0] = ~u64(0);
    check("DADDIU 64-bit wrap", c.run(16) == Stop::Break && c.GPR.r[2].UD[0] == 0);

    program(c, {imm(0x0b, 1, 2, -1), imm(0x0f, 0, 3, 0x8000), brk}); c.GPR.r[1].UD[0] = 1;
    check("SLTIU signed immediate / LUI", c.run(16) == Stop::Break
        && c.GPR.r[2].UD[0] == 1 && c.GPR.r[3].UD[0] == 0xffffffff80000000ULL);

    program(c, {reg(0x1a, 1, 2, 0), brk});
    c.GPR.r[1].UD[0] = 0x80000000; c.GPR.r[2].UD[0] = 0xffffffff;
    check("DIV INT_MIN / -1", c.run(16) == Stop::Break
        && c.LO.UD[0] == 0xffffffff80000000ULL && c.HI.UD[0] == 0);

    program(c, {reg(0x1a, 1, 2, 0), brk}); c.GPR.r[1].SD[0] = -3;
    check("DIV negative / zero", c.run(16) == Stop::Break && c.LO.UD[0] == 1 && c.HI.SD[0] == -3);

    program(c, {reg(0x1b, 1, 2, 0), brk}); c.GPR.r[1].UD[0] = 0x80000000; c.GPR.r[2].UD[0] = 1;
    check("DIVU result sign extension", c.run(16) == Stop::Break && c.LO.UD[0] == 0xffffffff80000000ULL);

    program(c, {reg(0x18, 1, 2, 3), brk}); c.GPR.r[1].SD[0] = -2; c.GPR.r[2].UD[0] = 3;
    check("MULT HI/LO and EE rd", c.run(16) == Stop::Break && c.LO.SD[0] == -6
        && c.HI.SD[0] == -1 && c.GPR.r[3].SD[0] == -6);

    program(c, {reg(2, 0, 1, 2), reg(0x3c, 0, 3, 4, 1), brk});
    c.GPR.r[1].UD[0] = 0x80000000; c.GPR.r[3].UD[0] = 1;
    check("SRL sign extension / DSLL32", c.run(16) == Stop::Break
        && c.GPR.r[2].UD[0] == 0xffffffff80000000ULL && c.GPR.r[4].UD[0] == 0x200000000ULL);

    program(c, {imm(9, 0, 0, 7), reg(0x21, 1, 1, 0), brk}); c.GPR.r[1].UD[0] = 3;
    check("Zero register is immutable", c.run(16) == Stop::Break && c.GPR.r[0].UD[0] == 0 && c.GPR.r[0].UD[1] == 0);

    program(c, {imm(4, 0, 0, 2), imm(9, 0, 1, 7), imm(9, 0, 1, 99), brk});
    check("Taken branch executes delay slot", c.run(16) == Stop::Break && c.GPR.r[1].UD[0] == 7 && c.instructions == 3);

    program(c, {imm(5, 0, 0, 2), imm(9, 0, 1, 7), imm(9, 1, 1, 1), brk});
    check("Untaken branch keeps delay slot", c.run(16) == Stop::Break && c.GPR.r[1].UD[0] == 8);

    program(c, {imm(0x15, 0, 0, 2), imm(9, 0, 1, 99), imm(9, 0, 2, 7), brk});
    check("Untaken likely annuls delay slot", c.run(16) == Stop::Break && c.GPR.r[1].UD[0] == 0 && c.GPR.r[2].UD[0] == 7);

    program(c, {imm(4, 0, 0, 2), imm(1, 1, 0x18, 3), 0, reg(0x28, 0, 0, 2), brk});
    c.GPR.r[1].UD[0] = 5;
    check("MTSAB is legal inside a delay slot", c.run(16) == Stop::Break && c.GPR.r[2].UD[0] == 6);

    program(c, {(3u << 26) | ((base + 12) >> 2), imm(9, 0, 1, 7), brk, reg(8, 31, 0, 0), imm(9, 1, 1, 1)});
    check("JAL/JR link and both delay slots", c.run(16) == Stop::Break
        && c.GPR.r[31].UD[0] == base + 8 && c.GPR.r[1].UD[0] == 8);

    program(c, {imm(0x2b, 1, 2, 0), imm(0x23, 1, 3, 0), imm(0x27, 1, 4, 0), brk});
    c.GPR.r[1].UD[0] = 0x2000; c.GPR.r[2].UD[0] = 0x80000001;
    check("SW/LW/LWU little endian", c.run(16) == Stop::Break
        && c.GPR.r[3].UD[0] == 0xffffffff80000001ULL && c.GPR.r[4].UD[0] == 0x80000001);

    program(c, {imm(0x3f, 1, 2, 0), imm(0x37, 1, 3, 0), brk});
    c.GPR.r[1].UD[0] = 0xa0002000; c.GPR.r[2].UD[0] = 0x1122334455667788ULL;
    u64 memory = 0;
    const bool sd_ok = c.run(16) == Stop::Break;
    c.read(0x2000, 8, memory);
    check("SD/LD and KSEG1 RAM alias", sd_ok && c.GPR.r[3].UD[0] == memory && memory == 0x1122334455667788ULL);

    program(c, {imm(0x20, 1, 2, 0), imm(0x24, 1, 3, 0), imm(0x21, 1, 4, 0), brk});
    c.GPR.r[1].UD[0] = 0x2000; c.write(0x2000, 2, 0xff80);
    check("Signed/unsigned byte and halfword", c.run(16) == Stop::Break
        && c.GPR.r[2].SD[0] == -128 && c.GPR.r[3].UD[0] == 128 && c.GPR.r[4].SD[0] == -128);

    program(c, {imm(0x23, 1, 0, 1), brk}); c.GPR.r[1].UD[0] = 0x2000;
    check("Unaligned load to zero still faults", c.run(16) == Stop::AddressError && c.fault_pc == base && c.fault_address == 0x2001);

    program(c, {imm(0x23, 1, 2, 0), brk}); c.GPR.r[1].UD[0] = 0x10000000;
    check("MMIO is rejected, never RAM-masked", c.run(16) == Stop::AddressError && c.fault_address == 0x10000000);

    program(c, {0x46000008, brk});
    check("Reserved FPU function stops", c.run(16) == Stop::Unsupported && c.fault_pc == base && c.code == 0x46000008);

    program(c, {imm(4, 0, 0, -1), 0});
    check("Infinite loop is instruction-limited", c.run(100) == Stop::Budget && c.instructions == 100);

    std::string error;
    auto elf = test_elf();
    c.write(base + 8, 8, ~u64(0));
    bool loaded = load_elf(c, elf, error);
    c.read(base + 8, 8, memory);
    check("ELF load, zero BSS and execute", loaded && memory == 0
        && c.run(16) == Stop::Break && c.GPR.r[2].UD[0] == 42);

    elf = test_elf(); elf.pop_back();
    const u64 before = c.GPR.r[2].UD[0];
    check("Truncated ELF is transactional", !load_elf(c, elf, error) && c.GPR.r[2].UD[0] == before);

    elf = test_elf(); put32(elf, 60, 0x10000000);
    check("ELF segment outside RAM rejected", !load_elf(c, elf, error));
    elf = test_elf(); put32(elf, 24, base + 0x100);
    check("ELF entry must be executable", !load_elf(c, elf, error));
    elf = test_elf(); elf[5] = 2;
    check("Big-endian ELF rejected", !load_elf(c, elf, error));
    elf = test_elf(); put32(elf, 28, 0xfffffff0);
    check("Overflowing ELF table rejected", !load_elf(c, elf, error));

    const auto extra = extended_tests(c, emit, context, total);
    passed += extra.passed; total += extra.total;
    const auto system = system_tests(c, emit, context, total);
    passed += system.passed; total += system.total;
    const auto packed = mmi_arithmetic_tests(c, emit, context, total);
    passed += packed.passed; total += packed.total;
    const auto accumulators = mmi_accumulator_tests(c, emit, context, total);
    passed += accumulators.passed; total += accumulators.total;
    const auto fpu = fpu_tests(c, emit, context, total);
    passed += fpu.passed; total += fpu.total;
    const auto conversions = conversion_tests(c, emit, context, total);
    passed += conversions.passed; total += conversions.total;
    const auto arithmetic = fpu_arithmetic_tests(c, emit, context, total);
    passed += arithmetic.passed; total += arithmetic.total;
    const auto divide_unit = fpu_unit_tests(c, emit, context, total);
    passed += divide_unit.passed; total += divide_unit.total;
    const auto composed = fpu_accumulate_tests(c, emit, context, total);
    passed += composed.passed; total += composed.total;
    const auto horizontal = mmi_horizontal_tests(c, emit, context, total);
    passed += horizontal.passed; total += horizontal.total;
    const auto word_mac = mmi_word_mac_tests(c, emit, context, total);
    passed += word_mac.passed; total += word_mac.total;
    const auto rom = rom_tests(c, emit, context, total);
    passed += rom.passed; total += rom.total;
    const auto boot = boot_tests(c, emit, context, total);
    passed += boot.passed; total += boot.total;
    const auto control = cp0_control_tests(c, emit, context, total);
    passed += control.passed; total += control.total;
    const auto intc = intc_tests(c, emit, context, total);
    passed += intc.passed; total += intc.total;
    const auto irq = interrupt_tests(c, emit, context, total);
    passed += irq.passed; total += irq.total;
    const auto lanes = intc_lane_tests(c, emit, context, total);
    passed += lanes.passed; total += lanes.total;
    char summary[100];
    std::snprintf(summary, sizeof(summary), "SELFTEST %u/%u %s", passed, total, passed == total ? "PASS" : "FAIL");
    emit(context, summary);
    return passed == total;
}

void prepare_benchmark(Cpu& cpu) {
    cpu.clear_rom();
    program(cpu, {imm(9, 1, 1, 1), imm(9, 2, 2, -1), imm(5, 2, 0, -3), 0, brk});
    cpu.GPR.r[2].UD[0] = 250000;
}

bool verify_benchmark(const Cpu& c) {
    return c.stop == Stop::Break && c.fault_pc == base + 16 && c.instructions == 1000001
        && c.GPR.r[1].UD[0] == 250000 && c.GPR.r[2].UD[0] == 0
        && !c.exception.valid && !c.exception_count;
}

bool configure_bundled(Cpu& c, BundledProgram program) {
    c.clear_rom();
    if (program == BundledProgram::Intc) { c.request_intc(2); c.request_intc(9); }
    if (program == BundledProgram::Interrupt) c.request_intc(2);
    if (program == BundledProgram::IntcLanes) for(unsigned bit:{0u,7u,15u,23u,31u})c.request_intc(bit);
    c.exception_mode = program == BundledProgram::System || program == BundledProgram::RomVector || program == BundledProgram::Interrupt ? ExceptionMode::Vector : ExceptionMode::Stop;
    return program != BundledProgram::RomVector || install_test_rom(c);
}

bool verify_bundled(const Cpu& c, BundledProgram program) {
    if (c.stop != Stop::Break) return false;
    if (program == BundledProgram::IntcLanes) {
        const u32 expected[]={0xffffff80,0x80,0xffff8080,0x8080,0x80808080,0x8080,0x201,0x301,0x301,0x300,0,0x300};
        for(unsigned i=0;i<12;++i){u64 v=0;if(!c.read(Cpu::scratch_base+4*i,4,v) || v!=expected[i])return false;}
        return c.instructions==40 && c.fault_pc==base+156 && !c.GPR.r[2].UD[0] && c.GPR.r[4].UD[0]==0x300
            && !c.intc_status() && c.intc_mask()==0x300 && !c.intc_pending() && c.cp0_config()==0x440
            && !c.cp0.status && !c.cp0.cause && !c.exception_count && !c.exception.valid && !c.fcr31 && !c.fpu_acc;
    }
    if (program == BundledProgram::Interrupt) {
        const u32 expected[]={base+32,0x400,4,0,4};
        for(unsigned i=0;i<5;++i){u64 value=0;if(!c.read(Cpu::scratch_base+4*i,4,value) || value!=expected[i])return false;}
        return c.instructions==23 && c.fault_pc==base+56 && c.GPR.r[2].UD[0]==0x2468 && c.GPR.r[4].UD[0]==0x400
            && !c.intc_status() && c.intc_mask()==4 && !c.intc_pending() && c.cp0.status==0x10401 && c.cp0.cause==0x400
            && c.cp0.epc==base+32 && c.exception_count==1 && c.exception.valid && c.exception.dispatched
            && c.exception.cause==0x400 && c.exception.epc==base+32 && c.exception.vector==0x80000200 && !c.exception.bad_vaddr;
    }
    if (program == BundledProgram::Intc) {
        const u32 expected[]={0x204,4,0x200,0x200,4,0,4};
        for(unsigned i=0;i<7;++i){u64 value=0;if(!c.read(Cpu::scratch_base+4*i,4,value) || value!=expected[i])return false;}
        return c.instructions==28 && c.fault_pc==base+108 && !c.GPR.r[2].UD[0] && c.GPR.r[4].UD[0]==4
            && !c.intc_status() && c.intc_mask()==4 && !c.intc_pending() && c.cp0_config()==0x440
            && !c.cp0.status && !c.cp0.cause && !c.cp0.epc && !c.exception.valid && !c.exception_count && !c.fcr31 && !c.fpu_acc;
    }
    if (program == BundledProgram::Control) {
        const u32 expected[]={0xfffff47f,0x440,0x10000,0,0x10,0x30010,0x20010};
        for(unsigned i=0;i<7;++i){u64 value=0;if(!c.read(Cpu::scratch_base+4*i,4,value) || value!=expected[i])return false;}
        return c.instructions==31 && c.fault_pc==base+120 && c.GPR.r[2].UD[0]==0x440 && c.GPR.r[4].UD[0]==0x20010
            && c.cp0_config()==0x440 && c.cp0.status==0x20010 && !c.cp0.cause && !c.cp0.epc
            && !c.exception.valid && !c.exception_count && !c.fcr31 && !c.fpu_acc;
    }
    if (program == BundledProgram::RomVector) {
        u64 marker=0,cause=0,data=0;
        return c.has_rom() && c.read(Cpu::scratch_base,4,marker) && marker==0x1357
            && c.read(Cpu::scratch_base+4,4,cause) && cause==0x20
            && c.read(Cpu::scratch_base+8,4,data) && data==0xeacfa085
            && c.fault_pc==base+40 && c.instructions==22 && c.GPR.r[2].UD[0]==0x1359
            && c.GPR.r[4].UD[0]==0x20 && c.GPR.r[31].UD[0]==base+20
            && c.cp0.status==Cpu::status_bev && c.cp0.epc==base+24 && c.cp0.cause==0x20
            && c.exception_count==1 && c.exception.valid && c.exception.dispatched
            && c.exception.vector==0xbfc00380 && c.exception.epc==base+20
            && c.exception.cause==0x20 && c.fcr31==0 && c.fpu_acc==0 && c.sa==0;
    }
    if (program == BundledProgram::Smoke)
        return c.fault_pc == base + 24 && c.instructions == 403 && c.GPR.r[2].UD[0] == 5050;
    if (program == BundledProgram::System) {
        u64 scratch_value = 0, scratch_cause = 0;
        return c.read(Cpu::scratch_base, 4, scratch_value) && c.read(Cpu::scratch_base + 4, 4, scratch_cause)
            && c.fault_pc == base + 36 && c.instructions == 16 && c.GPR.r[2].UD[0] == 0x1235
            && c.GPR.r[4].UD[0] == 0x20 && c.GPR.r[5].UD[0] == base + 24
            && scratch_value == 0x1234 && scratch_cause == 0x20 && c.exception_count == 1
            && c.exception.dispatched && c.exception.epc == base + 20
            && c.cp0.epc == base + 24 && (c.cp0.status & Cpu::status_exl) == 0;
    }
    if (program == BundledProgram::Packed) {
        const u64 expected[] = {0x800000007fffffffULL,0x8000000000000000ULL,
            0x000000007ffffffeULL,0x00000000fffffffeULL,0x3fffffff40000000ULL,0x4000000000000000ULL,
            0x800000007ffffffeULL,0x00000000fffffffeULL};
        bool memory_ok = true;
        for (unsigned i = 0; i < 8; ++i) {
            u64 value = 0;
            memory_ok &= c.read(Cpu::scratch_base + 8 * i, 8, value) && value == expected[i];
        }
        return memory_ok && c.fault_pc == base + 68 && c.instructions == 18
            && c.GPR.r[2].UD[0] == 0x7fffffff && c.GPR.r[4].UD[0] == 0x7ffffffe
            && c.GPR.r[13].UD[0] == 0xffffffffffffffffULL && c.GPR.r[13].UD[1] == 0
            && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Accumulator) {
        const u64 expected[]={0xffffffffffffffebULL,0x0000000080000000ULL,
            0xffffffffffffffebULL,0x0000000080000000ULL,
            0x00000002ffffffd6ULL,0x8000000000000000ULL,
            0xfffffffffffffffeULL,0xffffffff80000000ULL,0xffffffffffffffffULL,0,
            0xffffffffffffffebULL,0x0000000080000000ULL};
        bool memory_ok=true;
        for (unsigned i=0;i<12;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+8*i,8,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+100 && c.instructions==26
            && c.GPR.r[2].UD[0]==0xfffffffffffffffaULL && c.GPR.r[4].UD[0]==0xffffffffffffffffULL
            && c.GPR.r[20].UD[0]==0xffffffffffffffd6ULL && c.GPR.r[21].UD[0]==0xfffffffffffffffaULL
            && c.HI.UD[0]==0xffffffffffffffffULL && c.HI.UD[1]==0xffffffff00000000ULL
            && c.LO.UD[0]==0xffffffffffffffebULL && c.LO.UD[1]==0xffffffff80000000ULL
            && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Cop1) {
        const u32 expected[]={0,0x80000001,0x7fc12345,0x80000000,0x7fc12345,0x00830078};
        bool memory_ok=true;
        for (unsigned i=0;i<6;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+4*i,4,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+148 && c.instructions==34
            && c.GPR.r[2].UD[0]==7 && c.GPR.r[4].UD[0]==0x00830078 && c.fcr31==0x00830078
            && c.fpr[5]==0 && c.fpr[6]==0x80000001 && c.fpr[7]==0x7fc12345
            && c.fpr[8]==0x80000000 && c.fpr[9]==0x7fc12345 && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Convert) {
        const u32 expected[]={0x4b800001,0x01000002,0x4effffff,0x7fffff80,
            0x7fffffff,0x80000000,0xffffffff,0xa583c07b};
        bool memory_ok=true;
        for (unsigned i=0;i<8;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+4*i,4,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+112 && c.instructions==29
            && c.GPR.r[2].UD[0]==0x01000002 && c.GPR.r[4].UD[0]==0xffffffffa583c07bULL
            && c.fcr31==0xa583c07b && c.fpr[2]==0x4b800001 && c.fpr[3]==0x01000002
            && c.fpr[5]==0x4effffff && c.fpr[6]==0x7fffff80 && c.fpr[8]==0x7fffffff
            && c.fpr[10]==0x80000000 && c.fpr[12]==0xffffffff && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Arithmetic) {
        const u32 expected[]={0x40700000,0x3f400000,0x40340000,0x7f7fffff,0x8010,0,0x4018,0x40700000,0x18};
        bool memory_ok=true;
        for (unsigned i=0;i<9;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+4*i,4,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+128 && c.instructions==33
            && c.GPR.r[2].UD[0]==2 && c.GPR.r[4].UD[0]==0x18 && c.fcr31==0x18
            && c.fpu_acc==0x40340000 && c.fpr[3]==0x40700000 && c.fpr[4]==0x3f400000
            && c.fpr[5]==0x40340000 && c.fpr[8]==0x7f7fffff && c.fpr[11]==0
            && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::DivideUnit) {
        const u32 expected[]={0x3eaaaaab,0x3fb504f3,0x40000000,0x20040,0x7f7fffff,0x10060,
            0x7f7fffff,0x20060,0x80000000,0x60,0x3eaaaaab,0x60};
        bool memory_ok=true;
        for(unsigned i=0;i<12;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+4*i,4,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+132 && c.instructions==34
            && c.GPR.r[2].UD[0]==0x3eaaaaab && c.GPR.r[4].UD[0]==0x60 && c.fcr31==0x60
            && c.fpu_acc==0 && c.fpr[3]==0x3eaaaaab && c.fpr[4]==0x3fb504f3
            && c.fpr[7]==0x40000000 && c.fpr[8]==0x7f7fffff && c.fpr[9]==0x7f7fffff
            && c.fpr[11]==0x80000000 && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Composed) {
        const u32 expected[]={0x40700000,0x40100000,0x40300000,0x3f800000,0x3f800000,
            0x20040,0xff7fffff,0x10060,0x3f800000,0x60};
        bool memory_ok=true;
        for(unsigned i=0;i<10;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+4*i,4,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+136 && c.instructions==35
            && c.GPR.r[2].UD[0]==3 && c.GPR.r[4].UD[0]==0x60 && c.fcr31==0x60
            && c.fpu_acc==0x40300000 && c.fpr[4]==0x40700000 && c.fpr[5]==0x40100000
            && c.fpr[6]==0x40300000 && c.fpr[8]==0x3f800000 && c.fpr[10]==0x3f800000
            && c.fpr[12]==0xff7fffff && c.fpr[13]==0x3f800000 && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::WordMac) {
        const u64 expected[]={0x00000001fffffffdULL,0xbfffffff00000000ULL,
            0xfffffffffffffffdULL,0,1,0xffffffffbfffffffULL,
            0x00000000ffffffffULL,0x7fffffff00000000ULL,
            0xffffffffffffffffULL,0,0,0x000000007fffffffULL,
            0x00000001fffffffdULL,0xbfffffff00000000ULL,
            0xfffffffffffffffdULL,0,1,0xffffffffbfffffffULL};
        bool memory_ok=true;
        for(unsigned i=0;i<18;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+8*i,8,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+116 && c.instructions==30 && c.GPR.r[2].UD[0]==u64(-3LL)
            && c.GPR.r[4].UD[0]==1 && c.sa==0 && c.LO.UD[0]==u64(-3LL) && c.LO.UD[1]==0
            && c.HI.UD[0]==1 && c.HI.UD[1]==0xffffffffbfffffffULL && c.fcr31==0 && c.fpu_acc==0
            && !c.exception.valid && !c.exception_count;
    }
    if (program == BundledProgram::Horizontal) {
        const u64 expected[]={0x0000000e00000006ULL,0x0000001e00000016ULL,
            0x0000000400000006ULL,0x0000000c00000016ULL,0x000000080000000eULL,0x000000100000001eULL,
            0x0000000200000002ULL,0x0000000200000002ULL,0xfffffffb00000002ULL,0xfffffff300000002ULL,
            0xfffffff700000002ULL,0xffffffef00000002ULL,0x0f0e0d0c0b0a0908ULL,0x8786858483828180ULL,
            0x868584838281800fULL,0x8e8d8c8b8a898887ULL,0x0908070605040302ULL,0x81800f0e0d0c0b0aULL};
        bool memory_ok=true;
        for(unsigned i=0;i<18;++i) {
            u64 value=0;
            memory_ok &= c.read(Cpu::scratch_base+8*i,8,value) && value==expected[i];
        }
        return memory_ok && c.fault_pc==base+124 && c.instructions==32 && c.GPR.r[2].UD[0]==2
            && c.GPR.r[4].UD[0]==2 && c.sa==2 && c.LO.UD[0]==0xfffffffb00000002ULL
            && c.LO.UD[1]==0xfffffff300000002ULL && c.HI.UD[0]==0xfffffff700000002ULL
            && c.HI.UD[1]==0xffffffef00000002ULL && c.fcr31==0 && c.fpu_acc==0
            && !c.exception.valid && !c.exception_count;
    }
    return c.fault_pc == base + 84 && c.instructions == 22 && c.GPR.r[2].UD[0] == 0x1122340e
        && c.GPR.r[4].UD[0] == 0xca && c.GPR.r[14].UD[0] == 0x11223344
        && c.GPR.r[12].UD[0] == 0x11223344 && c.GPR.r[12].UD[1] == 0xffffffffaabbccddULL
        && c.fpr[4] == 0xca;
}

void report_cpu(const Cpu& c, Emit emit, void* context) {
    char line[180];
    if (c.intc_status() || c.intc_mask()) {
        std::snprintf(line,sizeof(line),"INTC STAT=%08x MASK=%08x pending=%u (instruction-boundary IRQ profile)",
            unsigned(c.intc_status()),unsigned(c.intc_mask()),unsigned(c.intc_pending()));
        emit(context,line);
    }
    std::snprintf(line, sizeof(line), "%s PC=%08x OP=%08x ADDR=%08x", stop_name(c.stop), unsigned(c.fault_pc), unsigned(c.code), unsigned(c.fault_address));
    emit(context, line);
    if (c.fcr31 || c.fpu_acc) {
        std::snprintf(line, sizeof(line), "FCR31=%08x C=%u ACC=%08x",unsigned(c.fcr31),unsigned(bool(c.fcr31 & Cpu::fpu_condition)),unsigned(c.fpu_acc));
        emit(context, line);
    }
    if (c.exception.valid) {
        std::snprintf(line, sizeof(line), "Last EE event: Cause=%08x EPC=%08x BadVAddr=%08x BD=%u",
            unsigned(c.exception.cause), unsigned(c.exception.epc), unsigned(c.exception.bad_vaddr),
            unsigned(c.exception.cause >> 31));
        emit(context, line);
        std::snprintf(line, sizeof(line), "CP0 Status=%08x Cause=%08x EPC=%08x vector=%08x dispatched=%u events=%llu",
            unsigned(c.cp0.status), unsigned(c.cp0.cause), unsigned(c.cp0.epc), unsigned(c.exception.vector),
            unsigned(c.exception.dispatched), static_cast<unsigned long long>(c.exception_count));
        emit(context, line);
    }
    std::snprintf(line, sizeof(line), "Instructions=%llu v0=%016llx a0=%016llx", static_cast<unsigned long long>(c.instructions),
        static_cast<unsigned long long>(c.GPR.r[2].UD[0]), static_cast<unsigned long long>(c.GPR.r[4].UD[0]));
    emit(context, line);
}
} // namespace vitasx2
