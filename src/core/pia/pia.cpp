#include "core/pia/pia.hpp"

namespace atari {

Pia6520::Pia6520() {
    reset();
}

void Pia6520::reset() {
    ora_ = 0xFF;
    orb_ = 0xFF;
    ddra_ = 0x00;
    ddrb_ = 0xFF;
    pactl_ = 0x3C;
    pbctl_ = 0x3C;
    joy0_ = 0x0F;
    joy1_ = 0x0F;
    paddle_fire_mask_ = 0xFF;
}

void Pia6520::setJoystick(int port, u8 dir_mask_active_low) {
    if (port == 0) {
        joy0_ = dir_mask_active_low & 0x0F;
    } else if (port == 1) {
        joy1_ = dir_mask_active_low & 0x0F;
    }
}

void Pia6520::setPaddleFire(int paddle_idx, bool pressed) {
    static constexpr u8 kBits[4] = { 0x04, 0x08, 0x40, 0x80 };
    if (paddle_idx < 0 || paddle_idx > 3) return;
    if (pressed) {
        paddle_fire_mask_ &= static_cast<u8>(~kBits[paddle_idx]);
    } else {
        paddle_fire_mask_ |= kBits[paddle_idx];
    }
}

u8 Pia6520::portA() const {
    u8 input = static_cast<u8>(((joy1_ << 4) | (joy0_ & 0x0F)) & paddle_fire_mask_);
    return static_cast<u8>((ora_ & ddra_) | (input & ~ddra_));
}

u8 Pia6520::portB() const {
    // Unconfigured input bits float high via pull-ups on XL/XE
    return static_cast<u8>((orb_ & ddrb_) | (~ddrb_));
}

u8 Pia6520::read(u16 addr) {
    switch (addr & 0x03) {
        case 0x00:
            return (pactl_ & 0x04) ? portA() : ddra_;
        case 0x01:
            return (pbctl_ & 0x04) ? portB() : ddrb_;
        case 0x02:
            return pactl_;
        case 0x03:
            return pbctl_;
        default:
            return 0xFF;
    }
}

void Pia6520::write(u16 addr, u8 val) {
    switch (addr & 0x03) {
        case 0x00:
            if (pactl_ & 0x04) {
                ora_ = val;
            } else {
                ddra_ = val;
            }
            break;
        case 0x01:
            if (pbctl_ & 0x04) {
                orb_ = val;
            } else {
                ddrb_ = val;
            }
            break;
        case 0x02:
            pactl_ = (val & 0x3F) | (pactl_ & 0xC0);
            break;
        case 0x03:
            pbctl_ = (val & 0x3F) | (pbctl_ & 0xC0);
            break;
    }
}

} // namespace atari
