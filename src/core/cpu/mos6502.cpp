#include "core/cpu/mos6502.hpp"

namespace atari {

#define O(op, mode, acc) { Mos6502C::Op::op, Mos6502C::AddrMode::mode, Mos6502C::Access::acc }

const Mos6502C::OpcodeInfo Mos6502C::kOpcodeTable[256] = {
    // 0x00 - 0x0F
    O(BRK, IMP, NONE), O(ORA, INDX, READ), O(JAM, IMP, NONE), O(SLO, INDX, RMW),
    O(NOP, ZP,  READ), O(ORA, ZP,   READ), O(ASL, ZP,   RMW), O(SLO, ZP,   RMW),
    O(PHP, IMP, NONE), O(ORA, IMM,  READ), O(ASL, ACC,  NONE),O(ANC, IMM,  READ),
    O(NOP, ABS, READ), O(ORA, ABS,  READ), O(ASL, ABS,  RMW), O(SLO, ABS,  RMW),
    // 0x10 - 0x1F
    O(BPL, REL, NONE), O(ORA, INDY, READ), O(JAM, IMP, NONE), O(SLO, INDY, RMW),
    O(NOP, ZPX, READ), O(ORA, ZPX,  READ), O(ASL, ZPX,  RMW), O(SLO, ZPX,  RMW),
    O(CLC, IMP, NONE), O(ORA, ABSY, READ), O(NOP, IMP,  NONE),O(SLO, ABSY, RMW),
    O(NOP, ABSX,READ), O(ORA, ABSX, READ), O(ASL, ABSX, RMW), O(SLO, ABSX, RMW),
    // 0x20 - 0x2F
    O(JSR, ABS, NONE), O(AND, INDX, READ), O(JAM, IMP, NONE), O(RLA, INDX, RMW),
    O(BIT, ZP,  READ), O(AND, ZP,   READ), O(ROL, ZP,   RMW), O(RLA, ZP,   RMW),
    O(PLP, IMP, NONE), O(AND, IMM,  READ), O(ROL, ACC,  NONE),O(ANC, IMM,  READ),
    O(BIT, ABS, READ), O(AND, ABS,  READ), O(ROL, ABS,  RMW), O(RLA, ABS,  RMW),
    // 0x30 - 0x3F
    O(BMI, REL, NONE), O(AND, INDY, READ), O(JAM, IMP, NONE), O(RLA, INDY, RMW),
    O(NOP, ZPX, READ), O(AND, ZPX,  READ), O(ROL, ZPX,  RMW), O(RLA, ZPX,  RMW),
    O(SEC, IMP, NONE), O(AND, ABSY, READ), O(NOP, IMP,  NONE),O(RLA, ABSY, RMW),
    O(NOP, ABSX,READ), O(AND, ABSX, READ), O(ROL, ABSX, RMW), O(RLA, ABSX, RMW),
    // 0x40 - 0x4F
    O(RTI, IMP, NONE), O(EOR, INDX, READ), O(JAM, IMP, NONE), O(SRE, INDX, RMW),
    O(NOP, ZP,  READ), O(EOR, ZP,   READ), O(LSR, ZP,   RMW), O(SRE, ZP,   RMW),
    O(PHA, IMP, NONE), O(EOR, IMM,  READ), O(LSR, ACC,  NONE),O(ALR, IMM,  READ),
    O(JMP, ABS, NONE), O(EOR, ABS,  READ), O(LSR, ABS,  RMW), O(SRE, ABS,  RMW),
    // 0x50 - 0x5F
    O(BVC, REL, NONE), O(EOR, INDY, READ), O(JAM, IMP, NONE), O(SRE, INDY, RMW),
    O(NOP, ZPX, READ), O(EOR, ZPX,  READ), O(LSR, ZPX,  RMW), O(SRE, ZPX,  RMW),
    O(CLI, IMP, NONE), O(EOR, ABSY, READ), O(NOP, IMP,  NONE),O(SRE, ABSY, RMW),
    O(NOP, ABSX,READ), O(EOR, ABSX, READ), O(LSR, ABSX, RMW), O(SRE, ABSX, RMW),
    // 0x60 - 0x6F
    O(RTS, IMP, NONE), O(ADC, INDX, READ), O(JAM, IMP, NONE), O(RRA, INDX, RMW),
    O(NOP, ZP,  READ), O(ADC, ZP,   READ), O(ROR, ZP,   RMW), O(RRA, ZP,   RMW),
    O(PLA, IMP, NONE), O(ADC, IMM,  READ), O(ROR, ACC,  NONE),O(ARR, IMM,  READ),
    O(JMP, IND, NONE), O(ADC, ABS,  READ), O(ROR, ABS,  RMW), O(RRA, ABS,  RMW),
    // 0x70 - 0x7F
    O(BVS, REL, NONE), O(ADC, INDY, READ), O(JAM, IMP, NONE), O(RRA, INDY, RMW),
    O(NOP, ZPX, READ), O(ADC, ZPX,  READ), O(ROR, ZPX,  RMW), O(RRA, ZPX,  RMW),
    O(SEI, IMP, NONE), O(ADC, ABSY, READ), O(NOP, IMP,  NONE),O(RRA, ABSY, RMW),
    O(NOP, ABSX,READ), O(ADC, ABSX, READ), O(ROR, ABSX, RMW), O(RRA, ABSX, RMW),
    // 0x80 - 0x8F
    O(NOP, IMM, READ), O(STA, INDX, WRITE),O(NOP, IMM, READ), O(SAX, INDX, WRITE),
    O(STY, ZP,  WRITE),O(STA, ZP,   WRITE),O(STX, ZP,  WRITE),O(SAX, ZP,   WRITE),
    O(DEY, IMP, NONE), O(NOP, IMM,  READ), O(TXA, IMP, NONE), O(XAA, IMM,  READ),
    O(STY, ABS, WRITE),O(STA, ABS,  WRITE),O(STX, ABS, WRITE),O(SAX, ABS,  WRITE),
    // 0x90 - 0x9F
    O(BCC, REL, NONE), O(STA, INDY, WRITE),O(JAM, IMP, NONE), O(SHA, INDY, WRITE),
    O(STY, ZPX, WRITE),O(STA, ZPX,  WRITE),O(STX, ZPY, WRITE),O(SAX, ZPY,  WRITE),
    O(TYA, IMP, NONE), O(STA, ABSY, WRITE),O(TXS, IMP, NONE), O(TAS, ABSY, WRITE),
    O(SHY, ABSX,WRITE),O(STA, ABSX, WRITE),O(SHX, ABSY,WRITE),O(SHA, ABSY, WRITE),
    // 0xA0 - 0xAF
    O(LDY, IMM, READ), O(LDA, INDX, READ), O(LDX, IMM, READ), O(LAX, INDX, READ),
    O(LDY, ZP,  READ), O(LDA, ZP,   READ), O(LDX, ZP,  READ), O(LAX, ZP,   READ),
    O(TAY, IMP, NONE), O(LDA, IMM,  READ), O(TAX, IMP, NONE), O(LAX, IMM,  READ),
    O(LDY, ABS, READ), O(LDA, ABS,  READ), O(LDX, ABS, READ), O(LAX, ABS,  READ),
    // 0xB0 - 0xBF
    O(BCS, REL, NONE), O(LDA, INDY, READ), O(JAM, IMP, NONE), O(LAX, INDY, READ),
    O(LDY, ZPX, READ), O(LDA, ZPX,  READ), O(LDX, ZPY, READ), O(LAX, ZPY,  READ),
    O(CLV, IMP, NONE), O(LDA, ABSY, READ), O(TSX, IMP, NONE), O(LAS, ABSY, READ),
    O(LDY, ABSX,READ), O(LDA, ABSX, READ), O(LDX, ABSY,READ), O(LAX, ABSY, READ),
    // 0xC0 - 0xCF
    O(CPY, IMM, READ), O(CMP, INDX, READ), O(NOP, IMM, READ), O(DCP, INDX, RMW),
    O(CPY, ZP,  READ), O(CMP, ZP,   READ), O(DEC, ZP,  RMW),  O(DCP, ZP,   RMW),
    O(INY, IMP, NONE), O(CMP, IMM,  READ), O(DEX, IMP, NONE), O(SBX, IMM,  READ),
    O(CPY, ABS, READ), O(CMP, ABS,  READ), O(DEC, ABS, RMW),  O(DCP, ABS,  RMW),
    // 0xD0 - 0xDF
    O(BNE, REL, NONE), O(CMP, INDY, READ), O(JAM, IMP, NONE), O(DCP, INDY, RMW),
    O(NOP, ZPX, READ), O(CMP, ZPX,  READ), O(DEC, ZPX, RMW),  O(DCP, ZPX,  RMW),
    O(CLD, IMP, NONE), O(CMP, ABSY, READ), O(NOP, IMP, NONE), O(DCP, ABSY, RMW),
    O(NOP, ABSX,READ), O(CMP, ABSX, READ), O(DEC, ABSX,RMW),  O(DCP, ABSX, RMW),
    // 0xE0 - 0xEF
    O(CPX, IMM, READ), O(SBC, INDX, READ), O(NOP, IMM, READ), O(ISB, INDX, RMW),
    O(CPX, ZP,  READ), O(SBC, ZP,   READ), O(INC, ZP,  RMW),  O(ISB, ZP,   RMW),
    O(INX, IMP, NONE), O(SBC, IMM,  READ), O(NOP, IMP, NONE), O(SBC, IMM,  READ),
    O(CPX, ABS, READ), O(SBC, ABS,  READ), O(INC, ABS, RMW),  O(ISB, ABS,  RMW),
    // 0xF0 - 0xFF
    O(BEQ, REL, NONE), O(SBC, INDY, READ), O(JAM, IMP, NONE), O(ISB, INDY, RMW),
    O(NOP, ZPX, READ), O(SBC, ZPX,  READ), O(INC, ZPX, RMW),  O(ISB, ZPX,  RMW),
    O(SED, IMP, NONE), O(SBC, ABSY, READ), O(NOP, IMP, NONE), O(ISB, ABSY, RMW),
    O(NOP, ABSX,READ), O(SBC, ABSX, READ), O(INC, ABSX,RMW),  O(ISB, ABSX, RMW),
};

#undef O

Mos6502C::Mos6502C(CpuBus& bus) : bus_(bus) {}

void Mos6502C::reset() {
    a_ = 0;
    x_ = 0;
    y_ = 0;
    sp_ = 0xFD;
    p_ = FLAG_U | FLAG_I;
    jammed_ = false;
    halted_ = false;
    nmi_pending_ = false;
    prev_nmi_pending_ = false;
    prev_irq_pending_ = false;
    state_ = State::RESET_SEQ;
    t_ = 0;
}

void Mos6502C::setPC(u16 pc) {
    pc_ = pc;
    state_ = State::FETCH_OPCODE;
    t_ = 0;
}

void Mos6502C::pollInterrupts() {
    prev_nmi_pending_ = nmi_pending_;
    prev_irq_pending_ = irq_line_ && !getFlag(FLAG_I);
}

void Mos6502C::finishInstruction() {
    state_ = State::FETCH_OPCODE;
    t_ = 0;
}

bool Mos6502C::tickCycle() {
    if (halted_) {
        return false;
    }
    ++total_cycles_;
    if (jammed_) {
        return true;
    }

    switch (state_) {
        case State::RESET_SEQ:
            stepReset();
            break;
        case State::FETCH_OPCODE:
            if (prev_nmi_pending_) {
                nmi_pending_ = false;
                prev_nmi_pending_ = false;
                in_brk_ = false;
                state_ = State::NMI_SEQ;
                t_ = 0;
                stepInterrupt(true);
            } else if (prev_irq_pending_) {
                prev_irq_pending_ = false;
                in_brk_ = false;
                state_ = State::IRQ_SEQ;
                t_ = 0;
                stepInterrupt(false);
            } else {
                opcode_ = read(pc_++);
                t_ = 1;
                state_ = State::EXEC_INSTRUCTION;
            }
            break;
        case State::EXEC_INSTRUCTION:
            stepInstructionCycle();
            break;
        case State::NMI_SEQ:
            stepInterrupt(true);
            break;
        case State::IRQ_SEQ:
            stepInterrupt(false);
            break;
    }
    return true;
}

int Mos6502C::stepInstruction() {
    int cycles = 0;
    do {
        if (!tickCycle()) {
            break;
        }
        ++cycles;
    } while (state_ != State::FETCH_OPCODE && !jammed_ && cycles < 16);
    return cycles;
}

void Mos6502C::stepReset() {
    switch (t_) {
        case 0: case 1: case 2: case 3: case 4:
            (void)read(0x0100 | sp_);
            ++t_;
            break;
        case 5:
            eff_addr_ = read(0xFFFC);
            ++t_;
            break;
        case 6:
            pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(read(0xFFFD)) << 8));
            sp_ = 0xFD;
            p_ = FLAG_U | FLAG_I;
            pollInterrupts();
            finishInstruction();
            break;
        default:
            finishInstruction();
            break;
    }
}

