#include <gtest/gtest.h>
#include "core/system/atari_system.hpp"

using namespace atari;

namespace {

void writeBcb(VbxeCore& vbxe, u32 bcb_adr,
              u32 src_adr, i16 src_sy, i8 src_sx,
              u32 dst_adr, i16 dst_sy, i8 dst_sx,
              u16 width_bytes, u16 height_lines,
              u8 and_mask, u8 xor_mask, u8 col_mask,
              u8 zoom, u8 pattern, u8 control) {
    u16 w = static_cast<u16>(width_bytes - 1);
    u8 h = static_cast<u8>(height_lines - 1);
    const u8 raw[21] = {
        static_cast<u8>(src_adr & 0xFF),
        static_cast<u8>((src_adr >> 8) & 0xFF),
        static_cast<u8>((src_adr >> 16) & 0x07),
        static_cast<u8>(src_sy & 0xFF),
        static_cast<u8>((src_sy >> 8) & 0xFF),
        static_cast<u8>(src_sx),
        static_cast<u8>(dst_adr & 0xFF),
        static_cast<u8>((dst_adr >> 8) & 0xFF),
        static_cast<u8>((dst_adr >> 16) & 0x07),
        static_cast<u8>(dst_sy & 0xFF),
        static_cast<u8>((dst_sy >> 8) & 0xFF),
        static_cast<u8>(dst_sx),
        static_cast<u8>(w & 0xFF),
        static_cast<u8>((w >> 8) & 0x01),
        h,
        and_mask,
        xor_mask,
        col_mask,
        zoom,
        pattern,
        control
    };
    for (u32 i = 0; i < 21; ++i) {
        vbxe.writeVram(bcb_adr + i, raw[i]);
    }
}

} // namespace

TEST(VbxeTest, CoreDetectionAndBaseAddresses) {
    // FX 1.26 at $D640 (non-RAMBO)
    {
        AtariSystem sys;
        SystemConfig cfg;
        cfg.vbxe_enabled = true;
        cfg.vbxe_version = VbxeVersion::FX_1_26;
        cfg.vbxe_base = VbxeBase::D640;
        cfg.vbxe_rambo_core = false;
        ASSERT_TRUE(sys.initialize(cfg));

        EXPECT_EQ(sys.bus().cpuRead(0xD640), 0x10);
        EXPECT_EQ(sys.bus().cpuRead(0xD641), 0x26);
        EXPECT_EQ(sys.bus().cpuRead(0xD740), 0xFF); // Not mapped at $D740
        EXPECT_EQ(sys.bus().cpuRead(0xD644), 0xFF); // Write-only reg returns $FF
    }

    // FX 1.24 at $D740 with RAMBO A-core
    {
        AtariSystem sys;
        SystemConfig cfg;
        cfg.vbxe_enabled = true;
        cfg.vbxe_version = VbxeVersion::FX_1_24;
        cfg.vbxe_base = VbxeBase::D740;
        cfg.vbxe_rambo_core = true;
        ASSERT_TRUE(sys.initialize(cfg));

        EXPECT_EQ(sys.bus().cpuRead(0xD740), 0x10);
        EXPECT_EQ(sys.bus().cpuRead(0xD741), 0xA4); // $24 | $80 (RAMBO)
    }
}

