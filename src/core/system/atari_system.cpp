#include "core/system/atari_system.hpp"
#include <algorithm>
#include <cstdio>

namespace atari {

namespace {
// Frames of OS cold start (~2.4 s PAL) before an .XEX given on the command line is loaded.
constexpr int kXexBootFrames = 120;
}

AtariSystem::AtariSystem()
    : sio_(pokey_, pia_, disk_, tape_),
      antic_(bus_, gtia_),
      cpu_(bus_),
      framebuffer_(FB_WIDTH * FB_HEIGHT, 0xFF000000u),
      breakpoints_(65536, 0) {
    bus_.attachDevices(&antic_, &gtia_, &pokey_, &pia_, &vbxe_, &pokey_right_, &cart_, &covox_, &rtime8_);
    pokey_.setSeroutCallback([](void* ctx, u8 byte) {
        static_cast<SioBus*>(ctx)->onSeroutByte(byte);
    }, &sio_);
}

void AtariSystem::applyRuntimeConfig(const SystemConfig& cfg) {
    const bool stereo_disabled = cfg_.stereo_pokey && !cfg.stereo_pokey;
    cfg_ = cfg;
    bus_.configure(cfg_);
    gtia_.configure(cfg_.video_standard);
    pokey_.configure(cfg_.video_standard, 44100);
    if (stereo_disabled) {
        pokey_right_.reset();
    }
    pokey_right_.configure(cfg_.video_standard, 44100);
    sio_.configure(cfg_.video_standard);
    antic_.configure(cfg_.video_standard);
    vbxe_.configure(cfg_);
}

bool AtariSystem::initialize(const SystemConfig& cfg, std::string* error_out) {
    applyRuntimeConfig(cfg);

    if (!cfg_.os_rom_path.empty()) {
        if (!loadOsRom(cfg_.os_rom_path)) {
            if (error_out) *error_out = "Failed to load OS ROM: " + cfg_.os_rom_path;
            return false;
        }
    } else {
        bus_.installMinimalStubRom();
    }

    if (!cfg_.basic_rom_path.empty()) {
        if (!loadBasicRom(cfg_.basic_rom_path)) {
            if (error_out) *error_out = "Failed to load BASIC ROM: " + cfg_.basic_rom_path;
            return false;
        }
    }

    if (!cfg_.cart_path.empty()) {
        if (!loadCart(cfg_.cart_path, error_out)) {
            return false;
        }
    } else {
        cart_.unload();
    }

    reset(true);

    if (!cfg_.atr_path.empty()) {
        if (!loadAtr(cfg_.atr_path)) {
            if (error_out) *error_out = "Failed to load ATR image: " + cfg_.atr_path;
            return false;
        }
    }

    if (!cfg_.cas_path.empty()) {
        if (!loadCas(cfg_.cas_path)) {
            if (error_out) *error_out = "Failed to load CAS tape: " + cfg_.cas_path;
            return false;
        }
    }

    if (!cfg_.xex_path.empty()) {
        // With a real OS ROM, let it finish cold start first (interrupts, VBI, RTCLOK),
        // as a DOS would on real hardware: INIT routines often wait for VBLANK.
        if (!cfg_.os_rom_path.empty()) {
            for (int f = 0; f < kXexBootFrames; ++f) runFrame();
            // Discard audio generated during silent OS cold-boot so playback starts with zero latency
            std::vector<i16> discard_audio;
            consumeStereoAudioSamples(discard_audio);
        }
        if (!loadXex(cfg_.xex_path)) {
            if (error_out) *error_out = "Failed to load XEX file: " + cfg_.xex_path;
            return false;
        }
    } else if (cfg_.os_rom_path.empty() && cfg_.atr_path.empty() &&
               cfg_.cas_path.empty() && cfg_.cart_path.empty() && cfg_.vbxe_enabled) {
        installBuiltInVbxeDemo();
    }

    return true;
}

void AtariSystem::reset(bool cold) {
    if (cold) {
        bus_.reset();
    }
    gtia_.reset();
    pokey_.reset();
    pokey_right_.reset();
    pia_.reset();
    vbxe_.reset();
    cart_.reset();
    sio_.reset();
    covox_.reset();
    rtime8_.reset();
    antic_.reset();

    gtia_.setCartridgeRd5(cart_.rd5());
    // Hold Option key on boot if BASIC disabled
    gtia_.setConsoleKeys(false, false, !cfg_.basic_enabled);

    // Default PORTB: OS ON (bit 0=1), BASIC controlled by cfg, Self-Test OFF (bit 7=1)
    u8 portb = cfg_.basic_enabled ? 0xFD : 0xFF;
    pia_.write(0xD301, portb);

    cpu_.reset();
    last_trap_ = DebugTrapEvent{};
    ignore_bp_once_ = false;
    std::fill(framebuffer_.begin(), framebuffer_.end(), 0xFF000000u);
    frame_count_ = 0;
}

double AtariSystem::targetFps() const {
    if (cfg_.video_standard == VideoStandard::PAL) {
        return CPU_CLOCK_PAL / (CYCLES_PER_SCANLINE * SCANLINES_PAL); // ~49.86 Hz
    }
    return CPU_CLOCK_NTSC / (CYCLES_PER_SCANLINE * SCANLINES_NTSC);   // ~59.92 Hz
}

void AtariSystem::consumeStereoAudioSamples(std::vector<i16>& out_interleaved) {
    std::vector<i16> left;
    pokey_.consumeAudioSamples(left);
    if (cfg_.stereo_pokey || cfg_.covox_enabled) {
        std::vector<i16> right;
        pokey_right_.consumeAudioSamples(right);
        std::size_t n = std::min(left.size(), right.size());
        out_interleaved.reserve(out_interleaved.size() + n * 2);
        for (std::size_t i = 0; i < n; ++i) {
            out_interleaved.push_back(left[i]);
            out_interleaved.push_back(right[i]);
        }
    } else {
        out_interleaved.reserve(out_interleaved.size() + left.size() * 2);
        for (i16 s : left) {
            out_interleaved.push_back(s);
            out_interleaved.push_back(s);
        }
    }
}

bool AtariSystem::loadOsRom(const std::string& path) {
    std::vector<u8> data;
    if (!readBinaryFile(path, data)) return false;
    cfg_.os_rom_path = path;
    return bus_.loadOsRom(data);
}

bool AtariSystem::loadBasicRom(const std::string& path) {
    std::vector<u8> data;
    if (!readBinaryFile(path, data)) return false;
    cfg_.basic_rom_path = path;
    return bus_.loadBasicRom(data);
}

bool AtariSystem::loadAtr(const std::string& path) {
    if (!disk_.loadFromFile(path)) return false;
    cfg_.atr_path = path;
    return true;
}

bool AtariSystem::loadAtrBytes(const std::vector<u8>& bytes) {
    return disk_.loadFromBytes(bytes);
}

bool AtariSystem::loadCas(const std::string& path) {
    if (!tape_.loadFromFile(path)) return false;
    cfg_.cas_path = path;
    sio_.rewindTape();
    return true;
}

bool AtariSystem::loadCasBytes(const std::vector<u8>& bytes) {
    if (!tape_.loadFromBytes(bytes)) return false;
    sio_.rewindTape();
    return true;
}

bool AtariSystem::loadCart(const std::string& path, std::string* error_out) {
    if (!cart_.loadFromFile(path, error_out)) return false;
    cfg_.cart_path = path;
    gtia_.setCartridgeRd5(cart_.rd5());
    return true;
}

bool AtariSystem::loadCartBytes(const std::vector<u8>& bytes, std::string* error_out) {
    if (!cart_.loadFromBytes(bytes, error_out)) return false;
    gtia_.setCartridgeRd5(cart_.rd5());
    return true;
}

bool AtariSystem::loadXex(const std::string& path) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) return false;
    return loadXexBytes(bytes);
}