void Mos6502C::stepInterrupt(bool is_nmi) {
    switch (t_) {
        case 0:
            (void)read(pc_);
            ++t_;
            break;
        case 1:
            (void)read(pc_);
            ++t_;
            break;
        case 2:
            write(0x0100 | sp_--, static_cast<u8>(pc_ >> 8));
            ++t_;
            break;
        case 3:
            write(0x0100 | sp_--, static_cast<u8>(pc_ & 0xFF));
            ++t_;
            break;
        case 4: {
            u8 status = (p_ | FLAG_U) & ~FLAG_B;
            write(0x0100 | sp_--, status);
            // Check NMI hijack during IRQ
            if (!is_nmi && nmi_pending_) {
                nmi_pending_ = false;
                state_ = State::NMI_SEQ;
            }
            setFlag(FLAG_I, true);
            ++t_;
            break;
        }
        case 5: {
            u16 vec = (state_ == State::NMI_SEQ) ? 0xFFFA : 0xFFFE;
            eff_addr_ = read(vec);
            ++t_;
            break;
        }
        case 6: {
            u16 vec = (state_ == State::NMI_SEQ) ? 0xFFFB : 0xFFFF;
            pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(read(vec)) << 8));
            pollInterrupts();
            finishInstruction();
            break;
        }
        default:
            finishInstruction();
            break;
    }
}

