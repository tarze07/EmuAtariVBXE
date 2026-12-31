#include "core/antic/antic.hpp"
#include "core/bus/memory_bus.hpp"
#include "core/gtia/gtia.hpp"
#include <algorithm>

namespace atari {

namespace {
// Playfield DMA never steals cycles 105-113 (see prepareScanlinePixels)
constexpr int kPlayfieldDmaEndCycle = 105;
}

Antic::Antic(MemoryBus& bus, Gtia& gtia) : bus_(bus), gtia_(gtia) {
    configure(VideoStandard::PAL);
    reset();
}

void Antic::configure(VideoStandard standard) {
    standard_ = standard;
    total_scanlines_ = (standard == VideoStandard::PAL) ? SCANLINES_PAL : SCANLINES_NTSC;
}

void Antic::reset() {
    dmactl_ = 0;
    chactl_ = 0;
    dlist_ = 0;
    hscrol_ = 0;
    vscrol_ = 0;
    pmbase_ = 0;
    chbase_ = 0;
    nmien_ = 0;
    nmist_ = 0x1F;
    penh_ = 0;
    penv_ = 0;

    scanline_ = 0;
    cycle_ = 0;
    frame_completed_ = false;
    wsync_halt_ = false;

    ir_ = 0;
    msc_ = 0;
    mode_line_ = 0;
    mode_height_ = 1;
    in_vscrol_ = false;
    jvb_wait_ = false;
    need_dl_fetch_ = true;

    pf_line_buf_.fill(0);
    ch_data_buf_.fill(0);
    scanline_an_.fill(0);
    dma_steal_map_.fill(0);
    scanline_hires_ = false;
}

u8 Antic::read(u16 addr) {
    switch (addr & 0x0F) {
        case 0x0B: // VCOUNT
            return static_cast<u8>((scanline_ >> 1) & 0xFF);
        case 0x0C: // PENH
            return penh_;
        case 0x0D: // PENV
            return penv_;
        case 0x0F: // NMIST
            return nmist_;
        default:
            return 0xFF;
    }
}

void Antic::write(u16 addr, u8 val) {
    switch (addr & 0x0F) {
        case 0x00: dmactl_ = val; break;
        case 0x01: chactl_ = val; break;
        case 0x02: dlist_ = static_cast<u16>((dlist_ & 0xFF00) | val); break;
        case 0x03: dlist_ = static_cast<u16>((dlist_ & 0x00FF) | (static_cast<u16>(val) << 8)); break;
        case 0x04: hscrol_ = val & 0x0F; break;
        case 0x05: vscrol_ = val & 0x0F; break;
        case 0x07: pmbase_ = val; break;
        case 0x09: chbase_ = val; break;
        case 0x0A: // WSYNC: halt CPU until cycle 105
            wsync_halt_ = true;
            break;
        case 0x0E: // NMIEN
            nmien_ = val & 0xC0;
            break;
        case 0x0F: // NMIRES
            nmist_ = 0x1F;
            break;
        default:
            break;
    }
}

u16 Antic::incDlist(u16 addr) {
    // Display List counter wraps at 1 KB boundaries
    return static_cast<u16>((addr & 0xFC00) | ((addr + 1) & 0x03FF));
}

u16 Antic::incMsc(u16 addr) {
    // Memory Scan Counter wraps at 4 KB boundaries
    return static_cast<u16>((addr & 0xF000) | ((addr + 1) & 0x0FFF));
}

int Antic::modeTotalLines(u8 ir) {
    u8 mode = ir & 0x0F;
    switch (mode) {
        case 0x00: return ((ir >> 4) & 0x07) + 1;
        case 0x01: return 1;
        case 0x02: return 8;
        case 0x03: return 10;
        case 0x04: return 8;
        case 0x05: return 16;
        case 0x06: return 8;
        case 0x07: return 16;
        case 0x08: return 8;
        case 0x09: return 4;
        case 0x0A: return 4;
        case 0x0B: return 2;
        case 0x0C: return 1;
        case 0x0D: return 2;
        case 0x0E: return 1;
        case 0x0F: return 1;
        default:   return 1;
    }
}

bool Antic::modeIsHires(u8 mode) {
    return mode == 0x02 || mode == 0x03 || mode == 0x0F;
}

int Antic::modeBytesPerLine(u8 mode, u8 pf_width, bool hscrol_en) {
    if (pf_width == 0) return 0;
    // Narrow=1, Normal=2, Wide=3; HSCROL widens Narrow->Normal, Normal->Wide
    int eff = pf_width;
    if (hscrol_en && eff < 3) ++eff;

    int base40 = (eff == 1) ? 32 : (eff == 2 ? 40 : 48);
    switch (mode) {
        case 0x02: case 0x03: case 0x04: case 0x05:
        case 0x0D: case 0x0E: case 0x0F:
            return base40;
        case 0x06: case 0x07:
        case 0x0A: case 0x0B: case 0x0C:
            return base40 / 2;
        case 0x08: case 0x09:
            return base40 / 4;
        default:
            return 0;
    }
}

void Antic::fetchDisplayList() {
    if ((dmactl_ & 0x20) == 0 || jvb_wait_) {
        ir_ = 0x00;
        mode_line_ = 0;
        mode_height_ = 1;
        return;
    }

    ir_ = bus_.read(dlist_, BusMaster::ANTIC);
    dlist_ = incDlist(dlist_);
    dma_steal_map_[1] = 1;

    u8 mode = ir_ & 0x0F;
    if (mode == 0x01) {
        // JMP ($01) or JVB ($41)
        u8 lo = bus_.read(dlist_, BusMaster::ANTIC);
        dlist_ = incDlist(dlist_);
        u8 hi = bus_.read(dlist_, BusMaster::ANTIC);
        dlist_ = incDlist(dlist_);
        dlist_ = static_cast<u16>(lo | (static_cast<u16>(hi) << 8));
        dma_steal_map_[6] = 1;
        dma_steal_map_[7] = 1;
        if (ir_ & 0x40) {
            jvb_wait_ = true;
        }
        mode_line_ = 0;
        mode_height_ = 1;
        return;
    }

    // Load Memory Scan (LMS) for modes 2..F when bit 6 is set
    if (mode >= 0x02 && (ir_ & 0x40)) {
        u8 lo = bus_.read(dlist_, BusMaster::ANTIC);
        dlist_ = incDlist(dlist_);
        u8 hi = bus_.read(dlist_, BusMaster::ANTIC);
        dlist_ = incDlist(dlist_);
        msc_ = static_cast<u16>(lo | (static_cast<u16>(hi) << 8));
        dma_steal_map_[6] = 1;
        dma_steal_map_[7] = 1;
    }

    int base_h = modeTotalLines(ir_);
    bool vsc_bit = (mode >= 0x02) && ((ir_ & 0x20) != 0);

    if (vsc_bit && !in_vscrol_) {
        // Entering vertical scroll zone
        in_vscrol_ = true;
        mode_line_ = std::min<int>(vscrol_, base_h - 1);
        mode_height_ = base_h;
    } else if (!vsc_bit && in_vscrol_) {
        // Exiting vertical scroll zone
        in_vscrol_ = false;
        mode_line_ = 0;
        mode_height_ = std::min<int>(vscrol_ + 1, base_h);
    } else {
        mode_line_ = 0;
        mode_height_ = base_h;
    }
}

void Antic::doPmgDma(int cyc) {
    bool missile_dma = (dmactl_ & 0x04) != 0;
    bool player_dma = (dmactl_ & 0x08) != 0;
    if (!missile_dma && !player_dma) return;

    bool single_line = (dmactl_ & 0x10) != 0;
    bool odd = (scanline_ & 1) != 0;
    u16 base = single_line
        ? static_cast<u16>((pmbase_ & 0xF8) << 8)
        : static_cast<u16>((pmbase_ & 0xFC) << 8);
    u16 row = single_line
        ? static_cast<u16>(scanline_ & 0xFF)
        : static_cast<u16>((scanline_ >> 1) & 0x7F);

    if (cyc == 0 && (missile_dma || player_dma)) {
        u16 addr = single_line ? static_cast<u16>(base + 0x300 + row) : static_cast<u16>(base + 0x180 + row);
        gtia_.loadMissileDma(bus_.read(addr, BusMaster::ANTIC), odd);
        dma_steal_map_[0] = 1;
    } else if (player_dma && cyc >= 2 && cyc <= 5) {
        int p = cyc - 2;
        u16 addr = single_line
            ? static_cast<u16>(base + 0x400 + p * 0x100 + row)
            : static_cast<u16>(base + 0x200 + p * 0x80 + row);
        gtia_.loadPlayerDma(p, bus_.read(addr, BusMaster::ANTIC), odd);
        dma_steal_map_[cyc] = 1;
    }
}

void Antic::beginScanline() {
    gtia_.beginScanline();
    dma_steal_map_.fill(0);
    scanline_an_.fill(0); // Background by default
    scanline_hires_ = false;

    // DRAM refresh steals up to 9 cycles per scanline (cycles 25, 29, 33, 37, 41, 45, 49, 53, 57)
    for (int r = 0; r < 9; ++r) {
        dma_steal_map_[25 + r * 4] = 1;
    }

    if (scanline_ == FB_FIRST_SCANLINE) {
        jvb_wait_ = false;
        in_vscrol_ = false;
        need_dl_fetch_ = true;
    }

    if (!isActiveDisplayLine()) {
        // Horizontal/Vertical blank outside lines 8..247
        scanline_an_.fill(1);
        return;
    }

    // The scanline right after a display list fetch is the first row of the mode line, whatever
    // its row number (inside a vertical scroll zone the first line starts at row VSCROL)
    const bool first_row = need_dl_fetch_;
    if (need_dl_fetch_) {
        fetchDisplayList();
        need_dl_fetch_ = false;
    }

    prepareScanlinePixels(first_row);
}

void Antic::prepareScanlinePixels(bool first_row) {
    const u8 mode = ir_ & 0x0F;
    const u8 pf_width = dmactl_ & 0x03;

    if (mode < 0x02 || pf_width == 0) {
        scanline_hires_ = false;
        return;
    }

    const bool hscrol_en = (ir_ & 0x10) != 0;
    const int nbytes = modeBytesPerLine(mode, pf_width, hscrol_en);
    const bool is_char_mode = (mode >= 0x02 && mode <= 0x07);

    // Playfield DMA timing. The DMA clock starts at cycle 10/18/26 for a wide/normal/narrow fetch
    // width, one cycle later for every 2 in HSCROL. Character names are fetched on the clock,
    // bitmap data 2 cycles and character data 3 cycles after it, every 2 cycles (modes 2-5, D-F),
    // 4 cycles (6-7, A-C) or 8 cycles (8-9). No playfield DMA cycle is taken from cycle 105 on:
    // the remaining fetches of a wide line land in HBLANK without halting the CPU, so code that
    // follows a WSYNC keeps cycles 105-113 (DLI chains rely on that).
    int fetch_width = pf_width;
    if (hscrol_en && fetch_width < 3) ++fetch_width;
    const int dma_clock_start = (fetch_width == 3 ? 10 : (fetch_width == 2 ? 18 : 26)) +
                                (hscrol_en ? ((hscrol_ & 0x0E) >> 1) : 0);
    const int dma_step = (mode == 0x08 || mode == 0x09) ? 8
                       : ((mode == 0x06 || mode == 0x07 || (mode >= 0x0A && mode <= 0x0C)) ? 4 : 2);
    auto stealPlayfieldCycle = [&](int i, int offset) {
        const int cyc = dma_clock_start + offset + i * dma_step;
        if (cyc < kPlayfieldDmaEndCycle) dma_steal_map_[cyc] = 1;
    };

    // Fetch playfield bytes from RAM on the first scanline of each mode line only; the other
    // scanlines of tall modes (bitmap 8/9/A/B/D, all text modes) reuse the same data
    if (first_row) {
        for (int i = 0; i < nbytes; ++i) {
            pf_line_buf_[i] = bus_.read(msc_, BusMaster::ANTIC);
            msc_ = incMsc(msc_);
            stealPlayfieldCycle(i, is_char_mode ? 0 : 2);
        }
    }

    // Fetch character bitmap glyphs for text modes
    if (is_char_mode) {
        const u16 font_base = (mode == 0x06 || mode == 0x07)
            ? static_cast<u16>((chbase_ & 0xFE) << 8) // 512B aligned (64 chars)
            : static_cast<u16>((chbase_ & 0xFC) << 8); // 1KB aligned (128 chars)
        int glyph_row = mode_line_;
        if (mode == 0x05 || mode == 0x07) glyph_row >>= 1;
        if (chactl_ & 0x04) glyph_row = 7 - (glyph_row & 7); // Vertical reflect

        for (int i = 0; i < nbytes; ++i) {
            u8 ch = pf_line_buf_[i];
            u8 code = (mode == 0x06 || mode == 0x07) ? (ch & 0x3F) : (ch & 0x7F);
            u8 glyph = 0;
            if (mode == 0x03) {
                // Mode 3: 10-line descenders for codes 96..127
                if (code >= 96) {
                    if (glyph_row >= 2 && glyph_row < 10) {
                        glyph = bus_.read(static_cast<u16>(font_base + code * 8 + (glyph_row - 2)), BusMaster::ANTIC);
                    }
                } else if (glyph_row < 8) {
                    glyph = bus_.read(static_cast<u16>(font_base + code * 8 + glyph_row), BusMaster::ANTIC);
                }
            } else {
                glyph = bus_.read(static_cast<u16>(font_base + code * 8 + (glyph_row & 7)), BusMaster::ANTIC);
            }
            ch_data_buf_[i] = glyph;
            stealPlayfieldCycle(i, 3);
        }
    }

    scanline_hires_ = modeIsHires(mode);

    // Determine visible playfield clip boundaries in color clocks
    int vis_start_cc = (pf_width == 1) ? 64 : (pf_width == 2 ? 48 : 32);
    int vis_end_cc   = (pf_width == 1) ? 192 : (pf_width == 2 ? 208 : 224);

    // Start color clock of fetched data (shifted by HSCROL if enabled)
    int data_start_cc = (fetch_width == 1) ? 64 : (fetch_width == 2 ? 48 : 32);
    if (hscrol_en) {
        data_start_cc += static_cast<int>(hscrol_) - 16;
        if (pf_width == 3) data_start_cc = 32 + static_cast<int>(hscrol_);
    }

    auto putAn = [&](int cc, u8 an) {
        if (cc >= vis_start_cc && cc < vis_end_cc && cc >= 0 && cc < 228) {
            scanline_an_[cc] = an;
        }
    };

    // Expand fetched data into AN0..AN2 color clocks
    switch (mode) {
        case 0x02:
        case 0x03: { // 40-col HiRes text: 4 color clocks per char, 2 bits per color clock
            for (int i = 0; i < nbytes; ++i) {
                u8 ch = pf_line_buf_[i];
                u8 glyph = ch_data_buf_[i];
                if (ch & 0x80) {
                    if (chactl_ & 0x02) glyph ^= 0xFF; // Invert
                    if (chactl_ & 0x01) glyph = 0x00;  // Blank
                }
                int base_cc = data_start_cc + i * 4;
                putAn(base_cc + 0, static_cast<u8>(4 | ((glyph >> 6) & 3)));
                putAn(base_cc + 1, static_cast<u8>(4 | ((glyph >> 4) & 3)));
                putAn(base_cc + 2, static_cast<u8>(4 | ((glyph >> 2) & 3)));
                putAn(base_cc + 3, static_cast<u8>(4 | (glyph & 3)));
            }
            break;
        }
        case 0x04:
        case 0x05: { // 40-col 5-color text: 4 color clocks per char (2-bit pixels)
            for (int i = 0; i < nbytes; ++i) {
                bool hi = (pf_line_buf_[i] & 0x80) != 0;
                u8 glyph = ch_data_buf_[i];
                int base_cc = data_start_cc + i * 4;
                for (int p = 0; p < 4; ++p) {
                    u8 bits = (glyph >> (6 - p * 2)) & 3;
                    u8 an = 0;
                    if (bits == 1) an = 4;      // PF0
                    else if (bits == 2) an = 5; // PF1
                    else if (bits == 3) an = hi ? 7 : 6; // PF3 or PF2
                    putAn(base_cc + p, an);
                }
            }
            break;
        }
        case 0x06:
        case 0x07: { // 20-col 5-color text: 8 color clocks per char
            for (int i = 0; i < nbytes; ++i) {
                u8 color_an = static_cast<u8>(4 + ((pf_line_buf_[i] >> 6) & 3));
                u8 glyph = ch_data_buf_[i];
                int base_cc = data_start_cc + i * 8;
                for (int bit = 0; bit < 8; ++bit) {
                    putAn(base_cc + bit, (glyph & (0x80 >> bit)) ? color_an : 0);
                }
            }
            break;
        }
        case 0x08: { // 40-px 4-color bitmap: 16 color clocks per byte (4 cc per 2-bit pixel)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 16;
                for (int p = 0; p < 4; ++p) {
                    u8 bits = (b >> (6 - p * 2)) & 3;
                    u8 an = bits ? static_cast<u8>(3 + bits) : 0;
                    for (int k = 0; k < 4; ++k) putAn(base_cc + p * 4 + k, an);
                }
            }
            break;
        }
        case 0x09: { // 80-px 2-color bitmap: 16 color clocks per byte (2 cc per bit)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 16;
                for (int bit = 0; bit < 8; ++bit) {
                    u8 an = (b & (0x80 >> bit)) ? 4 : 0;
                    putAn(base_cc + bit * 2 + 0, an);
                    putAn(base_cc + bit * 2 + 1, an);
                }
            }
            break;
        }
        case 0x0A: { // 80-px 4-color bitmap: 8 color clocks per byte (2 cc per 2-bit pixel)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 8;
                for (int p = 0; p < 4; ++p) {
                    u8 bits = (b >> (6 - p * 2)) & 3;
                    u8 an = bits ? static_cast<u8>(3 + bits) : 0;
                    putAn(base_cc + p * 2 + 0, an);
                    putAn(base_cc + p * 2 + 1, an);
                }
            }
            break;
        }
        case 0x0B:
        case 0x0C: { // 160-px 2-color bitmap: 8 color clocks per byte (1 cc per bit)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 8;
                for (int bit = 0; bit < 8; ++bit) {
                    putAn(base_cc + bit, (b & (0x80 >> bit)) ? 4 : 0);
                }
            }
            break;
        }
        case 0x0D:
        case 0x0E: { // 160-px 4-color bitmap: 4 color clocks per byte (1 cc per 2-bit pixel)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 4;
                for (int p = 0; p < 4; ++p) {
                    u8 bits = (b >> (6 - p * 2)) & 3;
                    u8 an = bits ? static_cast<u8>(3 + bits) : 0;
                    putAn(base_cc + p, an);
                }
            }
            break;
        }
        case 0x0F: { // 320-px HiRes bitmap: 4 color clocks per byte (2 bits per cc)
            for (int i = 0; i < nbytes; ++i) {
                u8 b = pf_line_buf_[i];
                int base_cc = data_start_cc + i * 4;
                putAn(base_cc + 0, static_cast<u8>(4 | ((b >> 6) & 3)));
                putAn(base_cc + 1, static_cast<u8>(4 | ((b >> 4) & 3)));
                putAn(base_cc + 2, static_cast<u8>(4 | ((b >> 2) & 3)));
                putAn(base_cc + 3, static_cast<u8>(4 | (b & 3)));
            }
            break;
        }
        default:
            break;
    }
}

