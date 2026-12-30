#pragma once

#include <functional>
#include <string>
#include "core/types.hpp"

namespace atari {

struct DisasmLine {
    u16 addr = 0;
    u8 length = 1;
    u8 bytes[3] = {0, 0, 0};
    std::string text; // e.g. "LDA $D640"
};

// Disassemble a single 6502C instruction (all 256 official + undocumented opcodes)
// using a side-effect-free memory peek callback.
DisasmLine disassemble6502(u16 addr, const std::function<u8(u16)>& peek);

} // namespace atari
