#include <gtest/gtest.h>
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
#include <cstdio>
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