void Mos6502C::doAdc(u8 val) {
    u16 carry = getFlag(FLAG_C) ? 1 : 0;
    if (getFlag(FLAG_D)) {
        // NMOS 6502 BCD ADC
        u16 bin = static_cast<u16>(a_) + val + carry;
        setFlag(FLAG_Z, (bin & 0xFF) == 0);

        u16 al = (a_ & 0x0F) + (val & 0x0F) + carry;
        if (al >= 10) {
            al = ((al + 6) & 0x0F) + 0x10;
        }
        u16 sum = (a_ & 0xF0) + (val & 0xF0) + al;
        setFlag(FLAG_N, (sum & 0x80) != 0);
        setFlag(FLAG_V, (~(a_ ^ val) & (a_ ^ sum) & 0x80) != 0);
        if (sum >= 0xA0) {
            sum += 0x60;
        }
        setFlag(FLAG_C, sum >= 0x100);
        a_ = static_cast<u8>(sum & 0xFF);
    } else {
        u16 sum = static_cast<u16>(a_) + val + carry;
        setFlag(FLAG_C, sum > 0xFF);
        setFlag(FLAG_V, (~(a_ ^ val) & (a_ ^ sum) & 0x80) != 0);
        a_ = static_cast<u8>(sum & 0xFF);
        setZN(a_);
    }
}

