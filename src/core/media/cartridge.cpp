#include "core/media/cartridge.hpp"
#include "core/media/media.hpp"
#include <algorithm>

namespace atari {

Cartridge::Type Cartridge::mapCarTypeId(u32 id) {
    switch (id) {
        case 1:  return Type::Standard8K;
        case 2:  return Type::Standard16K;
        case 3:  return Type::Oss034M16K;
        case 8:  return Type::Williams64K;
        case 11: return Type::Sdx64K;
        case 12: return Type::Xegs32K;
        case 13: return Type::Xegs64K;
        case 14: return Type::Xegs128K;
        case 15: return Type::OssM09116K;
        case 26: return Type::MegaCart16K;
        case 27: return Type::MegaCart32K;
        case 28: return Type::MegaCart64K;
        case 29: return Type::MegaCart128K;
        case 30: return Type::MegaCart256K;
        case 31: return Type::MegaCart512K;
        case 32: return Type::MegaCart1MB;
        case 41: return Type::Atarimax128K;
        case 42: return Type::Atarimax1MB;
        case 43: return Type::Sdx128K;
        case 44: return Type::Oss8K;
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
        case Type::Oss034M16K:   return "OSS 16 KB (034M)";
        case Type::Williams64K:  return "Williams 64 KB";
        case Type::Sdx64K:       return "SpartaDOS X 64 KB";
        case Type::Xegs32K:      return "XEGS 32 KB";
        case Type::Xegs64K:      return "XEGS 64 KB";
        case Type::Xegs128K:     return "XEGS 128 KB";
        case Type::OssM09116K:   return "OSS 16 KB (M091)";
        case Type::MegaCart16K:  return "MegaCart 16 KB";
        case Type::MegaCart32K:  return "MegaCart 32 KB";
        case Type::MegaCart64K:  return "MegaCart 64 KB";
        case Type::MegaCart128K: return "MegaCart 128 KB";
        case Type::MegaCart256K: return "MegaCart 256 KB";
        case Type::MegaCart512K: return "MegaCart 512 KB";
        case Type::MegaCart1MB:  return "MegaCart 1 MB";
        case Type::Atarimax128K: return "Atarimax 128 KB";
        case Type::Atarimax1MB:  return "Atarimax 1 MB";
        case Type::Sdx128K:      return "SpartaDOS X 128 KB";
        case Type::Oss8K:        return "OSS 8 KB";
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
    bank_ = (type_ == Type::OssM09116K || type_ == Type::Oss8K) ? 1 : 0;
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
        case Type::MegaCart16K:
        case Type::MegaCart32K:
        case Type::MegaCart64K:
        case Type::MegaCart128K:
        case Type::MegaCart256K:
        case Type::MegaCart512K:
        case Type::MegaCart1MB:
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
        case Type::Oss034M16K:
            // $A000-$AFFF: switchable 4 KB bank (0..2); $B000-$BFFF: fixed bank 3
            if (addr < 0xB000) {
                off = static_cast<std::size_t>(bank_ & 0x03) * 4096u + (addr - 0xA000);
            } else {
                off = 3u * 4096u + (addr - 0xB000);
            }
            break;
        case Type::OssM09116K:
            // $A000-$AFFF: switchable 4 KB bank (1..3); $B000-$BFFF: fixed bank 0
            if (addr < 0xB000) {
                off = static_cast<std::size_t>(bank_ & 0x03) * 4096u + (addr - 0xA000);
            } else {
                off = addr - 0xB000;
            }
            break;
        case Type::Oss8K:
            // $A000-$AFFF: bank 1 (or 0); $B000-$BFFF: fixed bank 0
            if (addr < 0xB000) {
                off = static_cast<std::size_t>(bank_ & 0x01) * 4096u + (addr - 0xA000);
            } else {
                off = addr - 0xB000;
            }
            break;
        case Type::Williams64K:
        case Type::Atarimax128K:
        case Type::Atarimax1MB:
        case Type::Sdx64K:
        case Type::Sdx128K:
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
        case Type::MegaCart16K:
        case Type::MegaCart32K:
        case Type::MegaCart64K:
        case Type::MegaCart128K:
        case Type::MegaCart256K:
        case Type::MegaCart512K:
        case Type::MegaCart1MB:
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
        case Type::Oss034M16K:
            // Two-chip OSS 034M: bit 3 disables cart; otherwise bit 0 -> bank 1, bit 1 -> bank 2, else bank 0
            if (reg & 0x08) {
                enabled_ = false;
            } else {
                enabled_ = true;
                if (reg & 0x01) bank_ = 1;
                else if (reg & 0x02) bank_ = 2;
                else bank_ = 0;
            }
            break;

        case Type::OssM09116K:
            // One-chip OSS M091: address bits 3 and 0 select bank or disable
            switch (reg & 0x09) {
                case 0x00: enabled_ = true;  bank_ = 1; break;
                case 0x01: enabled_ = true;  bank_ = 3; break;
                case 0x08: enabled_ = false; break;
                case 0x09: enabled_ = true;  bank_ = 2; break;
            }
            break;

        case Type::Oss8K:
            if (reg & 0x08) {
                enabled_ = false;
            } else {
                enabled_ = true;
                bank_ = (reg & 0x01) ? 0 : 1;
            }
            break;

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

        case Type::Sdx64K:
            // SpartaDOS X 64 KB: $D5E0-$D5E7 selects bank (~reg & 7); $D5E8-$D5EF disables cart
            if (reg >= 0xE0 && reg <= 0xEF) {
                if (reg & 0x08) {
                    enabled_ = false;
                } else {
                    enabled_ = true;
                    bank_ = (~reg) & 0x07;
                }
            }
            break;

        case Type::Sdx128K:
            // SpartaDOS X 128 KB: $D5E0-$D5E7 banks 0..7, $D5F0-$D5F7 banks 8..15; bit 3 disables
            if (reg >= 0xE0) {
                if (reg & 0x08) {
                    enabled_ = false;
                } else {
                    enabled_ = true;
                    bank_ = ((reg & 0x10) ? 8 : 0) + ((~reg) & 0x07);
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

        case Type::MegaCart16K:
        case Type::MegaCart32K:
        case Type::MegaCart64K:
        case Type::MegaCart128K:
        case Type::MegaCart256K:
        case Type::MegaCart512K:
        case Type::MegaCart1MB:
            // MegaCart: write to $D500-$D5FF; bit 7 disables cart, lower bits select 16 KB bank
            if (is_write) {
                if (val & 0x80) {
                    enabled_ = false;
                } else {
                    enabled_ = true;
                    int n_banks = static_cast<int>(rom_.size() / 16384u);
                    if (n_banks > 0) {
                        bank_ = val & (n_banks - 1);
                    }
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
