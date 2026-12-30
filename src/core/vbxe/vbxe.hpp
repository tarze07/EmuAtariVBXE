#pragma once

#include <array>
#include <vector>
#include "core/types.hpp"

namespace atari {

class Gtia;

// Complete VideoBoard XE (VBXE) FX 1.24 / FX 1.26 hardware core:
// - 512 KB VRAM with MEMAC A (programmable 4/8/16/32 KB) and MEMAC B ($4000-$7FFF 16 KB)
// - Optional RAMBO 256 KB A-core integration into upper VRAM ($40000-$7FFFF)
// - 4 x 256-entry 21-bit (7-bit/channel) RGB palettes
// - XDL (Extended Display List) engine: Text 80-col, LR (160), SR (320), HR (640), Attribute Map
// - GTIA + VBXE pixel mixer with OV_PRI, P0..P3, XCOLOR, NO_TRANS, TRANS15, and COLDETECT
// - 21-byte BCB Blitter (modes 0-6, zoom, pattern, collision, chain) with 14 MHz cycle arbitration & IRQ
class VbxeCore {
public:
    VbxeCore();

    void configure(const SystemConfig& cfg);
    void reset();

    // Register I/O ($D640-$D65F or $D740-$D75F)
    bool matchesIoAddr(u16 addr) const;
    u8 readReg(u16 addr);
    void writeReg(u16 addr, u8 val);

    // MEMAC A / MEMAC B memory interception (returns true if VBXE handled the access)
    bool memacRead(u16 addr, BusMaster master, u8& val_out);
    bool memacWrite(u16 addr, BusMaster master, u8 val);

    // RAMBO A-core access (maps 16 x 16 KB banks to VRAM $40000-$7FFFF)
    u8 ramboRead(int bank, u16 offset);
    void ramboWrite(int bank, u16 offset, u8 val);
    bool isRamboCore() const { return cfg_.vbxe_enabled && cfg_.vbxe_rambo_core; }

    // Video pipeline hooks called from AtariSystem
    void onVblStart();
    void beginScanline(int scanline);
    // Mix 1 color clock (4 HR pixels) from GTIA with VBXE Overlay/AttrMap and write to ARGB8888 line buffer
    void renderColorClock(int scanline, int cc, const GtiaPixel gtia_hr[4], u32* fb_line_out);

    // Advance VBXE by 1 Atari CPU cycle (= 8 VBXE 14 MHz ticks) for Blitter execution & IRQ
    void tickCpuCycle();

    bool irqActive() const { return (irq_status_ & 0x01) != 0; }
    bool xcolorEnabled() const { return cfg_.vbxe_enabled && ((video_control_ & 0x02) != 0); }
    bool isEnabled() const { return cfg_.vbxe_enabled; }
    bool isBlitterBusy() const { return blt_active_; }

    // Direct VRAM access (for tests / debugger)
    u8 readVram(u32 addr) const { return vram_[addr & 0x7FFFFu]; }
    void writeVram(u32 addr, u8 val) { vram_[addr & 0x7FFFFu] = val; }
    const u8* vramData() const { return vram_.data(); }
    u8* vramData() { return vram_.data(); }

    // Palette inspection
    u32 paletteColor(int pal, int idx) const { return palettes_[pal & 3][idx & 0xFF]; }

    // Read-only hardware register snapshot for live debugger / CLI inspector
    struct DebugState {
        bool enabled = false;
        VbxeVersion version = VbxeVersion::FX_1_26;
        VbxeBase base = VbxeBase::D640;
        bool rambo_core = false;
        u8 video_control = 0;
        bool xdl_enabled_latched = false;
        u32 xdl_adr = 0;
        u8 colmask = 0;
        u8 coldetect = 0;
        u32 bl_adr = 0;
        u8 blt_collision_code = 0;
        bool blt_active = false;
        u8 irq_control = 0;
        u8 irq_status = 0;
        std::array<u8, 4> pri_regs{};
        u8 memac_b_control = 0;
        u8 memac_control = 0;
        u8 memac_bank_sel = 0;
    };
    DebugState debugState() const {
        return DebugState{
            cfg_.vbxe_enabled, cfg_.vbxe_version, cfg_.vbxe_base, cfg_.vbxe_rambo_core,
            video_control_, xdl_enabled_latched_, xdl_adr_, colmask_, coldetect_,
            bl_adr_, blt_collision_code_, blt_active_, irq_control_, irq_status_,
            pri_regs_, memac_b_control_, memac_control_, memac_bank_sel_
        };
    }

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    struct XdlState {
        bool xdl_active = false;
        bool xdl_ended = false;
        u32 xdl_ptr = 0;
        int rptl_remaining = 0;

        // Overlay mode
        enum class OvMode : u8 { OFF, TEXT, SR, HR, LR };
        OvMode ov_mode = OvMode::OFF;
        u32 ov_adr = 0;
        u16 ov_step = 0;
        u8 ov_hscrl = 0;
        u8 ov_vscrl = 0;
        int ov_text_row = 0;
        u8 chbase = 0;

        // Attribute map
        bool map_on = false;
        u32 map_adr = 0;
        u16 map_step = 0;
        u8 map_hscrl = 0;
        u8 map_vscrl = 0;
        u8 map_width = 7;   // 7..31 -> 8..32 SR pixels
        u8 map_height = 7;  // 0..31 -> 1..32 scanlines
        int map_row = 0;

        // Attributes & priority
        u8 width_mode = 1;  // 0=Narrow(256), 1=Normal(320), 2/3=Wide(336)
        u8 ov_palette = 1;  // Default overlay palette 1
        u8 pf_palette = 0;  // Default playfield palette 0
        u8 ov_pri = 0xFF;   // Default overlay over all GTIA layers
    };