bool AtariSystem::loadXexBytes(const std::vector<u8>& bytes) {
    XexImage img;
    if (!parseXexBytes(bytes, img)) return false;

    // Clear RUNAD ($02E0-$02E1) and INITAD ($02E2-$02E3) before loading
    bus_.ramByte(0x02E0) = 0;
    bus_.ramByte(0x02E1) = 0;
    bus_.ramByte(0x02E2) = 0;
    bus_.ramByte(0x02E3) = 0;

    // Load segments sequentially, executing any INITAD ($02E2-$02E3) routine via full system stepping
    for (const auto& seg : img.segments) {
        bus_.ramByte(0x02E2) = 0;
        bus_.ramByte(0x02E3) = 0;

        for (std::size_t i = 0; i < seg.data.size(); ++i) {
            u16 addr = static_cast<u16>(seg.start_addr + i);
            bus_.cpuWrite(addr, seg.data[i]);
        }

        u16 init_addr = static_cast<u16>(bus_.ramByte(0x02E2) |
                                         (static_cast<u16>(bus_.ramByte(0x02E3)) << 8));
        if (init_addr != 0) {
            // Push synthetic return address ($FFFE -> RTS returns to $FFFF sentinel)
            constexpr u16 kReturnSentinel = 0xFFFF;
            u8 sp = cpu_.sp();
            bus_.ramByte(static_cast<u16>(0x0100 | sp--)) = static_cast<u8>((kReturnSentinel - 1) >> 8);
            bus_.ramByte(static_cast<u16>(0x0100 | sp--)) = static_cast<u8>((kReturnSentinel - 1) & 0xFF);
            cpu_.setSP(sp);
            cpu_.setPC(init_addr);

            constexpr u64 kMaxInitCycles = 10'000'000;
            for (u64 c = 0; c < kMaxInitCycles; ++c) {
                if (cpu_.atInstructionBoundary() && cpu_.pc() == kReturnSentinel) {
                    break;
                }
                if (cpu_.isJammed()) break;
                tickCycle();
            }
        }
    }

    u16 run_addr = static_cast<u16>(bus_.ramByte(0x02E0) |
                                    (static_cast<u16>(bus_.ramByte(0x02E1)) << 8));
    if (run_addr != 0) {
        cpu_.setPC(run_addr);
    } else if (img.has_run_addr) {
        cpu_.setPC(img.run_addr);
    } else if (!img.segments.empty()) {
        cpu_.setPC(img.segments.front().start_addr);
    }
    return true;
}

