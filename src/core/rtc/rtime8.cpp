#include "core/rtc/rtime8.hpp"

namespace atari {

RTime8::RTime8() {
    reset();
}

void RTime8::reset() {
    state_ = State::Idle;
    reg_ = 0;
    latched_byte_ = 0;
    write_hi_ = 0;
}

void RTime8::setFixedTime(std::time_t epoch) {
    use_fixed_time_ = true;
    fixed_time_ = epoch;
}

void RTime8::clearFixedTime() {
    use_fixed_time_ = false;
}

u8 RTime8::toBcd(int v) {
    if (v < 0) v = 0;
    if (v > 99) v %= 100;
    return static_cast<u8>(((v / 10) << 4) | (v % 10));
}

u8 RTime8::readRegisterByte(u8 reg) const {
    if (reg >= 8 && reg < 16) {
        return ram_[reg - 8];
    }

    std::time_t now = use_fixed_time_ ? fixed_time_ : std::time(nullptr);
    std::tm tm_val{};
#ifdef _WIN32
    if (use_fixed_time_) {
        gmtime_s(&tm_val, &now);
    } else {
        localtime_s(&tm_val, &now);
    }
#else
    if (use_fixed_time_) {
        gmtime_r(&now, &tm_val);
    } else {
        localtime_r(&now, &tm_val);
    }
#endif

    switch (reg) {
        case 0: return toBcd(tm_val.tm_sec);
        case 1: return toBcd(tm_val.tm_min);
        case 2: return toBcd(tm_val.tm_hour);
        case 3: return toBcd(tm_val.tm_mday);
        case 4: return toBcd(tm_val.tm_mon + 1);
        case 5: return toBcd(tm_val.tm_year % 100);
        case 6: return toBcd(tm_val.tm_wday + 1); // 1=Sun..7=Sat
        default: return 0x00;
    }
}

u8 RTime8::read(u16 /*addr*/) {
    switch (state_) {
        case State::RegSelected:
            latched_byte_ = readRegisterByte(reg_);
            state_ = State::ReadLo;
            return static_cast<u8>((latched_byte_ >> 4) & 0x0F);
        case State::ReadLo:
            state_ = State::Idle;
            return static_cast<u8>(latched_byte_ & 0x0F);
        case State::Idle:
        case State::WriteLo:
        default:
            state_ = State::Idle;
            return 0x00;
    }
}

void RTime8::write(u16 /*addr*/, u8 val) {
    u8 nib = val & 0x0F;
    switch (state_) {
        case State::Idle:
        case State::ReadLo:
            reg_ = nib;
            state_ = State::RegSelected;
            break;
        case State::RegSelected:
            write_hi_ = nib;
            state_ = State::WriteLo;
            break;
        case State::WriteLo:
            if (reg_ >= 8 && reg_ < 16) {
                ram_[reg_ - 8] = static_cast<u8>((write_hi_ << 4) | nib);
            }
            state_ = State::Idle;
            break;
    }
}

} // namespace atari
