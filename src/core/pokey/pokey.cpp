#include "core/pokey/pokey.hpp"
#include <algorithm>
#include <cmath>

namespace atari {

Pokey::Pokey() {
    configure(VideoStandard::PAL, 44100);
    reset();
}

void Pokey::configure(VideoStandard standard, int sample_rate) {
    standard_ = standard;
    sample_rate_ = (sample_rate > 0) ? sample_rate : 44100;
    double cpu_hz = (standard == VideoStandard::PAL) ? CPU_CLOCK_PAL : CPU_CLOCK_NTSC;
    cycles_per_sample_ = cpu_hz / static_cast<double>(sample_rate_);
}

void Pokey::reset() {
    for (auto& c : ch_) {
        c = Channel{};
    }
    audctl_ = 0;
    irqen_ = 0;
    irqst_ = 0xFF;
    skctl_ = 0x03;
    kbcode_ = 0xFF;
    serin_ = 0xFF;
    gtia_speaker_ = false;
    key_down_ = false;
    shift_down_ = false;
    pot_count_.fill(0);
    allpot_ = 0xFF;
    pot_scanning_ = false;
    pot_cycle_div_ = 0;
    div64_ = 0;
    div15_ = 0;
    poly4_ = 0x0F;
    poly5_ = 0x1F;
    poly9_ = 0x1FF;
    poly17_ = 0x1FFFF;
    sample_accum_cycles_ = 0.0;
    sample_sum_ = 0.0;
    sample_count_ = 0;
    dc_prev_in_ = 0.0;
    dc_prev_out_ = 0.0;
    audio_buf_.clear();
}

u8 Pokey::read(u16 addr) {
    switch (addr & 0x0F) {
        case 0x00: case 0x01: case 0x02: case 0x03:
        case 0x04: case 0x05: case 0x06: case 0x07:
            return pot_count_[addr & 7];
        case 0x08: // ALLPOT
            return allpot_;
        case 0x09: // KBCODE
            return kbcode_;
        case 0x0A: // RANDOM
            if ((skctl_ & 0x03) == 0) {
                return 0xFF; // Poly counters frozen in INIT mode
            }
            if (audctl_ & 0x80) {
                return static_cast<u8>(poly9_ & 0xFF);
            }
            return static_cast<u8>((poly17_ >> 9) & 0xFF);
        case 0x0D: // SERIN
            return serin_;
        case 0x0E: // IRQST
            return irqst_;
        case 0x0F: { // SKSTAT
            u8 st = 0xFF;
            if (key_down_) st &= ~0x04;
            if (shift_down_) st &= ~0x08;
            return st;
        }
        default:
            return 0xFF;
    }
}

void Pokey::write(u16 addr, u8 val) {
    switch (addr & 0x0F) {
        case 0x00: ch_[0].audf = val; break;
        case 0x01: ch_[0].audc = val; break;
        case 0x02: ch_[1].audf = val; break;
        case 0x03: ch_[1].audc = val; break;
        case 0x04: ch_[2].audf = val; break;
        case 0x05: ch_[2].audc = val; break;
        case 0x06: ch_[3].audf = val; break;
        case 0x07: ch_[3].audc = val; break;
        case 0x08: // AUDCTL
            audctl_ = val;
            break;
        case 0x09: // STIMER: reset dividers and outputs
            for (int i = 0; i < 4; ++i) {
                reloadChannel(i);
                ch_[i].output = 0;
            }
            break;
        case 0x0A: // SKRES: reset serial/keyboard error bits
            break;
        case 0x0B: // POTGO
            pot_count_.fill(0);
            allpot_ = 0xFF;
            pot_scanning_ = true;
            pot_cycle_div_ = 0;
            break;
        case 0x0D: // SEROUT
            if (serout_cb_) {
                serout_cb_(serout_ctx_, val);
            }
            // Signal serial output buffer empty (bit 4) and complete (bit 3)
            if (irqen_ & 0x10) irqst_ &= ~0x10;
            if (irqen_ & 0x08) irqst_ &= ~0x08;
            break;
        case 0x0E: // IRQEN
            irqen_ = val;
            // Clearing a bit in IRQEN resets the corresponding latch in IRQST (sets it to 1)
            irqst_ |= static_cast<u8>(~irqen_);
            // Bit 3 (serial output complete) is not a latch on real POKEY: it reflects the
            // idle output shift register. Serial output is instantaneous here, so enabling
            // it raises the IRQ at once (the OS SIO enables it after the last byte and waits).
            if (irqen_ & 0x08) irqst_ &= ~0x08;
            break;
        case 0x0F: // SKCTL
            skctl_ = val;
            break;
        default:
            break;
    }
}

void Pokey::keyDown(u8 atari_scancode, bool shift, bool ctrl) {
    u8 code = atari_scancode & 0x3F;
    if (shift) code |= 0x40;
    if (ctrl)  code |= 0x80;
    kbcode_ = code;
    key_down_ = true;
    shift_down_ = shift;
    if (irqen_ & 0x40) {
        irqst_ &= ~0x40;
    }
}

void Pokey::keyUp() {
    key_down_ = false;
}

void Pokey::triggerBreak() {
    if (irqen_ & 0x80) {
        irqst_ &= ~0x80;
    }
}

void Pokey::setPot(int idx, u8 val) {
    if (idx >= 0 && idx < 8) {
        pot_target_[idx] = val;
    }
}

void Pokey::stepPolys() {
    // 4-bit LFSR (taps 3, 2 -> x^4 + x^3 + 1)
    u32 b4 = ((poly4_ >> 3) ^ (poly4_ >> 2)) & 1;
    poly4_ = ((poly4_ << 1) | b4) & 0x0F;
    if (poly4_ == 0) poly4_ = 0x0F;

    // 5-bit LFSR (taps 4, 2 -> x^5 + x^3 + 1)
    u32 b5 = ((poly5_ >> 4) ^ (poly5_ >> 2)) & 1;
    poly5_ = ((poly5_ << 1) | b5) & 0x1F;
    if (poly5_ == 0) poly5_ = 0x1F;

    // 9-bit LFSR (taps 8, 3 -> x^9 + x^4 + 1)
    u32 b9 = ((poly9_ >> 8) ^ (poly9_ >> 3)) & 1;
    poly9_ = ((poly9_ << 1) | b9) & 0x1FF;
    if (poly9_ == 0) poly9_ = 0x1FF;

    // 17-bit LFSR (taps 16, 11 -> x^17 + x^12 + 1)
    u32 b17 = ((poly17_ >> 16) ^ (poly17_ >> 11)) & 1;
    poly17_ = ((poly17_ << 1) | b17) & 0x1FFFF;
    if (poly17_ == 0) poly17_ = 0x1FFFF;
}

void Pokey::reloadChannel(int idx) {
    bool fast1 = (audctl_ & 0x40) != 0;
    bool fast3 = (audctl_ & 0x20) != 0;
    bool join12 = (audctl_ & 0x10) != 0;
    bool join34 = (audctl_ & 0x08) != 0;

    int extra = 1;
    if (idx == 0 && fast1) extra = 4;
    if (idx == 2 && fast3) extra = 4;
    if (idx == 1 && join12) extra = fast1 ? 7 : 1;
    if (idx == 3 && join34) extra = fast3 ? 7 : 1;

    ch_[idx].counter = static_cast<int>(ch_[idx].audf) + extra;
}

void Pokey::clockChannel(int idx) {
    auto& c = ch_[idx];
    const u8 dist = (c.audc >> 5) & 0x07;

    // Poly5 gating when bit 7 of AUDC is 0
    bool pass5 = ((dist & 0x04) != 0) || ((poly5_ & 1) != 0);
    if (pass5) {
        // AUDC bit 5 ($20): pure tone; otherwise bit 6 ($40) selects poly4 over poly17/9.
        // E.g. $A0/$E0 = pure tone, $C0 = poly4 ("buzzy bass"), $80 = poly17 noise.
        if (dist & 0x01) {
            // Pure tone (toggle)
            c.output ^= 1;
        } else if (dist & 0x02) {
            // 4-bit poly
            c.output = static_cast<u8>(poly4_ & 1);
        } else {
            // 17-bit or 9-bit poly
            c.output = static_cast<u8>((audctl_ & 0x80) ? (poly9_ & 1) : (poly17_ & 1));
        }
    }

    // High-pass filter latching: ch3 clocks ch1 HP latch, ch4 clocks ch2 HP latch
    if (idx == 2 && (audctl_ & 0x04)) {
        ch_[0].hp_latch = ch_[0].output;
    }
    if (idx == 3 && (audctl_ & 0x02)) {
        ch_[1].hp_latch = ch_[1].output;
    }

    // Timer IRQs: ch0 -> bit 0, ch1 -> bit 1, ch3 -> bit 2
    if (idx == 0 && (irqen_ & 0x01)) irqst_ &= ~0x01;
    if (idx == 1 && (irqen_ & 0x02)) irqst_ &= ~0x02;
    if (idx == 3 && (irqen_ & 0x04)) irqst_ &= ~0x04;
}

void Pokey::receiveSerialByte(u8 byte) {
    serin_ = byte;
    if (irqen_ & 0x20) {
        irqst_ &= ~0x20; // Serial input data ready IRQ
    }
}

void Pokey::signalSerialOutputComplete() {
    if (irqen_ & 0x08) {
        irqst_ &= ~0x08;
    }
}

float Pokey::computeCurrentOutput() const {
    // Max POKEY sum = 60 (4 * 15); mix GTIA console speaker (~25% level) + external DAC (Covox)
    float pokey_level = toneLevel();
    if (gtia_speaker_) {
        pokey_level += 0.25f;
    }
    pokey_level += external_audio_;
    return pokey_level;
}

float Pokey::toneLevel() const {
    int sum = 0;
    for (int i = 0; i < 4; ++i) {
        const auto& c = ch_[i];
        int vol = c.audc & 0x0F;
        if (c.audc & 0x10) {
            // Volume-only (DAC) mode
            sum += vol;
        } else {
            u8 out = c.output;
            if (i == 0 && (audctl_ & 0x04)) {
                out ^= c.hp_latch;
            } else if (i == 1 && (audctl_ & 0x02)) {
                out ^= c.hp_latch;
            }
            if (out) sum += vol;
        }
    }
    return static_cast<float>(sum) / 60.0f;
}

void Pokey::tickCycle(bool gtia_speaker, float external_audio) {
    gtia_speaker_ = gtia_speaker;
    external_audio_ = external_audio;
    bool poly_run = (skctl_ & 0x03) != 0;
    if (poly_run) {
        stepPolys();
    }

    // Potentiometer scan (1 count per scanline = 114 cycles, or every cycle in fast pot mode)
    if (pot_scanning_) {
        bool fast_pot = (skctl_ & 0x04) != 0;
        if (fast_pot || (++pot_cycle_div_ >= CYCLES_PER_SCANLINE)) {
            pot_cycle_div_ = 0;
            bool any_left = false;
            for (int i = 0; i < 8; ++i) {
                if (allpot_ & (1 << i)) {
                    if (pot_count_[i] >= pot_target_[i] || pot_count_[i] >= 228) {
                        allpot_ &= ~static_cast<u8>(1 << i);
                    } else {
                        ++pot_count_[i];
                        any_left = true;
                    }
                }
            }
            if (!any_left) {
                pot_scanning_ = false;
            }
        }
    }

    // Base clock ticks (64 kHz = /28, 15 kHz = /114)
    bool tick64 = (++div64_ >= 28);
    if (tick64) div64_ = 0;
    bool tick15 = (++div15_ >= 114);
    if (tick15) div15_ = 0;
    bool base_tick = (audctl_ & 0x01) ? tick15 : tick64;

    bool fast1 = (audctl_ & 0x40) != 0;
    bool fast3 = (audctl_ & 0x20) != 0;
    bool join12 = (audctl_ & 0x10) != 0;
    bool join34 = (audctl_ & 0x08) != 0;

    bool underflow0 = false;
    bool underflow2 = false;

    // Channel 0
    if (fast1 || base_tick) {
        if (--ch_[0].counter <= 0) {
            underflow0 = true;
            if (!join12) {
                reloadChannel(0);
            } else {
                ch_[0].counter = static_cast<int>(ch_[0].audf) + 1;
            }
            clockChannel(0);
        }
    }

    // Channel 1
    if (join12 ? underflow0 : base_tick) {
        if (--ch_[1].counter <= 0) {
            reloadChannel(1);
            if (join12) {
                ch_[0].counter = static_cast<int>(ch_[0].audf) + (fast1 ? 7 : 1);
            }
            clockChannel(1);
        }
    }

    // Channel 2
    if (fast3 || base_tick) {
        if (--ch_[2].counter <= 0) {
            underflow2 = true;
            if (!join34) {
                reloadChannel(2);
            } else {
                ch_[2].counter = static_cast<int>(ch_[2].audf) + 1;
            }
            clockChannel(2);
        }
    }

    // Channel 3
    if (join34 ? underflow2 : base_tick) {
        if (--ch_[3].counter <= 0) {
            reloadChannel(3);
            if (join34) {
                ch_[2].counter = static_cast<int>(ch_[2].audf) + (fast3 ? 7 : 1);
            }
            clockChannel(3);
        }
    }

    // Accumulate audio sample
    sample_sum_ += computeCurrentOutput();
    ++sample_count_;
    sample_accum_cycles_ += 1.0;

    if (sample_accum_cycles_ >= cycles_per_sample_) {
        sample_accum_cycles_ -= cycles_per_sample_;
        double raw = (sample_count_ > 0) ? (sample_sum_ / sample_count_) : 0.0;
        sample_sum_ = 0.0;
        sample_count_ = 0;

        // First-order DC-blocking high-pass filter (R = 0.995)
        double filtered = raw - dc_prev_in_ + 0.995 * dc_prev_out_;
        dc_prev_in_ = raw;
        dc_prev_out_ = filtered;

        double scaled = std::clamp(filtered * 24000.0, -32767.0, 32767.0);
        if (audio_buf_.size() < 16384) {
            audio_buf_.push_back(static_cast<i16>(scaled));
        }
    }
}

void Pokey::consumeAudioSamples(std::vector<i16>& out) {
    out.insert(out.end(), audio_buf_.begin(), audio_buf_.end());
    audio_buf_.clear();
}

} // namespace atari