void AtariSystem::stepInstruction() {
    if (hasDebugTrap()) {
        clearDebugTrap();
    }
    u64 start_cycles = cpu_.totalCycles();
    constexpr int kMaxTicks = 4096;
    for (int i = 0; i < kMaxTicks; ++i) {
        tickCycle();
        if (hasDebugTrap()) break;
        if (cpu_.totalCycles() > start_cycles && cpu_.atInstructionBoundary()) {
            break;
        }
    }
}

void AtariSystem::stepScanline() {
    if (hasDebugTrap()) {
        clearDebugTrap();
    }
    int start_line = antic_.scanline();
    for (int i = 0; i < CYCLES_PER_SCANLINE * 2; ++i) {
        tickCycle();
        if (hasDebugTrap()) break;
        if (antic_.scanline() != start_line) {
            break;
        }
    }
}

u8 AtariSystem::peekMemory(u16 addr) const {
    if (addr >= 0xD000 && addr < 0xD800) {
        return 0xFF; // Avoid triggering I/O read side effects during disassembly
    }
    return bus_.baseRam()[addr];
}

void AtariSystem::pokeMemory(u16 addr, u8 val) {
    bus_.ramByte(addr) = val;
}

void AtariSystem::addBreakpoint(u16 addr) {
    if (breakpoints_[addr] == 0) {
        breakpoints_[addr] = 1;
        ++breakpoint_count_;
    }
}

void AtariSystem::removeBreakpoint(u16 addr) {
    if (breakpoints_[addr] != 0) {
        breakpoints_[addr] = 0;
        if (breakpoint_count_ > 0) --breakpoint_count_;
    }
}

void AtariSystem::toggleBreakpoint(u16 addr) {
    if (breakpoints_[addr] != 0) removeBreakpoint(addr);
    else addBreakpoint(addr);
}

void AtariSystem::clearAllBreakpoints() {
    std::fill(breakpoints_.begin(), breakpoints_.end(), 0);
    breakpoint_count_ = 0;
}

std::vector<u16> AtariSystem::listBreakpoints() const {
    std::vector<u16> out;
    if (breakpoint_count_ == 0) return out;
    for (u32 a = 0; a < 65536; ++a) {
        if (breakpoints_[a] != 0) out.push_back(static_cast<u16>(a));
    }
    return out;
}

void AtariSystem::clearDebugTrap() {
    if (last_trap_.kind == DebugTrapKind::Breakpoint) {
        ignore_bp_once_ = true;
    }
    last_trap_ = DebugTrapEvent{};
    (void)bus_.consumeWatchTrap();
}

