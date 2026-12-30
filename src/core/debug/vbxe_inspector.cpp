#include "core/debug/vbxe_inspector.hpp"
#include <cstdio>

namespace atari {

std::vector<DecodedXdlEntry> decodeVbxeXdl(const VbxeCore& vbxe, int max_entries) {
    std::vector<DecodedXdlEntry> out;
    const auto st = vbxe.debugState();
    if (!st.enabled) return out;

    u32 ptr = st.xdl_adr & 0x7FFFFu;
    auto rb = [&]() -> u8 {
        u8 v = vbxe.readVram(ptr);
        ptr = (ptr + 1) & 0x7FFFFu;
        return v;
    };

    for (int i = 0; i < max_entries; ++i) {
        DecodedXdlEntry e{};
        e.vram_addr = ptr;
        u8 lo = rb();
        u8 hi = rb();
        e.xdlc = static_cast<u16>(lo | (static_cast<u16>(hi) << 8));

        auto addFlag = [&](const char* name) {
            if (!e.flags.empty()) e.flags += '|';
            e.flags += name;
        };

        if (lo & 0x01) addFlag("TMON");
        if (lo & 0x02) addFlag("GMON");
        if (lo & 0x04) addFlag("OVOFF");
        if (lo & 0x08) addFlag("MAPON");
        if (lo & 0x10) addFlag("MAPOFF");
        if (hi & 0x10) addFlag("HR");
        if (hi & 0x20) addFlag("LR");
        if (hi & 0x80) { addFlag("END"); e.is_end = true; }

        char buf[160]{};
        auto appendDetail = [&](const char* s) {
            if (!e.details.empty()) e.details += "  ";
            e.details += s;
        };

        if (e.xdlc & 0x0020) {
            u8 rpt = rb();
            e.repeat_lines = static_cast<int>(rpt) + 1;
            std::snprintf(buf, sizeof(buf), "RPTL=%d", e.repeat_lines);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0040) {
            u32 a = rb() | (static_cast<u32>(rb()) << 8) | (static_cast<u32>(rb() & 7) << 16);
            u16 step = rb() | (static_cast<u16>(rb() & 0x0F) << 8);
            std::snprintf(buf, sizeof(buf), "OV=$%05X(+%u)", a, step);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0080) {
            u8 hs = rb() & 7;
            u8 vs = rb() & 7;
            std::snprintf(buf, sizeof(buf), "OVSCRL=(%u,%u)", hs, vs);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0100) {
            u8 ch = rb();
            std::snprintf(buf, sizeof(buf), "CHBASE=$%02X($%05X)", ch, static_cast<u32>(ch) << 11);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0200) {
            u32 a = rb() | (static_cast<u32>(rb()) << 8) | (static_cast<u32>(rb() & 7) << 16);
            u16 step = rb() | (static_cast<u16>(rb() & 0x0F) << 8);
            std::snprintf(buf, sizeof(buf), "MAP=$%05X(+%u)", a, step);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0400) {
            u8 hs = rb() & 0x1F;
            u8 vs = rb() & 0x1F;
            u8 w = (rb() & 0x1F) + 1;
            u8 h = (rb() & 0x1F) + 1;
            std::snprintf(buf, sizeof(buf), "MAPPAR=%ux%u(%u,%u)", w, h, hs, vs);
            appendDetail(buf);
        }
        if (e.xdlc & 0x0800) {
            u8 att = rb();
            u8 pri = rb();
            const char* wname = ((att & 3) == 0) ? "NARROW" : ((att & 3) == 1 ? "NORMAL" : "WIDE");
            std::snprintf(buf, sizeof(buf), "ATT=%s OV_P=%u PF_P=%u PRI=$%02X",
                          wname, (att >> 4) & 3, (att >> 6) & 3, pri);
            appendDetail(buf);
        }

        out.push_back(std::move(e));
        if (out.back().is_end) break;
    }
    return out;
}

std::vector<DecodedBcbEntry> decodeVbxeBcbList(const VbxeCore& vbxe, int max_entries) {
    static constexpr const char* kModeNames[8] = {
        "COPY/FILL", "TRANS", "ADD", "OR", "AND", "XOR", "HR4", "RSVD"
    };

    std::vector<DecodedBcbEntry> out;
    const auto st = vbxe.debugState();
    if (!st.enabled) return out;

    u32 bcb = st.bl_adr & 0x7FFFFu;
    for (int i = 0; i < max_entries; ++i) {
        auto rb = [&](u32 off) -> u8 { return vbxe.readVram((bcb + off) & 0x7FFFFu); };

        DecodedBcbEntry e{};
        e.vram_addr  = bcb;
        e.src_adr    = rb(0) | (static_cast<u32>(rb(1)) << 8) | (static_cast<u32>(rb(2) & 7) << 16);
        e.src_step_y = static_cast<i16>(rb(3) | (static_cast<u16>(rb(4)) << 8));
        e.src_step_x = static_cast<i8>(rb(5));
        e.dst_adr    = rb(6) | (static_cast<u32>(rb(7)) << 8) | (static_cast<u32>(rb(8) & 7) << 16);
        e.dst_step_y = static_cast<i16>(rb(9) | (static_cast<u16>(rb(10)) << 8));
        e.dst_step_x = static_cast<i8>(rb(11));
        e.width      = static_cast<u16>((rb(12) | (static_cast<u16>(rb(13) & 1) << 8)) + 1);
        e.height     = static_cast<u16>(rb(14)) + 1;
        e.and_mask   = rb(15);
        e.xor_mask   = rb(16);
        e.col_mask   = rb(17);
        u8 zoom      = rb(18);
        e.zoom_x     = static_cast<u8>((zoom & 7) + 1);
        e.zoom_y     = static_cast<u8>(((zoom >> 4) & 7) + 1);
        u8 pat       = rb(19);
        e.pattern_en = (pat & 0x80) != 0;
        e.pattern_w  = static_cast<u8>((pat & 0x3F) + 1);
        u8 ctrl      = rb(20);
        e.mode       = ctrl & 7;
        e.has_next   = (ctrl & 0x08) != 0;
        e.mode_name  = kModeNames[e.mode];

        out.push_back(std::move(e));
        if (!out.back().has_next) break;
        bcb = (bcb + 21) & 0x7FFFFu;
    }
    return out;
}

DecodedMemacInfo decodeVbxeMemac(const VbxeCore::DebugState& st) {
    DecodedMemacInfo info{};
    info.memac_a_active = (st.memac_bank_sel & 0x80) != 0;
    info.memac_a_cpu = info.memac_a_active && ((st.memac_control & 0x08) != 0);
    info.memac_a_antic = info.memac_a_active && ((st.memac_control & 0x04) != 0);
    info.memac_a_size = 4096u << (st.memac_control & 0x03);
    u32 mask = info.memac_a_size - 1u;
    info.memac_a_base = static_cast<u16>((static_cast<u32>(st.memac_control & 0xF0) << 8) & ~mask);
    info.memac_a_vram_base = (static_cast<u32>(st.memac_bank_sel & 0x7F) << 12) & ~mask;

    info.memac_b_cpu = (st.memac_b_control & 0x80) != 0;
    info.memac_b_antic = (st.memac_b_control & 0x40) != 0;
    info.memac_b_vram_base = static_cast<u32>(st.memac_b_control & 0x1F) << 14;
    return info;
}

} // namespace atari
