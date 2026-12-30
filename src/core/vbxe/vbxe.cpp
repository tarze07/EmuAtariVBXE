#include "core/vbxe/vbxe.hpp"
#include "core/gtia/gtia.hpp"
#include <algorithm>

namespace atari {

VbxeCore::VbxeCore() : vram_(VBXE_VRAM_SIZE, 0) {
    reset();
}

void VbxeCore::configure(const SystemConfig& cfg) {
    cfg_ = cfg;
    palettes_[0] = Gtia::buildStandardPalette(cfg_.video_standard);
}

void VbxeCore::reset() {
    std::fill(vram_.begin(), vram_.end(), 0);
    palettes_[0] = Gtia::buildStandardPalette(cfg_.video_standard);
    for (int p = 1; p < 4; ++p) {
        palettes_[p].fill(0xFF000000u);
    }

    csel_ = 0;
    psel_ = 0;
    video_control_ = 0;
    xdl_enabled_latched_ = false;
    xdl_adr_ = 0;
    colmask_ = 0;
    coldetect_ = 0;

    bl_adr_ = 0;
    blt_collision_code_ = 0;
    blt_active_ = false;
    irq_control_ = 0;
    irq_status_ = 0;
    pri_regs_ = {0xFF, 0xFF, 0xFF, 0xFF};

    memac_b_control_ = 0;
    memac_control_ = 0;
    memac_bank_sel_ = 0;

    xdl_ = XdlState{};
    blt_ = BlitterState{};
    vram_cycles_stolen_ = 0;
}

bool VbxeCore::matchesIoAddr(u16 addr) const {
    if (!cfg_.vbxe_enabled) return false;
    u16 base = static_cast<u16>(cfg_.vbxe_base); // $D640 or $D740
    return (addr >= base) && (addr < base + 0x20);
}

u8 VbxeCore::readReg(u16 addr) {
    if (!cfg_.vbxe_enabled) return 0xFF;
    switch (addr & 0x1F) {
        case 0x00: // CORE_VERSION ($10 = FX core)
            return 0x10;
        case 0x01: { // MINOR_REVISION ($24 or $26, bit 7 = RAMBO A-core)
            u8 rev = static_cast<u8>(cfg_.vbxe_version);
            if (cfg_.vbxe_rambo_core) rev |= 0x80;
            return rev;
        }
        case 0x0A: // COLDETECT
            return coldetect_;
        case 0x10: // BLT_COLLISION_CODE
            return blt_collision_code_;
        case 0x13: // BLITTER_BUSY
            if (!blt_active_) return 0x00;
            return blt_.need_bcb_load ? 0x03 : 0x02;
        case 0x14: // IRQ_STATUS
            return irq_status_ & 0x01;
        case 0x1E: // MEMAC_CONTROL
            return memac_control_;
        case 0x1F: // MEMAC_BANK_SEL
            return memac_bank_sel_;
        default:
            return 0xFF;
    }
}

void VbxeCore::writeReg(u16 addr, u8 val) {
    if (!cfg_.vbxe_enabled) return;
    switch (addr & 0x1F) {
        case 0x00: // VIDEO_CONTROL
            video_control_ = val & 0x0F;
            break;
        case 0x01: // XDL_ADR0
            xdl_adr_ = (xdl_adr_ & 0x7FF00u) | val;
            break;
        case 0x02: // XDL_ADR1
            xdl_adr_ = (xdl_adr_ & 0x700FFu) | (static_cast<u32>(val) << 8);
            break;
        case 0x03: // XDL_ADR2
            xdl_adr_ = (xdl_adr_ & 0x0FFFFu) | (static_cast<u32>(val & 0x07) << 16);
            break;
        case 0x04: // CSEL
            csel_ = val;
            break;
        case 0x05: // PSEL
            psel_ = val & 0x03;
            break;
        case 0x06: { // CR (7-bit DAC: bits 7..1)
            u32 r = static_cast<u32>((val & 0xFE) | (val >> 7));
            u32& entry = palettes_[psel_][csel_];
            entry = (entry & 0xFF00FFFFu) | (r << 16);
            break;
        }
        case 0x07: { // CG
            u32 g = static_cast<u32>((val & 0xFE) | (val >> 7));
            u32& entry = palettes_[psel_][csel_];
            entry = (entry & 0xFFFF00FFu) | (g << 8);
            break;
        }
        case 0x08: { // CB (auto-increments CSEL)
            u32 b = static_cast<u32>((val & 0xFE) | (val >> 7));
            u32& entry = palettes_[psel_][csel_];
            entry = (entry & 0xFFFFFF00u) | b;
            ++csel_;
            break;
        }
        case 0x09: // COLMASK
            colmask_ = val;
            break;
        case 0x0A: // COLCLR
            coldetect_ = 0;
            break;
        case 0x10: // BL_ADR0
            bl_adr_ = (bl_adr_ & 0x7FF00u) | val;
            break;
        case 0x11: // BL_ADR1
            bl_adr_ = (bl_adr_ & 0x700FFu) | (static_cast<u32>(val) << 8);
            break;
        case 0x12: // BL_ADR2
            bl_adr_ = (bl_adr_ & 0x0FFFFu) | (static_cast<u32>(val & 0x07) << 16);
            break;
        case 0x13: // BLITTER_START
            if (val & 0x01) {
                blt_active_ = true;
                blt_collision_code_ = 0;
                blt_ = BlitterState{};
                blt_.bcb_adr = bl_adr_ & 0x7FFFFu;
                blt_.need_bcb_load = true;
            } else {
                blt_active_ = false;
            }
            break;
        case 0x14: // IRQ_CONTROL (any write clears pending IRQ)
            irq_control_ = val & 0x01;
            irq_status_ = 0;
            break;
        case 0x15: pri_regs_[0] = val; break;
        case 0x16: pri_regs_[1] = val; break;
        case 0x17: pri_regs_[2] = val; break;
        case 0x18: pri_regs_[3] = val; break;
        case 0x1D: // MEMAC_B_CONTROL
            memac_b_control_ = val;
            break;
        case 0x1E: // MEMAC_CONTROL
            memac_control_ = val;
            break;
        case 0x1F: // MEMAC_BANK_SEL
            memac_bank_sel_ = val;
            break;
        default:
            break;
    }
}

bool VbxeCore::mapMemacA(u16 addr, BusMaster master, u32& vram_addr) const {
    // MGE (bit 7 of MEMAC_BANK_SEL) must be set
    if ((memac_bank_sel_ & 0x80) == 0) return false;
    // Check CPU (bit 3) or ANTIC (bit 2) enable in MEMAC_CONTROL
    if (master == BusMaster::CPU && (memac_control_ & 0x08) == 0) return false;
    if (master == BusMaster::ANTIC && (memac_control_ & 0x04) == 0) return false;

    const u32 win_size = 4096u << (memac_control_ & 0x03); // 4K, 8K, 16K, 32K
    const u32 win_mask = win_size - 1u;
    const u16 win_base = static_cast<u16>((static_cast<u32>(memac_control_ & 0xF0) << 8) & ~win_mask);

    if (addr < win_base || addr >= win_base + win_size) {
        return false;
    }

    const u32 bank_base = (static_cast<u32>(memac_bank_sel_ & 0x7F) << 12) & ~win_mask;
    vram_addr = (bank_base | (addr & win_mask)) & 0x7FFFFu;
    return true;
}

bool VbxeCore::mapMemacB(u16 addr, BusMaster master, u32& vram_addr) const {
    if (addr < 0x4000 || addr >= 0x8000) return false;
    if (master == BusMaster::CPU && (memac_b_control_ & 0x80) == 0) return false;
    if (master == BusMaster::ANTIC && (memac_b_control_ & 0x40) == 0) return false;

    const u32 bank = static_cast<u32>(memac_b_control_ & 0x1F);
    vram_addr = ((bank << 14) | (addr & 0x3FFFu)) & 0x7FFFFu;
    return true;
}

bool VbxeCore::memacRead(u16 addr, BusMaster master, u8& val_out) {
    if (!cfg_.vbxe_enabled) return false;
    u32 vram_addr = 0;
    // MEMAC A takes priority over MEMAC B
    if (mapMemacA(addr, master, vram_addr) || mapMemacB(addr, master, vram_addr)) {
        val_out = vram_[vram_addr];
        ++vram_cycles_stolen_;
        return true;
    }
    return false;
}

bool VbxeCore::memacWrite(u16 addr, BusMaster master, u8 val) {
    if (!cfg_.vbxe_enabled) return false;
    u32 vram_addr = 0;
    if (mapMemacA(addr, master, vram_addr) || mapMemacB(addr, master, vram_addr)) {
        vram_[vram_addr] = val;
        ++vram_cycles_stolen_;
        return true;
    }
    return false;
}

u8 VbxeCore::ramboRead(int bank, u16 offset) {
    // RAMBO maps 16 x 16 KB banks into upper 256 KB of VRAM ($40000-$7FFFF)
    u32 addr = 0x40000u + (static_cast<u32>(bank & 0x0F) << 14) + (offset & 0x3FFFu);
    ++vram_cycles_stolen_;
    return vram_[addr];
}

void VbxeCore::ramboWrite(int bank, u16 offset, u8 val) {
    u32 addr = 0x40000u + (static_cast<u32>(bank & 0x0F) << 14) + (offset & 0x3FFFu);
    ++vram_cycles_stolen_;
    vram_[addr] = val;
}

void VbxeCore::onVblStart() {
    // XDL_ENABLED is latched at VBL
    xdl_enabled_latched_ = cfg_.vbxe_enabled && ((video_control_ & 0x01) != 0);
    xdl_ = XdlState{};
    xdl_.xdl_active = xdl_enabled_latched_;
    xdl_.xdl_ptr = xdl_adr_ & 0x7FFFFu;
}

void VbxeCore::fetchNextXdlEntry() {
    if (!xdl_.xdl_active || xdl_.xdl_ended) return;

    auto readByte = [&]() -> u8 {
        u8 b = vram_[xdl_.xdl_ptr];
        xdl_.xdl_ptr = (xdl_.xdl_ptr + 1) & 0x7FFFFu;
        ++vram_cycles_stolen_;
        return b;
    };

    u8 lo = readByte();
    u8 hi = readByte();
    u16 xdlc = static_cast<u16>(lo | (static_cast<u16>(hi) << 8));

    // Overlay mode selection (bits 0..2: TMON, GMON, OVOFF; bits 12..13: HR, LR)
    u8 ov_bits = lo & 0x07;
    if (ov_bits != 0) {
        if (ov_bits == 0x01) {
            xdl_.ov_mode = XdlState::OvMode::TEXT;
            xdl_.ov_text_row = 0;
        } else if (ov_bits == 0x02) {
            bool hr = (hi & 0x10) != 0;
            bool lr = (hi & 0x20) != 0;
            if (hr && !lr) xdl_.ov_mode = XdlState::OvMode::HR;
            else if (lr && !hr) xdl_.ov_mode = XdlState::OvMode::LR;
            else if (!hr && !lr) xdl_.ov_mode = XdlState::OvMode::SR;
            else xdl_.ov_mode = XdlState::OvMode::OFF;
        } else {
            // OVOFF or conflicting bits -> disable overlay
            xdl_.ov_mode = XdlState::OvMode::OFF;
        }
    }

    // Attribute map enable/disable (bits 3..4: MAPON, MAPOFF)
    u8 map_bits = (lo >> 3) & 0x03;
    if (map_bits == 0x01) {
        xdl_.map_on = true;
    } else if (map_bits != 0) {
        xdl_.map_on = false;
    }

    // Optional fields in strict hardware bit order:
    // 1. XDLC_RPTL (bit 5, 1 byte)
    if (xdlc & 0x0020) {
        xdl_.rptl_remaining = readByte();
    } else {
        xdl_.rptl_remaining = 0;
    }

    // 2. XDLC_OVADR (bit 6, 5 bytes: 3B addr + 2B step)
    if (xdlc & 0x0040) {
        u32 a0 = readByte();
        u32 a1 = readByte();
        u32 a2 = readByte() & 0x07;
        u16 s0 = readByte();
        u16 s1 = readByte() & 0x0F;
        xdl_.ov_adr = (a2 << 16) | (a1 << 8) | a0;
        xdl_.ov_step = static_cast<u16>((s1 << 8) | s0);
        xdl_.ov_text_row = 0;
    }

    // 3. XDLC_OVSCRL (bit 7, 2 bytes: hscrl, vscrl)
    if (xdlc & 0x0080) {
        xdl_.ov_hscrl = readByte() & 0x07;
        xdl_.ov_vscrl = readByte() & 0x07;
    }

    // 4. XDLC_CHBASE (bit 8, 1 byte)
    if (xdlc & 0x0100) {
        xdl_.chbase = readByte();
    }

    // 5. XDLC_MAPADR (bit 9, 5 bytes: 3B addr + 2B step)
    if (xdlc & 0x0200) {
        u32 a0 = readByte();
        u32 a1 = readByte();
        u32 a2 = readByte() & 0x07;
        u16 s0 = readByte();
        u16 s1 = readByte() & 0x0F;
        xdl_.map_adr = (a2 << 16) | (a1 << 8) | a0;
        xdl_.map_step = static_cast<u16>((s1 << 8) | s0);
        xdl_.map_row = 0;
    }

    // 6. XDLC_MAPPAR (bit 10, 4 bytes: hscrl, vscrl, width, height)
    if (xdlc & 0x0400) {
        xdl_.map_hscrl = readByte() & 0x1F;
        xdl_.map_vscrl = readByte() & 0x1F;
        xdl_.map_width = std::clamp<u8>(readByte() & 0x1F, 7, 31);
        xdl_.map_height = readByte() & 0x1F;
    }

    // 7. XDLC_OVATT (bit 11, 2 bytes: width/palettes + main priority)
    if (xdlc & 0x0800) {
        u8 att = readByte();
        u8 pri = readByte();
        xdl_.width_mode = att & 0x03;
        xdl_.ov_palette = (att >> 4) & 0x03;
        xdl_.pf_palette = (att >> 6) & 0x03;
        xdl_.ov_pri = pri;
    }

    if (xdlc & 0x8000) {
        xdl_.xdl_ended = true;
    }
}

bool VbxeCore::isOvColorTransparent(u8 color) const {
    if (video_control_ & 0x04) {
        return false; // NO_TRANS = 1 -> no transparent colors
    }
    if (color == 0) return true;
    if ((video_control_ & 0x08) && ((color & 0x0F) == 0x0F)) {
        return true; // TRANS15 = 1 -> $xF is also transparent
    }
    return false;
}

void VbxeCore::renderScanlineOverlayAndAttr() {
    for (auto& px : line_ov_) {
        px.color = 0;
        px.transparent = true;
    }
    for (auto& ac : line_attr_) {
        ac.valid = false;
    }

    if (!xdl_.xdl_active) return;

    // Determine active HR pixel bounds in FB coordinates (0..767):
    // Narrow (256 SR / 512 HR): x = 128..639
    // Normal (320 SR / 640 HR): x =  64..703
    // Wide   (336 SR / 672 HR): x =  48..719
    int x_start = 64;
    int sr_width = 320;
    if (xdl_.width_mode == 0) {
        x_start = 128;
        sr_width = 256;
    } else if (xdl_.width_mode >= 2) {
        x_start = 48;
        sr_width = 336;
    }
    const int hr_width = sr_width * 2;

    // 1. Attribute Map decode (if enabled)
    if (xdl_.map_on) {
        const int cell_w_sr = static_cast<int>(xdl_.map_width) + 1;   // 8..32 SR pixels
        const int cell_h    = static_cast<int>(xdl_.map_height) + 1;  // 1..32 scanlines
        const int hscrl_sr  = static_cast<int>(xdl_.map_hscrl);

        int cells_fetched = 0;
        for (int sx = 0; sx < sr_width; ++sx) {
            int scrolled_x = sx + hscrl_sr;
            int cell_idx = scrolled_x / cell_w_sr;
            u32 cell_adr = (xdl_.map_adr + static_cast<u32>(cell_idx) * 4u) & 0x7FFFFu;

            AttrCell ac{};
            ac.valid = true;
            ac.pf0 = vram_[cell_adr];
            ac.pf1 = vram_[(cell_adr + 1) & 0x7FFFFu];
            ac.pf2 = vram_[(cell_adr + 2) & 0x7FFFFu];
            u8 ctrl = vram_[(cell_adr + 3) & 0x7FFFFu];
            ac.pf_pal = (ctrl >> 6) & 0x03;
            ac.ov_pal = (ctrl >> 4) & 0x03;
            ac.catt = (ctrl & 0x08) != 0;
            ac.res_swap = (ctrl & 0x04) != 0;
            ac.psel = ctrl & 0x03;

            int fb_x = x_start + sx * 2;
            line_attr_[fb_x] = ac;
            line_attr_[fb_x + 1] = ac;
            cells_fetched = std::max(cells_fetched, cell_idx + 1);
        }
        vram_cycles_stolen_ += cells_fetched * 4;

        // Advance attribute map row counter
        ++xdl_.map_row;
        if (xdl_.map_row >= cell_h - static_cast<int>(xdl_.map_vscrl)) {
            xdl_.map_row = 0;
            xdl_.map_vscrl = 0;
            xdl_.map_adr = (xdl_.map_adr + xdl_.map_step) & 0x7FFFFu;
        }
    }

    // 2. Overlay decode
    const bool no_trans = (video_control_ & 0x04) != 0;
    const bool trans15 = (video_control_ & 0x08) != 0;

    switch (xdl_.ov_mode) {
        case XdlState::OvMode::OFF:
            break;

        case XdlState::OvMode::SR: {
            // 256/320/336 bytes (1 byte = 1 SR pixel = 2 HR pixels)
            for (int sx = 0; sx < sr_width; ++sx) {
                u8 c = vram_[(xdl_.ov_adr + static_cast<u32>(sx)) & 0x7FFFFu];
                bool tr = isOvColorTransparent(c);
                int fb_x = x_start + sx * 2;
                line_ov_[fb_x]     = {c, tr};
                line_ov_[fb_x + 1] = {c, tr};
            }
            vram_cycles_stolen_ += sr_width;
            xdl_.ov_adr = (xdl_.ov_adr + xdl_.ov_step) & 0x7FFFFu;
            break;
        }

        case XdlState::OvMode::LR: {
            // 128/160/168 bytes (1 byte = 1 LR pixel = 4 HR pixels)
            const int lr_width = sr_width / 2;
            for (int lx = 0; lx < lr_width; ++lx) {
                u8 c = vram_[(xdl_.ov_adr + static_cast<u32>(lx)) & 0x7FFFFu];
                bool tr = isOvColorTransparent(c);
                int fb_x = x_start + lx * 4;
                for (int k = 0; k < 4; ++k) {
                    line_ov_[fb_x + k] = {c, tr};
                }
            }
            vram_cycles_stolen_ += lr_width;
            xdl_.ov_adr = (xdl_.ov_adr + xdl_.ov_step) & 0x7FFFFu;
            break;
        }

        case XdlState::OvMode::HR: {
            // 256/320/336 bytes (1 byte = 2 HR nibbles: high nibble = left, low nibble = right)
            for (int sx = 0; sx < sr_width; ++sx) {
                u8 b = vram_[(xdl_.ov_adr + static_cast<u32>(sx)) & 0x7FFFFu];
                u8 c0 = (b >> 4) & 0x0F;
                u8 c1 = b & 0x0F;
                int fb_x = x_start + sx * 2;
                line_ov_[fb_x]     = {c0, isOvColorTransparent(c0)};
                line_ov_[fb_x + 1] = {c1, isOvColorTransparent(c1)};
            }
            vram_cycles_stolen_ += sr_width;
            xdl_.ov_adr = (xdl_.ov_adr + xdl_.ov_step) & 0x7FFFFu;
            break;
        }

        case XdlState::OvMode::TEXT: {
            // 64/80/84 chars (2 bytes/char: char code + attr), 8x8 glyph from chbase << 11
            const u32 font_base = static_cast<u32>(xdl_.chbase) << 11;
            const int glyph_y = (xdl_.ov_text_row + xdl_.ov_vscrl) & 7;
            const int hscrl = xdl_.ov_hscrl & 7;

            int chars_read = 0;
            for (int hx = 0; hx < hr_width; ++hx) {
                int scrolled_hx = hx + hscrl;
                int char_idx = scrolled_hx >> 3;
                int bit = 7 - (scrolled_hx & 7);
                u32 cell_adr = (xdl_.ov_adr + static_cast<u32>(char_idx) * 2u) & 0x7FFFFu;
                u8 ch = vram_[cell_adr];
                u8 attr = vram_[(cell_adr + 1) & 0x7FFFFu];
                u8 glyph = vram_[(font_base + static_cast<u32>(ch) * 8u + static_cast<u32>(glyph_y)) & 0x7FFFFu];
                bool fg_on = (glyph & (1u << bit)) != 0;

                u8 color = 0;
                bool tr = false;
                if (fg_on) {
                    color = attr & 0x7F;
                    if (!no_trans && trans15 && ((color & 0x0F) == 0x0F)) tr = true;
                } else {
                    if (attr & 0x80) {
                        color = static_cast<u8>((attr & 0x7F) + 0x80);
                        if (!no_trans && trans15 && ((color & 0x0F) == 0x0F)) tr = true;
                    } else if (no_trans) {
                        color = 0x80;
                    } else {
                        color = 0;
                        tr = true;
                    }
                }
                line_ov_[x_start + hx] = {color, tr};
                chars_read = std::max(chars_read, char_idx + 1);
            }
            vram_cycles_stolen_ += chars_read * 3;

            ++xdl_.ov_text_row;
            if (xdl_.ov_text_row + xdl_.ov_vscrl >= 8) {
                xdl_.ov_text_row = 0;
                xdl_.ov_vscrl = 0;
                xdl_.ov_adr = (xdl_.ov_adr + xdl_.ov_step) & 0x7FFFFu;
            }
            break;
        }
    }
}

void VbxeCore::beginScanline(int scanline) {
    if (!cfg_.vbxe_enabled) return;

    if (scanline == FB_FIRST_SCANLINE) {
        onVblStart();
    }

    if (scanline < FB_FIRST_SCANLINE || scanline > FB_LAST_SCANLINE) {
        return;
    }

    if (xdl_.xdl_active) {
        if (xdl_.rptl_remaining > 0) {
            --xdl_.rptl_remaining;
        } else if (!xdl_.xdl_ended) {
            fetchNextXdlEntry();
        }
    }

    renderScanlineOverlayAndAttr();
}

void VbxeCore::renderColorClock(int /*scanline*/, int cc, const GtiaPixel gtia_hr[4], u32* fb_line_out) {
    int fb_x_base = (cc - FB_FIRST_CC) * 4;
    if (fb_x_base < 0 || fb_x_base + 4 > FB_WIDTH) return;

    const bool xcolor = xcolorEnabled();
    const u8 col_mask = xcolor ? 0xFF : 0xFE;

    for (int i = 0; i < 4; ++i) {
        const int fx = fb_x_base + i;
        const GtiaPixel& gp = gtia_hr[i];

        // Fast path when VBXE is disabled or XDL is off
        if (!cfg_.vbxe_enabled || !xdl_.xdl_active) {
            u8 gcol = gp.color;
            if (xcolor && gp.hires && gp.hires_on) {
                // Handled in attribute/GTIA below; if XDL off, Palette 0 maps GTIA directly
            }
            fb_line_out[fx] = palettes_[0][gcol];
            continue;
        }

        const AttrCell& ac = line_attr_[fx];
        const OvPixel& ov = line_ov_[fx];

        // 1. Resolve GTIA color (potentially overridden by Attribute Map)
        u8 gtia_col = gp.color;
        u8 pf_pal = ac.valid ? ac.pf_pal : xdl_.pf_palette;
        u8 ov_pal = ac.valid ? ac.ov_pal : xdl_.ov_palette;
        u8 pri_mask = ac.valid ? pri_regs_[ac.psel] : xdl_.ov_pri;

        if (ac.valid) {
            const bool is_pmg_layer = (gp.layer == GtiaLayer::PM0 || gp.layer == GtiaLayer::PM1 ||
                                       gp.layer == GtiaLayer::PM2 || gp.layer == GtiaLayer::PM3);
            if (!is_pmg_layer) {
                const bool eff_hires = ac.res_swap ? !gp.hires : gp.hires;
                if (eff_hires) {
                    bool bit_on = gp.hires_on;
                    if (ac.res_swap) {
                        // Locally swapped from CCR -> HiRes: interpret AN0..AN2 as 2 hires pixels
                        u8 pair = (gp.raw_an >= 4) ? (gp.raw_an & 0x03) : 0;
                        bit_on = (i < 2) ? ((pair & 0x02) != 0) : ((pair & 0x01) != 0);
                    }
                    if (bit_on) {
                        gtia_col = xcolor ? ac.pf1 : static_cast<u8>((ac.pf2 & 0xF0) | (ac.pf1 & 0x0E));
                    } else if (gp.raw_an >= 4 || gp.layer == GtiaLayer::PF2) {
                        gtia_col = ac.pf2 & col_mask;
                    }
                } else if (ac.res_swap && gp.hires) {
                    // Locally swapped from HiRes -> CCR: AN=4->PF0, 5->PF1, 6->PF2, 7->PF3
                    if (gp.raw_an == 4) gtia_col = ac.pf0 & col_mask;
                    else if (gp.raw_an == 5) gtia_col = ac.pf1 & col_mask;
                    else if (gp.raw_an == 6) gtia_col = ac.pf2 & col_mask;
                    else if (gp.raw_an == 7) gtia_col = gp.colpf3 & col_mask;
                } else {
                    if (gp.layer == GtiaLayer::PF0) gtia_col = ac.pf0 & col_mask;
                    else if (gp.layer == GtiaLayer::PF1) gtia_col = ac.pf1 & col_mask;
                    else if (gp.layer == GtiaLayer::PF2) gtia_col = ac.pf2 & col_mask;
                }
            }
        }

        // 2. Overlay-to-GTIA collision detection (COLDETECT)
        if (!ov.transparent) {
            u8 col_group_bit = static_cast<u8>(1u << ((ov.color >> 5) & 7));
            if ((colmask_ & col_group_bit) != 0) {
                // Bits 0..3: PM0..PM3
                coldetect_ |= (gp.pmg_mask & 0x0F);
                // Bit 4: PF0, Bit 5: PF1, Bit 6: PF2 or PF3
                if (gp.pf_mask & 0x01) coldetect_ |= 0x10;
                if (gp.pf_mask & 0x02) coldetect_ |= 0x20;
                if (gp.pf_mask & 0x0C) coldetect_ |= 0x40;
                // Bit 7: Attribute map cell with CATT bit set
                if (ac.valid && ac.catt) coldetect_ |= 0x80;
            }
        }

        // 3. Priority resolution between Overlay and GTIA layer
        bool show_overlay = false;
        if (!ov.transparent) {
            switch (gp.layer) {
                case GtiaLayer::BAK: show_overlay = true; break;
                case GtiaLayer::PM0: show_overlay = (pri_mask & 0x01) != 0; break;
                case GtiaLayer::PM1: show_overlay = (pri_mask & 0x02) != 0; break;
                case GtiaLayer::PM2: show_overlay = (pri_mask & 0x04) != 0; break;
                case GtiaLayer::PM3: show_overlay = (pri_mask & 0x08) != 0; break;
                case GtiaLayer::PF0: show_overlay = (pri_mask & 0x10) != 0; break;
                case GtiaLayer::PF1: show_overlay = (pri_mask & 0x20) != 0; break;
                case GtiaLayer::PF2: show_overlay = (pri_mask & 0x40) != 0; break;
                case GtiaLayer::PF3: show_overlay = (pri_mask & 0x80) != 0; break;
            }
        }

        fb_line_out[fx] = show_overlay ? palettes_[ov_pal][ov.color] : palettes_[pf_pal][gtia_col];
    }
}

void VbxeCore::loadNextBcb() {
    auto rb = [&](u32 off) -> u8 {
        return vram_[(blt_.bcb_adr + off) & 0x7FFFFu];
    };

    // 21-byte FX 1.24 / FX 1.26 BCB layout
    blt_.src_row_adr = (static_cast<u32>(rb(2) & 0x07) << 16) |
                       (static_cast<u32>(rb(1)) << 8) | rb(0);
    blt_.src_step_y  = static_cast<i16>(rb(3) | (static_cast<u16>(rb(4)) << 8));
    blt_.src_step_x  = static_cast<i8>(rb(5));

    blt_.dst_row_adr = (static_cast<u32>(rb(8) & 0x07) << 16) |
                       (static_cast<u32>(rb(7)) << 8) | rb(6);
    blt_.dst_step_y  = static_cast<i16>(rb(9) | (static_cast<u16>(rb(10)) << 8));
    blt_.dst_step_x  = static_cast<i8>(rb(11));

    blt_.width  = static_cast<u16>((rb(12) | (static_cast<u16>(rb(13) & 0x01) << 8)) + 1);
    blt_.height = static_cast<u16>(rb(14)) + 1;

    blt_.and_mask = rb(15);
    blt_.xor_mask = rb(16);
    blt_.col_mask = rb(17);

    u8 zoom = rb(18);
    blt_.zoom_x = static_cast<u8>((zoom & 0x07) + 1);
    blt_.zoom_y = static_cast<u8>(((zoom >> 4) & 0x07) + 1);

    u8 pat = rb(19);
    blt_.pattern_en = (pat & 0x80) != 0;
    blt_.pattern_w  = static_cast<u8>((pat & 0x3F) + 1);

    u8 ctrl = rb(20);
    blt_.mode     = ctrl & 0x07;
    blt_.has_next = (ctrl & 0x08) != 0;

    blt_.bcb_adr = (blt_.bcb_adr + 21) & 0x7FFFFu;
    blt_.src_cur_adr = blt_.src_row_adr;
    blt_.dst_cur_adr = blt_.dst_row_adr;
    blt_.cur_y = 0;
    blt_.cur_zy = 0;
    blt_.cur_x = 0;
    blt_.cur_zx = 0;
    blt_.cur_pat_x = 0;
    blt_.src_fetched = false;
    blt_.need_bcb_load = false;
}

int VbxeCore::stepBlitterPixel() {
    int cycles = 0;

    // Fetch source byte if starting a new zoom_x run
    if (!blt_.src_fetched) {
        if (blt_.and_mask == 0) {
            // Constant source fill optimization (no VRAM source read cycle!)
            blt_.latched_src = blt_.xor_mask;
        } else {
            u8 raw = vram_[blt_.src_cur_adr & 0x7FFFFu];
            blt_.latched_src = static_cast<u8>((raw & blt_.and_mask) ^ blt_.xor_mask);
            ++cycles;
        }
        blt_.src_fetched = true;
    }

    const u8 src = blt_.latched_src;
    const u32 dst_adr = blt_.dst_cur_adr & 0x7FFFFu;

    switch (blt_.mode) {
        case 0: // Fill / Copy (no transparency, no collision)
            vram_[dst_adr] = src;
            ++cycles;
            break;

        case 1: // Transparent copy (skip if src == 0)
            if (src != 0) {
                if (blt_.col_mask != 0) {
                    u8 dst = vram_[dst_adr];
                    ++cycles;
                    if (dst & blt_.col_mask) {
                        blt_collision_code_ = dst;
                    }
                }
                vram_[dst_adr] = src;
                ++cycles;
            }
            break;

        case 2: // Add
            if (src != 0) {
                u8 dst = vram_[dst_adr];
                ++cycles;
                if (dst & blt_.col_mask) blt_collision_code_ = dst;
                vram_[dst_adr] = static_cast<u8>(dst + src);
                ++cycles;
            }
            break;

        case 3: // OR
            if (src != 0) {
                u8 dst = vram_[dst_adr];
                ++cycles;
                if (dst & blt_.col_mask) blt_collision_code_ = dst;
                vram_[dst_adr] = static_cast<u8>(dst | src);
                ++cycles;
            }
            break;

        case 4: { // AND (always reads & writes dest)
            u8 dst = vram_[dst_adr];
            ++cycles;
            if (src != 0 && (dst & blt_.col_mask)) {
                blt_collision_code_ = dst;
            }
            vram_[dst_adr] = static_cast<u8>(dst & src);
            ++cycles;
            break;
        }

        case 5: // XOR
            if (src != 0) {
                u8 dst = vram_[dst_adr];
                ++cycles;
                if (dst & blt_.col_mask) blt_collision_code_ = dst;
                vram_[dst_adr] = static_cast<u8>(dst ^ src);
                ++cycles;
            }
            break;

        case 6: // HR 4-bit nibble transparent copy
            if (src != 0) {
                u8 dst = vram_[dst_adr];
                ++cycles;
                u8 out = dst;
                u8 cmask = blt_.col_mask & 0x0F;
                if (src & 0x0F) {
                    if ((dst & 0x0F) & cmask) {
                        blt_collision_code_ = (blt_collision_code_ & 0xF0) | (dst & 0x0F);
                    }
                    out = (out & 0xF0) | (src & 0x0F);
                }
                if (src & 0xF0) {
                    if (((dst >> 4) & 0x0F) & cmask) {
                        blt_collision_code_ = (blt_collision_code_ & 0x0F) | (dst & 0xF0);
                    }
                    out = (out & 0x0F) | (src & 0xF0);
                }
                vram_[dst_adr] = out;
                ++cycles;
            }
            break;

        default:
            break;
    }

    // Advance destination X
    blt_.dst_cur_adr = (blt_.dst_cur_adr + static_cast<i32>(blt_.dst_step_x)) & 0x7FFFFu;

    // Advance zoom X / source X
    ++blt_.cur_zx;
    if (blt_.cur_zx >= blt_.zoom_x) {
        blt_.cur_zx = 0;
        blt_.src_fetched = false;
        ++blt_.cur_x;

        if (blt_.pattern_en) {
            ++blt_.cur_pat_x;
            if (blt_.cur_pat_x >= blt_.pattern_w) {
                blt_.cur_pat_x = 0;
                blt_.src_cur_adr = blt_.src_row_adr;
            } else {
                blt_.src_cur_adr = (blt_.src_cur_adr + static_cast<i32>(blt_.src_step_x)) & 0x7FFFFu;
            }
        } else {
            blt_.src_cur_adr = (blt_.src_cur_adr + static_cast<i32>(blt_.src_step_x)) & 0x7FFFFu;
        }

        // End of horizontal row?
        if (blt_.cur_x >= blt_.width) {
            blt_.cur_x = 0;
            blt_.cur_pat_x = 0;
            blt_.dst_row_adr = (blt_.dst_row_adr + static_cast<i32>(blt_.dst_step_y)) & 0x7FFFFu;
            blt_.dst_cur_adr = blt_.dst_row_adr;

            ++blt_.cur_zy;
            if (blt_.cur_zy >= blt_.zoom_y) {
                blt_.cur_zy = 0;
                ++blt_.cur_y;
                blt_.src_row_adr = (blt_.src_row_adr + static_cast<i32>(blt_.src_step_y)) & 0x7FFFFu;
            }
            blt_.src_cur_adr = blt_.src_row_adr;

            // End of entire BCB?
            if (blt_.cur_y >= blt_.height) {
                if (blt_.has_next) {
                    blt_.need_bcb_load = true;
                } else {
                    blt_active_ = false;
                    if (irq_control_ & 0x01) {
                        irq_status_ = 0x01;
                    }
                }
            }
        }
    }

    return std::max(cycles, 1);
}

void VbxeCore::tickCpuCycle() {
    if (!cfg_.vbxe_enabled) return;

    // 1 Atari CPU cycle = 8 VBXE 14 MHz cycles, minus VRAM cycles stolen by MEMAC/XDL/Overlay
    int budget = VBXE_TICKS_PER_CPU_CYCLE;
    if (vram_cycles_stolen_ > 0) {
        int deduct = std::min(budget, vram_cycles_stolen_);
        budget -= deduct;
        vram_cycles_stolen_ -= deduct;
    }

    while (blt_active_ && budget > 0) {
        if (blt_.need_bcb_load) {
            loadNextBcb();
            budget -= 21; // 21 VRAM reads to load BCB
            if (budget < 0) {
                vram_cycles_stolen_ += (-budget);
                budget = 0;
            }
        } else {
            int spent = stepBlitterPixel();
            budget -= spent;
        }
    }
}

} // namespace atari