TEST(VbxeTest, MemacABAndRamboPriority) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    cfg.vbxe_base = VbxeBase::D640;
    cfg.vbxe_rambo_core = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Base RAM at $4000 = $11
    sys.bus().cpuWrite(0x4000, 0x11);

    // Enable RAMBO bank 0 via PORTB (bit4=0, bits 2,3,5,6=0 -> $83)
    // Maps to VBXE VRAM $40000
    sys.pia().write(0xD301, 0x83);
    sys.bus().cpuWrite(0x4000, 0x55);
    EXPECT_EQ(sys.vbxe().readVram(0x40000), 0x55);

    // Enable MEMAC B for CPU only at bank 2 (VRAM $08000) -> overrides RAMBO at $4000
    sys.bus().cpuWrite(0xD65D, 0x82); // CPU=1, ANTIC=0, bank=2
    sys.bus().cpuWrite(0x4000, 0x77);
    EXPECT_EQ(sys.vbxe().readVram(0x08000), 0x77);
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::CPU), 0x77);
    // ANTIC does NOT have MEMAC B enabled -> still sees RAMBO ($55)
    EXPECT_EQ(sys.bus().read(0x4000, BusMaster::ANTIC), 0x55);

    // Enable MEMAC A (8 KB window at $4000, CPU=1, ANTIC=1, bank 6 -> 6 * 4KB = $06000)
    // MEMAC A has higher priority than MEMAC B!
    sys.bus().cpuWrite(0xD65E, 0x4D); // base=$4000, CPU=1(8), ANTIC=1(4), size=8KB(1) -> 0x4D
    sys.bus().cpuWrite(0xD65F, 0x86); // MGE=1, bank=6 (8KB aligned: bit0 ignored -> 6 & ~1 = 6 -> $06000)
    sys.bus().cpuWrite(0x4123, 0x99);
    EXPECT_EQ(sys.vbxe().readVram(0x06123), 0x99);
    EXPECT_EQ(sys.bus().read(0x4123, BusMaster::ANTIC), 0x99);
}

TEST(VbxeTest, Palettes7BitDacAndAutoIncrement) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    sys.bus().cpuWrite(0xD645, 2);    // PSEL = 2
    sys.bus().cpuWrite(0xD644, 0xFE); // CSEL = $FE

    // Write color $FE: R=$FE, G=$80, B=$00
    sys.bus().cpuWrite(0xD646, 0xFE);
    sys.bus().cpuWrite(0xD647, 0x80);
    sys.bus().cpuWrite(0xD648, 0x00); // auto-inc CSEL -> $FF

    // Write color $FF: R=$00, G=$FE, B=$FE
    sys.bus().cpuWrite(0xD646, 0x00);
    sys.bus().cpuWrite(0xD647, 0xFE);
    sys.bus().cpuWrite(0xD648, 0xFE); // auto-inc wraps CSEL -> $00

    // Write color $00: R=$20, G=$40, B=$60
    sys.bus().cpuWrite(0xD646, 0x20);
    sys.bus().cpuWrite(0xD647, 0x40);
    sys.bus().cpuWrite(0xD648, 0x60);

    EXPECT_EQ(sys.vbxe().paletteColor(2, 0xFE), 0xFFFF8100u);
    EXPECT_EQ(sys.vbxe().paletteColor(2, 0xFF), 0xFF00FFFFu);
    EXPECT_EQ(sys.vbxe().paletteColor(2, 0x00), 0xFF204060u);
}