void Antic::tickCycle(bool& halt_cpu, bool& nmi_pulse, u8& cc0_an, u8& cc1_an, bool& hires_mode) {
    nmi_pulse = false;

    if (cycle_ == 0) {
        beginScanline();
    }

    // PMG DMA during cycles 0 and 2..5
    if (isActiveDisplayLine() && (cycle_ == 0 || (cycle_ >= 2 && cycle_ <= 5))) {
        doPmgDma(cycle_);
    }

    // DLI & VBI NMI generation at cycle 7
    if (cycle_ == 7) {
        if (isActiveDisplayLine() && (ir_ & 0x80) && (mode_line_ + 1 >= mode_height_)) {
            nmist_ = (nmist_ & 0x1F) | 0x80; // DLI flag
            if (nmien_ & 0x80) {
                nmi_pulse = true;
            }
        } else if (scanline_ == 248) {
            nmist_ = (nmist_ & 0x1F) | 0x40; // VBI flag
            if (nmien_ & 0x40) {
                nmi_pulse = true;
            }
        }
    }

    // Release WSYNC at cycle 105
    if (cycle_ == 105) {
        wsync_halt_ = false;
    }

    halt_cpu = wsync_halt_ || (dma_steal_map_[cycle_] != 0);

    int cc0 = cycle_ * 2;
    int cc1 = cc0 + 1;
    cc0_an = scanline_an_[cc0];
    cc1_an = scanline_an_[cc1];
    hires_mode = scanline_hires_;

    // Advance cycle & scanline counters
    ++cycle_;
    if (cycle_ >= CYCLES_PER_SCANLINE) {
        cycle_ = 0;
        if (isActiveDisplayLine()) {
            ++mode_line_;
            if (mode_line_ >= mode_height_) {
                need_dl_fetch_ = true;
            }
        }
        ++scanline_;
        if (scanline_ >= total_scanlines_) {
            scanline_ = 0;
            frame_completed_ = true;
        }
    }
}

} // namespace atari
