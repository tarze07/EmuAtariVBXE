#pragma once

#include <array>
#include <vector>
#include "core/types.hpp"
#include "core/cpu/mos6502.hpp"

namespace atari {

class Antic;
class Gtia;
class Pokey;
class Pia6520;
class VbxeCore;
class Cartridge;
class Covox;
class RTime8;

// Atari XL/XE 64 KB address bus + PORTB MMU + extended RAM (130XE/RAMBO) + Cartridge + VBXE MEMAC A/B + Covox + R-Time 8.
class MemoryBus : public CpuBus {
public:
    MemoryBus();

    void attachDevices(Antic* antic, Gtia* gtia, Pokey* pokey, Pia6520* pia, VbxeCore* vbxe,
                       Pokey* pokey_right = nullptr, Cartridge* cart = nullptr,
                       Covox* covox = nullptr, RTime8* rtime8 = nullptr);
    void configure(const SystemConfig& cfg);
    void reset();

    // ROM loading
    bool loadOsRom(const std::vector<u8>& data);    // 16 KB ($C000-$FFFF)
    bool loadBasicRom(const std::vector<u8>& data); //  8 KB ($A000-$BFFF)
    void installMinimalStubRom();                   // Fallback minimal ROM if none supplied

    // CpuBus interface
    u8 cpuRead(u16 addr) override;
    void cpuWrite(u16 addr, u8 val) override;

    // Master-aware access (CPU vs ANTIC — essential for 130XE & VBXE MEMAC A/B)
    u8 read(u16 addr, BusMaster master);
    void write(u16 addr, u8 val, BusMaster master);

    // Direct RAM access (for XEX loader, tests, debugging)
    u8& ramByte(u16 addr) { return base_ram_[addr]; }
    const u8* baseRam() const { return base_ram_.data(); }
    u8* baseRam() { return base_ram_.data(); }
    bool hasOsRom() const { return os_rom_loaded_; }
    bool hasBasicRom() const { return basic_rom_loaded_; }

    // Memory watchpoints (bit 0 = Read, bit 1 = Write)
    static constexpr u8 WATCH_READ  = 0x01;
    static constexpr u8 WATCH_WRITE = 0x02;
    void setWatchpoint(u16 addr, bool on_read, bool on_write);
    void clearWatchpoint(u16 addr);
    void clearAllWatchpoints();
    u8 watchpointFlags(u16 addr) const { return watch_flags_[addr]; }
    std::vector<std::pair<u16, u8>> listWatchpoints() const;
    bool hasWatchTrap() const { return watch_trap_.kind != DebugTrapKind::None; }
    DebugTrapEvent consumeWatchTrap();

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    Antic* antic_ = nullptr;
    Gtia* gtia_ = nullptr;
    Pokey* pokey_ = nullptr;
    Pokey* pokey_right_ = nullptr;
    Pia6520* pia_ = nullptr;
    VbxeCore* vbxe_ = nullptr;
    Cartridge* cart_ = nullptr;
    Covox* covox_ = nullptr;
    RTime8* rtime8_ = nullptr;

    SystemConfig cfg_{};

    std::array<u8, 65536> base_ram_{};
    std::vector<u8> ext_ram_; // Up to 256 KB (16 x 16 KB banks) for 130XE/RAMBO
    std::array<u8, 16384> os_rom_{};
    std::array<u8, 8192> basic_rom_{};
    bool os_rom_loaded_ = false;
    bool basic_rom_loaded_ = false;

    std::vector<u8> watch_flags_;
    u32 watch_count_ = 0;
    DebugTrapEvent watch_trap_{};

    u8 readIo(u16 addr);
    void writeIo(u16 addr, u8 val);
    bool resolveExtendedBank(u8 portb, BusMaster master, int& bank_out) const;
};

} // namespace atari
