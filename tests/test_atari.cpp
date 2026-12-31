#include <gtest/gtest.h>
#include <cstdlib>
#include <vector>
#include "core/system/atari_system.hpp"

using namespace atari;

TEST(AtariHardwareTest, PortbBanking130XeAndRambo) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.memory_config = MemoryConfig::XE_128K;
    ASSERT_TRUE(sys.initialize(cfg));

    // Write marker in base RAM at $4000
    sys.bus().cpuWrite(0x4000, 0x11);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), 0x11);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::ANTIC), 0x11);

    // 130XE PORTB: enable CPU ext bank 2 (bit4=0, bits 3..2=10 -> $08), keep ANTIC on main RAM (bit5=1)
    // PORTB = 0b1110_1011 = $EB
    sys.pia().write(0xD301, 0xEB);
    sys.bus().cpuWrite(0x4000, 0x22);

    // CPU sees extended bank 2 ($22), ANTIC still sees main RAM ($11)
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), 0x22);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::ANTIC), 0x11);

    // Switch ANTIC to ext bank 2 as well (bit5=0 -> $CB)
    sys.pia().write(0xD301, 0xCB);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::ANTIC), 0x22);

    // Disable extended RAM (bit4=1, bit5=1 -> $FF) -> main RAM returns
    sys.pia().write(0xD301, 0xFF);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), 0x11);
}

TEST(AtariHardwareTest, PortbBankingRambo576kHas32Banks) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.memory_config = MemoryConfig::RAMBO_576K;
    ASSERT_TRUE(sys.initialize(cfg));

    // 32 banks selected by PORTB bits 2,3,5,6,7 with bit 4 = 0 (OS on, BASIC off: bits 1..0 = 11)
    std::vector<u8> portb_values;
    for (int bank = 0; bank < 32; ++bank) {
        u8 v = static_cast<u8>(0x03 | ((bank & 0x03) << 2) | (((bank >> 2) & 0x07) << 5));
        portb_values.push_back(v);
    }

    sys.pia().write(0xD301, 0xFF);
    sys.bus().cpuWrite(0x4000, 0xEE);  // base RAM marker
    for (std::size_t i = 0; i < portb_values.size(); ++i) {
        sys.pia().write(0xD301, portb_values[i]);
        sys.bus().cpuWrite(0x4000, static_cast<u8>(i + 1));
    }
    // Every bank keeps its own value (no aliasing), for CPU and ANTIC
    for (std::size_t i = 0; i < portb_values.size(); ++i) {
        sys.pia().write(0xD301, portb_values[i]);
        EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), static_cast<u8>(i + 1)) << "bank " << i;
        EXPECT_EQ(sys.bus().read(0x4000, BusMaster::ANTIC), static_cast<u8>(i + 1)) << "bank " << i;
    }
    // Bit 4 = 1 -> main RAM again
    sys.pia().write(0xD301, 0xFF);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), 0xEE);
}

TEST(AtariHardwareTest, MonoPokeyIsHeardOnBothChannelsWithCovoxEnabled) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.stereo_pokey = false;
    cfg.covox_enabled = true;   // default: forces the stereo output path
    ASSERT_TRUE(sys.initialize(cfg));

    // Channel 1: pure tone, volume 15
    sys.bus().cpuWrite(0xD208, 0x00);  // AUDCTL
    sys.bus().cpuWrite(0xD20F, 0x03);  // SKCTL
    sys.bus().cpuWrite(0xD200, 0x40);  // AUDF1
    sys.bus().cpuWrite(0xD201, 0xAF);  // AUDC1
    std::vector<i16> buf;
    for (int f = 0; f < 10; ++f) { sys.runFrame(); sys.consumeStereoAudioSamples(buf); }
    ASSERT_GT(buf.size(), 1000u);

    long long left = 0, right = 0;
    for (std::size_t i = 0; i + 1 < buf.size(); i += 2) {
        left += std::abs(static_cast<int>(buf[i]));
        right += std::abs(static_cast<int>(buf[i + 1]));
    }
    EXPECT_GT(left, 0);
    EXPECT_GT(right, left / 2);   // right channel must not be silent
}

TEST(AtariHardwareTest, PokeyAudcDistortionBits) {
    // AUDC $A0 = pure tone: a square wave at 63921 / (2 * (AUDF + 1)) Hz (64 kHz clock, PAL).
    // AUDC $C0 = 4-bit poly ("buzzy bass"): not a plain square wave at that pitch.
    auto crossings = [](u8 audc) {
        AtariSystem sys;
        SystemConfig cfg;
        cfg.vbxe_enabled = false;
        cfg.covox_enabled = false;
        EXPECT_TRUE(sys.initialize(cfg));
        sys.bus().cpuWrite(0xD208, 0x00);   // AUDCTL: 64 kHz base clock
        sys.bus().cpuWrite(0xD20F, 0x03);   // SKCTL: polys running
        sys.bus().cpuWrite(0xD200, 0x40);   // AUDF1 = 64
        sys.bus().cpuWrite(0xD201, static_cast<u8>(audc | 0x0F));
        std::vector<i16> buf;
        for (int f = 0; f < 60; ++f) { sys.runFrame(); sys.consumeStereoAudioSamples(buf); }
        int n = 0, frames = 0;
        for (std::size_t i = 4410 * 2; i + 2 < buf.size(); i += 2, ++frames) {
            if ((buf[i] < 0) != (buf[i + 2] < 0)) ++n;
        }
        return n * 44100.0 / frames / 2.0;   // Hz
    };
    const double expected = 63921.0 / (2.0 * 65.0);   // ~491.7 Hz
    EXPECT_NEAR(crossings(0xA0), expected, expected * 0.03);
    EXPECT_NEAR(crossings(0xE0), expected, expected * 0.03);
    double buzzy = crossings(0xC0);
    EXPECT_TRUE(buzzy < expected * 0.9 || buzzy > expected * 1.1) << buzzy;
}