void Mos6502C::doSbc(u8 val) {
    u16 borrow = getFlag(FLAG_C) ? 0 : 1;
    u16 diff = static_cast<u16>(a_) - val - borrow;
    setFlag(FLAG_C, diff < 0x100);
    setFlag(FLAG_V, ((a_ ^ val) & (a_ ^ diff) & 0x80) != 0);
    setZN(static_cast<u8>(diff & 0xFF));

    if (getFlag(FLAG_D)) {
        // NMOS 6502 BCD SBC (flags come from binary diff!)
        int al = static_cast<int>(a_ & 0x0F) - static_cast<int>(val & 0x0F) - static_cast<int>(borrow);
        if (al < 0) {
            al = ((al - 6) & 0x0F) - 0x10;
        }
        int res = static_cast<int>(a_ & 0xF0) - static_cast<int>(val & 0xF0) + al;
        if (res < 0) {
            res -= 0x60;
        }
        a_ = static_cast<u8>(res & 0xFF);
    } else {
        a_ = static_cast<u8>(diff & 0xFF);
    }
}

void Mos6502C::doCompare(u8 reg, u8 val) {
    u16 diff = static_cast<u16>(reg) - val;
    setFlag(FLAG_C, reg >= val);
    setZN(static_cast<u8>(diff & 0xFF));
}

bool Mos6502C::checkBranch(Op op) const {
    switch (op) {
        case Op::BPL: return !getFlag(FLAG_N);
        case Op::BMI: return getFlag(FLAG_N);
        case Op::BVC: return !getFlag(FLAG_V);
        case Op::BVS: return getFlag(FLAG_V);
        case Op::BCC: return !getFlag(FLAG_C);
        case Op::BCS: return getFlag(FLAG_C);
        case Op::BNE: return !getFlag(FLAG_Z);
        case Op::BEQ: return getFlag(FLAG_Z);
        default:      return false;
    }
}