TEST(VbxeTest, XdlOverlayModesAndGtiaPriorityAndCollisions) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Setup Palette 1: color $01 = pure Red, color $25 = pure Green, color $0F = pure Blue
    sys.bus().cpuWrite(0xD645, 1);
    sys.bus().cpuWrite(0xD644, 0x01);
    sys.bus().cpuWrite(0xD646, 0xFE); sys.bus().cpuWrite(0xD647, 0x00); sys.bus().cpuWrite(0xD648, 0x00);
    sys.bus().cpuWrite(0xD644, 0x25);
    sys.bus().cpuWrite(0xD646, 0x00); sys.bus().cpuWrite(0xD647, 0xFE); sys.bus().cpuWrite(0xD648, 0x00);
    sys.bus().cpuWrite(0xD644, 0x0F);
    sys.bus().cpuWrite(0xD646, 0x00); sys.bus().cpuWrite(0xD647, 0x00); sys.bus().cpuWrite(0xD648, 0xFE);

    // XDL at VRAM $0000:
    // Line 0 (scanline 8): SR 320px Normal, OV_PAL=1, OV_PRI=$FE (PM0 beats Overlay, Overlay beats PM1-3/PF0-3)
    // Line 1 (scanline 9): HR 640px Normal, OV_PAL=1, OV_PRI=$FF, XDLC_END
    const u8 xdl[] = {
        // Entry 0: GMON($02) | OVADR($40) | OVATT($0800) = $0842
        0x42, 0x08,
        0x00, 0x10, 0x00, 0x40, 0x01, // OVADR=$1000, step=320
        0x11, 0xFE,                   // Normal(1), OV_PAL=1, OV_PRI=$FE (PM0 in front of Overlay!)
        // Entry 1: GMON($02) | OVADR($40) | OVATT($0800) | HR($1000) | END($8000) = $9842
        0x42, 0x98,
        0x00, 0x20, 0x00, 0x40, 0x01, // OVADR=$2000, step=320
        0x11, 0xFF                    // Normal(1), OV_PAL=1, OV_PRI=$FF
    };
    for (std::size_t i = 0; i < sizeof(xdl); ++i) sys.vbxe().writeVram(i, xdl[i]);

    // SR line 0 pixels: x=0 -> $01 (Red), x=1 -> $25 (Green), x=2 -> $00 (Transparent), x=3 -> $0F
    sys.vbxe().writeVram(0x1000, 0x01);
    sys.vbxe().writeVram(0x1001, 0x25);
    sys.vbxe().writeVram(0x1002, 0x00);
    sys.vbxe().writeVram(0x1003, 0x0F);

    // HR line 1 byte 0: high nibble $1 (Red), low nibble $0 (transparent)
    sys.vbxe().writeVram(0x2000, 0x10);

    // Put GTIA Player 0 at HPOSP0 = 48 (left edge of Normal playfield -> FB x = 64..95)
    sys.gtia().write(0xD000, 48);
    sys.gtia().write(0xD00D, 0x80); // Only leftmost color clock (cc=48 -> FB x=64..67 -> SR x=0..1!)
    sys.gtia().write(0xD012, 0x0E); // COLPM0 = white in Palette 0
    sys.gtia().write(0xD01A, 0x00); // COLBK = black

    // Enable collision detection for overlay color group 1 ($20..$3F -> COLMASK bit 1 = $02)
    sys.bus().cpuWrite(0xD649, 0x02);
    sys.bus().cpuWrite(0xD64A, 0x00); // COLCLR

    // Enable XDL + TRANS15 ($01 | $08 = $09)
    sys.bus().cpuWrite(0xD641, 0x00);
    sys.bus().cpuWrite(0xD642, 0x00);
    sys.bus().cpuWrite(0xD643, 0x00);
    sys.bus().cpuWrite(0xD640, 0x09);

    // Keep CPU idle
    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    sys.runFrame();

    const auto& fb = sys.framebuffer();
    // Row 0 (scanline 8), Normal starts at FB x=64:
    // x=64..67 is covered by PM0 (cc=48), and OV_PRI bit 0 = 0 -> PM0 beats Overlay!
    EXPECT_EQ(fb[0 * FB_WIDTH + 64], sys.vbxe().paletteColor(0, 0x0E));
    // And SR x=1 (FB x=66..67) had Overlay color $25 colliding with PM0 -> COLDETECT bit 0 set!
    EXPECT_NE(sys.bus().cpuRead(0xD64A) & 0x01, 0);
    // SR x=3 (FB x=70) had color $0F with TRANS15=1 -> transparent -> shows COLBK (black)
    EXPECT_EQ(fb[0 * FB_WIDTH + 70], sys.vbxe().paletteColor(0, 0x00));

    // Row 1 (scanline 9): HR mode, OV_PRI=$FF (Overlay beats PM0)
    // Byte 0 = $10 -> FB x=64 is color $1 (Red), FB x=65 is color $0 (transparent -> PM0 white!)
    EXPECT_EQ(fb[1 * FB_WIDTH + 64], 0xFFFF0000u);
    EXPECT_EQ(fb[1 * FB_WIDTH + 65], sys.vbxe().paletteColor(0, 0x0E));
}