void AtariSystem::setJoystick(int port, u8 dir_mask_active_low, bool fire) {
    pia_.setJoystick(port, dir_mask_active_low);
    gtia_.setTrigger(port, fire);
}

void AtariSystem::setPaddle(int idx, u8 value, bool fire) {
    pokey_.setPot(idx, value);
    pia_.setPaddleFire(idx, fire);
}

bool AtariSystem::saveFramebufferPpm(const std::string& path, bool crop_visible) const {
    const int x0 = crop_visible ? 48 : 0;
    const int w  = crop_visible ? 672 : FB_WIDTH;
    const int h  = FB_HEIGHT;

    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::vector<u8> row(static_cast<std::size_t>(w) * 3u);
    for (int y = 0; y < h; ++y) {
        const u32* src = framebuffer_.data() + y * FB_WIDTH + x0;
        for (int x = 0; x < w; ++x) {
            u32 argb = src[x];
            row[x * 3 + 0] = static_cast<u8>((argb >> 16) & 0xFF);
            row[x * 3 + 1] = static_cast<u8>((argb >> 8) & 0xFF);
            row[x * 3 + 2] = static_cast<u8>(argb & 0xFF);
        }
        std::fwrite(row.data(), 1, row.size(), f);
    }
    std::fclose(f);
    return true;
}

bool AtariSystem::handleHleSio() {
    // Intercept standard Atari OS / AltirraOS SIOV entry ($E459) for D1: when HLE SIO is enabled
    if (!cfg_.hle_sio || !disk_.isLoaded() || !cpu_.atInstructionBoundary() || cpu_.pc() != 0xE459) {
        return false;
    }

    const u8 ddevic = bus_.ramByte(0x0300);
    const u8 dunit  = bus_.ramByte(0x0301);
    const u8 dcomnd = bus_.ramByte(0x0302);
    const u16 dbuf  = static_cast<u16>(bus_.ramByte(0x0304) | (static_cast<u16>(bus_.ramByte(0x0305)) << 8));
    const u16 dbyt  = static_cast<u16>(bus_.ramByte(0x0308) | (static_cast<u16>(bus_.ramByte(0x0309)) << 8));
    const u16 daux  = static_cast<u16>(bus_.ramByte(0x030A) | (static_cast<u16>(bus_.ramByte(0x030B)) << 8));

    if (ddevic != 0x31 || dunit != 0x01) {
        return false;
    }

    u8 status = 0x01; // Complete OK
    if (dcomnd == 0x52) { // 'R' Read sector
        std::vector<u8> sec;
        if (disk_.readSector(daux, sec)) {
            std::size_t n = std::min<std::size_t>(sec.size(), dbyt > 0 ? dbyt : sec.size());
            for (std::size_t i = 0; i < n; ++i) {
                bus_.cpuWrite(static_cast<u16>(dbuf + i), sec[i]);
            }
        } else {
            status = 0x90; // Device error
        }
    } else if (dcomnd == 0x53) { // 'S' Status
        u8 st[4] = {
            static_cast<u8>(disk_.sectorSize() == 256 ? 0x20 : 0x00),
            0xFF, 0xE0, 0x00
        };
        for (int i = 0; i < 4; ++i) {
            bus_.cpuWrite(static_cast<u16>(dbuf + i), st[i]);
        }
    } else if (dcomnd == 0x57 || dcomnd == 0x50) { // 'W' / 'P' Write sector
        std::size_t n = (daux <= 3) ? 128 : disk_.sectorSize();
        std::vector<u8> sec(n, 0);
        for (std::size_t i = 0; i < n; ++i) {
            sec[i] = bus_.cpuRead(static_cast<u16>(dbuf + i));
        }
        if (!disk_.writeSector(daux, sec)) {
            status = 0x90;
        }
    } else {
        status = 0x8B; // NAK
    }

    bus_.ramByte(0x0303) = status;
    cpu_.setY(status);
    u8 p = cpu_.p();
    p = (p & ~(Mos6502C::FLAG_N | Mos6502C::FLAG_Z)) | (status & 0x80) | (status == 0 ? Mos6502C::FLAG_Z : 0);
    cpu_.setP(p);

    // Emulate RTS from $E459
    u8 sp = cpu_.sp();
    u8 lo = bus_.ramByte(static_cast<u16>(0x0100 | (++sp)));
    u8 hi = bus_.ramByte(static_cast<u16>(0x0100 | (++sp)));
    cpu_.setSP(sp);
    cpu_.setPC(static_cast<u16>((lo | (static_cast<u16>(hi) << 8)) + 1));
    return true;
}

