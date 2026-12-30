#pragma once

#include <array>
#include <vector>
#include "core/types.hpp"

namespace atari {

// Atari POKEY chip: 4 audio channels with poly counters, timer IRQs, keyboard, pots, RNG, SIO.
class Pokey {
public:
    Pokey();

    void configure(VideoStandard standard, int sample_rate = 44100);
    void reset();

    u8 read(u16 addr);
    void write(u16 addr, u8 val);

    // Step 1 machine cycle (1.77 MHz PAL / 1.79 MHz NTSC)
    void tickCycle(bool gtia_speaker = false, float external_audio = 0.0f);

    // Hardware SIO serial interface (SEROUT callback + SERIN byte injection)
    using SeroutCallback = void(*)(void* ctx, u8 byte);
    void setSeroutCallback(SeroutCallback cb, void* ctx) { serout_cb_ = cb; serout_ctx_ = ctx; }
    void receiveSerialByte(u8 byte);
    void signalSerialOutputComplete();

    // True if POKEY is asserting /IRQ to CPU
    bool irqActive() const { return ((~irqst_) & irqen_) != 0; }

    // Keyboard input
    void keyDown(u8 atari_scancode, bool shift, bool ctrl);
    void keyUp();
    void setShift(bool pressed) { shift_down_ = pressed; }
    void triggerBreak();

    // Paddle / POT input (0..228)
    void setPot(int idx, u8 val);

    // Audio buffer retrieval (16-bit signed mono PCM samples)
    void consumeAudioSamples(std::vector<i16>& out);
    // Level of the 4 tone channels only (0..1), without GTIA speaker or external DAC
    float toneLevel() const;

    void saveState(class StateWriter& w) const;
    bool loadState(class StateReader& r);

private:
    struct Channel {
        u8 audf = 0;
        u8 audc = 0;
        int counter = 0;
        u8 output = 0;      // 0 or 1 flip-flop
        u8 hp_latch = 0;    // High-pass filter latch
    };

    VideoStandard standard_ = VideoStandard::PAL;
    int sample_rate_ = 44100;
    double cycles_per_sample_ = 40.214;

    std::array<Channel, 4> ch_{};
    u8 audctl_ = 0;
    u8 irqen_ = 0;
    u8 irqst_ = 0xFF;  // Active low: 0 = interrupt pending
    u8 skctl_ = 0x03;
    u8 kbcode_ = 0xFF;
    u8 serin_ = 0xFF;
    bool gtia_speaker_ = false;
    float external_audio_ = 0.0f;
    SeroutCallback serout_cb_ = nullptr;
    void* serout_ctx_ = nullptr;
    bool key_down_ = false;
    bool shift_down_ = false;

    // Potentiometer scanning
    std::array<u8, 8> pot_target_{228, 228, 228, 228, 228, 228, 228, 228};
    std::array<u8, 8> pot_count_{};
    u8 allpot_ = 0xFF;
    bool pot_scanning_ = false;
    int pot_cycle_div_ = 0;

    // Base clock dividers
    int div64_ = 0;
    int div15_ = 0;

    // Poly LFSR states
    u32 poly4_ = 0x0F;
    u32 poly5_ = 0x1F;
    u32 poly9_ = 0x1FF;
    u32 poly17_ = 0x1FFFF;

    // Audio resampling & DC blocker
    double sample_accum_cycles_ = 0.0;
    double sample_sum_ = 0.0;
    int sample_count_ = 0;
    double dc_prev_in_ = 0.0;
    double dc_prev_out_ = 0.0;
    std::vector<i16> audio_buf_;

    void clockChannel(int idx);
    void reloadChannel(int idx);
    void stepPolys();
    float computeCurrentOutput() const;
};

} // namespace atari
