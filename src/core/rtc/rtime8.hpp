#pragma once

#include <array>
#include <ctime>
#include "core/types.hpp"

namespace atari {

// Atari R-Time 8 cartridge (M3002 Real-Time Clock at $D5B8-$D5BF).
// Uses standard nibble protocol: write register (0..15), then read 2 BCD nibbles (hi, lo)
// or write 2 nibbles (hi, lo) to battery-backed RAM (regs 8..15).
class RTime8 {
public:
    RTime8();

    void reset();
    u8 read(u16 addr);
    void write(u16 addr, u8 val);

    // Optional deterministic clock override for unit tests
    void setFixedTime(std::time_t epoch);
    void clearFixedTime();

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    enum class State : u8 {
        Idle = 0,
        RegSelected = 1,
        ReadLo = 2,
        WriteLo = 3
    };

    State state_ = State::Idle;
    u8 reg_ = 0;
    u8 latched_byte_ = 0;
    u8 write_hi_ = 0;
    std::array<u8, 8> ram_{}; // Battery-backed 8-byte RAM (registers 8..15)

    bool use_fixed_time_ = false;
    std::time_t fixed_time_ = 0;

    static u8 toBcd(int v);
    u8 readRegisterByte(u8 reg) const;
};

} // namespace atari
