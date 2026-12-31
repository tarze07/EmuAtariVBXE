#pragma once

#include <array>
#include "core/types.hpp"

namespace atari {

class MemoryBus;
class Gtia;

// Atari ANTIC video DMA controller: Display List, character/bitmap fetch, PMG DMA, WSYNC, DLI/VBI.
class Antic {
public:
    Antic(MemoryBus& bus, Gtia& gtia);

    void configure(VideoStandard standard);
    void reset();

    u8 read(u16 addr);
    void write(u16 addr, u8 val);

    // Advance 1 machine cycle.
    // Outputs:
    //   halt_cpu: true if CPU should be stalled this cycle (WSYNC or DMA steal)
    //   nmi_pulse: true on the exact cycle a DLI or VBI NMI triggers
    //   cc0_an, cc1_an: AN0-AN2 bus values for the 2 color clocks of this cycle
    //   hires_mode: true if current scanline mode is HiRes (modes 2, 3, F)
    void tickCycle(bool& halt_cpu, bool& nmi_pulse, u8& cc0_an, u8& cc1_an, bool& hires_mode);

    int scanline() const { return scanline_; }
    int cycle() const { return cycle_; }
    int totalScanlines() const { return total_scanlines_; }
    bool frameCompleted() const { return frame_completed_; }
    void clearFrameCompleted() { frame_completed_ = false; }

    bool isActiveDisplayLine() const {
        return scanline_ >= FB_FIRST_SCANLINE && scanline_ <= FB_LAST_SCANLINE;
    }

    u8 dmactl() const { return dmactl_; }
    u16 dlist() const { return dlist_; }
    u8 chbase() const { return chbase_; }
    u8 pmbase() const { return pmbase_; }
    u8 nmien() const { return nmien_; }
    u8 nmist() const { return nmist_; }

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    MemoryBus& bus_;
    Gtia& gtia_;

    VideoStandard standard_ = VideoStandard::PAL;
    int total_scanlines_ = SCANLINES_PAL;

    // Registers
    u8 dmactl_ = 0;
    u8 chactl_ = 0;
    u16 dlist_ = 0;
    u8 hscrol_ = 0;
    u8 vscrol_ = 0;
    u8 pmbase_ = 0;
    u8 chbase_ = 0;
    u8 nmien_ = 0;
    u8 nmist_ = 0x1F;
    u8 penh_ = 0;
    u8 penv_ = 0;

    // Internal timing & state
    int scanline_ = 0;
    int cycle_ = 0;
    bool frame_completed_ = false;
    bool wsync_halt_ = false;

    // Display list execution state
    u8 ir_ = 0;             // Current Display List Instruction Register
    u16 msc_ = 0;           // Memory Scan Counter (playfield data address)
    int mode_line_ = 0;     // Current row inside mode line (0..mode_height-1)
    int mode_height_ = 1;   // Total scanlines in current mode line
    bool in_vscrol_ = false;
    bool jvb_wait_ = false;
    bool need_dl_fetch_ = true;

    // Cached row data fetched for current scanline (up to 48 bytes wide)
    std::array<u8, 48> pf_line_buf_{};
    std::array<u8, 48> ch_data_buf_{};
    std::array<u8, 228> scanline_an_{};
    std::array<u8, CYCLES_PER_SCANLINE> dma_steal_map_{};
    bool scanline_hires_ = false;

    void beginScanline();
    void fetchDisplayList();
    void prepareScanlinePixels(bool first_row);
    void doPmgDma(int cyc);

    static int modeTotalLines(u8 ir);
    static bool modeIsHires(u8 mode);
    static int modeBytesPerLine(u8 mode, u8 pf_width, bool hscrol_en);
    static u16 incDlist(u16 addr);
    static u16 incMsc(u16 addr);
};

} // namespace atari