void AtariSystem::tickCycle() {
    // Check 6502 execution breakpoint before starting a new instruction
    if (breakpoint_count_ > 0 && cpu_.atInstructionBoundary() && breakpoints_[cpu_.pc()] != 0) {
        if (ignore_bp_once_) {
            ignore_bp_once_ = false;
        } else {
            last_trap_ = DebugTrapEvent{DebugTrapKind::Breakpoint, cpu_.pc(), peekMemory(cpu_.pc()), cpu_.pc()};
            return;
        }
    }

    const int cur_scanline = antic_.scanline();
    const int cur_cycle = antic_.cycle();

    if (cur_cycle == 0) {
        vbxe_.beginScanline(cur_scanline);
    }

    bool halt_cpu = false;
    bool nmi_pulse = false;
    u8 cc0_an = 0;
    u8 cc1_an = 0;
    bool hires_mode = false;

    antic_.tickCycle(halt_cpu, nmi_pulse, cc0_an, cc1_an, hires_mode);

    if (nmi_pulse) {
        cpu_.triggerNmi();
    }

    cpu_.setIrqLine(pokey_.irqActive() || vbxe_.irqActive());
    cpu_.setHalt(halt_cpu);

    if (!halt_cpu && !handleHleSio()) {
        cpu_.tickCycle();
        if (bus_.hasWatchTrap()) {
            last_trap_ = bus_.consumeWatchTrap();
            last_trap_.pc = cpu_.pc();
        }
    }

    const bool spk = gtia_.speakerBit();
    const float covox_l = cfg_.covox_enabled ? covox_.leftSample() : 0.0f;
    const float covox_r = cfg_.covox_enabled ? covox_.rightSample() : 0.0f;
    pokey_.tickCycle(spk, covox_l);
    if (cfg_.stereo_pokey) {
        pokey_right_.tickCycle(spk, covox_r);
    } else if (cfg_.covox_enabled) {
        // Mono POKEY (stereo off) is heard on both channels; the right channel
        // carries it together with the right Covox DAC.
        pokey_right_.tickCycle(spk, covox_r + pokey_.toneLevel());
    }
    sio_.tickCycle();
    vbxe_.tickCpuCycle();

    // Render the 2 color clocks of this machine cycle when inside active display (scanlines 8..247)
    if (cur_scanline >= FB_FIRST_SCANLINE && cur_scanline <= FB_LAST_SCANLINE) {
        u32* line_out = framebuffer_.data() + (cur_scanline - FB_FIRST_SCANLINE) * FB_WIDTH;
        const bool xcolor = vbxe_.xcolorEnabled();
        GtiaPixel hr[4];

        const int cc0 = cur_cycle * 2;
        gtia_.renderColorClock(cc0, cc0_an, hires_mode, xcolor, hr);
        vbxe_.renderColorClock(cur_scanline, cc0, hr, line_out);

        const int cc1 = cc0 + 1;
        gtia_.renderColorClock(cc1, cc1_an, hires_mode, xcolor, hr);
        vbxe_.renderColorClock(cur_scanline, cc1, hr, line_out);
    }
}

void AtariSystem::runFrame() {
    antic_.clearFrameCompleted();
    while (!antic_.frameCompleted()) {
        tickCycle();
        if (hasDebugTrap()) {
            return;
        }
    }
    ++frame_count_;
}

void AtariSystem::runCycles(u64 cycles) {
    for (u64 i = 0; i < cycles; ++i) {
        tickCycle();
        if (hasDebugTrap()) {
            return;
        }
    }
}