TEST(VbxeTest, BlitterAllSevenModesZoomPatternCollisionChainAndIrq) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    auto& vbxe = sys.vbxe();
    vbxe.reset();

    // Prepare source bytes at $01000: { $00, $12, $30, $0F }
    vbxe.writeVram(0x01000, 0x00);
    vbxe.writeVram(0x01001, 0x12);
    vbxe.writeVram(0x01002, 0x30);
    vbxe.writeVram(0x01003, 0x0F);

    // Prepare destination bytes at $02000: { $AA, $05, $21, $44 }
    vbxe.writeVram(0x02000, 0xAA);
    vbxe.writeVram(0x02001, 0x05);
    vbxe.writeVram(0x02002, 0x21);
    vbxe.writeVram(0x02003, 0x44);

    // Chain 2 BCBs at $00500:
    // BCB 0: Mode 1 (Transparent copy) 4x1 from $01000 -> $02000, col_mask=$FF, NEXT=1
    writeBcb(vbxe, 0x00500,
             0x01000, 4, 1,
             0x02000, 4, 1,
             4, 1,
             0xFF, 0x00, 0xFF,
             0x00, 0x00, 0x09); // mode=1 | NEXT($08)

    // BCB 1: Mode 0 Constant Fill ($and=0, $xor=$7E) with Zoom 2x2 (zoom=$11) -> 2x1 src becomes 4x2 dst at $03000
    writeBcb(vbxe, 0x00500 + 21,
             0x00000, 0, 0,
             0x03000, 8, 1,
             2, 1,
             0x00, 0x7E, 0x00,
             0x11, 0x00, 0x00); // zoom_x=2, zoom_y=2, mode=0, NEXT=0

    // Enable Blitter IRQ and start blitter at $00500
    sys.bus().cpuWrite(0xD654, 0x01); // IRQ_CONTROL = enable
    sys.bus().cpuWrite(0xD650, 0x00);
    sys.bus().cpuWrite(0xD651, 0x05);
    sys.bus().cpuWrite(0xD652, 0x00);
    sys.bus().cpuWrite(0xD653, 0x01); // BLITTER_START

    EXPECT_NE(sys.bus().cpuRead(0xD653), 0x00); // Must report BUSY right after start!

    // Advance enough CPU cycles for 14 MHz blitter to finish both BCBs
    for (int i = 0; i < 64; ++i) {
        vbxe.tickCpuCycle();
    }

    EXPECT_EQ(sys.bus().cpuRead(0xD653), 0x00); // IDLE
    EXPECT_EQ(sys.bus().cpuRead(0xD654), 0x01); // IRQ_STATUS pending!
    EXPECT_TRUE(vbxe.irqActive());

    // Verify BCB 0 (Mode 1 transparent copy): byte 0 ($00) skipped ($AA preserved), bytes 1..3 overwritten
    EXPECT_EQ(vbxe.readVram(0x02000), 0xAA);
    EXPECT_EQ(vbxe.readVram(0x02001), 0x12);
    EXPECT_EQ(vbxe.readVram(0x02002), 0x30);
    EXPECT_EQ(vbxe.readVram(0x02003), 0x0F);
    // Last colliding destination byte overwritten was $44
    EXPECT_EQ(sys.bus().cpuRead(0xD650), 0x44);

    // Verify BCB 1 (Zoom 2x2 constant fill $7E into 2 rows of 4 bytes at $03000 and $03008)
    for (int r = 0; r < 2; ++r) {
        for (int x = 0; x < 4; ++x) {
            EXPECT_EQ(vbxe.readVram(0x03000 + r * 8 + x), 0x7E);
        }
        EXPECT_EQ(vbxe.readVram(0x03000 + r * 8 + 4), 0x00);
    }

    // Acknowledge IRQ via IRQ_CONTROL write
    sys.bus().cpuWrite(0xD654, 0x00);
    EXPECT_FALSE(vbxe.irqActive());

    // Test Mode 6 (HR 4-bit nibble transparent copy) + Modes 2/3/4/5
    vbxe.writeVram(0x04000, 0xA0); // High nibble=$A, Low nibble=$0 (transparent)
    vbxe.writeVram(0x04001, 0x05); // High nibble=$0 (transparent), Low nibble=$5
    vbxe.writeVram(0x04100, 0x12);
    vbxe.writeVram(0x04101, 0x34);

    writeBcb(vbxe, 0x00600,
             0x04000, 2, 1,
             0x04100, 2, 1,
             2, 1,
             0xFF, 0x00, 0x0F,
             0x00, 0x00, 0x06); // Mode 6 HR
    sys.bus().cpuWrite(0xD650, 0x00);
    sys.bus().cpuWrite(0xD651, 0x06);
    sys.bus().cpuWrite(0xD652, 0x00);
    sys.bus().cpuWrite(0xD653, 0x01);
    for (int i = 0; i < 32; ++i) vbxe.tickCpuCycle();

    EXPECT_EQ(vbxe.readVram(0x04100), 0xA2); // High=$A replaced, Low=$2 preserved
    EXPECT_EQ(vbxe.readVram(0x04101), 0x35); // High=$3 preserved, Low=$5 replaced

    // Test Modes 2 (Add), 3 (OR), 4 (AND), 5 (XOR)
    const u8 modes[4] = { 2, 3, 4, 5 };
    const u8 expected[4] = {
        static_cast<u8>(0x20 + 0x15), // Add = $35
        static_cast<u8>(0x20 | 0x15), // OR  = $35
        static_cast<u8>(0x20 & 0x15), // AND = $00
        static_cast<u8>(0x20 ^ 0x15)  // XOR = $35
    };
    for (int i = 0; i < 4; ++i) {
        vbxe.writeVram(0x05000, 0x15);
        vbxe.writeVram(0x05100, 0x20);
        writeBcb(vbxe, 0x00700, 0x05000, 1, 1, 0x05100, 1, 1, 1, 1, 0xFF, 0x00, 0x00, 0x00, 0x00, modes[i]);
        sys.bus().cpuWrite(0xD650, 0x00);
        sys.bus().cpuWrite(0xD651, 0x07);
        sys.bus().cpuWrite(0xD652, 0x00);
        sys.bus().cpuWrite(0xD653, 0x01);
        for (int c = 0; c < 16; ++c) vbxe.tickCpuCycle();
        EXPECT_EQ(vbxe.readVram(0x05100), expected[i]);
    }
}

