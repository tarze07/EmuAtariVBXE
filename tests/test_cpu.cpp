#include <gtest/gtest.h>
#include <array>
#include <vector>
#include "core/cpu/mos6502.hpp"

using namespace atari;

namespace {

class FlatTestBus : public CpuBus {
public:
    std::array<u8, 65536> mem{};
    struct AccessLog { u16 addr; u8 val; bool write; };
    std::vector<AccessLog> log;
    bool record = false;

    u8 cpuRead(u16 addr) override {
        u8 v = mem[addr];
        if (record) log.push_back({addr, v, false});
        return v;
    }
    void cpuWrite(u16 addr, u8 val) override {
        mem[addr] = val;
        if (record) log.push_back({addr, val, true});
    }
};

} // namespace

TEST(Cpu6502Test, ResetAndBasicArithmetic) {
    FlatTestBus bus;
    // Reset vector -> $0200
    bus.mem[0xFFFC] = 0x00;
    bus.mem[0xFFFD] = 0x02;

    // $0200: LDA #$15; CLC; ADC #$27; STA $10; INX; DEX; LDY #$05; DEY
    const u8 prog[] = {
        0xA9, 0x15,       // LDA #$15 (2)
        0x18,             // CLC      (2)
        0x69, 0x27,       // ADC #$27 (2) -> $3C
        0x85, 0x10,       // STA $10  (3)
        0xA2, 0xFF,       // LDX #$FF (2)
        0xE8,             // INX      (2) -> $00, Z=1
        0xCA,             // DEX      (2) -> $FF, N=1
        0xA0, 0x05,       // LDY #$05 (2)
        0x88              // DEY      (2) -> $04
    };
    for (std::size_t i = 0; i < sizeof(prog); ++i) bus.mem[0x0200 + i] = prog[i];

    Mos6502C cpu(bus);
    cpu.reset();
    // Complete 7-cycle reset
    for (int i = 0; i < 7; ++i) cpu.tickCycle();
    EXPECT_EQ(cpu.pc(), 0x0200);

    EXPECT_EQ(cpu.stepInstruction(), 2); // LDA
    EXPECT_EQ(cpu.a(), 0x15);
    EXPECT_EQ(cpu.stepInstruction(), 2); // CLC
    EXPECT_EQ(cpu.stepInstruction(), 2); // ADC
    EXPECT_EQ(cpu.a(), 0x3C);
    EXPECT_EQ(cpu.stepInstruction(), 3); // STA $10
    EXPECT_EQ(bus.mem[0x10], 0x3C);
    EXPECT_EQ(cpu.stepInstruction(), 2); // LDX
    EXPECT_EQ(cpu.stepInstruction(), 2); // INX
    EXPECT_EQ(cpu.x(), 0x00);
    EXPECT_TRUE(cpu.p() & Mos6502C::FLAG_Z);
    EXPECT_EQ(cpu.stepInstruction(), 2); // DEX
    EXPECT_EQ(cpu.x(), 0xFF);
    EXPECT_TRUE(cpu.p() & Mos6502C::FLAG_N);
    EXPECT_EQ(cpu.stepInstruction(), 2); // LDY
    EXPECT_EQ(cpu.stepInstruction(), 2); // DEY
    EXPECT_EQ(cpu.y(), 0x04);
}

TEST(Cpu6502Test, NmosDecimalModeAdcAndSbc) {
    FlatTestBus bus;
    // SED; CLC; LDA #$58; ADC #$46 -> $04 with C=1; SEC; LDA #$50; SBC #$01 -> $49 with C=1
    const u8 prog[] = {
        0xF8,             // SED
        0x18,             // CLC
        0xA9, 0x58,       // LDA #$58
        0x69, 0x46,       // ADC #$46 -> $04, C=1
        0x38,             // SEC
        0xA9, 0x50,       // LDA #$50
        0xE9, 0x01,       // SBC #$01 -> $49, C=1
        0xD8              // CLD
    };
    for (std::size_t i = 0; i < sizeof(prog); ++i) bus.mem[0x0400 + i] = prog[i];

    Mos6502C cpu(bus);
    cpu.setPC(0x0400);
    cpu.stepInstruction(); // SED
    cpu.stepInstruction(); // CLC
    cpu.stepInstruction(); // LDA #$58
    cpu.stepInstruction(); // ADC #$46
    EXPECT_EQ(cpu.a(), 0x04);
    EXPECT_TRUE(cpu.p() & Mos6502C::FLAG_C);

    cpu.stepInstruction(); // SEC
    cpu.stepInstruction(); // LDA #$50
    cpu.stepInstruction(); // SBC #$01
    EXPECT_EQ(cpu.a(), 0x49);
    EXPECT_TRUE(cpu.p() & Mos6502C::FLAG_C);
}