TEST(AtariHardwareTest, PokeyRandomTimerIrqAndAudioOutput) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));

    // Verify RANDOM advances via LFSR
    u8 r1 = sys.pokey().read(0xD20A);
    sys.runCycles(37);
    u8 r2 = sys.pokey().read(0xD20A);
    EXPECT_NE(r1, r2);

    // Enable Timer 1 IRQ and audio channel 0 pure tone
    sys.pokey().write(0xD200, 10);   // AUDF1 = 10
    sys.pokey().write(0xD201, 0xAF); // AUDC1 = pure tone, max volume 15
    sys.pokey().write(0xD208, 0x40); // AUDCTL = ch1 1.79 MHz fast clock
    sys.pokey().write(0xD209, 0x00); // STIMER
    sys.pokey().write(0xD20E, 0x01); // IRQEN = Timer 1

    EXPECT_FALSE(sys.pokey().irqActive());
    sys.runCycles(500);
    EXPECT_TRUE(sys.pokey().irqActive());
    EXPECT_EQ(sys.pokey().read(0xD20E) & 0x01, 0x00); // Active low IRQST bit 0

    // Clearing IRQEN acknowledges IRQST
    sys.pokey().write(0xD20E, 0x00);
    EXPECT_FALSE(sys.pokey().irqActive());

    // Audio samples should be generated and non-silent
    std::vector<i16> samples;
    sys.consumeAudioSamples(samples);
    EXPECT_GT(samples.size(), 5u);
    bool non_zero = false;
    for (i16 s : samples) {
        if (s != 0) { non_zero = true; break; }
    }
    EXPECT_TRUE(non_zero);
}

TEST(AtariHardwareTest, AnticDisplayListWsyncDliAndGtiaPmg) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));

    // Build minimal Display List at $1000:
    //   $80 (1 blank line + DLI), $4F $00 $30 (Mode F LMS $3000), $41 $00 $10 (JVB $1000)
    const u8 dl[] = { 0x80, 0x4F, 0x00, 0x30, 0x41, 0x00, 0x10 };
    for (std::size_t i = 0; i < sizeof(dl); ++i) sys.bus().ramByte(0x1000 + i) = dl[i];

    // Fill 40 bytes at $3000 with $FF (all foreground pixels ON)
    for (int i = 0; i < 40; ++i) sys.bus().ramByte(0x3000 + i) = 0xFF;

    // Install DLI handler at $0600 that increments $0080 and hits WSYNC
    const u8 dli[] = {
        0xE6, 0x80,       // INC $80
        0x8D, 0x0A, 0xD4, // STA WSYNC
        0x40              // RTI
    };
    for (std::size_t i = 0; i < sizeof(dli); ++i) sys.bus().ramByte(0x0600 + i) = dli[i];
    sys.bus().ramByte(0x0200) = 0x00;
    sys.bus().ramByte(0x0201) = 0x06;

    // Idle loop at $2000: JMP $2000
    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    // Enable ANTIC DL + normal playfield + DLI + VBI, set colors and Player 0
    sys.antic().write(0xD402, 0x00);
    sys.antic().write(0xD403, 0x10);
    sys.antic().write(0xD400, 0x22); // DMACTL = DL + Normal PF
    sys.antic().write(0xD40E, 0xC0); // NMIEN = DLI + VBI
    sys.gtia().write(0xD01A, 0x84);  // COLBK
    sys.gtia().write(0xD018, 0x00);  // COLPF2
    sys.gtia().write(0xD017, 0x0E);  // COLPF1 (bright white)
    sys.gtia().write(0xD000, 0x40);  // HPOSP0 = 64 (inside normal playfield)
    sys.gtia().write(0xD00D, 0xFF);  // GRAFP0 = solid 8px
    sys.gtia().write(0xD012, 0x46);  // COLPM0 = red

    sys.runFrame();

    // DLI should have executed once this frame
    EXPECT_EQ(sys.bus().ramByte(0x0080), 1);
    // Player 0 overlapped PF2 on scanline 9 (FB row 1) -> P0PF bit 2 must be set!
    EXPECT_NE(sys.gtia().read(0xD004) & 0x04, 0);
    // HITCLR clears collision
    sys.gtia().write(0xD01E, 0x00);
    EXPECT_EQ(sys.gtia().read(0xD004), 0);
}

TEST(AtariHardwareTest, XexAndAtrMediaLoaders) {
    // Build valid 2-segment XEX with RUNAD=$2000
    std::vector<u8> xex = {
        0xFF, 0xFF,
        0x00, 0x20, 0x02, 0x20, 0xA9, 0x42, 0xEA, // $2000..$2002: LDA #$42; NOP
        0xE0, 0x02, 0xE1, 0x02, 0x00, 0x20        // RUNAD = $2000
    };
    XexImage img;
    ASSERT_TRUE(parseXexBytes(xex, img));
    EXPECT_TRUE(img.has_run_addr);
    EXPECT_EQ(img.run_addr, 0x2000);
    ASSERT_EQ(img.segments.size(), 2u);

    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    ASSERT_TRUE(sys.loadXexBytes(xex));
    EXPECT_EQ(sys.cpu().pc(), 0x2000);
    sys.cpu().stepInstruction();
    EXPECT_EQ(sys.cpu().a(), 0x42);

    // Build minimal 4-sector SD ATR disk image (16B header + 4*128B)
    std::vector<u8> atr(16 + 4 * 128, 0);
    atr[0] = 0x96; atr[1] = 0x02; // ATR magic
    u32 paras = (4 * 128) / 16;   // 32 paragraphs
    atr[2] = static_cast<u8>(paras & 0xFF);
    atr[3] = static_cast<u8>((paras >> 8) & 0xFF);
    atr[4] = 128; atr[5] = 0;     // 128 bytes/sector
    atr[16 + 128 + 5] = 0xAB;     // Sector 2, byte 5 = $AB

    AtrDisk disk;
    ASSERT_TRUE(disk.loadFromBytes(atr));
    EXPECT_EQ(disk.sectorSize(), 128);
    EXPECT_EQ(disk.sectorCount(), 4u);
    std::vector<u8> sec2;
    ASSERT_TRUE(disk.readSector(2, sec2));
    ASSERT_EQ(sec2.size(), 128u);
    EXPECT_EQ(sec2[5], 0xAB);
}

