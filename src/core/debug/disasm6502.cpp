#include "core/debug/disasm6502.hpp"
#include <cstdio>

namespace atari {

namespace {

enum class DMode : u8 {
    IMP, ACC, IMM, ZP, ZPX, ZPY, ABS, ABSX, ABSY, IND, INDX, INDY, REL
};

struct DEntry {
    const char* mnem;
    DMode mode;
};

#define E(m, mode) { m, DMode::mode }

constexpr DEntry kTable[256] = {
    // 00-0F
    E("BRK",IMP), E("ORA",INDX), E("JAM",IMP), E("SLO",INDX), E("NOP",ZP),  E("ORA",ZP),   E("ASL",ZP),   E("SLO",ZP),
    E("PHP",IMP), E("ORA",IMM),  E("ASL",ACC), E("ANC",IMM),  E("NOP",ABS), E("ORA",ABS),  E("ASL",ABS),  E("SLO",ABS),
    // 10-1F
    E("BPL",REL), E("ORA",INDY), E("JAM",IMP), E("SLO",INDY), E("NOP",ZPX), E("ORA",ZPX),  E("ASL",ZPX),  E("SLO",ZPX),
    E("CLC",IMP), E("ORA",ABSY), E("NOP",IMP), E("SLO",ABSY), E("NOP",ABSX),E("ORA",ABSX), E("ASL",ABSX), E("SLO",ABSX),
    // 20-2F
    E("JSR",ABS), E("AND",INDX), E("JAM",IMP), E("RLA",INDX), E("BIT",ZP),  E("AND",ZP),   E("ROL",ZP),   E("RLA",ZP),
    E("PLP",IMP), E("AND",IMM),  E("ROL",ACC), E("ANC",IMM),  E("BIT",ABS), E("AND",ABS),  E("ROL",ABS),  E("RLA",ABS),
    // 30-3F
    E("BMI",REL), E("AND",INDY), E("JAM",IMP), E("RLA",INDY), E("NOP",ZPX), E("AND",ZPX),  E("ROL",ZPX),  E("RLA",ZPX),
    E("SEC",IMP), E("AND",ABSY), E("NOP",IMP), E("RLA",ABSY), E("NOP",ABSX),E("AND",ABSX), E("ROL",ABSX), E("RLA",ABSX),
    // 40-4F
    E("RTI",IMP), E("EOR",INDX), E("JAM",IMP), E("SRE",INDX), E("NOP",ZP),  E("EOR",ZP),   E("LSR",ZP),   E("SRE",ZP),
    E("PHA",IMP), E("EOR",IMM),  E("LSR",ACC), E("ALR",IMM),  E("JMP",ABS), E("EOR",ABS),  E("LSR",ABS),  E("SRE",ABS),
    // 50-5F
    E("BVC",REL), E("EOR",INDY), E("JAM",IMP), E("SRE",INDY), E("NOP",ZPX), E("EOR",ZPX),  E("LSR",ZPX),  E("SRE",ZPX),
    E("CLI",IMP), E("EOR",ABSY), E("NOP",IMP), E("SRE",ABSY), E("NOP",ABSX),E("EOR",ABSX), E("LSR",ABSX), E("SRE",ABSX),
    // 60-6F
    E("RTS",IMP), E("ADC",INDX), E("JAM",IMP), E("RRA",INDX), E("NOP",ZP),  E("ADC",ZP),   E("ROR",ZP),   E("RRA",ZP),
    E("PLA",IMP), E("ADC",IMM),  E("ROR",ACC), E("ARR",IMM),  E("JMP",IND), E("ADC",ABS),  E("ROR",ABS),  E("RRA",ABS),
    // 70-7F
    E("BVS",REL), E("ADC",INDY), E("JAM",IMP), E("RRA",INDY), E("NOP",ZPX), E("ADC",ZPX),  E("ROR",ZPX),  E("RRA",ZPX),
    E("SEI",IMP), E("ADC",ABSY), E("NOP",IMP), E("RRA",ABSY), E("NOP",ABSX),E("ADC",ABSX), E("ROR",ABSX), E("RRA",ABSX),
    // 80-8F
    E("NOP",IMM), E("STA",INDX), E("NOP",IMM), E("SAX",INDX), E("STY",ZP),  E("STA",ZP),   E("STX",ZP),   E("SAX",ZP),
    E("DEY",IMP), E("NOP",IMM),  E("TXA",IMP), E("XAA",IMM),  E("STY",ABS), E("STA",ABS),  E("STX",ABS),  E("SAX",ABS),
    // 90-9F
    E("BCC",REL), E("STA",INDY), E("JAM",IMP), E("SHA",INDY), E("STY",ZPX), E("STA",ZPX),  E("STX",ZPY),  E("SAX",ZPY),
    E("TYA",IMP), E("STA",ABSY), E("TXS",IMP), E("TAS",ABSY), E("SHY",ABSX),E("STA",ABSX), E("SHX",ABSY), E("SHA",ABSY),
    // A0-AF
    E("LDY",IMM), E("LDA",INDX), E("LDX",IMM), E("LAX",INDX), E("LDY",ZP),  E("LDA",ZP),   E("LDX",ZP),   E("LAX",ZP),
    E("TAY",IMP), E("LDA",IMM),  E("TAX",IMP), E("LAX",IMM),  E("LDY",ABS), E("LDA",ABS),  E("LDX",ABS),  E("LAX",ABS),
    // B0-BF
    E("BCS",REL), E("LDA",INDY), E("JAM",IMP), E("LAX",INDY), E("LDY",ZPX), E("LDA",ZPX),  E("LDX",ZPY),  E("LAX",ZPY),
    E("CLV",IMP), E("LDA",ABSY), E("TSX",IMP), E("LAS",ABSY), E("LDY",ABSX),E("LDA",ABSX), E("LDX",ABSY), E("LAX",ABSY),
    // C0-CF
    E("CPY",IMM), E("CMP",INDX), E("NOP",IMM), E("DCP",INDX), E("CPY",ZP),  E("CMP",ZP),   E("DEC",ZP),   E("DCP",ZP),
    E("INY",IMP), E("CMP",IMM),  E("DEX",IMP), E("SBX",IMM),  E("CPY",ABS), E("CMP",ABS),  E("DEC",ABS),  E("DCP",ABS),
    // D0-DF
    E("BNE",REL), E("CMP",INDY), E("JAM",IMP), E("DCP",INDY), E("NOP",ZPX), E("CMP",ZPX),  E("DEC",ZPX),  E("DCP",ZPX),
    E("CLD",IMP), E("CMP",ABSY), E("NOP",IMP), E("DCP",ABSY), E("NOP",ABSX),E("CMP",ABSX), E("DEC",ABSX), E("DCP",ABSX),
    // E0-EF
    E("CPX",IMM), E("SBC",INDX), E("NOP",IMM), E("ISB",INDX), E("CPX",ZP),  E("SBC",ZP),   E("INC",ZP),   E("ISB",ZP),
    E("INX",IMP), E("SBC",IMM),  E("NOP",IMP), E("SBC",IMM),  E("CPX",ABS), E("SBC",ABS),  E("INC",ABS),  E("ISB",ABS),
    // F0-FF
    E("BEQ",REL), E("SBC",INDY), E("JAM",IMP), E("ISB",INDY), E("NOP",ZPX), E("SBC",ZPX),  E("INC",ZPX),  E("ISB",ZPX),
    E("SED",IMP), E("SBC",ABSY), E("NOP",IMP), E("ISB",ABSY), E("NOP",ABSX),E("SBC",ABSX), E("INC",ABSX), E("ISB",ABSX)
};

#undef E

} // namespace

DisasmLine disassemble6502(u16 addr, const std::function<u8(u16)>& peek) {
    DisasmLine out{};
    out.addr = addr;
    u8 op = peek(addr);
    out.bytes[0] = op;
    const DEntry& e = kTable[op];

    auto b1 = [&]() -> u8 { out.bytes[1] = peek(static_cast<u16>(addr + 1)); return out.bytes[1]; };
    auto b2 = [&]() -> u8 { out.bytes[2] = peek(static_cast<u16>(addr + 2)); return out.bytes[2]; };

    char buf[48]{};
    switch (e.mode) {
        case DMode::IMP:
            out.length = 1;
            std::snprintf(buf, sizeof(buf), "%s", e.mnem);
            break;
        case DMode::ACC:
            out.length = 1;
            std::snprintf(buf, sizeof(buf), "%s A", e.mnem);
            break;
        case DMode::IMM:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s #$%02X", e.mnem, b1());
            break;
        case DMode::ZP:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s $%02X", e.mnem, b1());
            break;
        case DMode::ZPX:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s $%02X,X", e.mnem, b1());
            break;
        case DMode::ZPY:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s $%02X,Y", e.mnem, b1());
            break;
        case DMode::REL: {
            out.length = 2;
            u8 rel = b1();
            u16 target = static_cast<u16>(addr + 2 + static_cast<i8>(rel));
            std::snprintf(buf, sizeof(buf), "%s $%04X", e.mnem, target);
            break;
        }
        case DMode::INDX:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s ($%02X,X)", e.mnem, b1());
            break;
        case DMode::INDY:
            out.length = 2;
            std::snprintf(buf, sizeof(buf), "%s ($%02X),Y", e.mnem, b1());
            break;
        case DMode::ABS: {
            out.length = 3;
            u16 w = static_cast<u16>(b1() | (static_cast<u16>(b2()) << 8));
            std::snprintf(buf, sizeof(buf), "%s $%04X", e.mnem, w);
            break;
        }
        case DMode::ABSX: {
            out.length = 3;
            u16 w = static_cast<u16>(b1() | (static_cast<u16>(b2()) << 8));
            std::snprintf(buf, sizeof(buf), "%s $%04X,X", e.mnem, w);
            break;
        }
        case DMode::ABSY: {
            out.length = 3;
            u16 w = static_cast<u16>(b1() | (static_cast<u16>(b2()) << 8));
            std::snprintf(buf, sizeof(buf), "%s $%04X,Y", e.mnem, w);
            break;
        }
        case DMode::IND: {
            out.length = 3;
            u16 w = static_cast<u16>(b1() | (static_cast<u16>(b2()) << 8));
            std::snprintf(buf, sizeof(buf), "%s ($%04X)", e.mnem, w);
            break;
        }
    }
    out.text = buf;
    return out;
}

} // namespace atari