TEST(Cpu6502Test, IndirectJumpPageWrapBugAndBranchTiming) {
    FlatTestBus bus;
    bus.mem[0x03FF] = 0x34;
    bus.mem[0x0300] = 0x12; // 6502 wraps high byte within page $03
    bus.mem[0x0400] = 0x99; // Must NOT be read

    // $02FE: BNE +4 (crosses from $0300 to $0304? Start at $02FD so PC after fetch is $02FF -> +4 = $0303 -> page cross!)
    bus.mem[0x02FD] = 0xD0; // BNE
    bus.mem[0x02FE] = 0x04; // target = $02FF + 4 = $0303 (page cross -> 4 cycles)
    bus.mem[0x0303] = 0x6C; // JMP ($03FF)
    bus.mem[0x0304] = 0xFF;
    bus.mem[0x0305] = 0x03;

    Mos6502C cpu(bus);
    cpu.setPC(0x02FD);
    cpu.setP(0x00); // Z=0 so BNE taken

    EXPECT_EQ(cpu.stepInstruction(), 4); // BNE taken + page cross
    EXPECT_EQ(cpu.pc(), 0x0303);
    EXPECT_EQ(cpu.stepInstruction(), 5); // JMP (ind)
    EXPECT_EQ(cpu.pc(), 0x1234);
}

TEST(Cpu6502Test, RmwDummyWriteAndHaltStalling) {
    FlatTestBus bus;
    bus.mem[0x0020] = 0x41;
    // INC $20 (5 cycles: fetch, zp, read $41, dummy write $41, write $42)
    bus.mem[0x0500] = 0xE6;
    bus.mem[0x0501] = 0x20;

    Mos6502C cpu(bus);
    cpu.setPC(0x0500);
    bus.record = true;

    // Stall for 3 cycles via HALT
    cpu.setHalt(true);
    EXPECT_FALSE(cpu.tickCycle());
    EXPECT_FALSE(cpu.tickCycle());
    EXPECT_FALSE(cpu.tickCycle());
    EXPECT_TRUE(bus.log.empty());

    // Resume and execute INC $20
    cpu.setHalt(false);
    EXPECT_EQ(cpu.stepInstruction(), 5);
    EXPECT_EQ(bus.mem[0x0020], 0x42);

    // Verify dummy write of unmodified $41 occurred before final write of $42
    ASSERT_EQ(bus.log.size(), 5u);
    EXPECT_TRUE(bus.log[3].write);
    EXPECT_EQ(bus.log[3].addr, 0x0020);
    EXPECT_EQ(bus.log[3].val, 0x41);
    EXPECT_TRUE(bus.log[4].write);
    EXPECT_EQ(bus.log[4].val, 0x42);
}

