#pragma once

#include <string>
#include <vector>
#include "core/types.hpp"

namespace atari {

// Atari 8-bit cartridge (.CAR headered and raw 8 KB / 16 KB .ROM) mapper.
// Supports Standard 8K/16K, Williams 64K, XEGS 32K/64K/128K, Atarimax 128K/1MB, and SIC! 128K/256K/512K.
class Cartridge {
public:
    enum class Type : u32 {
        None = 0,
        Standard8K = 1,
        Standard16K = 2,
        Williams64K = 8,
        Xegs32K = 12,
        Xegs64K = 13,
        Xegs128K = 14,
        Atarimax128K = 41,
        Atarimax1MB = 42,
        Sic128K = 54,
        Sic256K = 55,
        Sic512K = 56
    };

    bool loadFromFile(const std::string& path, std::string* error_out = nullptr);
    bool loadFromBytes(const std::vector<u8>& bytes, std::string* error_out = nullptr);
    void unload();
    void reset();

    bool isLoaded() const { return type_ != Type::None && !rom_.empty(); }
    Type type() const { return type_; }
    const char* typeName() const;

    // Hardware cartridge lines:
    // RD4 = cartridge mapped at $8000-$9FFF
    // RD5 = cartridge mapped at $A000-$BFFF (reflected in GTIA TRIG3 $D013!)
    bool rd4() const;
    bool rd5() const;

    // Memory reads ($8000-$BFFF)
    bool readRom(u16 addr, u8& val_out) const;

    // Cartridge control area ($D500-$D5FF)
    u8 readCctl(u16 addr);
    void writeCctl(u16 addr, u8 val);

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    Type type_ = Type::None;
    std::vector<u8> rom_;
    int bank_ = 0;
    bool enabled_ = true;
    u8 sic_ctrl_ = 0x00; // SIC! control register ($D500-$D51F)

    void applyCctlAccess(u16 addr, u8 val, bool is_write);
    static Type mapCarTypeId(u32 id);
};

} // namespace atari