TEST(AtariHardwareTest, XexInitAdExecutesBetweenSegmentsAndWritesVbxeVram) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    cfg.vbxe_base = VbxeBase::D640;
    ASSERT_TRUE(sys.initialize(cfg));
    sys.vbxe().reset();

    // INIT routine at $2000:
    //   LDA #$81 ; STA $D65D (MEMAC B CPU enable, bank 1 -> VRAM $04000)
    //   LDA #$CA ; STA $4010
    //   LDA #$00 ; STA $D65D (disable MEMAC B)
    //   RTS
    std::vector<u8> xex = {
        0xFF, 0xFF,
        // Segment 1: $2000..$200F (16 bytes)
        0x00, 0x20, 0x0F, 0x20,
        0xA9, 0x81, 0x8D, 0x5D, 0xD6,
        0xA9, 0xCA, 0x8D, 0x10, 0x40,
        0xA9, 0x00, 0x8D, 0x5D, 0xD6,
        0x60,
        // Segment 2: INITAD ($02E2..$02E3) = $2000
        0xE2, 0x02, 0xE3, 0x02, 0x00, 0x20,
        // Segment 3: Main code at $3000..$3001 (LDA #$99)
        0x00, 0x30, 0x01, 0x30, 0xA9, 0x99,
        // Segment 4: RUNAD ($02E0..$02E1) = $3000
        0xE0, 0x02, 0xE1, 0x02, 0x00, 0x30
    };

    ASSERT_TRUE(sys.loadXexBytes(xex));
    // INITAD should have executed and written $CA into VBXE VRAM $04010!
    EXPECT_EQ(sys.vbxe().readVram(0x04010), 0xCA);
    // PC should now be at RUNAD ($3000)
    EXPECT_EQ(sys.cpu().pc(), 0x3000);
    sys.stepInstruction();
    EXPECT_EQ(sys.cpu().a(), 0x99);
}

TEST(AtariHardwareTest, CartridgeStandardAndBankedMappersAndTrig3) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));

    // No cartridge inserted -> TRIG3 ($D013) must be 0
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 0);

    // 1. Standard 8 KB raw ROM
    std::vector<u8> rom8k(8192, 0xEA);
    rom8k[0] = 0x5C;
    rom8k[8191] = 0xA3;
    ASSERT_TRUE(sys.loadCartBytes(rom8k));
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 1); // RD5 active -> TRIG3 = 1
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x5C);
    EXPECT_EQ(sys.bus().cpuRead(0xBFFF), 0xA3);
    // Writes to ROM must be ignored
    sys.bus().cpuWrite(0xA000, 0x11);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x5C);

    // 2. .CAR Type 12: XEGS 32 KB (4 x 8 KB banks: switchable $8000-$9FFF, fixed bank 3 at $A000-$BFFF)
    std::vector<u8> xegs(16 + 32768, 0);
    xegs[0] = 'C'; xegs[1] = 'A'; xegs[2] = 'R'; xegs[3] = 'T';
    xegs[7] = 12; // Type 12 = XEGS 32 KB
    for (int b = 0; b < 4; ++b) {
        xegs[16 + b * 8192] = static_cast<u8>(0xB0 + b);
    }
    ASSERT_TRUE(sys.loadCartBytes(xegs));
    EXPECT_EQ(sys.bus().cpuRead(0x8000), 0xB0); // Bank 0 at $8000
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0xB3); // Fixed last bank 3 at $A000
    sys.bus().cpuWrite(0xD500, 0x02);           // Select bank 2
    EXPECT_EQ(sys.bus().cpuRead(0x8000), 0xB2);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0xB3);

    // 3. .CAR Type 41: Atarimax 128 KB (16 x 8 KB banks; $D500-$D50F select bank, $D510 disables cart)
    std::vector<u8> amax(16 + 128 * 1024, 0);
    amax[0] = 'C'; amax[1] = 'A'; amax[2] = 'R'; amax[3] = 'T';
    amax[7] = 41;
    for (int b = 0; b < 16; ++b) {
        amax[16 + b * 8192] = static_cast<u8>(0x40 + b);
    }
    ASSERT_TRUE(sys.loadCartBytes(amax));
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 1);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x40);
    (void)sys.bus().cpuRead(0xD507); // Switch to bank 7
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x47);
    (void)sys.bus().cpuRead(0xD510); // Disable cart -> RD5 drops -> TRIG3 = 0!
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 0);
}

TEST(AtariHardwareTest, StereoPokeyIndependentLeftAndRightChannels) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.stereo_pokey = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Keep Left POKEY ($D200-$D20F) silent, play pure tone ONLY on Right POKEY ($D210-$D21F)
    sys.bus().cpuWrite(0xD201, 0x00); // Left ch1 volume = 0
    sys.bus().cpuWrite(0xD210, 12);   // Right AUDF1 = 12
    sys.bus().cpuWrite(0xD211, 0xAF); // Right AUDC1 = pure tone, volume 15
    sys.bus().cpuWrite(0xD218, 0x40); // Right AUDCTL = 1.79 MHz fast clock
    sys.bus().cpuWrite(0xD219, 0x00); // Right STIMER

    sys.runCycles(1000);

    std::vector<i16> stereo;
    sys.consumeStereoAudioSamples(stereo);
    ASSERT_GE(stereo.size(), 20u);
    ASSERT_EQ(stereo.size() % 2, 0u);

    bool left_any = false;
    bool right_any = false;
    for (std::size_t i = 0; i < stereo.size(); i += 2) {
        if (stereo[i] != 0) left_any = true;
        if (stereo[i + 1] != 0) right_any = true;
    }
    EXPECT_FALSE(left_any);
    EXPECT_TRUE(right_any);
}

#include "core/media/wav_writer.hpp"
#include <filesystem>

TEST(AtariHardwareTest, DeterministicSaveStateRoundTrip) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    cfg.stereo_pokey = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Run 8 frames (built-in VBXE + 6502 demo + POKEY), then snapshot mid-run
    for (int f = 0; f < 8; ++f) sys.runFrame();
    sys.runCycles(1234); // Snapshot mid-scanline / mid-instruction!

    std::vector<u8> state;
    sys.saveStateToBytes(state);
    EXPECT_GT(state.size(), 580000u);

    // Continue running 6 frames and capture exact cycle count + framebuffer + VBXE palette
    for (int f = 0; f < 6; ++f) sys.runFrame();
    const u64 expected_cycles = sys.cpu().totalCycles();
    const u16 expected_pc = sys.cpu().pc();
    const auto expected_fb = sys.framebuffer();
    const u32 expected_pal = sys.vbxe().paletteColor(1, 14);

    // Corrupt system by advancing further and mutating memory, then restore snapshot
    for (int f = 0; f < 4; ++f) sys.runFrame();
    sys.bus().ramByte(0x2000) = 0x00;
    sys.vbxe().writeVram(0x1000, 0x00);

    ASSERT_TRUE(sys.loadStateFromBytes(state));
    for (int f = 0; f < 6; ++f) sys.runFrame();

    EXPECT_EQ(sys.cpu().totalCycles(), expected_cycles);
    EXPECT_EQ(sys.cpu().pc(), expected_pc);
    EXPECT_EQ(sys.vbxe().paletteColor(1, 14), expected_pal);
    EXPECT_EQ(sys.framebuffer(), expected_fb);
}

