#pragma once

#include <string>
#include <vector>
#include "core/types.hpp"
#include "core/vbxe/vbxe.hpp"

namespace atari {

struct DecodedXdlEntry {
    u32 vram_addr = 0;
    u16 xdlc = 0;
    int repeat_lines = 1;
    std::string flags;
    std::string details;
    bool is_end = false;
};

struct DecodedBcbEntry {
    u32 vram_addr = 0;
    u32 src_adr = 0;
    i16 src_step_y = 0;
    i8 src_step_x = 0;
    u32 dst_adr = 0;
    i16 dst_step_y = 0;
    i8 dst_step_x = 0;
    u16 width = 1;
    u16 height = 1;
    u8 and_mask = 0;
    u8 xor_mask = 0;
    u8 col_mask = 0;
    u8 zoom_x = 1;
    u8 zoom_y = 1;
    bool pattern_en = false;
    u8 pattern_w = 1;
    u8 mode = 0;
    bool has_next = false;
    std::string mode_name;
};

struct DecodedMemacInfo {
    bool memac_a_active = false;
    bool memac_a_cpu = false;
    bool memac_a_antic = false;
    u16 memac_a_base = 0;
    u32 memac_a_size = 0;
    u32 memac_a_vram_base = 0;

    bool memac_b_cpu = false;
    bool memac_b_antic = false;
    u32 memac_b_vram_base = 0;
};

std::vector<DecodedXdlEntry> decodeVbxeXdl(const VbxeCore& vbxe, int max_entries = 64);
std::vector<DecodedBcbEntry> decodeVbxeBcbList(const VbxeCore& vbxe, int max_entries = 32);
DecodedMemacInfo decodeVbxeMemac(const VbxeCore::DebugState& st);

} // namespace atari
