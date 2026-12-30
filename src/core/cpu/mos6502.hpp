#pragma once

#include "core/types.hpp"

namespace atari {

class CpuBus {
public:
    virtual ~CpuBus() = default;
    virtual u8 cpuRead(u16 addr) = 0;
    virtual void cpuWrite(u16 addr, u8 val) = 0;
};

// Cycle-accurate MOS 6502C (SALLY) processor with HALT support and illegal opcodes.
class Mos6502C {
public:
    enum Flag : u8 {
        FLAG_C = 0x01,
        FLAG_Z = 0x02,
        FLAG_I = 0x04,
        FLAG_D = 0x08,
        FLAG_B = 0x10,
        FLAG_U = 0x20,
        FLAG_V = 0x40,
        FLAG_N = 0x80
    };

    explicit Mos6502C(CpuBus& bus);

    void reset();
    void setPC(u16 pc);

    // Execute exactly 1 machine cycle.
    // Returns true if a CPU cycle was executed, false if stalled by HALT.
    bool tickCycle();

    // Execute one complete instruction (for debugging / unit tests).
    // Returns number of cycles consumed.
    int stepInstruction();

    // Control lines
    void setHalt(bool halted) { halted_ = halted; }
    bool isHalted() const { return halted_; }
    void setIrqLine(bool active) { irq_line_ = active; }
    void triggerNmi() { nmi_pending_ = true; }
    void setNmiLine(bool active) {
        if (active && !nmi_line_) {
            nmi_pending_ = true;
        }
        nmi_line_ = active;
    }

    // Registers accessors
    u8 a() const { return a_; }
    u8 x() const { return x_; }
    u8 y() const { return y_; }
    u8 sp() const { return sp_; }
    u8 p() const { return p_; }
    u16 pc() const { return pc_; }
    u64 totalCycles() const { return total_cycles_; }
    bool isJammed() const { return jammed_; }
    bool atInstructionBoundary() const { return state_ == State::FETCH_OPCODE; }

    void setA(u8 v) { a_ = v; }
    void setX(u8 v) { x_ = v; }
    void setY(u8 v) { y_ = v; }
    void setSP(u8 v) { sp_ = v; }
    void setP(u8 v) { p_ = (v | FLAG_U) & ~FLAG_B; }

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    enum class State : u8 {
        RESET_SEQ,
        FETCH_OPCODE,
        EXEC_INSTRUCTION,
        NMI_SEQ,
        IRQ_SEQ
    };

    enum class AddrMode : u8 {
        IMP, ACC, IMM,
        ZP, ZPX, ZPY,
        ABS, ABSX, ABSY,
        IND, INDX, INDY,
        REL
    };

    enum class Op : u8 {
        // Official
        ADC, AND, ASL, BCC, BCS, BEQ, BIT, BMI, BNE, BPL, BRK, BVC, BVS,
        CLC, CLD, CLI, CLV, CMP, CPX, CPY, DEC, DEX, DEY, EOR, INC, INX, INY,
        JMP, JSR, LDA, LDX, LDY, LSR, NOP, ORA, PHA, PHP, PLA, PLP,
        ROL, ROR, RTI, RTS, SBC, SEC, SED, SEI, STA, STX, STY,
        TAX, TAY, TSX, TXA, TXS, TYA,
        // Undocumented / Illegal (common in Atari demos & games)
        LAX, SAX, DCP, ISB, SLO, RLA, SRE, RRA,
        ANC, ALR, ARR, SBX, XAA, LAS, SHA, SHX, SHY, TAS,
        JAM
    };

    enum class Access : u8 {
        NONE, READ, WRITE, RMW
    };

    struct OpcodeInfo {
        Op op;
        AddrMode mode;
        Access access;
    };

    static const OpcodeInfo kOpcodeTable[256];

    CpuBus& bus_;

    u8 a_ = 0;
    u8 x_ = 0;
    u8 y_ = 0;
    u8 sp_ = 0xFD;
    u8 p_ = FLAG_U | FLAG_I;
    u16 pc_ = 0;

    State state_ = State::RESET_SEQ;
    u8 t_ = 0; // micro-cycle counter within current state/instruction

    u8 opcode_ = 0;
    u16 eff_addr_ = 0;
    u16 ptr_addr_ = 0;
    u8 tmp_data_ = 0;
    bool page_crossed_ = false;
    bool branch_taken_ = false;

    bool halted_ = false;
    bool jammed_ = false;
    bool irq_line_ = false;
    bool nmi_line_ = false;
    bool nmi_pending_ = false;
    bool prev_irq_pending_ = false;
    bool prev_nmi_pending_ = false;
    bool in_brk_ = false;

    u64 total_cycles_ = 0;

    inline u8 read(u16 addr) { return bus_.cpuRead(addr); }
    inline void write(u16 addr, u8 val) { bus_.cpuWrite(addr, val); }
    inline void setZN(u8 val) {
        p_ = (p_ & ~(FLAG_Z | FLAG_N)) | (val == 0 ? FLAG_Z : 0) | (val & FLAG_N);
    }
    inline void setFlag(Flag f, bool cond) {
        if (cond) p_ |= f; else p_ &= ~f;
    }
    inline bool getFlag(Flag f) const { return (p_ & f) != 0; }

    void pollInterrupts();
    void finishInstruction();
    void executeReadOp(Op op, u8 val);
    u8 executeRmwOp(Op op, u8 val);
    u8 getWriteVal(Op op);
    void executeImplied(Op op);
    void doAdc(u8 val);
    void doSbc(u8 val);
    void doCompare(u8 reg, u8 val);
    bool checkBranch(Op op) const;

    void stepReset();
    void stepInterrupt(bool is_nmi);
    void stepInstructionCycle();
};

} // namespace atari
