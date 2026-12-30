#include "core/media/cartridge.hpp"
#include "core/media/media.hpp"
#include <algorithm>

namespace atari {

Cartridge::Type Cartridge::mapCarTypeId(u32 id) {
    switch (id) {
        case 1:  return Type::Standard8K;
        case 2:  return Type::Standard16K;
        case 8:  return Type::Williams64K;
        case 12: return Type::Xegs32K;
        case 13: return Type::Xegs64K;
        case 14: return Type::Xegs128K;
        case 41: return Type::Atarimax128K;
        case 42: return Type::Atarimax1MB;
        case 54: return Type::Sic128K;
        case 55: return Type::Sic256K;
        case 56: return Type::Sic512K;
        default: return Type::None;
    }
}

const char* Cartridge::typeName() const {
    switch (type_) {
        case Type::None:         return "None";
        case Type::Standard8K:   return "Standard 8 KB";
        case Type::Standard16K:  return "Standard 16 KB";
        case Type::Williams64K:  return "Williams 64 KB";
        case Type::Xegs32K:      return "XEGS 32 KB";
        case Type::Xegs64K:      return "XEGS 64 KB";
        case Type::Xegs128K:     return "XEGS 128 KB";
        case Type::Atarimax128K: return "Atarimax 128 KB";
        case Type::Atarimax1MB:  return "Atarimax 1 MB";
        case Type::Sic128K:      return "SIC! 128 KB";
        case Type::Sic256K:      return "SIC! 256 KB";
        case Type::Sic512K:      return "SIC! 512 KB";
    }
    return "Unknown";
}

bool Cartridge::loadFromFile(const std::string& path, std::string* error_out) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) {
        if (error_out) *error_out = "Failed to read cartridge file: " + path;
        return false;
    }
    return loadFromBytes(bytes, error_out);
}

bool Cartridge::loadFromBytes(const std::vector<u8>& bytes, std::string* error_out) {
    unload();
    if (bytes.empty()) {
        if (error_out) *error_out = "Empty cartridge file";
        return false;
    }

    // Check for standard 16-byte Atari800 .CAR header ("CART")
    if (bytes.size() > 16 && bytes[0] == 'C' && bytes[1] == 'A' && bytes[2] == 'R' && bytes[3] == 'T') {
        u32 type_id = (static_cast<u32>(bytes[4]) << 24) |
                      (static_cast<u32>(bytes[5]) << 16) |
                      (static_cast<u32>(bytes[6]) << 8) |
                      static_cast<u32>(bytes[7]);
        Type mapped = mapCarTypeId(type_id);
        if (mapped == Type::None) {
            if (error_out) *error_out = "Unsupported .CAR cartridge type ID: " + std::to_string(type_id);
            return false;
        }
        type_ = mapped;
        rom_.assign(bytes.begin() + 16, bytes.end());
        reset();
        return true;
    }

    // Raw headerless .ROM fallback (8 KB or 16 KB)
    if (bytes.size() == 8192) {
        type_ = Type::Standard8K;
        rom_ = bytes;
        reset();
        return true;
    }
    if (bytes.size() == 16384) {
        type_ = Type::Standard16K;
        rom_ = bytes;
        reset();
        return true;
    }

    if (error_out) *error_out = "Unrecognized cartridge format (expected .CAR or 8KB/16KB raw .ROM)";
    return false;
}

void Cartridge::unload() {
    type_ = Type::None;
    rom_.clear();
    bank_ = 0;
    enabled_ = false;
    sic_ctrl_ = 0;
}

void Cartridge::reset() {
    bank_ = 0;
    enabled_ = isLoaded();
    sic_ctrl_ = 0x00; // SIC! boots with $A000-$BFFF enabled (bit 6 = 0), $8000-$9FFF off (bit 5 = 0)
}

bool Cartridge::rd4() const {
    if (!isLoaded() || !enabled_) return false;
    switch (type_) {
        case Type::Standard16K:
        case Type::Xegs32K:
        case Type::Xegs64K:
        case Type::Xegs128K:
            return true;
        case Type::Sic128K:
        case Type::Sic256K:
        case Type::Sic512K:
            return (sic_ctrl_ & 0x20) != 0; // Bit 5 enables $8000-$9FFF
        default:
            return false;
    }
}

