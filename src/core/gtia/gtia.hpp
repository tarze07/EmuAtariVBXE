#pragma once

#include <array>
#include "core/types.hpp"

namespace atari {

class Gtia {
public:
    Gtia();

    void configure(VideoStandard standard);
    void reset();

    u8 read(u16 addr);
    void write(u16 addr, u8 val);

    // DMA updates from ANTIC (respects GRACTL & VDELAY)
    void loadMissileDma(u8 val, bool odd_scanline);
    void loadPlayerDma(int player, u8 val, bool odd_scanline);

    // Input controls (active low: 0 = pressed, 1 = released)
    void setTrigger(int port, bool pressed);
    // Atari XL/XE hardware: TRIG3 ($D013) reflects cartridge RD5 line (1 = cart at $A000-$BFFF, 0 = none)
    void setCartridgeRd5(bool rd5);
    void setConsoleKeys(bool start, bool select, bool option);
    bool speakerBit() const { return (consol_out_ & 0x08) != 0; }

    // Called at start of each scanline
    void beginScanline();

    // Evaluate one color clock (cc = 0..227) given ANTIC's AN0-AN2 bus value and hires flag.
    // Produces 4 HR pixels (representing 1 color clock = 2 SR pixels = 4 HR pixels).
    // If xcolor is true (VBXE VIDEO_CONTROL bit 1), bit 0 of GTIA color registers is preserved.
    void renderColorClock(int cc, u8 an, bool hires_mode, bool xcolor, GtiaPixel out_hr[4]);

    // Standard 256-entry ARGB8888 Atari palette (for PAL or NTSC)
    const std::array<u32, 256>& palette() const { return palette_; }
    static std::array<u32, 256> buildStandardPalette(VideoStandard standard);

    // Register inspection (for VBXE Attribute Map / debugging)
    u8 colpf(int idx) const { return colpf_[idx & 3]; }
    u8 colpm(int idx) const { return colpm_[idx & 3]; }
    u8 colbk() const { return colbk_; }
    u8 prior() const { return prior_; }

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    VideoStandard standard_ = VideoStandard::PAL;
    std::array<u32, 256> palette_{};

    std::array<u8, 4> hposp_{};
    std::array<u8, 4> hposm_{};
    std::array<u8, 4> sizep_{};
    u8 sizem_ = 0;

    std::array<u8, 4> grafp_{};
    std::array<u8, 4> grafp_delay_{};
    u8 grafm_ = 0;
    u8 grafm_delay_ = 0;

    std::array<u8, 4> colpm_{};
    std::array<u8, 4> colpf_{};
    u8 colbk_ = 0;
    u8 prior_ = 0;
    u8 vdelay_ = 0;
    u8 gractl_ = 0;
    u8 consol_out_ = 0;

    // Collisions
    std::array<u8, 4> m_pf_{};
    std::array<u8, 4> p_pf_{};
    std::array<u8, 4> m_pl_{};
    std::array<u8, 4> p_pl_{};

    // Triggers (0=pressed, 1=released)
    std::array<u8, 4> trig_{1, 1, 1, 1};
    std::array<u8, 4> trig_latched_{1, 1, 1, 1};
    u8 consol_keys_ = 0x07; // bits 0..2: Start, Select, Option (1=released)

    // GTIA 9/10/11 4-bit shift latch across odd/even color clocks
    u8 gtia_latch_ = 0;
    bool gtia_latch_phase_ = false;

    u8 samplePlayers(int cc) const;
    u8 sampleMissiles(int cc) const;
    void resolvePixel(u8 pf_bits, u8 pm_bits, u8 an_hires_bit, bool hires_mode,
                      bool xcolor, u8 gtia_mode, u8 gtia_val, GtiaPixel& out);
};

} // namespace atari