TEST(AtariHardwareTest, WavWriterProducesValidRiffWaveHeader) {
    const std::string tmp_path = (std::filesystem::temp_directory_path() / "emu_atari_vbxe_test.wav").string();
    WavWriter wav;
    ASSERT_TRUE(wav.open(tmp_path, 44100, 2));
    std::vector<i16> samples = { 1000, -1000, 2000, -2000, 3000, -3000 };
    wav.writeSamples(samples);
    wav.close();

    std::vector<u8> bytes;
    ASSERT_TRUE(readBinaryFile(tmp_path, bytes));
    std::remove(tmp_path.c_str());

    ASSERT_EQ(bytes.size(), 44u + samples.size() * sizeof(i16));
    EXPECT_EQ(bytes[0], 'R'); EXPECT_EQ(bytes[1], 'I');
    EXPECT_EQ(bytes[2], 'F'); EXPECT_EQ(bytes[3], 'F');
    EXPECT_EQ(bytes[8], 'W'); EXPECT_EQ(bytes[9], 'A');
    EXPECT_EQ(bytes[10], 'V'); EXPECT_EQ(bytes[11], 'E');
    EXPECT_EQ(bytes[36], 'd'); EXPECT_EQ(bytes[37], 'a');
    EXPECT_EQ(bytes[38], 't'); EXPECT_EQ(bytes[39], 'a');
    u32 data_sz = static_cast<u32>(bytes[40]) | (static_cast<u32>(bytes[41]) << 8) |
                  (static_cast<u32>(bytes[42]) << 16) | (static_cast<u32>(bytes[43]) << 24);
    EXPECT_EQ(data_sz, samples.size() * sizeof(i16));
}

#include "core/system/config_ini.hpp"

TEST(AtariHardwareTest, GtiaConsoleSpeakerMixesIntoPokeyAudio) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.stereo_pokey = false;
    ASSERT_TRUE(sys.initialize(cfg));

    // Keep all 4 POKEY audio channels completely silent
    for (u16 r = 0xD201; r <= 0xD207; r += 2) {
        sys.bus().cpuWrite(r, 0x00);
    }

    // Idle CPU loop so only GTIA speaker toggles drive audio
    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    // Toggle GTIA CONSOL ($D01F) bit 3 (console speaker) every 100 cycles
    for (int i = 0; i < 20; ++i) {
        sys.bus().cpuWrite(0xD01F, (i & 1) ? 0x08 : 0x00);
        sys.runCycles(100);
    }

    std::vector<i16> samples;
    sys.consumeAudioSamples(samples);
    ASSERT_GT(samples.size(), 20u);

    i16 max_abs = 0;
    for (i16 s : samples) {
        i16 a = (s < 0) ? static_cast<i16>(-s) : s;
        if (a > max_abs) max_abs = a;
    }
    EXPECT_GT(max_abs, 500);
}

TEST(AtariHardwareTest, HardwareSio19200BaudDiskReadAndCasTape) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.hle_sio = false; // Pure hardware SIO bus
    ASSERT_TRUE(sys.initialize(cfg));

    // Idle CPU so hardware SIO/POKEY state is driven directly by test
    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    // Build 4-sector SD ATR image with recognizable payload in sector 2
    std::vector<u8> atr(16 + 4 * 128, 0);
    atr[0] = 0x96; atr[1] = 0x02;
    u32 paras = (4 * 128) / 16;
    atr[2] = static_cast<u8>(paras & 0xFF);
    atr[3] = static_cast<u8>((paras >> 8) & 0xFF);
    atr[4] = 128; atr[5] = 0;
    for (int i = 0; i < 128; ++i) {
        atr[16 + 128 + i] = static_cast<u8>((i * 3 + 7) & 0xFF);
    }
    ASSERT_TRUE(sys.loadAtrBytes(atr));

    // Enable POKEY SERIN IRQ (bit 5 = $20)
    sys.bus().cpuWrite(0xD20E, 0x20);
    // Assert PIA COMMAND line (PBCTL $D303 bit 3 = 0)
    sys.bus().cpuWrite(0xD303, 0x34);
    sys.runCycles(4);

    // Send 5-byte D1: 'R' (Read sector 2) command frame over POKEY SEROUT ($D20D)
    const u8 cmd_hdr[4] = { 0x31, 0x52, 0x02, 0x00 };
    const u8 cmd_chk = SioBus::computeChecksum(cmd_hdr, 4);
    for (u8 b : cmd_hdr) sys.bus().cpuWrite(0xD20D, b);
    sys.bus().cpuWrite(0xD20D, cmd_chk);

    // Deassert PIA COMMAND line (PBCTL bit 3 = 1)
    sys.bus().cpuWrite(0xD303, 0x3C);

    // Receive 'A', 'C', 128 sector bytes, and 1 checksum byte = 131 bytes via SERIN IRQ
    std::vector<u8> rx;
    rx.reserve(131);
    for (int step = 0; step < 300000 && rx.size() < 131; ++step) {
        sys.runCycles(10);
        if ((sys.pokey().read(0xD20E) & 0x20) == 0) {
            rx.push_back(sys.pokey().read(0xD20D));
            // Acknowledge SERIN IRQ latch by toggling bit 5 in IRQEN
            sys.bus().cpuWrite(0xD20E, 0x00);
            sys.bus().cpuWrite(0xD20E, 0x20);
        }
    }

    ASSERT_EQ(rx.size(), 131u);
    EXPECT_EQ(rx[0], 'A');
    EXPECT_EQ(rx[1], 'C');
    for (int i = 0; i < 128; ++i) {
        EXPECT_EQ(rx[2 + i], static_cast<u8>((i * 3 + 7) & 0xFF));
    }
    EXPECT_EQ(rx[130], SioBus::computeChecksum(rx.data() + 2, 128));

    // Now test .CAS cassette loader + PIA MOTOR-gated streaming into POKEY SERIN
    std::vector<u8> cas;
    auto pushChunk = [&](const char id[4], u16 aux, const std::vector<u8>& payload) {
        cas.insert(cas.end(), id, id + 4);
        u16 len = static_cast<u16>(payload.size());
        cas.push_back(static_cast<u8>(len & 0xFF));
        cas.push_back(static_cast<u8>(len >> 8));
        cas.push_back(static_cast<u8>(aux & 0xFF));
        cas.push_back(static_cast<u8>(aux >> 8));
        cas.insert(cas.end(), payload.begin(), payload.end());
    };
    pushChunk("FUJI", 0, { 'T', 'E', 'S', 'T' });
    pushChunk("baud", 6000, {}); // Fast 6000 baud for quick test
    pushChunk("data", 1, { 0x55, 0x55, 0xFC, 0x42 });

    ASSERT_TRUE(sys.loadCasBytes(cas));
    ASSERT_TRUE(sys.tape().isLoaded());
    ASSERT_EQ(sys.tape().recordCount(), 1u);
    EXPECT_EQ(sys.tape().records()[0].baud, 6000);

    // Turn PIA MOTOR ON (PACTL $D302 bit 3 = 0)
    sys.bus().cpuWrite(0xD302, 0x34);
    std::vector<u8> cas_rx;
    for (int step = 0; step < 20000 && cas_rx.size() < 4; ++step) {
        sys.runCycles(50);
        if ((sys.pokey().read(0xD20E) & 0x20) == 0) {
            cas_rx.push_back(sys.pokey().read(0xD20D));
            sys.bus().cpuWrite(0xD20E, 0x00);
            sys.bus().cpuWrite(0xD20E, 0x20);
        }
    }
    // Turn motor off
    sys.bus().cpuWrite(0xD302, 0x3C);

    ASSERT_EQ(cas_rx.size(), 4u);
    EXPECT_EQ(cas_rx[0], 0x55);
    EXPECT_EQ(cas_rx[1], 0x55);
    EXPECT_EQ(cas_rx[2], 0xFC);
    EXPECT_EQ(cas_rx[3], 0x42);
}