void Mos6502C::executeReadOp(Op op, u8 val) {
    switch (op) {
        case Op::LDA: a_ = val; setZN(a_); break;
        case Op::LDX: x_ = val; setZN(x_); break;
        case Op::LDY: y_ = val; setZN(y_); break;
        case Op::ORA: a_ |= val; setZN(a_); break;
        case Op::AND: a_ &= val; setZN(a_); break;
        case Op::EOR: a_ ^= val; setZN(a_); break;
        case Op::ADC: doAdc(val); break;
        case Op::SBC: doSbc(val); break;
        case Op::CMP: doCompare(a_, val); break;
        case Op::CPX: doCompare(x_, val); break;
        case Op::CPY: doCompare(y_, val); break;
        case Op::BIT:
            setFlag(FLAG_Z, (a_ & val) == 0);
            setFlag(FLAG_V, (val & 0x40) != 0);
            setFlag(FLAG_N, (val & 0x80) != 0);
            break;
        case Op::NOP:
            break;
        // Illegal read ops
        case Op::LAX:
            a_ = val;
            x_ = val;
            setZN(a_);
            break;
        case Op::ANC:
            a_ &= val;
            setZN(a_);
            setFlag(FLAG_C, (a_ & 0x80) != 0);
            break;
        case Op::ALR:
            a_ &= val;
            setFlag(FLAG_C, (a_ & 0x01) != 0);
            a_ >>= 1;
            setZN(a_);
            break;
        case Op::ARR: {
            u8 tmp = a_ & val;
            u8 carry = getFlag(FLAG_C) ? 0x80 : 0;
            a_ = (tmp >> 1) | carry;
            setZN(a_);
            if (getFlag(FLAG_D)) {
                setFlag(FLAG_V, ((a_ ^ tmp) & 0x40) != 0);
                if ((tmp & 0x0F) + (tmp & 0x01) > 5) {
                    a_ = (a_ & 0xF0) | ((a_ + 6) & 0x0F);
                }
                bool hi_adj = ((tmp & 0xF0) + (tmp & 0x10)) > 0x50;
                setFlag(FLAG_C, hi_adj);
                if (hi_adj) {
                    a_ = static_cast<u8>((a_ + 0x60) & 0xFF);
                }
            } else {
                setFlag(FLAG_C, (a_ & 0x40) != 0);
                setFlag(FLAG_V, (((a_ >> 6) ^ (a_ >> 5)) & 1) != 0);
            }
            break;
        }
        case Op::SBX: {
            u8 ax = a_ & x_;
            u16 diff = static_cast<u16>(ax) - val;
            setFlag(FLAG_C, ax >= val);
            x_ = static_cast<u8>(diff & 0xFF);
            setZN(x_);
            break;
        }
        case Op::XAA:
            a_ = (a_ | 0xEE) & x_ & val;
            setZN(a_);
            break;
        case Op::LAS:
            a_ = x_ = sp_ = (val & sp_);
            setZN(a_);
            break;
        default:
            break;
    }
}

u8 Mos6502C::executeRmwOp(Op op, u8 val) {
    switch (op) {
        case Op::ASL:
            setFlag(FLAG_C, (val & 0x80) != 0);
            val <<= 1;
            setZN(val);
            return val;
        case Op::LSR:
            setFlag(FLAG_C, (val & 0x01) != 0);
            val >>= 1;
            setZN(val);
            return val;
        case Op::ROL: {
            u8 c = getFlag(FLAG_C) ? 1 : 0;
            setFlag(FLAG_C, (val & 0x80) != 0);
            val = static_cast<u8>((val << 1) | c);
            setZN(val);
            return val;
        }
        case Op::ROR: {
            u8 c = getFlag(FLAG_C) ? 0x80 : 0;
            setFlag(FLAG_C, (val & 0x01) != 0);
            val = static_cast<u8>((val >> 1) | c);
            setZN(val);
            return val;
        }
        case Op::INC:
            ++val;
            setZN(val);
            return val;
        case Op::DEC:
            --val;
            setZN(val);
            return val;
        // Illegal RMW ops
        case Op::SLO:
            setFlag(FLAG_C, (val & 0x80) != 0);
            val <<= 1;
            a_ |= val;
            setZN(a_);
            return val;
        case Op::RLA: {
            u8 c = getFlag(FLAG_C) ? 1 : 0;
            setFlag(FLAG_C, (val & 0x80) != 0);
            val = static_cast<u8>((val << 1) | c);
            a_ &= val;
            setZN(a_);
            return val;
        }
        case Op::SRE:
            setFlag(FLAG_C, (val & 0x01) != 0);
            val >>= 1;
            a_ ^= val;
            setZN(a_);
            return val;
        case Op::RRA: {
            u8 c = getFlag(FLAG_C) ? 0x80 : 0;
            setFlag(FLAG_C, (val & 0x01) != 0);
            val = static_cast<u8>((val >> 1) | c);
            doAdc(val);
            return val;
        }
        case Op::DCP:
            --val;
            doCompare(a_, val);
            return val;
        case Op::ISB:
            ++val;
            doSbc(val);
            return val;
        default:
            return val;
    }
}