TEST(VbxeTest, TextModeAndAttributeMapCattCollision) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));
    sys.vbxe().reset();

    // Palette 2: color $05 = Cyan ($00FFFF), color $85 = Yellow ($FFFF00)
    sys.bus().cpuWrite(0xD645, 2);
    sys.bus().cpuWrite(0xD644, 0x05);
    sys.bus().cpuWrite(0xD646, 0x00); sys.bus().cpuWrite(0xD647, 0xFE); sys.bus().cpuWrite(0xD648, 0xFE);
    sys.bus().cpuWrite(0xD644, 0x85);
    sys.bus().cpuWrite(0xD646, 0xFE); sys.bus().cpuWrite(0xD647, 0xFE); sys.bus().cpuWrite(0xD648, 0x00);

    // Put font glyph for char 'A' ($41) at CHBASE=$04 (VRAM $02000 + $41*8): row 0 = $80 (leftmost pixel ON)
    sys.vbxe().writeVram(0x02000 + 0x41 * 8 + 0, 0x80);

    // Text buffer at VRAM $01000: char 'A', attr = $85 (bit7=1 -> opaque bg $85, fg $05)
    sys.vbxe().writeVram(0x01000, 0x41);
    sys.vbxe().writeVram(0x01001, 0x85);

    // Attribute Map at VRAM $03000 (cell 0): PF0=$10, PF1=$20, PF2=$30,
    // CTRL = PF_PAL(0)<<6 | OV_PAL(2)<<4 | CATT(1)<<3 | PSEL(1) = $29
    sys.vbxe().writeVram(0x03000, 0x10);
    sys.vbxe().writeVram(0x03001, 0x20);
    sys.vbxe().writeVram(0x03002, 0x30);
    sys.vbxe().writeVram(0x03003, 0x29);

    // Priority register P1 = $FF (Overlay over everything)
    sys.bus().cpuWrite(0xD656, 0xFF);
    // COLMASK bit 0 = $01 (matches color $05 in range 0..31)
    sys.bus().cpuWrite(0xD649, 0x01);
    sys.bus().cpuWrite(0xD64A, 0x00); // COLCLR

    // XDL at $0000: TMON($01) | MAPON($08) | OVADR($40) | CHBASE($0100) | MAPADR($0200) | END($8000) = $8349
    const u8 xdl[] = {
        0x49, 0x83,
        0x00, 0x10, 0x00, 0xA0, 0x00, // OVADR=$1000, step=160
        0x04,                         // CHBASE=$04 ($02000)
        0x00, 0x30, 0x00, 0xA0, 0x00  // MAPADR=$3000, step=160
    };
    for (std::size_t i = 0; i < sizeof(xdl); ++i) sys.vbxe().writeVram(i, xdl[i]);

    sys.bus().cpuWrite(0xD641, 0x00);
    sys.bus().cpuWrite(0xD642, 0x00);
    sys.bus().cpuWrite(0xD643, 0x00);
    sys.bus().cpuWrite(0xD640, 0x01); // XDL_ENABLED

    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    sys.runFrame();

    const auto& fb = sys.framebuffer();
    // Row 0, Normal starts at FB x=64:
    // Pixel 0 (glyph bit 7 = 1) -> fg $05 in Palette 2 = Cyan ($FF00FFFF)
    // Pixel 1 (glyph bit 6 = 0) -> bg $85 in Palette 2 = Yellow ($FFFFFF00)
    EXPECT_EQ(fb[0 * FB_WIDTH + 64], 0xFF00FFFFu);
    EXPECT_EQ(fb[0 * FB_WIDTH + 65], 0xFFFFFF00u);
    // Attribute map cell 0 had CATT=1 -> COLDETECT bit 7 must be set!
    EXPECT_NE(sys.bus().cpuRead(0xD64A) & 0x80, 0);
}

