#pragma once

#include <array>
#include "core/types.hpp"

namespace atari {

// 4-channel 8-bit stereo Covox DAC ($D600-$D603).
// Standard Atari/Amiga stereo layout: Ch 0 & 3 -> Left, Ch 1 & 2 -> Right.
class Covox {
public:
    Covox();

    void reset();
    void write(u16 addr, u8 val);

    u8 channel(int idx) const { return ch_[idx & 3]; }

    // Normalized [-0.5, +0.5] per stereo channel for mixing into POKEY output
    float leftSample() const;
    float rightSample() const;
    float monoSample() const;

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    std::array<u8, 4> ch_{0x80, 0x80, 0x80, 0x80};
    bool active_ = false;
};

} // namespace atari