u8 Mos6502C::getWriteVal(Op op) {
    switch (op) {
        case Op::STA: return a_;
        case Op::STX: return x_;
        case Op::STY: return y_;
        case Op::SAX: return a_ & x_;
        case Op::SHA: return a_ & x_ & static_cast<u8>((eff_addr_ >> 8) + 1);
        case Op::SHX: return x_ & static_cast<u8>((eff_addr_ >> 8) + 1);
        case Op::SHY: return y_ & static_cast<u8>((eff_addr_ >> 8) + 1);
        case Op::TAS:
            sp_ = a_ & x_;
            return sp_ & static_cast<u8>((eff_addr_ >> 8) + 1);
        default: return 0;
    }
}

void Mos6502C::executeImplied(Op op) {
    switch (op) {
        case Op::ASL: a_ = executeRmwOp(Op::ASL, a_); break;
        case Op::LSR: a_ = executeRmwOp(Op::LSR, a_); break;
        case Op::ROL: a_ = executeRmwOp(Op::ROL, a_); break;
        case Op::ROR: a_ = executeRmwOp(Op::ROR, a_); break;
        case Op::TAX: x_ = a_; setZN(x_); break;
        case Op::TXA: a_ = x_; setZN(a_); break;
        case Op::TAY: y_ = a_; setZN(y_); break;
        case Op::TYA: a_ = y_; setZN(a_); break;
        case Op::TSX: x_ = sp_; setZN(x_); break;
        case Op::TXS: sp_ = x_; break;
        case Op::INX: ++x_; setZN(x_); break;
        case Op::DEX: --x_; setZN(x_); break;
        case Op::INY: ++y_; setZN(y_); break;
        case Op::DEY: --y_; setZN(y_); break;
        case Op::CLC: setFlag(FLAG_C, false); break;
        case Op::SEC: setFlag(FLAG_C, true); break;
        case Op::CLI: setFlag(FLAG_I, false); break;
        case Op::SEI: setFlag(FLAG_I, true); break;
        case Op::CLV: setFlag(FLAG_V, false); break;
        case Op::CLD: setFlag(FLAG_D, false); break;
        case Op::SED: setFlag(FLAG_D, true); break;
        case Op::NOP: break;
        default: break;
    }
}