#include "core/debug/vbxe_inspector.hpp"

TEST(VbxeTest, BlitterPatternAndNegativeSteps) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));
    auto& vbxe = sys.vbxe();
    vbxe.reset();

    // 1. Pattern mode: repeat 3-byte pattern { $11, $22, $33 } across 9 bytes at $02000
    vbxe.writeVram(0x01000, 0x11);
    vbxe.writeVram(0x01001, 0x22);
    vbxe.writeVram(0x01002, 0x33);

    writeBcb(vbxe, 0x00100,
             0x01000, 0, 1,
             0x02000, 0, 1,
             9, 1,
             0xFF, 0x00, 0x00,
             0x00, 0x82, 0x00); // pattern_en=1, pattern_w=3 (2+1), mode=0
    sys.bus().cpuWrite(0xD650, 0x00);
    sys.bus().cpuWrite(0xD651, 0x01);
    sys.bus().cpuWrite(0xD652, 0x00);
    sys.bus().cpuWrite(0xD653, 0x01);
    for (int i = 0; i < 32; ++i) vbxe.tickCpuCycle();

    const u8 exp_pat[9] = { 0x11, 0x22, 0x33, 0x11, 0x22, 0x33, 0x11, 0x22, 0x33 };
    for (int i = 0; i < 9; ++i) {
        EXPECT_EQ(vbxe.readVram(0x02000 + i), exp_pat[i]);
    }

    // 2. Negative step X (-1) and negative step Y (-16): horizontal flip + bottom-up copy
    // Source 3x2 at $03000..$03002 (row0: A,B,C) and $03010..$03012 (row1: D,E,F)
    vbxe.writeVram(0x03000, 'A'); vbxe.writeVram(0x03001, 'B'); vbxe.writeVram(0x03002, 'C');
    vbxe.writeVram(0x03010, 'D'); vbxe.writeVram(0x03011, 'E'); vbxe.writeVram(0x03012, 'F');

    // Start src at $03002 (step_x=-1, step_y=+16), dst at $04010 (step_x=+1, step_y=-16)
    writeBcb(vbxe, 0x00200,
             0x03002, 16, -1,
             0x04010, -16, 1,
             3, 2,
             0xFF, 0x00, 0x00,
             0x00, 0x00, 0x00);
    sys.bus().cpuWrite(0xD650, 0x00);
    sys.bus().cpuWrite(0xD651, 0x02);
    sys.bus().cpuWrite(0xD652, 0x00);
    sys.bus().cpuWrite(0xD653, 0x01);
    for (int i = 0; i < 32; ++i) vbxe.tickCpuCycle();

    // Row 0 of src (C,B,A) -> dst $04010; Row 1 of src (F,E,D) -> dst $04000
    EXPECT_EQ(vbxe.readVram(0x04010), 'C');
    EXPECT_EQ(vbxe.readVram(0x04011), 'B');
    EXPECT_EQ(vbxe.readVram(0x04012), 'A');
    EXPECT_EQ(vbxe.readVram(0x04000), 'F');
    EXPECT_EQ(vbxe.readVram(0x04001), 'E');
    EXPECT_EQ(vbxe.readVram(0x04002), 'D');
}