TEST(Cpu6502Test, NmiIrqAndIllegalOpcodes) {
    FlatTestBus bus;
    bus.mem[0xFFFA] = 0x00; bus.mem[0xFFFB] = 0x06; // NMI -> $0600
    bus.mem[0x0600] = 0xA9; bus.mem[0x0601] = 0x77; // LDA #$77
    bus.mem[0x0602] = 0x40;                         // RTI

    // $0300: LAX $10 ($A7 $10), SAX $11 ($87 $11), DCP $11 ($C7 $11)
    bus.mem[0x0010] = 0x5A;
    bus.mem[0x0300] = 0xA7; bus.mem[0x0301] = 0x10; // LAX $10 -> A=X=$5A
    bus.mem[0x0302] = 0x87; bus.mem[0x0303] = 0x11; // SAX $11 -> mem[$11]=$5A
    bus.mem[0x0304] = 0xC7; bus.mem[0x0305] = 0x11; // DCP $11 -> mem[$11]=$59, CMP A($5A) vs $59 -> C=1, Z=0
    bus.mem[0x0306] = 0xEA;                         // NOP

    Mos6502C cpu(bus);
    cpu.setPC(0x0300);

    cpu.stepInstruction(); // LAX
    EXPECT_EQ(cpu.a(), 0x5A);
    EXPECT_EQ(cpu.x(), 0x5A);
    cpu.stepInstruction(); // SAX
    EXPECT_EQ(bus.mem[0x11], 0x5A);

    cpu.triggerNmi();
    cpu.stepInstruction(); // DCP polls NMI at end
    EXPECT_EQ(bus.mem[0x11], 0x59);
    EXPECT_TRUE(cpu.p() & Mos6502C::FLAG_C);

    // Next step services NMI (7 cycles)
    EXPECT_EQ(cpu.stepInstruction(), 7);
    EXPECT_EQ(cpu.pc(), 0x0600);
    cpu.stepInstruction(); // LDA #$77
    EXPECT_EQ(cpu.a(), 0x77);
    cpu.stepInstruction(); // RTI -> back to $0306
    EXPECT_EQ(cpu.pc(), 0x0306);
}

#include "core/media/media.hpp"
#include "core/debug/disasm6502.hpp"

TEST(Cpu6502Test, KlausDormann6502FunctionalTest) {
    std::vector<u8> bin;
    std::string path = std::string(EMU_TEST_DATA_DIR) + "/6502_functional_test.bin";
    ASSERT_TRUE(readBinaryFile(path, bin)) << "Missing Dormann binary at " << path;
    ASSERT_EQ(bin.size(), 65536u);

    FlatTestBus bus;
    std::copy(bin.begin(), bin.end(), bus.mem.begin());

    Mos6502C cpu(bus);
    cpu.setPC(0x0400);

    u16 prev_pc = 0xFFFF;
    u64 max_instructions = 40'000'000;
    for (u64 i = 0; i < max_instructions; ++i) {
        u16 cur_pc = cpu.pc();
        if (cur_pc == prev_pc) {
            // Trapped in jmp * loop — $3469 is official pass address!
            EXPECT_EQ(cur_pc, 0x3469) << "Klaus Dormann 6502 test trapped at failure PC=$"
                                      << std::hex << cur_pc << " after " << std::dec << i << " instructions";
            return;
        }
        prev_pc = cur_pc;
        cpu.stepInstruction();
    }
    FAIL() << "Klaus Dormann 6502 test did not converge within instruction limit (PC=$"
           << std::hex << cpu.pc() << ")";
}

TEST(Cpu6502Test, Disassembler6502Coverage) {
    FlatTestBus bus;
    bus.mem[0x2000] = 0xAD; bus.mem[0x2001] = 0x40; bus.mem[0x2002] = 0xD6; // LDA $D640
    bus.mem[0x2003] = 0xD0; bus.mem[0x2004] = 0xFB;                         // BNE $2000
    bus.mem[0x2005] = 0xA7; bus.mem[0x2006] = 0x80;                         // LAX $80 (illegal)

    auto peek = [&](u16 a) { return bus.mem[a]; };
    auto d0 = disassemble6502(0x2000, peek);
    EXPECT_EQ(d0.length, 3);
    EXPECT_EQ(d0.text, "LDA $D640");

    auto d1 = disassemble6502(0x2003, peek);
    EXPECT_EQ(d1.length, 2);
    EXPECT_EQ(d1.text, "BNE $2000");

    auto d2 = disassemble6502(0x2005, peek);
    EXPECT_EQ(d2.length, 2);
    EXPECT_EQ(d2.text, "LAX $80");
}
