#pragma once

#include <deque>
#include <vector>
#include "core/types.hpp"
#include "core/media/media.hpp"

namespace atari {

class Pokey;
class Pia6520;

// Hardware-level Atari SIO serial bus (19200 baud disk D1: via POKEY SERIN/SEROUT + PIA COMMAND,
// plus .CAS cassette streaming via PIA MOTOR).
class SioBus {
public:
    SioBus(Pokey& pokey, Pia6520& pia, AtrDisk& disk, CasTape& tape);

    void configure(VideoStandard standard);
    void reset();
    void rewindTape();

    // Called from POKEY when CPU writes $D20D (SEROUT)
    void onSeroutByte(u8 byte);

    // Advance 1 machine cycle
    void tickCycle();

    static u8 computeChecksum(const u8* data, std::size_t len);

private:
    enum class State : u8 {
        IDLE,
        RECV_CMD,
        WAIT_WRITE_DATA,
        SENDING_RESPONSE
    };

    Pokey& pokey_;
    Pia6520& pia_;
    AtrDisk& disk_;
    CasTape& tape_;

    double cpu_hz_ = CPU_CLOCK_PAL;
    int cycles_per_sio_byte_ = 924; // ~19200 baud (10 bits/byte)

    State state_ = State::IDLE;
    bool prev_cmd_asserted_ = false;
    std::vector<u8> cmd_buf_;
    std::vector<u8> write_buf_;
    u16 pending_write_sector_ = 0;
    std::size_t expected_write_bytes_ = 0;

    std::deque<u8> rx_queue_;
    int rx_timer_ = 0;

    // Cassette playback cursor
    std::size_t cas_rec_idx_ = 0;
    std::size_t cas_byte_idx_ = 0;
    int cas_timer_ = 0;
    bool cas_in_irg_ = true;

    void processCommandFrame();
    void enqueueFrame(const std::vector<u8>& payload);
};

} // namespace atari