TEST(VbxeTest, VbxeXdlAndBcbInspectorDecoders) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));

    // Built-in demo installs a 1-entry XDL at $00000
    auto xdl = decodeVbxeXdl(sys.vbxe());
    ASSERT_EQ(xdl.size(), 1u);
    EXPECT_TRUE(xdl[0].is_end);
    EXPECT_EQ(xdl[0].repeat_lines, 240);

    // Setup a 2-BCB chain at $00400 and verify decoder
    writeBcb(sys.vbxe(), 0x00400, 0x01000, 320, 1, 0x02000, 320, 1, 16, 8, 0xFF, 0, 0, 0, 0, 0x09);
    writeBcb(sys.vbxe(), 0x00415, 0x03000, 320, 1, 0x04000, 320, 1, 32, 4, 0xFF, 0, 0, 0, 0, 0x06);
    sys.bus().cpuWrite(0xD650, 0x00);
    sys.bus().cpuWrite(0xD651, 0x04);
    sys.bus().cpuWrite(0xD652, 0x00);

    auto bcbs = decodeVbxeBcbList(sys.vbxe());
    ASSERT_EQ(bcbs.size(), 2u);
    EXPECT_EQ(bcbs[0].mode_name, "TRANS");
    EXPECT_TRUE(bcbs[0].has_next);
    EXPECT_EQ(bcbs[0].width, 16);
    EXPECT_EQ(bcbs[0].height, 8);
    EXPECT_EQ(bcbs[1].mode_name, "HR4");
    EXPECT_FALSE(bcbs[1].has_next);
}