TEST(AtariHardwareTest, ConfigIniSaveAndLoadRoundTrip) {
    const std::string ini_path = (std::filesystem::temp_directory_path() / "emu_atari_vbxe_test.ini").string();

    SystemConfig saved;
    saved.video_standard = VideoStandard::NTSC;
    saved.memory_config = MemoryConfig::RAMBO_320K;
    saved.basic_enabled = true;
    saved.stereo_pokey = true;
    saved.hle_sio = false;
    saved.covox_enabled = false;
    saved.rtime8_enabled = false;
    saved.mouse_paddle = true;
    saved.vbxe_enabled = true;
    saved.vbxe_version = VbxeVersion::FX_1_24;
    saved.vbxe_base = VbxeBase::D740;
    saved.vbxe_rambo_core = true;
    saved.scale = 3;
    saved.fullscreen = true;
    saved.crt_scanlines = true;
    saved.scanline_alpha = 120;
    saved.linear_filter = true;
    saved.os_rom_path = "roms/altirraos.rom";
    saved.basic_rom_path = "roms/basic.rom";

    ASSERT_TRUE(saveConfigIni(ini_path, saved));

    SystemConfig loaded;
    ASSERT_TRUE(loadConfigIni(ini_path, loaded));
    std::remove(ini_path.c_str());

    EXPECT_EQ(loaded.video_standard, VideoStandard::NTSC);
    EXPECT_EQ(loaded.memory_config, MemoryConfig::RAMBO_320K);
    EXPECT_EQ(loaded.basic_enabled, true);
    EXPECT_EQ(loaded.stereo_pokey, true);
    EXPECT_EQ(loaded.hle_sio, false);
    EXPECT_EQ(loaded.covox_enabled, false);
    EXPECT_EQ(loaded.rtime8_enabled, false);
    EXPECT_EQ(loaded.mouse_paddle, true);
    EXPECT_EQ(loaded.vbxe_enabled, true);
    EXPECT_EQ(loaded.vbxe_version, VbxeVersion::FX_1_24);
    EXPECT_EQ(loaded.vbxe_base, VbxeBase::D740);
    EXPECT_EQ(loaded.vbxe_rambo_core, true);
    EXPECT_EQ(loaded.scale, 3);
    EXPECT_EQ(loaded.fullscreen, true);
    EXPECT_EQ(loaded.crt_scanlines, true);
    EXPECT_EQ(loaded.scanline_alpha, 120);
    EXPECT_EQ(loaded.linear_filter, true);
    EXPECT_EQ(loaded.os_rom_path, "roms/altirraos.rom");
    EXPECT_EQ(loaded.basic_rom_path, "roms/basic.rom");
}

TEST(AtariHardwareTest, BreakpointsWatchpointsAndRamPoke) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));

    // Program at $2000:
    //   $2000: LDA #$42
    //   $2002: STA $3000
    //   $2005: LDA #$99
    //   $2007: STA $3001
    //   $200A: JMP $2000
    const u8 prog[] = {
        0xA9, 0x42,
        0x8D, 0x00, 0x30,
        0xA9, 0x99,
        0x8D, 0x01, 0x30,
        0x4C, 0x00, 0x20
    };
    for (std::size_t i = 0; i < sizeof(prog); ++i) {
        sys.pokeMemory(static_cast<u16>(0x2000 + i), prog[i]);
    }
    EXPECT_EQ(sys.peekMemory(0x2000), 0xA9);
    sys.cpu().setPC(0x2000);

    // Watch write to $3000 and set execution breakpoint at $2005
    sys.setWatchpoint(0x3000, false, true);
    sys.addBreakpoint(0x2005);

    // 1. Run until write watchpoint triggers on STA $3000
    sys.runCycles(50);
    ASSERT_TRUE(sys.hasDebugTrap());
    auto tr = sys.lastDebugTrap();
    EXPECT_EQ(tr.kind, DebugTrapKind::WatchpointWrite);
    EXPECT_EQ(tr.addr, 0x3000);
    EXPECT_EQ(tr.value, 0x42);

    // 2. Clear trap & watchpoint, continue until BP @ $2005
    sys.clearDebugTrap();
    sys.clearWatchpoint(0x3000);
    sys.runCycles(50);
    ASSERT_TRUE(sys.hasDebugTrap());
    tr = sys.lastDebugTrap();
    EXPECT_EQ(tr.kind, DebugTrapKind::Breakpoint);
    EXPECT_EQ(tr.addr, 0x2005);
    EXPECT_EQ(sys.cpu().pc(), 0x2005);
    EXPECT_EQ(sys.cpu().a(), 0x42); // Stopped BEFORE executing LDA #$99

    // 3. Single step past breakpoint executes LDA #$99
    sys.stepInstruction();
    EXPECT_EQ(sys.cpu().a(), 0x99);
    EXPECT_EQ(sys.cpu().pc(), 0x2007);
}