bool Cartridge::rd5() const {
    if (!isLoaded() || !enabled_) return false;
    switch (type_) {
        case Type::Sic128K:
        case Type::Sic256K:
        case Type::Sic512K:
            return (sic_ctrl_ & 0x40) == 0; // Bit 6 = 0 enables $A000-$BFFF
        default:
            return true;
    }
}

bool Cartridge::readRom(u16 addr, u8& val_out) const {
    if (!isLoaded() || !enabled_) return false;
    if (addr < 0x8000 || addr >= 0xC000) return false;

    const bool in_low  = (addr < 0xA000);
    const bool in_high = (addr >= 0xA000);
    if (in_low && !rd4()) return false;
    if (in_high && !rd5()) return false;

    const std::size_t rom_sz = rom_.size();
    std::size_t off = 0;

    switch (type_) {
        case Type::Standard8K:
            off = addr - 0xA000;
            break;
        case Type::Standard16K:
            off = addr - 0x8000;
            break;
        case Type::Williams64K:
        case Type::Atarimax128K:
        case Type::Atarimax1MB:
            off = static_cast<std::size_t>(bank_) * 8192u + (addr - 0xA000);
            break;
        case Type::Xegs32K:
        case Type::Xegs64K:
        case Type::Xegs128K:
            if (in_low) {
                off = static_cast<std::size_t>(bank_) * 8192u + (addr - 0x8000);
            } else {
                // Fixed last 8 KB bank at $A000-$BFFF
                off = (rom_sz >= 8192u ? rom_sz - 8192u : 0) + (addr - 0xA000);
            }
            break;
        case Type::Sic128K:
        case Type::Sic256K:
        case Type::Sic512K: {
            int max_banks = static_cast<int>(rom_sz / 16384u);
            int b = (max_banks > 0) ? (bank_ % max_banks) : 0;
            off = static_cast<std::size_t>(b) * 16384u + (addr - 0x8000);
            break;
        }
        default:
            return false;
    }

    if (off < rom_sz) {
        val_out = rom_[off];
        return true;
    }
    return false;
}

void Cartridge::applyCctlAccess(u16 addr, u8 val, bool is_write) {
    if (!isLoaded()) return;
    const u8 reg = static_cast<u8>(addr & 0xFF);

    switch (type_) {
        case Type::Williams64K:
            // Any read or write to $D500-$D50F: bit 3 disables cart, bits 0..2 select 8 KB bank
            if (reg <= 0x0F) {
                if (reg & 0x08) {
                    enabled_ = false;
                } else {
                    enabled_ = true;
                    bank_ = reg & 0x07;
                }
            }
            break;

        case Type::Xegs32K:
        case Type::Xegs64K:
        case Type::Xegs128K:
            if (is_write) {
                int n_banks = static_cast<int>(rom_.size() / 8192u);
                if (n_banks > 0) {
                    bank_ = val & (n_banks - 1);
                }
            }
            break;

        case Type::Atarimax128K:
            // Any read or write to $D500-$D50F selects bank 0..15; $D510-$D51F disables cart
            if (reg < 0x10) {
                enabled_ = true;
                bank_ = reg & 0x0F;
            } else if (reg < 0x20) {
                enabled_ = false;
            }
            break;

        case Type::Atarimax1MB:
            // Any read or write to $D500-$D57F selects bank 0..127; $D580-$D5FF disables cart
            if (reg < 0x80) {
                enabled_ = true;
                bank_ = reg & 0x7F;
            } else {
                enabled_ = false;
            }
            break;

        case Type::Sic128K:
        case Type::Sic256K:
        case Type::Sic512K:
            if (is_write && reg < 0x20) {
                sic_ctrl_ = val;
                bank_ = val & 0x1F;
                enabled_ = true;
            }
            break;

        default:
            break;
    }
}

u8 Cartridge::readCctl(u16 addr) {
    applyCctlAccess(addr, 0xFF, false);
    if ((type_ == Type::Sic128K || type_ == Type::Sic256K || type_ == Type::Sic512K) &&
        (addr & 0xFF) < 0x20) {
        return sic_ctrl_;
    }
    return 0xFF;
}

void Cartridge::writeCctl(u16 addr, u8 val) {
    applyCctlAccess(addr, val, true);
}

} // namespace atari