void AtariSystem::installBuiltInVbxeDemo() {
    // Built-in self-test scene exercising VBXE XDL + SR 320x240 256-color palette + Blitter + GTIA border:
    // Directly populates VRAM with a 256-color gradient/checkerboard and sets up a 6502 loop that
    // animates Palette 1 colors every frame using VCOUNT sync, proving CPU + ANTIC + GTIA + VBXE live.
    const u16 vb = static_cast<u16>(cfg_.vbxe_base);

    // 1. Setup Palette 1 with vibrant 256-color RGB gradient
    vbxe_.writeReg(vb + 0x05, 1); // PSEL = 1
    vbxe_.writeReg(vb + 0x04, 0); // CSEL = 0
    for (int i = 0; i < 256; ++i) {
        u8 r = static_cast<u8>((i * 4) & 0xFE);
        u8 g = static_cast<u8>(((i * 2) + 64) & 0xFE);
        u8 b = static_cast<u8>((255 - i) & 0xFE);
        vbxe_.writeReg(vb + 0x06, r);
        vbxe_.writeReg(vb + 0x07, g);
        vbxe_.writeReg(vb + 0x08, b);
    }

    // 2. Write XDL at VRAM $000000:
    //    XDLC = XDLC_GMON ($0002) | XDLC_RPTL ($0020) | XDLC_OVADR ($0040) | XDLC_OVATT ($0800) | XDLC_END ($8000)
    //         = $8862
    const u8 xdl[] = {
        0x62, 0x88,             // XDLC = $8862
        239,                    // RPTL = 239 (240 lines)
        0x00, 0x10, 0x00,       // OVADR = $001000
        0x40, 0x01,             // OVSTEP = 320 ($0140)
        0x11,                   // OVATT: Normal width (1), OV_PAL=1 (0x10), PF_PAL=0
        0xFF                    // OV_PRI = $FF (Overlay on top)
    };
    for (std::size_t i = 0; i < sizeof(xdl); ++i) {
        vbxe_.writeVram(static_cast<u32>(i), xdl[i]);
    }

    // 3. Draw a 320x240 plasma/color-bars pattern into VRAM $001000
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            u8 c = static_cast<u8>(((x ^ y) + (y >> 1)) & 0xFF);
            if (c == 0) c = 1;
            vbxe_.writeVram(0x1000u + static_cast<u32>(y * 320 + x), c);
        }
    }

    // 4. Enable XDL in VBXE registers and set GTIA dark blue border
    vbxe_.writeReg(vb + 0x01, 0x00); // XDL_ADR0
    vbxe_.writeReg(vb + 0x02, 0x00); // XDL_ADR1
    vbxe_.writeReg(vb + 0x03, 0x00); // XDL_ADR2
    vbxe_.writeReg(vb + 0x00, 0x01); // VIDEO_CONTROL = XDL_ENABLED
    gtia_.write(0xD01A, 0x82);       // COLBK = deep Atari blue

    // 5. Small 6502 animation program at $2000 cycling COLBK and Palette 1 entry 1..255 each frame
    const u8 vb_lo = static_cast<u8>(vb & 0xFF);
    const u8 vb_hi = static_cast<u8>(vb >> 8);
    const u8 prog[] = {
        0xA2, 0x00,                   // $2000: LDX #0 (phase)
        // wait_vbl:
        0xAD, 0x0B, 0xD4,             // $2002: LDA VCOUNT
        0xC9, 0x7C,                   // $2005: CMP #$7C (line 248)
        0xD0, 0xF9,                   // $2007: BNE wait_vbl
        0xE8,                         // $2009: INX
        0xA9, 0x01,                   // $200A: LDA #1
        0x8D, static_cast<u8>(vb_lo + 5), vb_hi, // STA PSEL
        0x8E, static_cast<u8>(vb_lo + 4), vb_hi, // STX CSEL
        0x8A,                         // TXA
        0x8D, static_cast<u8>(vb_lo + 6), vb_hi, // STA CR
        0x49, 0xAA,                   // EOR #$AA
        0x8D, static_cast<u8>(vb_lo + 7), vb_hi, // STA CG
        0x8D, static_cast<u8>(vb_lo + 8), vb_hi, // STA CB
        // wait_leave:
        0xAD, 0x0B, 0xD4,             // LDA VCOUNT
        0xC9, 0x7C,                   // CMP #$7C
        0xF0, 0xF9,                   // BEQ wait_leave
        0x4C, 0x02, 0x20              // JMP wait_vbl
    };
    for (std::size_t i = 0; i < sizeof(prog); ++i) {
        bus_.ramByte(static_cast<u16>(0x2000 + i)) = prog[i];
    }
    cpu_.setPC(0x2000);
}

} // namespace atari