TEST(AtariHardwareTest, Covox4ChannelStereoDacAudioMix) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.stereo_pokey = false;
    cfg.covox_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Silence all POKEY channels
    for (u16 r = 0xD201; r <= 0xD207; r += 2) {
        sys.bus().cpuWrite(r, 0x00);
    }
    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    // Drive Covox channel 0 ($D600 -> Left) with square wave, keep Right ($D601/$D602) centered at $80
    for (int i = 0; i < 20; ++i) {
        sys.bus().cpuWrite(0xD600, (i & 1) ? 0xF0 : 0x10);
        sys.runCycles(80);
    }

    std::vector<i16> stereo;
    sys.consumeStereoAudioSamples(stereo);
    ASSERT_GE(stereo.size(), 40u);

    int max_l = 0, max_r = 0;
    for (std::size_t i = 0; i < stereo.size(); i += 2) {
        max_l = std::max(max_l, std::abs(static_cast<int>(stereo[i])));
        max_r = std::max(max_r, std::abs(static_cast<int>(stereo[i + 1])));
    }
    EXPECT_GT(max_l, 1000);
    EXPECT_EQ(max_r, 0);

    // Now drive Covox channel 1 ($D601 -> Right) while holding Left at $80
    sys.bus().cpuWrite(0xD600, 0x80);
    for (int i = 0; i < 20; ++i) {
        sys.bus().cpuWrite(0xD601, (i & 1) ? 0xF0 : 0x10);
        sys.runCycles(80);
    }
    stereo.clear();
    sys.consumeStereoAudioSamples(stereo);
    max_r = 0;
    for (std::size_t i = 0; i < stereo.size(); i += 2) {
        max_r = std::max(max_r, std::abs(static_cast<int>(stereo[i + 1])));
    }
    EXPECT_GT(max_r, 1000);
}

TEST(AtariHardwareTest, RTime8RealTimeClockAndBatteryRam) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.rtime8_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Fixed UTC timestamp: 2026-07-19 14:35:48 UTC (1784471748)
    sys.rtime8().setFixedTime(static_cast<std::time_t>(1784471748));

    auto readRtcReg = [&](u8 reg) -> u8 {
        sys.bus().cpuWrite(0xD5B8, reg);
        u8 hi = sys.bus().cpuRead(0xD5B8) & 0x0F;
        u8 lo = sys.bus().cpuRead(0xD5B8) & 0x0F;
        return static_cast<u8>((hi << 4) | lo);
    };

    EXPECT_EQ(readRtcReg(0), 0x48); // Seconds = 48 BCD
    EXPECT_EQ(readRtcReg(1), 0x35); // Minutes = 35 BCD
    EXPECT_EQ(readRtcReg(2), 0x14); // Hours   = 14 BCD
    EXPECT_EQ(readRtcReg(3), 0x19); // Day     = 19 BCD
    EXPECT_EQ(readRtcReg(4), 0x07); // Month   = 07 BCD
    EXPECT_EQ(readRtcReg(5), 0x26); // Year    = 26 BCD

    // Write $A5 to battery-backed RAM register 8 via 3-write nibble sequence
    sys.bus().cpuWrite(0xD5B8, 8);
    sys.bus().cpuWrite(0xD5B8, 0x0A);
    sys.bus().cpuWrite(0xD5B8, 0x05);
    EXPECT_EQ(readRtcReg(8), 0xA5);
}

TEST(AtariHardwareTest, ExtendedCartridgeMappersOssMegaCartAndSdx) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.rtime8_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // 1. .CAR Type 15: OSS M091 16 KB (4 x 4 KB banks; bank 0 fixed at $B000, switchable at $A000)
    std::vector<u8> oss(16 + 16384, 0);
    oss[0] = 'C'; oss[1] = 'A'; oss[2] = 'R'; oss[3] = 'T';
    oss[7] = 15;
    for (int b = 0; b < 4; ++b) oss[16 + b * 4096] = static_cast<u8>(0x10 + b);
    ASSERT_TRUE(sys.loadCartBytes(oss));
    EXPECT_EQ(sys.bus().cpuRead(0xB000), 0x10); // Fixed bank 0
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x11); // Default bank 1
    (void)sys.bus().cpuRead(0xD509);            // Select bank 2
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x12);
    (void)sys.bus().cpuRead(0xD501);            // Select bank 3
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x13);
    (void)sys.bus().cpuRead(0xD508);            // Disable cart -> TRIG3 = 0
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 0);

    // 2. .CAR Type 29: MegaCart 128 KB (8 x 16 KB banks at $8000-$BFFF)
    std::vector<u8> mega(16 + 128 * 1024, 0);
    mega[0] = 'C'; mega[1] = 'A'; mega[2] = 'R'; mega[3] = 'T';
    mega[7] = 29;
    for (int b = 0; b < 8; ++b) {
        mega[16 + b * 16384] = static_cast<u8>(0x20 + b);
        mega[16 + b * 16384 + 8192] = static_cast<u8>(0x60 + b);
    }
    ASSERT_TRUE(sys.loadCartBytes(mega));
    EXPECT_EQ(sys.bus().cpuRead(0x8000), 0x20);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x60);
    sys.bus().cpuWrite(0xD500, 0x05); // Bank 5
    EXPECT_EQ(sys.bus().cpuRead(0x8000), 0x25);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x65);
    sys.bus().cpuWrite(0xD500, 0x80); // Bit 7 disables MegaCart
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 0);

    // 3. .CAR Type 43: SpartaDOS X 128 KB (16 x 8 KB banks via $D5E0-$D5FF) + coexisting R-Time 8 ($D5B8)
    std::vector<u8> sdx(16 + 128 * 1024, 0);
    sdx[0] = 'C'; sdx[1] = 'A'; sdx[2] = 'R'; sdx[3] = 'T';
    sdx[7] = 43;
    for (int b = 0; b < 16; ++b) sdx[16 + b * 8192] = static_cast<u8>(0x80 + b);
    ASSERT_TRUE(sys.loadCartBytes(sdx));
    (void)sys.bus().cpuRead(0xD5E7); // Bank 0 (~7 & 7 = 0)
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x80);
    (void)sys.bus().cpuRead(0xD5E0); // Bank 7 (~0 & 7 = 7)
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x87);
    (void)sys.bus().cpuRead(0xD5F2); // Bank 8 + (~2 & 7) = 13
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x8D);
    // R-Time 8 at $D5B8 still works alongside SDX without disturbing SDX bank!
    sys.bus().cpuWrite(0xD5B8, 9);
    sys.bus().cpuWrite(0xD5B8, 0x03);
    sys.bus().cpuWrite(0xD5B8, 0x0C);
    EXPECT_EQ(sys.bus().cpuRead(0xA000), 0x8D);
    (void)sys.bus().cpuRead(0xD5E8); // Disable SDX
    EXPECT_EQ(sys.bus().cpuRead(0xD013), 0);
}

