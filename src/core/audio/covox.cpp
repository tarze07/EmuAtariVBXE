#include "core/audio/covox.hpp"

namespace atari {

Covox::Covox() {
    reset();
}

void Covox::reset() {
    ch_.fill(0x80);
    active_ = false;
}

void Covox::write(u16 addr, u8 val) {
    ch_[addr & 0x03] = val;
    active_ = true;
}

float Covox::leftSample() const {
    if (!active_) return 0.0f;
    // Channels 0 and 3 feed left stereo channel; unsigned 8-bit centered around 0x80
    float s0 = (static_cast<float>(ch_[0]) - 128.0f) / 128.0f;
    float s3 = (static_cast<float>(ch_[3]) - 128.0f) / 128.0f;
    return (s0 + s3) * 0.25f;
}

float Covox::rightSample() const {
    if (!active_) return 0.0f;
    // Channels 1 and 2 feed right stereo channel; unsigned 8-bit centered around 0x80
    float s1 = (static_cast<float>(ch_[1]) - 128.0f) / 128.0f;
    float s2 = (static_cast<float>(ch_[2]) - 128.0f) / 128.0f;
    return (s1 + s2) * 0.25f;
}

float Covox::monoSample() const {
    if (!active_) return 0.0f;
    return (leftSample() + rightSample()) * 0.5f;
}

} // namespace atari
