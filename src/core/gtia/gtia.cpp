#include "core/gtia/gtia.hpp"
#include <algorithm>
#include <cmath>

namespace atari {

Gtia::Gtia() {
    configure(VideoStandard::PAL);
    reset();
}

void Gtia::configure(VideoStandard standard) {
    standard_ = standard;
    palette_ = buildStandardPalette(standard);
}

void Gtia::reset() {
    hposp_.fill(0);
    hposm_.fill(0);
    sizep_.fill(0);
    sizem_ = 0;
    grafp_.fill(0);
    grafp_delay_.fill(0);
    grafm_ = 0;
    grafm_delay_ = 0;
    colpm_.fill(0);
    colpf_.fill(0);
    colbk_ = 0;
    prior_ = 0;
    vdelay_ = 0;
    gractl_ = 0;
    consol_out_ = 0;
    m_pf_.fill(0);
    p_pf_.fill(0);
    m_pl_.fill(0);
    p_pl_.fill(0);
    trig_ = {1, 1, 1, 0};
    trig_latched_ = {1, 1, 1, 0};
    consol_keys_ = 0x07;
    gtia_latch_ = 0;
    gtia_latch_phase_ = false;
}

std::array<u32, 256> Gtia::buildStandardPalette(VideoStandard standard) {
    std::array<u32, 256> pal{};
    // Authentic Atari YIQ/YUV color generation supporting all 16 luminance steps (for XCOLOR too)
    constexpr double kPi = 3.14159265358979323846;
    const double start_angle = (standard == VideoStandard::PAL) ? -15.0 : -57.0;
    const double step_angle  = (standard == VideoStandard::PAL) ? 25.7 : 26.2;
    const double saturation  = 0.28;

    for (int hue = 0; hue < 16; ++hue) {
        for (int lum = 0; lum < 16; ++lum) {
            double y = static_cast<double>(lum) / 15.0;
            double r = y;
            double g = y;
            double b = y;

            if (hue > 0) {
                double angle = (start_angle + step_angle * (hue - 1)) * (kPi / 180.0);
                double i_comp = std::cos(angle) * saturation;
                double q_comp = std::sin(angle) * saturation;

                r = y + 0.956 * i_comp + 0.621 * q_comp;
                g = y - 0.272 * i_comp - 0.647 * q_comp;
                b = y - 1.107 * i_comp + 1.704 * q_comp;
            }

            auto clamp8 = [](double v) -> u32 {
                int iv = static_cast<int>(std::round(std::clamp(v, 0.0, 1.0) * 255.0));
                return static_cast<u32>(iv);
            };

            u32 argb = 0xFF000000u | (clamp8(r) << 16) | (clamp8(g) << 8) | clamp8(b);
            pal[(hue << 4) | lum] = argb;
        }
    }
    return pal;
}

void Gtia::setTrigger(int port, bool pressed) {
    if (port < 0 || port >= 3) return; // Port 3 is wired to RD5 cartridge line on XL/XE
    trig_[port] = pressed ? 0 : 1;
    if (pressed && (gractl_ & 0x04)) {
        trig_latched_[port] = 0;
    }
}

void Gtia::setCartridgeRd5(bool rd5) {
    trig_[3] = rd5 ? 1 : 0;
    if ((gractl_ & 0x04) == 0 || rd5) {
        trig_latched_[3] = trig_[3];
    }
}

void Gtia::setConsoleKeys(bool start, bool select, bool option) {
    consol_keys_ = 0x07;
    if (start)  consol_keys_ &= ~0x01;
    if (select) consol_keys_ &= ~0x02;
    if (option) consol_keys_ &= ~0x04;
}

u8 Gtia::read(u16 addr) {
    switch (addr & 0x1F) {
        case 0x00: case 0x01: case 0x02: case 0x03:
            return m_pf_[addr & 3] & 0x0F;
        case 0x04: case 0x05: case 0x06: case 0x07:
            return p_pf_[addr & 3] & 0x0F;
        case 0x08: case 0x09: case 0x0A: case 0x0B:
            return m_pl_[addr & 3] & 0x0F;
        case 0x0C: case 0x0D: case 0x0E: case 0x0F:
            return p_pl_[addr & 3] & 0x0F;
        case 0x10: case 0x11: case 0x12: case 0x13: {
            int idx = addr & 3;
            return (gractl_ & 0x04) ? trig_latched_[idx] : trig_[idx];
        }
        case 0x14: // PAL register
            return (standard_ == VideoStandard::PAL) ? 0x01 : 0x0F;
        case 0x1F: // CONSOL
            return static_cast<u8>((consol_keys_ & ~consol_out_) & 0x07);
        default:
            return 0x0F;
    }
}

void Gtia::write(u16 addr, u8 val) {
    const u8 reg = static_cast<u8>(addr & 0x1F);
    switch (reg) {
        case 0x00: case 0x01: case 0x02: case 0x03:
            hposp_[reg] = val;
            break;
        case 0x04: case 0x05: case 0x06: case 0x07:
            hposm_[reg - 0x04] = val;
            break;
        case 0x08: case 0x09: case 0x0A: case 0x0B:
            sizep_[reg - 0x08] = val & 0x03;
            break;
        case 0x0C:
            sizem_ = val;
            break;
        case 0x0D: case 0x0E: case 0x0F: case 0x10:
            grafp_[reg - 0x0D] = val;
            break;
        case 0x11:
            grafm_ = val;
            break;
        case 0x12: case 0x13: case 0x14: case 0x15:
            colpm_[reg - 0x12] = val;
            break;
        case 0x16: case 0x17: case 0x18: case 0x19:
            colpf_[reg - 0x16] = val;
            break;
        case 0x1A:
            colbk_ = val;
            break;
        case 0x1B:
            prior_ = val;
            break;
        case 0x1C:
            vdelay_ = val;
            break;
        case 0x1D:
            gractl_ = val;
            if ((val & 0x04) == 0) {
                trig_latched_ = trig_;
            }
            break;
        case 0x1E: // HITCLR
            m_pf_.fill(0);
            p_pf_.fill(0);
            m_pl_.fill(0);
            p_pl_.fill(0);
            break;
        case 0x1F: // CONSOL
            consol_out_ = val & 0x0F;
            break;
        default:
            break;
    }
}

void Gtia::loadMissileDma(u8 val, bool odd_scanline) {
    if ((gractl_ & 0x01) == 0) return;
    if (odd_scanline) {
        for (int m = 0; m < 4; ++m) {
            u8 mask = static_cast<u8>(0x03 << (m * 2));
            if (vdelay_ & (1 << m)) {
                grafm_ = static_cast<u8>((grafm_ & ~mask) | (grafm_delay_ & mask));
            } else {
                grafm_ = static_cast<u8>((grafm_ & ~mask) | (val & mask));
            }
        }
    } else {
        grafm_delay_ = val;
        for (int m = 0; m < 4; ++m) {
            if ((vdelay_ & (1 << m)) == 0) {
                u8 mask = static_cast<u8>(0x03 << (m * 2));
                grafm_ = static_cast<u8>((grafm_ & ~mask) | (val & mask));
            }
        }
    }
}

void Gtia::loadPlayerDma(int player, u8 val, bool odd_scanline) {
    if ((gractl_ & 0x02) == 0) return;
    player &= 3;
    bool delayed = (vdelay_ & (1 << (player + 4))) != 0;
    if (odd_scanline) {
        grafp_[player] = delayed ? grafp_delay_[player] : val;
    } else {
        grafp_delay_[player] = val;
        if (!delayed) {
            grafp_[player] = val;
        }
    }
}

void Gtia::beginScanline() {
    gtia_latch_ = 0;
    gtia_latch_phase_ = false;
}

u8 Gtia::samplePlayers(int cc) const {
    u8 mask = 0;
    for (int p = 0; p < 4; ++p) {
        if (hposp_[p] == 0 || grafp_[p] == 0) continue;
        int dx = cc - static_cast<int>(hposp_[p]);
        int shift = (sizep_[p] == 1) ? 1 : (sizep_[p] == 3 ? 2 : 0);
        int width = 8 << shift;
        if (dx >= 0 && dx < width) {
            int bit = 7 - (dx >> shift);
            if (grafp_[p] & (1 << bit)) {
                mask |= static_cast<u8>(1 << p);
            }
        }
    }
    return mask;
}

u8 Gtia::sampleMissiles(int cc) const {
    u8 mask = 0;
    for (int m = 0; m < 4; ++m) {
        u8 mg = (grafm_ >> (m * 2)) & 0x03;
        if (hposm_[m] == 0 || mg == 0) continue;
        int dx = cc - static_cast<int>(hposm_[m]);
        u8 sz = (sizem_ >> (m * 2)) & 0x03;
        int shift = (sz == 1) ? 1 : (sz == 3 ? 2 : 0);
        int width = 2 << shift;
        if (dx >= 0 && dx < width) {
            int bit = 1 - (dx >> shift);
            if (mg & (1 << bit)) {
                mask |= static_cast<u8>(1 << m);
            }
        }
    }
    return mask;
}

void Gtia::resolvePixel(u8 pf_bits, u8 pm_bits, u8 an_hires_bit, bool hires_mode,
                        bool xcolor, u8 gtia_mode, u8 gtia_val, GtiaPixel& out) {
    const u8 col_mask = xcolor ? 0xFF : 0xFE;
    const u8 pri = prior_ & 0x0F;
    const bool fifth_player = (prior_ & 0x10) != 0;
    const bool multi_player = (prior_ & 0x20) != 0;

    u8 p_bits = pm_bits & 0x0F;
    u8 m_bits = (pm_bits >> 4) & 0x0F;

    // 5th player merges all missiles into PF3
    u8 eff_pf = pf_bits;
    u8 eff_p = p_bits;
    if (fifth_player) {
        if (m_bits) eff_pf |= 0x08;
    } else {
        eff_p |= m_bits;
    }

    // Record hardware collisions
    for (int i = 0; i < 4; ++i) {
        if (m_bits & (1 << i)) {
            m_pf_[i] |= pf_bits;
            m_pl_[i] |= p_bits;
        }
        if (p_bits & (1 << i)) {
            p_pf_[i] |= pf_bits;
            p_pl_[i] |= static_cast<u8>(p_bits & ~(1 << i));
        }
    }

    out.pmg_mask = eff_p;
    out.pf_mask = eff_pf;
    out.hires = hires_mode && (gtia_mode == 0);
    out.hires_on = out.hires && (an_hires_bit != 0);

    // GTIA special modes (9, 10, 11)
    if (gtia_mode == 1) { // Mode 9: 16 luminances of COLBK
        u8 c = static_cast<u8>((colbk_ & 0xF0) | (gtia_val & 0x0F));
        out.color = c;
        out.layer = GtiaLayer::BAK;
        if (eff_p) {
            for (int p = 0; p < 4; ++p) {
                if (eff_p & (1 << p)) {
                    out.color = colpm_[p] & col_mask;
                    out.layer = static_cast<GtiaLayer>(static_cast<u8>(GtiaLayer::PM0) + p);
                    break;
                }
            }
        }
        return;
    } else if (gtia_mode == 2) { // Mode 10: 9 indexed colors
        u8 idx = gtia_val & 0x0F;
        if (idx < 4) {
            out.color = colpm_[idx] & col_mask;
            out.layer = static_cast<GtiaLayer>(static_cast<u8>(GtiaLayer::PM0) + idx);
        } else if (idx < 8) {
            out.color = colpf_[idx - 4] & col_mask;
            out.layer = static_cast<GtiaLayer>(static_cast<u8>(GtiaLayer::PF0) + (idx - 4));
        } else {
            out.color = colbk_ & col_mask;
            out.layer = GtiaLayer::BAK;
        }
        return;
    } else if (gtia_mode == 3) { // Mode 11: 16 hues at COLBK luminance
        u8 lum = colbk_ & 0x0E;
        u8 c = (gtia_val == 0) ? (colbk_ & 0x0E) : static_cast<u8>((gtia_val << 4) | lum);
        out.color = c;
        out.layer = GtiaLayer::BAK;
        if (eff_p) {
            for (int p = 0; p < 4; ++p) {
                if (eff_p & (1 << p)) {
                    out.color = colpm_[p] & col_mask;
                    out.layer = static_cast<GtiaLayer>(static_cast<u8>(GtiaLayer::PM0) + p);
                    break;
                }
            }
        }
        return;
    }

    // Standard GTIA priority equations
    bool p01 = (eff_p & 0x03) != 0;
    bool p23 = (eff_p & 0x0C) != 0;
    bool pf01 = (eff_pf & 0x03) != 0;
    bool pf23 = (eff_pf & 0x0C) != 0;

    // Determine winning layer according to PRIOR bits 0..3
    // Bit 0: PM0-3 > PF0-3 > BAK
    // Bit 1: PM0-1 > PF0-3 > PM2-3 > BAK
    // Bit 2: PF0-3 > PM0-3 > BAK
    // Bit 3: PF0-1 > PM0-3 > PF2-3 > BAK
    bool show_p01 = false;
    bool show_p23 = false;
    bool show_pf01 = false;
    bool show_pf23 = false;

    if (pri == 0x01) {
        show_p01 = p01;
        show_p23 = !p01 && p23;
        show_pf01 = !p01 && !p23 && pf01;
        show_pf23 = !p01 && !p23 && !pf01 && pf23;
    } else if (pri == 0x02) {
        show_p01 = p01;
        show_pf01 = !p01 && pf01;
        show_pf23 = !p01 && !pf01 && pf23;
        show_p23 = !p01 && !pf01 && !pf23 && p23;
    } else if (pri == 0x04) {
        show_pf01 = pf01;
        show_pf23 = !pf01 && pf23;
        show_p01 = !pf01 && !pf23 && p01;
        show_p23 = !pf01 && !pf23 && !p01 && p23;
    } else if (pri == 0x08) {
        show_pf01 = pf01;
        show_p01 = !pf01 && p01;
        show_p23 = !pf01 && !p01 && p23;
        show_pf23 = !pf01 && !p01 && !p23 && pf23;
    } else {
        // Default / combined priority fallback (hardware ANDs conflicting bits)
        show_p01 = p01 && ((pri & 0x0C) == 0 || (!pf01 && !pf23));
        show_p23 = !show_p01 && p23 && ((pri & 0x0E) == 0 || (!pf01 && !pf23));
        show_pf01 = !show_p01 && !show_p23 && pf01;
        show_pf23 = !show_p01 && !show_p23 && !show_pf01 && pf23;
    }

    u8 color = colbk_ & col_mask;
    GtiaLayer layer = GtiaLayer::BAK;

    if (show_p01) {
        if (multi_player && (eff_p & 0x03) == 0x03) {
            color = (colpm_[0] | colpm_[1]) & col_mask;
            layer = GtiaLayer::PM0;
        } else if (eff_p & 0x01) {
            color = colpm_[0] & col_mask;
            layer = GtiaLayer::PM0;
        } else {
            color = colpm_[1] & col_mask;
            layer = GtiaLayer::PM1;
        }
    } else if (show_p23) {
        if (multi_player && (eff_p & 0x0C) == 0x0C) {
            color = (colpm_[2] | colpm_[3]) & col_mask;
            layer = GtiaLayer::PM2;
        } else if (eff_p & 0x04) {
            color = colpm_[2] & col_mask;
            layer = GtiaLayer::PM2;
        } else {
            color = colpm_[3] & col_mask;
            layer = GtiaLayer::PM3;
        }
    } else if (show_pf01) {
        if (eff_pf & 0x01) {
            color = colpf_[0] & col_mask;
            layer = GtiaLayer::PF0;
        } else {
            color = colpf_[1] & col_mask;
            layer = GtiaLayer::PF1;
        }
    } else if (show_pf23) {
        if (eff_pf & 0x04) {
            color = colpf_[2] & col_mask;
            layer = GtiaLayer::PF2;
        } else {
            color = colpf_[3] & col_mask;
            layer = GtiaLayer::PF3;
        }
    }

    // HiRes luminance overlay: standard GTIA uses PF2 hue + PF1 lum; VBXE XCOLOR uses full COLPF1
    if (hires_mode && an_hires_bit && !show_p01 && !show_p23) {
        if (xcolor) {
            color = colpf_[1];
        } else {
            color = static_cast<u8>((color & 0xF0) | (colpf_[1] & 0x0E));
        }
        layer = GtiaLayer::PF1;
    }

    out.color = color;
    out.layer = layer;
}

void Gtia::renderColorClock(int cc, u8 an, bool hires_mode, bool xcolor, GtiaPixel out_hr[4]) {
    // Horizontal/Vertical blanking from ANTIC
    if (an == 1 || an == 2) {
        GtiaPixel blank{};
        blank.color = 0;
        blank.layer = GtiaLayer::BAK;
        out_hr[0] = out_hr[1] = out_hr[2] = out_hr[3] = blank;
        return;
    }

    const u8 gtia_mode = (prior_ >> 6) & 0x03;
    const u8 p_bits = samplePlayers(cc);
    const u8 m_bits = sampleMissiles(cc);
    const u8 pm_bits = static_cast<u8>((m_bits << 4) | p_bits);

    if (hires_mode) {
        // AN = 4..7 carries 2 hires pixels: bit 1 = left half, bit 0 = right half
        u8 pair = (an >= 4) ? (an & 0x03) : 0;

        if (gtia_mode != 0) {
            if (!gtia_latch_phase_) {
                gtia_latch_ = static_cast<u8>((gtia_latch_ & 0x0F) | (pair << 2));
                gtia_latch_phase_ = true;
            } else {
                gtia_latch_ = static_cast<u8>((gtia_latch_ & 0x0C) | pair);
                gtia_latch_phase_ = false;
            }
            GtiaPixel px{};
            resolvePixel(0x04, pm_bits, 0, true, xcolor, gtia_mode, gtia_latch_, px);
            out_hr[0] = out_hr[1] = out_hr[2] = out_hr[3] = px;
        } else {
            u8 pf_bits = (an >= 4) ? 0x04 : 0x00; // PF2 active in hires playfield
            GtiaPixel left{}, right{};
            resolvePixel(pf_bits, pm_bits, (pair >> 1) & 1, true, xcolor, 0, 0, left);
            resolvePixel(pf_bits, pm_bits, pair & 1, true, xcolor, 0, 0, right);
            out_hr[0] = left;
            out_hr[1] = left;
            out_hr[2] = right;
            out_hr[3] = right;
        }
    } else {
        u8 pf_bits = 0;
        if (an >= 4 && an <= 7) {
            pf_bits = static_cast<u8>(1 << (an - 4));
        }
        GtiaPixel px{};
        resolvePixel(pf_bits, pm_bits, 0, false, xcolor, 0, 0, px);
        out_hr[0] = out_hr[1] = out_hr[2] = out_hr[3] = px;
    }

    for (int k = 0; k < 4; ++k) {
        out_hr[k].raw_an = an;
        out_hr[k].colpf3 = colpf_[3];
    }
}

} // namespace atari