TEST(AtariHardwareTest, SecondJoystickAndPaddlesPotScan) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));

    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    // 1. Joystick 1 (Port 1): Up + Right pressed (active low: ~0x09 = 0x06) and Fire1 = true
    sys.setJoystick(1, 0x06, true);
    EXPECT_EQ((sys.bus().cpuRead(0xD300) >> 4) & 0x0F, 0x06);
    EXPECT_EQ(sys.bus().cpuRead(0xD011), 0); // TRIG1 active low = 0 when pressed

    // Release Joystick 1
    sys.setJoystick(1, 0x0F, false);
    EXPECT_EQ(sys.bus().cpuRead(0xD011), 1);

    // 2. Paddles: Paddle 0 = 77 + Fire ON (PORTA bit 2 = 0), Paddle 2 = 145 + Fire ON (PORTA bit 6 = 0)
    sys.setPaddle(0, 77, true);
    sys.setPaddle(2, 145, true);
    u8 porta = sys.bus().cpuRead(0xD300);
    EXPECT_EQ(porta & 0x04, 0x00); // Paddle 0 fire active low
    EXPECT_EQ(porta & 0x40, 0x00); // Paddle 2 fire active low

    // Trigger POKEY fast pot scan (SKCTL bit 2 = 1 -> 1 count per cycle) and POTGO ($D20B)
    sys.bus().cpuWrite(0xD20F, 0x07);
    sys.bus().cpuWrite(0xD20B, 0x00);
    sys.runCycles(250);

    EXPECT_EQ(sys.bus().cpuRead(0xD200), 77);  // POT0
    EXPECT_EQ(sys.bus().cpuRead(0xD202), 145); // POT2
    EXPECT_EQ(sys.bus().cpuRead(0xD208) & 0x05, 0x00); // ALLPOT bits 0 and 2 completed
}



TEST(AtariHardwareTest, PokeySerialOutputCompleteIrqIsLevelNotLatch) {
    // OS SIO sends a command frame with IRQEN=$10 (output needed), then enables $08 and
    // waits for "transmission complete". With nothing being sent, it must fire at once.
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    sys.bus().cpuWrite(0xD20E, 0x10);              // IRQEN: serial output needed
    sys.bus().cpuWrite(0xD20D, 0x31);              // SEROUT
    EXPECT_EQ(sys.pokey().read(0xD20E) & 0x10, 0); // output-needed IRQ pending
    sys.bus().cpuWrite(0xD20E, 0x08);              // IRQEN: transmission complete only
    EXPECT_EQ(sys.pokey().read(0xD20E) & 0x08, 0); // complete IRQ asserted immediately
    EXPECT_NE(sys.pokey().read(0xD20E) & 0x10, 0); // disabled latch cleared
    sys.bus().cpuWrite(0xD20E, 0x00);
    EXPECT_NE(sys.pokey().read(0xD20E) & 0x08, 0);
}

TEST(AtariHardwareTest, AnticBitmapModeFetchesOncePerModeLine) {
    // Mode D is 2 scanlines tall: both scanlines show the same 40 bytes, and the next mode
    // line continues at LMS+40 (it must not be consumed by the second scanline).
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    const u8 dl[] = { 0x4D, 0x00, 0x30, 0x0D, 0x41, 0x00, 0x10 }; // D LMS $3000, D, JVB
    for (std::size_t i = 0; i < sizeof(dl); ++i) sys.bus().ramByte(0x1000 + i) = dl[i];
    for (int i = 0; i < 40; ++i) sys.bus().ramByte(0x3000 + i) = 0xFF; // line 1: PF2
    for (int i = 40; i < 80; ++i) sys.bus().ramByte(0x3000 + i) = 0x00; // line 2: background
    sys.bus().ramByte(0x2000) = 0x4C; sys.bus().ramByte(0x2001) = 0x00; sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);
    sys.antic().write(0xD402, 0x00);
    sys.antic().write(0xD403, 0x10);
    sys.antic().write(0xD400, 0x22);
    sys.gtia().write(0xD01A, 0x00);  // COLBK
    sys.gtia().write(0xD018, 0x46);  // COLPF2
    sys.runFrame();
    sys.runFrame();

    const auto& fb = sys.framebuffer();
    const int x = FB_WIDTH / 2;
    const u32 bg = fb[static_cast<std::size_t>(100 * FB_WIDTH + x)];
    int lit_rows = 0;
    for (int y = 0; y < 20; ++y) {
        if (fb[static_cast<std::size_t>(y * FB_WIDTH + x)] != bg) ++lit_rows;
    }
    EXPECT_EQ(lit_rows, 2);
}