    struct BlitterState {
        u32 bcb_adr = 0;
        u32 src_row_adr = 0;
        u32 src_cur_adr = 0;
        i16 src_step_y = 0;
        i8 src_step_x = 0;

        u32 dst_row_adr = 0;
        u32 dst_cur_adr = 0;
        i16 dst_step_y = 0;
        i8 dst_step_x = 0;

        u16 width = 1;       // 1..512
        u16 height = 1;      // 1..256
        u8 and_mask = 0xFF;
        u8 xor_mask = 0x00;
        u8 col_mask = 0x00;
        u8 zoom_x = 1;       // 1..8
        u8 zoom_y = 1;       // 1..8
        bool pattern_en = false;
        u8 pattern_w = 1;    // 1..64
        u8 mode = 0;         // 0..6
        bool has_next = false;

        // Execution progress counters
        bool need_bcb_load = false;
        u16 cur_y = 0;
        u8 cur_zy = 0;
        u16 cur_x = 0;
        u8 cur_zx = 0;
        u8 cur_pat_x = 0;
        u8 latched_src = 0;
        bool src_fetched = false;
    };

    SystemConfig cfg_{};
    std::vector<u8> vram_; // 512 KB

    // 4 palettes x 256 ARGB8888 entries
    std::array<std::array<u32, 256>, 4> palettes_{};
    u8 csel_ = 0;
    u8 psel_ = 0;

    // Core registers
    u8 video_control_ = 0;
    bool xdl_enabled_latched_ = false;
    u32 xdl_adr_ = 0;
    u8 colmask_ = 0;
    u8 coldetect_ = 0;

    u32 bl_adr_ = 0;
    u8 blt_collision_code_ = 0;
    bool blt_active_ = false;
    u8 irq_control_ = 0;
    u8 irq_status_ = 0;

    std::array<u8, 4> pri_regs_{0xFF, 0xFF, 0xFF, 0xFF};

    // MEMAC registers
    u8 memac_b_control_ = 0;
    u8 memac_control_ = 0;
    u8 memac_bank_sel_ = 0;

    // Active scanline XDL & Blitter state
    XdlState xdl_{};
    BlitterState blt_{};
    int vram_cycles_stolen_ = 0;

    // Pre-decoded current scanline overlay & attribute buffers (indexed by FB x = 0..767)
    struct OvPixel {
        u8 color = 0;
        bool transparent = true;
    };
    struct AttrCell {
        bool valid = false;
        u8 pf0 = 0;
        u8 pf1 = 0;
        u8 pf2 = 0;
        u8 pf_pal = 0;
        u8 ov_pal = 1;
        bool catt = false;
        bool res_swap = false;
        u8 psel = 0;
    };
    std::array<OvPixel, FB_WIDTH> line_ov_{};
    std::array<AttrCell, FB_WIDTH> line_attr_{};

    // Helpers
    bool mapMemacA(u16 addr, BusMaster master, u32& vram_addr) const;
    bool mapMemacB(u16 addr, BusMaster master, u32& vram_addr) const;
    void fetchNextXdlEntry();
    void renderScanlineOverlayAndAttr();
    bool isOvColorTransparent(u8 color) const;

    // Blitter helpers
    void loadNextBcb();
    int stepBlitterPixel(); // returns VBXE 14 MHz cycles consumed
};

} // namespace atari