TEST(VbxeTest, AttributeMapResBitSwap) {
    AtariSystem sys;
    SystemConfig cfg;
    cfg.vbxe_enabled = true;
    ASSERT_TRUE(sys.initialize(cfg));
    sys.vbxe().reset();

    // Palette 1: $10=Red, $20=Green, $30=Blue, $40=Magenta
    sys.bus().cpuWrite(0xD645, 1);
    sys.bus().cpuWrite(0xD644, 0x10);
    sys.bus().cpuWrite(0xD646, 0xFE); sys.bus().cpuWrite(0xD647, 0x00); sys.bus().cpuWrite(0xD648, 0x00);
    sys.bus().cpuWrite(0xD644, 0x20);
    sys.bus().cpuWrite(0xD646, 0x00); sys.bus().cpuWrite(0xD647, 0xFE); sys.bus().cpuWrite(0xD648, 0x00);
    sys.bus().cpuWrite(0xD644, 0x30);
    sys.bus().cpuWrite(0xD646, 0x00); sys.bus().cpuWrite(0xD647, 0x00); sys.bus().cpuWrite(0xD648, 0xFE);
    sys.bus().cpuWrite(0xD644, 0x40);
    sys.bus().cpuWrite(0xD646, 0xFE); sys.bus().cpuWrite(0xD647, 0x00); sys.bus().cpuWrite(0xD648, 0xFE);

    // ANTIC Display List at $1000:
    //   Line 0 (scanline 8): Mode F (HiRes) LMS $3000
    //   Line 1 (scanline 9): Mode E (CCR 4-color) LMS $3100
    //   JVB $1000
    const u8 dl[] = {
        0x4F, 0x00, 0x30,
        0x4E, 0x00, 0x31,
        0x41, 0x00, 0x10
    };
    for (std::size_t i = 0; i < sizeof(dl); ++i) sys.bus().ramByte(0x1000 + i) = dl[i];

    // Mode F byte 0 at $3000 = 0b00_01_10_11 ($1B):
    //   cc 48 (FB x=64..67): AN=4 (pair 00) -> PF0 ($10 Red)
    //   cc 49 (FB x=68..71): AN=5 (pair 01) -> PF1 ($20 Green)
    //   cc 50 (FB x=72..75): AN=6 (pair 10) -> PF2 ($30 Blue)
    //   cc 51 (FB x=76..79): AN=7 (pair 11) -> COLPF3 ($40 Magenta)
    sys.bus().ramByte(0x3000) = 0x1B;

    // Mode E byte 0 at $3100 = 0b10_01_00_00 ($90):
    //   cc 48: bits 10 -> AN=5 (pair 01) -> locally HiRes: left OFF (PF2=$30 Blue), right ON (PF1=$20 Green)
    //   cc 49: bits 01 -> AN=4 (pair 00) -> locally HiRes: both OFF (PF2=$30 Blue)
    sys.bus().ramByte(0x3100) = 0x90;

    sys.antic().write(0xD402, 0x00);
    sys.antic().write(0xD403, 0x10);
    sys.antic().write(0xD400, 0x22); // DMACTL: DL + Normal PF
    sys.gtia().write(0xD019, 0x40);  // COLPF3 = $40 (Magenta in Palette 1)
    sys.gtia().write(0xD01A, 0x00);  // COLBK = $00

    // Attribute Map at VRAM $03000 (step 160, cell height = 1 scanline via MAPATT):
    // Both row 0 ($03000) and row 1 ($030A0) cell 0 have:
    //   PF0=$10, PF1=$20, PF2=$30, CTRL = PF_PAL(1)<<6 | RES(1)<<2 = $44
    for (u32 row_base : { 0x03000u, 0x030A0u }) {
        sys.vbxe().writeVram(row_base + 0, 0x10);
        sys.vbxe().writeVram(row_base + 1, 0x20);
        sys.vbxe().writeVram(row_base + 2, 0x30);
        sys.vbxe().writeVram(row_base + 3, 0x44); // PF_PAL=1, RES=1
    }

    // XDL at $0000: MAPON($08) | MAPADR($0200) | MAPPAR($0400) | END($8000) = $8608
    // MAPPAR: hscrl=0, vscrl=0, width=8 SR px (field=7), height=1 scanline (field=0)
    const u8 xdl[] = {
        0x08, 0x86,
        0x00, 0x30, 0x00, 0xA0, 0x00, // MAPADR=$3000, step=160
        0x00, 0x00, 0x07, 0x00        // hscrl=0, vscrl=0, width=8 SR px (16 HR px), height=1 scanline
    };
    for (std::size_t i = 0; i < sizeof(xdl); ++i) sys.vbxe().writeVram(i, xdl[i]);

    sys.bus().cpuWrite(0xD641, 0x00);
    sys.bus().cpuWrite(0xD642, 0x00);
    sys.bus().cpuWrite(0xD643, 0x00);
    sys.bus().cpuWrite(0xD640, 0x03); // XDL_ENABLED | XCOLOR

    sys.bus().ramByte(0x2000) = 0x4C;
    sys.bus().ramByte(0x2001) = 0x00;
    sys.bus().ramByte(0x2002) = 0x20;
    sys.cpu().setPC(0x2000);

    sys.runFrame();

    const auto& fb = sys.framebuffer();
    // Row 0 (Mode F locally swapped to CCR):
    EXPECT_EQ(fb[0 * FB_WIDTH + 64], 0xFFFF0000u); // cc 48 (AN=4 -> PF0 Red)
    EXPECT_EQ(fb[0 * FB_WIDTH + 68], 0xFF00FF00u); // cc 49 (AN=5 -> PF1 Green)
    EXPECT_EQ(fb[0 * FB_WIDTH + 72], 0xFF0000FFu); // cc 50 (AN=6 -> PF2 Blue)
    EXPECT_EQ(fb[0 * FB_WIDTH + 76], 0xFFFF00FFu); // cc 51 (AN=7 -> COLPF3 Magenta)

    // Row 1 (Mode E locally swapped to HiRes):
    // cc 48 has AN=5 (pair 01): left half (fx=64..65) OFF -> PF2 Blue, right half (fx=66..67) ON -> PF1 Green!
    EXPECT_EQ(fb[1 * FB_WIDTH + 64], 0xFF0000FFu);
    EXPECT_EQ(fb[1 * FB_WIDTH + 66], 0xFF00FF00u);
    // cc 49 has AN=4 (pair 00): both halves OFF -> PF2 Blue
    EXPECT_EQ(fb[1 * FB_WIDTH + 68], 0xFF0000FFu);
    EXPECT_EQ(fb[1 * FB_WIDTH + 70], 0xFF0000FFu);
}