TEST(AtariHardwareTest, AnticVscrollZoneFetchesEachModeLineOnce) {
    // VSCROL=3: the first mode 4 line shows rows 3-7, the next one all 8 rows, the closing
    // line rows 0-3. A full line inside the scroll zone must not fetch its data again when
    // its row counter reaches VSCROL.
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    const u8 dl[] = { 0x64, 0x00, 0x30, 0x24, 0x04, 0x04, 0x41, 0x00, 0x10 };
    for (std::size_t i = 0; i < sizeof(dl); ++i) sys.bus().ramByte(0x1000 + i) = dl[i];
    for (int i = 0; i < 160; ++i) sys.bus().ramByte(0x3000 + i) = (i < 80) ? 0x01 : 0x00;
    for (int i = 0; i < 16; ++i) sys.bus().ramByte(0x4000 + i) = (i >= 8) ? 0x55 : 0x00; // char 1: PF0
    sys.bus().ramByte(0x2000) = 0x4C; sys.bus().ramByte(0x2001) = 0x00; sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);
    sys.antic().write(0xD402, 0x00);
    sys.antic().write(0xD403, 0x10);
    sys.antic().write(0xD405, 0x03);  // VSCROL
    sys.antic().write(0xD409, 0x40);  // CHBASE $4000
    sys.antic().write(0xD400, 0x22);
    sys.gtia().write(0xD01A, 0x00);  // COLBK
    sys.gtia().write(0xD016, 0x46);  // COLPF0
    sys.runFrame();
    sys.runFrame();

    const auto& fb = sys.framebuffer();
    const int x = FB_WIDTH / 2;
    const u32 bg = fb[static_cast<std::size_t>(100 * FB_WIDTH + x)];
    int lit_rows = 0;
    for (int y = 0; y < 40; ++y) {
        if (fb[static_cast<std::size_t>(y * FB_WIDTH + x)] != bg) ++lit_rows;
    }
    EXPECT_EQ(lit_rows, 5 + 8);
}

TEST(AtariHardwareTest, AnticPlayfieldDmaLeavesCycles105To113ToCpu) {
    // Wide text mode: playfield DMA ends before cycle 105, so code that follows a WSYNC gets
    // cycles 105-113 (DLI chains that rewrite VDSLST right after WSYNC depend on it).
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    std::vector<u8> dl;
    dl.push_back(0x42); dl.push_back(0x00); dl.push_back(0x30);
    for (int i = 0; i < 20; ++i) dl.push_back(0x02);
    dl.push_back(0x41); dl.push_back(0x00); dl.push_back(0x10);
    for (std::size_t i = 0; i < dl.size(); ++i) sys.bus().ramByte(static_cast<u16>(0x1000 + i)) = dl[i];
    sys.bus().ramByte(0x2000) = 0x4C; sys.bus().ramByte(0x2001) = 0x00; sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);
    sys.antic().write(0xD402, 0x00);
    sys.antic().write(0xD403, 0x10);
    sys.antic().write(0xD400, 0x23);  // wide playfield, DL DMA
    sys.runFrame();
    sys.runFrame();

    while (!(sys.antic().scanline() == 40 && sys.antic().cycle() == 0)) sys.tickCycle();
    int halted_before_105 = 0;
    for (int c = 0; c < CYCLES_PER_SCANLINE; ++c) {
        const int cyc = sys.antic().cycle();
        sys.tickCycle();
        if (!sys.cpu().isHalted()) continue;
        if (cyc >= 105) {
            ADD_FAILURE() << "CPU halted by DMA on cycle " << cyc;
        } else if (cyc >= 10) {
            ++halted_before_105;
        }
    }
    EXPECT_GT(halted_before_105, 40);
}

TEST(AtariHardwareTest, XexLongInitRunsAsNormalEmulationAndLoadingResumes) {
    // An INIT routine that runs for ~400 frames (an intro) must not be cut short: the
    // loader resumes with the next segment only when it returns, while frames keep running.
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    std::vector<u8> xex = {
        0xFF, 0xFF,
        // $2000: LDY #2 / LDX #200 / wait VCOUNT=0 / wait VCOUNT!=0 / DEX,BNE / DEY,BNE /
        //        LDA #$5A / STA $80 / RTS
        0x00, 0x20, 0x19, 0x20,
        0xA0, 0x02,             // 2000 LDY #$02
        0xA2, 0xC8,             // 2002 LDX #$C8
        0xAD, 0x0B, 0xD4,       // 2004 LDA VCOUNT
        0xD0, 0xFB,             // 2007 BNE $2004
        0xAD, 0x0B, 0xD4,       // 2009 LDA VCOUNT
        0xF0, 0xFB,             // 200C BEQ $2009
        0xCA,                   // 200E DEX
        0xD0, 0xF3,             // 200F BNE $2004
        0x88,                   // 2011 DEY
        0xD0, 0xEE,             // 2012 BNE $2002
        0xA9, 0x5A,             // 2014 LDA #$5A
        0x85, 0x80,             // 2016 STA $80
        0x60,                   // 2018 RTS
        0xEA,                   // 2019 (pad)
        0xE2, 0x02, 0xE3, 0x02, 0x00, 0x20,                   // INITAD = $2000
        0x00, 0x30, 0x06, 0x30,                               // $3000: main program
        0xA9, 0x99, 0x85, 0x81, 0x4C, 0x04, 0x30,             // LDA #$99 / STA $81 / JMP *
        0xE0, 0x02, 0xE1, 0x02, 0x00, 0x30                    // RUNAD = $3000
    };
    ASSERT_TRUE(sys.loadXexBytes(xex));
    EXPECT_EQ(sys.bus().ramByte(0x3000), 0x00);   // next segment not loaded yet
    for (int f = 0; f < 300; ++f) sys.runFrame();
    EXPECT_EQ(sys.bus().ramByte(0x0080), 0x00);   // INIT still running (no 10M-cycle cut-off)
    EXPECT_EQ(sys.bus().ramByte(0x3000), 0x00);
    for (int f = 0; f < 150; ++f) sys.runFrame();
    EXPECT_EQ(sys.bus().ramByte(0x0080), 0x5A);   // INIT completed
    EXPECT_EQ(sys.bus().ramByte(0x3000), 0xA9);   // loading resumed
    EXPECT_EQ(sys.bus().ramByte(0x0081), 0x99);   // RUNAD program is running
}

TEST(AtariHardwareTest, BootOptionKeyHeldOnlyWithBasicRomAndReleased) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = false;
    cfg.basic_enabled = false;
    ASSERT_TRUE(sys.initialize(cfg));
    EXPECT_NE(sys.gtia().read(0xD01F) & 0x04, 0);  // no BASIC ROM: Option not held

    ASSERT_TRUE(sys.bus().loadBasicRom(std::vector<u8>(8192, 0x60)));
    sys.reset(true);
    EXPECT_EQ(sys.gtia().read(0xD01F) & 0x04, 0);  // held during cold start
    for (int f = 0; f < 40; ++f) sys.runFrame();
    EXPECT_NE(sys.gtia().read(0xD01F) & 0x04, 0);  // released afterwards
}
