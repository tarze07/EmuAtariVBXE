#pragma once

#include "core/types.hpp"

namespace atari {

// Motorola 6520 PIA: Joystick ports (PORTA) and XL/XE MMU banking (PORTB).
class Pia6520 {
public:
    Pia6520();
    void reset();

    u8 read(u16 addr);
    void write(u16 addr, u8 val);

    // Effective PORTB output (respects DDRB; inputs pulled high by XL/XE pull-ups)
    u8 portB() const;
    u8 portA() const;

    // Hardware SIO control lines: CB2 (PBCTL bit 3) = COMMAND (active low), CA2 (PACTL bit 3) = MOTOR (active low)
    bool commandLineAsserted() const { return (pbctl_ & 0x08) == 0; }
    bool motorLineOn() const { return (pactl_ & 0x08) == 0; }

    // Input state (active low bits: 0=up, 1=down, 2=left, 3=right)
    void setJoystick(int port, u8 dir_mask_active_low);

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    u8 ora_ = 0xFF;
    u8 orb_ = 0xFF;
    u8 ddra_ = 0x00;
    u8 ddrb_ = 0xFF;
    u8 pactl_ = 0x3C;
    u8 pbctl_ = 0x3C;

    u8 joy0_ = 0x0F; // active low
    u8 joy1_ = 0x0F; // active low
};

} // namespace atari