void Mos6502C::stepInstructionCycle() {
    const OpcodeInfo& info = kOpcodeTable[opcode_];

    if (info.op == Op::JAM) {
        jammed_ = true;
        return;
    }

    // Special multi-cycle control & stack instructions
    switch (info.op) {
        case Op::BRK:
            switch (t_) {
                case 1: (void)read(pc_++); ++t_; return;
                case 2: write(0x0100 | sp_--, static_cast<u8>(pc_ >> 8)); ++t_; return;
                case 3: write(0x0100 | sp_--, static_cast<u8>(pc_ & 0xFF)); ++t_; return;
                case 4:
                    write(0x0100 | sp_--, static_cast<u8>(p_ | FLAG_B | FLAG_U));
                    in_brk_ = !nmi_pending_;
                    if (nmi_pending_) {
                        nmi_pending_ = false;
                    }
                    setFlag(FLAG_I, true);
                    ++t_;
                    return;
                case 5: {
                    u16 vec = in_brk_ ? 0xFFFE : 0xFFFA;
                    eff_addr_ = read(vec);
                    ++t_;
                    return;
                }
                case 6: {
                    u16 vec = in_brk_ ? 0xFFFF : 0xFFFB;
                    pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(read(vec)) << 8));
                    pollInterrupts();
                    finishInstruction();
                    return;
                }
                default: finishInstruction(); return;
            }
        case Op::PHA:
        case Op::PHP:
            if (t_ == 1) {
                (void)read(pc_);
                ++t_;
            } else {
                u8 v = (info.op == Op::PHA) ? a_ : static_cast<u8>(p_ | FLAG_B | FLAG_U);
                write(0x0100 | sp_--, v);
                pollInterrupts();
                finishInstruction();
            }
            return;
        case Op::PLA:
        case Op::PLP:
            switch (t_) {
                case 1: (void)read(pc_); ++t_; return;
                case 2: (void)read(0x0100 | sp_); ++sp_; ++t_; return;
                case 3: {
                    u8 v = read(0x0100 | sp_);
                    pollInterrupts(); // PLP delays I-flag effect until after next opcode fetch
                    if (info.op == Op::PLA) {
                        a_ = v;
                        setZN(a_);
                    } else {
                        p_ = (v | FLAG_U) & ~FLAG_B;
                    }
                    finishInstruction();
                    return;
                }
                default: finishInstruction(); return;
            }
        case Op::JSR:
            switch (t_) {
                case 1: eff_addr_ = read(pc_++); ++t_; return;
                case 2: (void)read(0x0100 | sp_); ++t_; return;
                case 3: write(0x0100 | sp_--, static_cast<u8>(pc_ >> 8)); ++t_; return;
                case 4: write(0x0100 | sp_--, static_cast<u8>(pc_ & 0xFF)); ++t_; return;
                case 5: {
                    u8 hi = read(pc_);
                    pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(hi) << 8));
                    pollInterrupts();
                    finishInstruction();
                    return;
                }
                default: finishInstruction(); return;
            }
        case Op::RTS:
            switch (t_) {
                case 1: (void)read(pc_); ++t_; return;
                case 2: (void)read(0x0100 | sp_); ++sp_; ++t_; return;
                case 3: eff_addr_ = read(0x0100 | sp_); ++sp_; ++t_; return;
                case 4: pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(read(0x0100 | sp_)) << 8)); ++t_; return;
                case 5:
                    (void)read(pc_++);
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }
        case Op::RTI:
            switch (t_) {
                case 1: (void)read(pc_); ++t_; return;
                case 2: (void)read(0x0100 | sp_); ++sp_; ++t_; return;
                case 3: p_ = (read(0x0100 | sp_) | FLAG_U) & ~FLAG_B; ++sp_; ++t_; return;
                case 4: eff_addr_ = read(0x0100 | sp_); ++sp_; ++t_; return;
                case 5:
                    pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(read(0x0100 | sp_)) << 8));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }
        case Op::JMP:
            if (info.mode == AddrMode::ABS) {
                if (t_ == 1) {
                    eff_addr_ = read(pc_++);
                    ++t_;
                } else {
                    u8 hi = read(pc_++);
                    pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(hi) << 8));
                    pollInterrupts();
                    finishInstruction();
                }
            } else { // IND with 6502 page-wrap bug
                switch (t_) {
                    case 1: ptr_addr_ = read(pc_++); ++t_; return;
                    case 2: ptr_addr_ |= static_cast<u16>(read(pc_++)) << 8; ++t_; return;
                    case 3: eff_addr_ = read(ptr_addr_); ++t_; return;
                    case 4: {
                        u16 hi_addr = static_cast<u16>((ptr_addr_ & 0xFF00) | ((ptr_addr_ + 1) & 0x00FF));
                        u8 hi = read(hi_addr);
                        pc_ = static_cast<u16>(eff_addr_ | (static_cast<u16>(hi) << 8));
                        pollInterrupts();
                        finishInstruction();
                        return;
                    }
                    default: finishInstruction(); return;
                }
            }
            return;
        default:
            break;
    }

    // Standard addressing modes
    switch (info.mode) {
        case AddrMode::IMP:
        case AddrMode::ACC:
            (void)read(pc_);
            pollInterrupts(); // CLI/SEI delay I-flag change by 1 instruction
            executeImplied(info.op);
            finishInstruction();
            return;

        case AddrMode::IMM: {
            u8 val = read(pc_++);
            executeReadOp(info.op, val);
            pollInterrupts();
            finishInstruction();
            return;
        }

        case AddrMode::REL:
            if (t_ == 1) {
                tmp_data_ = read(pc_++);
                branch_taken_ = checkBranch(info.op);
                pollInterrupts();
                if (!branch_taken_) {
                    finishInstruction();
                } else {
                    ++t_;
                }
            } else if (t_ == 2) {
                (void)read(pc_);
                u16 target = static_cast<u16>(pc_ + static_cast<i8>(tmp_data_));
                eff_addr_ = target;
                if ((target & 0xFF00) == (pc_ & 0xFF00)) {
                    pc_ = target;
                    finishInstruction();
                } else {
                    ++t_;
                }
            } else {
                u16 dummy = static_cast<u16>((pc_ & 0xFF00) | (eff_addr_ & 0x00FF));
                (void)read(dummy);
                pc_ = eff_addr_;
                pollInterrupts();
                finishInstruction();
            }
            return;

        case AddrMode::ZP:
            switch (t_) {
                case 1: eff_addr_ = read(pc_++); ++t_; return;
                case 2:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 3:
                    write(eff_addr_, tmp_data_); // Dummy write
                    ++t_;
                    return;
                case 4:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        case AddrMode::ZPX:
        case AddrMode::ZPY:
            switch (t_) {
                case 1: ptr_addr_ = read(pc_++); ++t_; return;
                case 2:
                    (void)read(ptr_addr_);
                    eff_addr_ = (ptr_addr_ + (info.mode == AddrMode::ZPX ? x_ : y_)) & 0xFF;
                    ++t_;
                    return;
                case 3:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 4:
                    write(eff_addr_, tmp_data_);
                    ++t_;
                    return;
                case 5:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        case AddrMode::ABS:
            switch (t_) {
                case 1: eff_addr_ = read(pc_++); ++t_; return;
                case 2: eff_addr_ |= static_cast<u16>(read(pc_++)) << 8; ++t_; return;
                case 3:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 4:
                    write(eff_addr_, tmp_data_);
                    ++t_;
                    return;
                case 5:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        case AddrMode::ABSX:
        case AddrMode::ABSY:
            switch (t_) {
                case 1: ptr_addr_ = read(pc_++); ++t_; return;
                case 2: {
                    ptr_addr_ |= static_cast<u16>(read(pc_++)) << 8;
                    u8 idx = (info.mode == AddrMode::ABSX) ? x_ : y_;
                    eff_addr_ = static_cast<u16>(ptr_addr_ + idx);
                    page_crossed_ = (eff_addr_ & 0xFF00) != (ptr_addr_ & 0xFF00);
                    ++t_;
                    return;
                }
                case 3:
                    if (info.access == Access::READ && !page_crossed_) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        u16 dummy = static_cast<u16>((ptr_addr_ & 0xFF00) | (eff_addr_ & 0x00FF));
                        (void)read(dummy);
                        ++t_;
                    }
                    return;
                case 4:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 5:
                    write(eff_addr_, tmp_data_);
                    ++t_;
                    return;
                case 6:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        case AddrMode::INDX:
            switch (t_) {
                case 1: ptr_addr_ = read(pc_++); ++t_; return;
                case 2:
                    (void)read(ptr_addr_);
                    ptr_addr_ = (ptr_addr_ + x_) & 0xFF;
                    ++t_;
                    return;
                case 3: eff_addr_ = read(ptr_addr_); ++t_; return;
                case 4: eff_addr_ |= static_cast<u16>(read((ptr_addr_ + 1) & 0xFF)) << 8; ++t_; return;
                case 5:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 6:
                    write(eff_addr_, tmp_data_);
                    ++t_;
                    return;
                case 7:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        case AddrMode::INDY:
            switch (t_) {
                case 1: ptr_addr_ = read(pc_++); ++t_; return;
                case 2: eff_addr_ = read(ptr_addr_); ++t_; return;
                case 3: {
                    u16 base = static_cast<u16>(eff_addr_ | (static_cast<u16>(read((ptr_addr_ + 1) & 0xFF)) << 8));
                    ptr_addr_ = base;
                    eff_addr_ = static_cast<u16>(base + y_);
                    page_crossed_ = (eff_addr_ & 0xFF00) != (base & 0xFF00);
                    ++t_;
                    return;
                }
                case 4:
                    if (info.access == Access::READ && !page_crossed_) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        u16 dummy = static_cast<u16>((ptr_addr_ & 0xFF00) | (eff_addr_ & 0x00FF));
                        (void)read(dummy);
                        ++t_;
                    }
                    return;
                case 5:
                    if (info.access == Access::READ) {
                        executeReadOp(info.op, read(eff_addr_));
                        pollInterrupts();
                        finishInstruction();
                    } else if (info.access == Access::WRITE) {
                        write(eff_addr_, getWriteVal(info.op));
                        pollInterrupts();
                        finishInstruction();
                    } else {
                        tmp_data_ = read(eff_addr_);
                        ++t_;
                    }
                    return;
                case 6:
                    write(eff_addr_, tmp_data_);
                    ++t_;
                    return;
                case 7:
                    write(eff_addr_, executeRmwOp(info.op, tmp_data_));
                    pollInterrupts();
                    finishInstruction();
                    return;
                default: finishInstruction(); return;
            }

        default:
            finishInstruction();
            return;
    }
}

} // namespace atari
