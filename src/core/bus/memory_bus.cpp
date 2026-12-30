#include "core/bus/memory_bus.hpp"
#include "core/antic/antic.hpp"
#include "core/gtia/gtia.hpp"
#include "core/pokey/pokey.hpp"
#include "core/pia/pia.hpp"
#include "core/vbxe/vbxe.hpp"
#include "core/media/cartridge.hpp"
#include "core/audio/covox.hpp"
#include "core/rtc/rtime8.hpp"
#include <algorithm>

namespace atari {

MemoryBus::MemoryBus() : watch_flags_(65536, 0) {
    reset();
}

void MemoryBus::attachDevices(Antic* antic, Gtia* gtia, Pokey* pokey, Pia6520* pia, VbxeCore* vbxe,
                              Pokey* pokey_right, Cartridge* cart, Covox* covox, RTime8* rtime8) {
    antic_ = antic;
    gtia_ = gtia;
    pokey_ = pokey;
    pokey_right_ = pokey_right;
    pia_ = pia;
    vbxe_ = vbxe;
    cart_ = cart;
    covox_ = covox;
    rtime8_ = rtime8;
}

void MemoryBus::configure(const SystemConfig& cfg) {
    cfg_ = cfg;
    switch (cfg_.memory_config) {
        case MemoryConfig::XL_64K:
            ext_ram_.clear();
            break;
        case MemoryConfig::XE_128K:
            ext_ram_.assign(4 * 16384, 0); // 64 KB extra (4 banks)
            break;
        case MemoryConfig::RAMBO_320K:
        case MemoryConfig::COMPY_320K:
            ext_ram_.assign(16 * 16384, 0); // 256 KB extra (16 banks)
            break;
        case MemoryConfig::RAMBO_576K:
            ext_ram_.assign(32 * 16384, 0); // 512 KB extra (32 banks)
            break;
    }
}

void MemoryBus::reset() {
    base_ram_.fill(0);
    std::fill(ext_ram_.begin(), ext_ram_.end(), 0);
}

bool MemoryBus::loadOsRom(const std::vector<u8>& data) {
    if (data.size() != 16384) return false;
    std::copy(data.begin(), data.end(), os_rom_.begin());
    os_rom_loaded_ = true;
    return true;
}

bool MemoryBus::loadBasicRom(const std::vector<u8>& data) {
    if (data.size() != 8192) return false;
    std::copy(data.begin(), data.end(), basic_rom_.begin());
    basic_rom_loaded_ = true;
    return true;
}

void MemoryBus::installMinimalStubRom() {
    // Minimal clean fallback OS ROM at $C000-$FFFF:
    // - NMI handler ($FF00): dispatches DLI via ($0200) or VBI via ($0222)
    // - IRQ handler ($FF20): returns cleanly via RTI
    // - Reset vector ($E477 / $FF40): clears hardware, sets up idle loop
    os_rom_.fill(0xEA); // NOP

    // Minimal NMI dispatcher at $FF00 (offset $3F00 in 16KB OS ROM)
    //   BIT $D40F ; NMIST
    //   BPL +3    ; if bit 7 == 0 -> VBI
    //   JMP ($0200) ; VDSLST (DLI vector)
    //   PHA / TXA / PHA / TYA / PHA
    //   STA $D40F ; NMIRES
    //   JMP ($0222) ; VVBLKI
    const u8 nmi_code[] = {
        0x2C, 0x0F, 0xD4,       // BIT $D40F
        0x10, 0x03,             // BPL +3
        0x6C, 0x00, 0x02,       // JMP ($0200)
        0x48, 0x8A, 0x48, 0x98, 0x48, // PHA / TXA / PHA / TYA / PHA
        0x8D, 0x0F, 0xD4,       // STA $D40F
        0x6C, 0x22, 0x02        // JMP ($0222)
    };
    std::copy(std::begin(nmi_code), std::end(nmi_code), os_rom_.begin() + 0x3F00);

    // Default VBI exit at $E462 (XITVBV: PLA/TAY/PLA/TAX/PLA/RTI)
    const u8 xitvbv[] = { 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40 };
    std::copy(std::begin(xitvbv), std::end(xitvbv), os_rom_.begin() + 0x2462);

    // Default DLI stub at $FF18 (RTI)
    os_rom_[0x3F18] = 0x40;

    // Minimal IRQ handler at $FF20 (RTI)
    os_rom_[0x3F20] = 0x40;

    // Reset routine at $FF40: SEI, CLD, LDX #$FF, TXS, init vectors, CLI, JMP *
    const u8 reset_code[] = {
        0x78,                   // SEI
        0xD8,                   // CLD
        0xA2, 0xFF, 0x9A,       // LDX #$FF / TXS
        0xA9, 0x18, 0x8D, 0x00, 0x02, // VDSLST = $FF18
        0xA9, 0xFF, 0x8D, 0x01, 0x02,
        0xA9, 0x62, 0x8D, 0x22, 0x02, // VVBLKI = $E462
        0xA9, 0xE4, 0x8D, 0x23, 0x02,
        0x58,                   // CLI
        0x4C, 0x5A, 0xFF        // JMP $FF5A (idle loop)
    };
    std::copy(std::begin(reset_code), std::end(reset_code), os_rom_.begin() + 0x3F40);

    // Vectors at $FFFA-$FFFF (offsets $3FFA-$3FFF)
    os_rom_[0x3FFA] = 0x00; os_rom_[0x3FFB] = 0xFF; // NMI  -> $FF00
    os_rom_[0x3FFC] = 0x40; os_rom_[0x3FFD] = 0xFF; // RESET-> $FF40
    os_rom_[0x3FFE] = 0x20; os_rom_[0x3FFF] = 0xFF; // IRQ  -> $FF20

    os_rom_loaded_ = true;
}

bool MemoryBus::resolveExtendedBank(u8 portb, BusMaster master, int& bank_out) const {
    if (vbxe_ && vbxe_->isRamboCore()) {
        // VBXE RAMBO A-core: bit 4 = 0 enables extended bank for both CPU and ANTIC;
        // bits 2,3,5,6 select 1 of 16 banks (256 KB in upper VRAM)
        if ((portb & 0x10) == 0) {
            int bank = ((portb >> 2) & 0x03) | (((portb >> 5) & 0x03) << 2);
            bank_out = bank;
            return true;
        }
        return false;
    }

    if (cfg_.memory_config == MemoryConfig::XL_64K || ext_ram_.empty()) {
        return false;
    }

    if (cfg_.memory_config == MemoryConfig::XE_128K) {
        bool cpu_ext = (portb & 0x10) == 0;
        bool antic_ext = (portb & 0x20) == 0;
        if ((master == BusMaster::CPU && cpu_ext) || (master == BusMaster::ANTIC && antic_ext)) {
            bank_out = (portb >> 2) & 0x03;
            return true;
        }
        return false;
    }

    if (cfg_.memory_config == MemoryConfig::RAMBO_576K) {
        // 576K (RAMBO/Compy 512 KB upgrade): bit 4 = 0 enables the bank for CPU and ANTIC;
        // bits 2,3,5,6,7 select 1 of 32 banks
        if ((portb & 0x10) == 0) {
            bank_out = ((portb >> 2) & 0x03) | (((portb >> 5) & 0x07) << 2);
            return true;
        }
        return false;
    }

    if (cfg_.memory_config == MemoryConfig::RAMBO_320K) {
        if ((portb & 0x10) == 0) {
            bank_out = ((portb >> 2) & 0x03) | (((portb >> 5) & 0x03) << 2);
            return true;
        }
        return false;
    }

    // COMPY_320K: bit 4 CPU, bit 5 ANTIC, bits 2,3,6,7 (simplified 16 banks)
    bool cpu_ext = (portb & 0x10) == 0;
    bool antic_ext = (portb & 0x20) == 0;
    if ((master == BusMaster::CPU && cpu_ext) || (master == BusMaster::ANTIC && antic_ext)) {
        bank_out = ((portb >> 2) & 0x03) | (((portb >> 6) & 0x03) << 2);
        return true;
    }
    return false;
}

u8 MemoryBus::readIo(u16 addr) {
    if (vbxe_ && vbxe_->matchesIoAddr(addr)) {
        return vbxe_->readReg(addr);
    }
    switch (addr & 0xFF00) {
        case 0xD000: return gtia_  ? gtia_->read(addr)  : 0xFF;
        case 0xD200:
            if (cfg_.stereo_pokey && pokey_right_ && (addr & 0x0010)) {
                return pokey_right_->read(addr);
            }
            return pokey_ ? pokey_->read(addr) : 0xFF;
        case 0xD300: return pia_   ? pia_->read(addr)   : 0xFF;
        case 0xD400: return antic_ ? antic_->read(addr) : 0xFF;
        case 0xD500: {
            if (cfg_.rtime8_enabled && rtime8_ && addr >= 0xD5B8 && addr <= 0xD5BF) {
                return rtime8_->read(addr);
            }
            u8 v = cart_ ? cart_->readCctl(addr) : 0xFF;
            if (gtia_ && cart_) gtia_->setCartridgeRd5(cart_->rd5());
            return v;
        }
        default:     return 0xFF;
    }
}

void MemoryBus::writeIo(u16 addr, u8 val) {
    if (vbxe_ && vbxe_->matchesIoAddr(addr)) {
        vbxe_->writeReg(addr, val);
        return;
    }
    if (cfg_.covox_enabled && covox_ && addr >= 0xD600 && addr <= 0xD603) {
        covox_->write(addr, val);
        return;
    }
    switch (addr & 0xFF00) {
        case 0xD000: if (gtia_)  gtia_->write(addr, val);  break;
        case 0xD200:
            if (cfg_.stereo_pokey && pokey_right_ && (addr & 0x0010)) {
                pokey_right_->write(addr, val);
            } else if (pokey_) {
                pokey_->write(addr, val);
            }
            break;
        case 0xD300: if (pia_)   pia_->write(addr, val);   break;
        case 0xD400: if (antic_) antic_->write(addr, val); break;
        case 0xD500:
            if (cfg_.rtime8_enabled && rtime8_ && addr >= 0xD5B8 && addr <= 0xD5BF) {
                rtime8_->write(addr, val);
                break;
            }
            if (cart_) {
                cart_->writeCctl(addr, val);
                if (gtia_) gtia_->setCartridgeRd5(cart_->rd5());
            }
            break;
        default: break;
    }
}

u8 MemoryBus::read(u16 addr, BusMaster master) {
    // Hardware I/O ($D000-$D7FF) always takes top priority over MEMAC/RAM/ROM
    if (addr >= 0xD000 && addr < 0xD800) {
        return readIo(addr);
    }

    // VBXE MEMAC A / MEMAC B interception (takes priority over RAM/ROM/RAMBO/Cartridge)
    if (vbxe_) {
        u8 vval = 0;
        if (vbxe_->memacRead(addr, master, vval)) {
            return vval;
        }
    }

    // Cartridge ROM ($8000-$BFFF, overrides BASIC ROM and base RAM when RD4/RD5 active)
    if (cart_ && addr >= 0x8000 && addr < 0xC000) {
        u8 cval = 0;
        if (cart_->readRom(addr, cval)) {
            return cval;
        }
    }

    const u8 portb = pia_ ? pia_->portB() : 0xFF;
    const bool os_en = (portb & 0x01) != 0;
    const bool basic_en = (portb & 0x02) == 0;
    const bool selftest_en = os_en && ((portb & 0x80) == 0) &&
                             !(cfg_.memory_config == MemoryConfig::RAMBO_576K && (portb & 0x10) == 0);

    // Self-Test ROM ($5000-$57FF -> maps to OS ROM $D000-$D7FF, offset $1000..$17FF)
    if (selftest_en && addr >= 0x5000 && addr < 0x5800 && os_rom_loaded_) {
        return os_rom_[0x1000 + (addr - 0x5000)];
    }

    // Extended RAM window ($4000-$7FFF)
    if (addr >= 0x4000 && addr < 0x8000) {
        int bank = 0;
        if (resolveExtendedBank(portb, master, bank)) {
            if (vbxe_ && vbxe_->isRamboCore()) {
                return vbxe_->ramboRead(bank, static_cast<u16>(addr - 0x4000));
            }
            std::size_t off = static_cast<std::size_t>(bank) * 16384u + (addr - 0x4000);
            if (off < ext_ram_.size()) {
                return ext_ram_[off];
            }
        }
    }

    // BASIC ROM ($A000-$BFFF)
    if (basic_en && addr >= 0xA000 && addr < 0xC000 && basic_rom_loaded_) {
        return basic_rom_[addr - 0xA000];
    }

    // OS ROM ($C000-$CFFF and $D800-$FFFF)
    if (os_en && addr >= 0xC000 && os_rom_loaded_) {
        return os_rom_[addr - 0xC000];
    }

    return base_ram_[addr];
}

void MemoryBus::write(u16 addr, u8 val, BusMaster master) {
    // Hardware I/O ($D000-$D7FF)
    if (addr >= 0xD000 && addr < 0xD800) {
        writeIo(addr, val);
        return;
    }

    // VBXE MEMAC A / MEMAC B interception
    if (vbxe_ && vbxe_->memacWrite(addr, master, val)) {
        return;
    }

    // Writes to active Cartridge ROM regions are ignored
    if (cart_ && addr >= 0x8000 && addr < 0xC000) {
        if ((addr < 0xA000 && cart_->rd4()) || (addr >= 0xA000 && cart_->rd5())) {
            return;
        }
    }

    const u8 portb = pia_ ? pia_->portB() : 0xFF;
    const bool os_en = (portb & 0x01) != 0;
    const bool basic_en = (portb & 0x02) == 0;
    const bool selftest_en = os_en && ((portb & 0x80) == 0) &&
                             !(cfg_.memory_config == MemoryConfig::RAMBO_576K && (portb & 0x10) == 0);

    // Writes to enabled ROM regions are ignored
    if (selftest_en && addr >= 0x5000 && addr < 0x5800 && os_rom_loaded_) {
        return;
    }
    if (basic_en && addr >= 0xA000 && addr < 0xC000 && basic_rom_loaded_) {
        return;
    }
    if (os_en && addr >= 0xC000 && os_rom_loaded_) {
        return;
    }

    // Extended RAM window ($4000-$7FFF)
    if (addr >= 0x4000 && addr < 0x8000) {
        int bank = 0;
        if (resolveExtendedBank(portb, master, bank)) {
            if (vbxe_ && vbxe_->isRamboCore()) {
                vbxe_->ramboWrite(bank, static_cast<u16>(addr - 0x4000), val);
                return;
            }
            std::size_t off = static_cast<std::size_t>(bank) * 16384u + (addr - 0x4000);
            if (off < ext_ram_.size()) {
                ext_ram_[off] = val;
                return;
            }
        }
    }

    base_ram_[addr] = val;
}

void MemoryBus::setWatchpoint(u16 addr, bool on_read, bool on_write) {
    u8 old_f = watch_flags_[addr];
    u8 new_f = static_cast<u8>((on_read ? WATCH_READ : 0) | (on_write ? WATCH_WRITE : 0));
    if (old_f == 0 && new_f != 0) ++watch_count_;
    else if (old_f != 0 && new_f == 0 && watch_count_ > 0) --watch_count_;
    watch_flags_[addr] = new_f;
}

void MemoryBus::clearWatchpoint(u16 addr) {
    setWatchpoint(addr, false, false);
}

void MemoryBus::clearAllWatchpoints() {
    std::fill(watch_flags_.begin(), watch_flags_.end(), 0);
    watch_count_ = 0;
    watch_trap_ = DebugTrapEvent{};
}

std::vector<std::pair<u16, u8>> MemoryBus::listWatchpoints() const {
    std::vector<std::pair<u16, u8>> out;
    if (watch_count_ == 0) return out;
    for (u32 a = 0; a < 65536; ++a) {
        if (watch_flags_[a] != 0) {
            out.emplace_back(static_cast<u16>(a), watch_flags_[a]);
        }
    }
    return out;
}

DebugTrapEvent MemoryBus::consumeWatchTrap() {
    DebugTrapEvent ev = watch_trap_;
    watch_trap_ = DebugTrapEvent{};
    return ev;
}

u8 MemoryBus::cpuRead(u16 addr) {
    u8 val = read(addr, BusMaster::CPU);
    if (watch_count_ > 0 && (watch_flags_[addr] & WATCH_READ)) {
        watch_trap_ = DebugTrapEvent{DebugTrapKind::WatchpointRead, addr, val, 0};
    }
    return val;
}

void MemoryBus::cpuWrite(u16 addr, u8 val) {
    write(addr, val, BusMaster::CPU);
    if (watch_count_ > 0 && (watch_flags_[addr] & WATCH_WRITE)) {
        watch_trap_ = DebugTrapEvent{DebugTrapKind::WatchpointWrite, addr, val, 0};
    }
}

} // namespace atari
