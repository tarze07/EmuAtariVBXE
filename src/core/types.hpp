#pragma once

#include <cstdint>
#include <cstddef>
#include <string>

namespace atari {

using u8  = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8  = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

enum class VideoStandard : u8 {
    PAL = 0,
    NTSC = 1
};

enum class VbxeVersion : u8 {
    FX_1_24 = 0x24,
    FX_1_26 = 0x26
};

enum class VbxeBase : u16 {
    D640 = 0xD640,
    D740 = 0xD740
};

enum class MemoryConfig : u8 {
    XL_64K = 0,
    XE_128K = 1,
    RAMBO_320K = 2,
    COMPY_320K = 3,
    RAMBO_576K = 4   // 512 KB extra (32 banks, PORTB bits 2,3,5,6,7)
};

struct SystemConfig {
    VideoStandard video_standard = VideoStandard::PAL;
    bool vbxe_enabled = true;
    VbxeVersion vbxe_version = VbxeVersion::FX_1_26;
    VbxeBase vbxe_base = VbxeBase::D640;
    bool vbxe_rambo_core = false; // A-core (bit 7 in MINOR_REVISION, shares VRAM as PORTB extended RAM)
    MemoryConfig memory_config = MemoryConfig::XE_128K;
    bool basic_enabled = false;   // Option key held on boot disables BASIC
    bool stereo_pokey = false;
    bool hle_sio = true;          // Fast HLE SIO ($E459) in addition to hardware SIO ($D20D)
    bool covox_enabled = true;    // 4-channel 8-bit stereo Covox DAC ($D600-$D603)
    bool rtime8_enabled = true;   // R-Time 8 M3002 real-time clock ($D5B8-$D5BF)
    bool mouse_paddle = false;    // Map host mouse X + LMB to Paddle 0 (POT0)

    // Display & UI preferences (persisted in config.ini)
    int scale = 2;
    bool fullscreen = false;
    bool crt_scanlines = false;
    int scanline_alpha = 90;
    bool linear_filter = false;

    std::string os_rom_path;
    std::string basic_rom_path;
    std::string xex_path;
    std::string atr_path;
    std::string cas_path;
    std::string cart_path;
};

// Debugger execution breakpoint / memory watchpoint trap notification
enum class DebugTrapKind : u8 {
    None = 0,
    Breakpoint = 1,
    WatchpointRead = 2,
    WatchpointWrite = 3
};

struct DebugTrapEvent {
    DebugTrapKind kind = DebugTrapKind::None;
    u16 addr = 0;
    u8 value = 0;
    u16 pc = 0;
};

// Framebuffer layout:
// Covers 192 color clocks horizontally (color clocks 32..223) at 4 HR pixels/color clock = 768 px.
// Covers 240 active scanlines vertically (scanlines 8..247).
//   Narrow (256 SR / 512 HR): color clocks 64..191 -> x = 128..639
//   Normal (320 SR / 640 HR): color clocks 48..207 -> x =  64..703
//   Wide VBXE (336 SR / 672 HR): color clocks 44..211 -> x = 48..719
//   Wide ANTIC (384 SR / 768 HR): color clocks 32..223 -> x = 0..767
inline constexpr int FB_WIDTH = 768;
inline constexpr int FB_HEIGHT = 240;
inline constexpr int FB_FIRST_SCANLINE = 8;
inline constexpr int FB_LAST_SCANLINE = 247;
inline constexpr int FB_FIRST_CC = 32;

inline constexpr int CYCLES_PER_SCANLINE = 114;
inline constexpr int SCANLINES_PAL = 312;
inline constexpr int SCANLINES_NTSC = 262;
inline constexpr double CPU_CLOCK_PAL = 1773447.0;
inline constexpr double CPU_CLOCK_NTSC = 1789772.5;
inline constexpr int VBXE_TICKS_PER_CPU_CYCLE = 8;
inline constexpr std::size_t VBXE_VRAM_SIZE = 512 * 1024; // 512 KB

// Pixel source classification from GTIA to VBXE Video Mixer
enum class GtiaLayer : u8 {
    BAK = 0, // Background
    PF0 = 1, // Playfield 0
    PF1 = 2, // Playfield 1
    PF2 = 3, // Playfield 2
    PF3 = 4, // Playfield 3 (5th player / mode 4-5)
    PM0 = 5, // Player/Missile 0
    PM1 = 6, // Player/Missile 1
    PM2 = 7, // Player/Missile 2
    PM3 = 8  // Player/Missile 3
};

// One pixel produced by GTIA at HR resolution (or expanded from color clock / hires)
struct GtiaPixel {
    u8 color = 0;         // Atari 8-bit color index (HUE<<4 | LUM)
    GtiaLayer layer = GtiaLayer::BAK;
    bool hires = false;   // True for ANTIC mode 2/3/F hires pixels
    bool hires_on = false;// True when foreground bit=1 in hires mode
    u8 pmg_mask = 0;      // Bitmask of active PM0..PM3 (bits 0..3) for collision/priority
    u8 pf_mask = 0;       // Bitmask of active PF0..PF3 (bits 0..3) for collision
    u8 raw_an = 0;        // Raw ANTIC AN0-AN2 bus value (for VBXE AttrMap RES HiRes<->CCR swap)
    u8 colpf3 = 0;        // GTIA COLPF3 register for AN=7 when RES swaps HiRes->CCR
};

// Bus master performing a memory access (critical for VBXE MEMAC A/B CPU vs ANTIC routing)
enum class BusMaster : u8 {
    CPU = 0,
    ANTIC = 1
};

} // namespace atari
