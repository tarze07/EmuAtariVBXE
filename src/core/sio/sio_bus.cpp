#include "core/sio/sio_bus.hpp"
#include "core/pokey/pokey.hpp"
#include "core/pia/pia.hpp"
#include <algorithm>

namespace atari {

SioBus::SioBus(Pokey& pokey, Pia6520& pia, AtrDisk& disk, CasTape& tape)
    : pokey_(pokey), pia_(pia), disk_(disk), tape_(tape) {
    configure(VideoStandard::PAL);
    reset();
}

void SioBus::configure(VideoStandard standard) {
    cpu_hz_ = (standard == VideoStandard::PAL) ? CPU_CLOCK_PAL : CPU_CLOCK_NTSC;
    // Standard Atari SIO = 19200 baud, 10 bits/byte (1 start + 8 data + 1 stop)
    cycles_per_sio_byte_ = static_cast<int>(cpu_hz_ / 1920.0);
}

void SioBus::reset() {
    state_ = State::IDLE;
    prev_cmd_asserted_ = false;
    cmd_buf_.clear();
    write_buf_.clear();
    pending_write_sector_ = 0;
    expected_write_bytes_ = 0;
    rx_queue_.clear();
    rx_timer_ = 0;
    rewindTape();
}

void SioBus::rewindTape() {
    cas_rec_idx_ = 0;
    cas_byte_idx_ = 0;
    cas_timer_ = 0;
    cas_in_irg_ = true;
}

u8 SioBus::computeChecksum(const u8* data, std::size_t len) {
    u16 sum = 0;
    for (std::size_t i = 0; i < len; ++i) {
        sum += data[i];
        if (sum >= 256) {
            sum = (sum & 0xFF) + 1;
        }
    }
    return static_cast<u8>(sum & 0xFF);
}

void SioBus::enqueueFrame(const std::vector<u8>& payload) {
    for (u8 b : payload) rx_queue_.push_back(b);
    rx_queue_.push_back(computeChecksum(payload.data(), payload.size()));
}

void SioBus::onSeroutByte(u8 byte) {
    const bool cmd_active = pia_.commandLineAsserted();

    if (cmd_active) {
        if (state_ != State::RECV_CMD) {
            cmd_buf_.clear();
            state_ = State::RECV_CMD;
        }
        if (cmd_buf_.size() < 5) {
            cmd_buf_.push_back(byte);
        }
        if (cmd_buf_.size() == 5) {
            processCommandFrame();
        }
        return;
    }

    if (state_ == State::WAIT_WRITE_DATA) {
        write_buf_.push_back(byte);
        if (write_buf_.size() == expected_write_bytes_ + 1) {
            u8 expected_chk = computeChecksum(write_buf_.data(), expected_write_bytes_);
            u8 got_chk = write_buf_.back();
            write_buf_.pop_back();
            rx_queue_.clear();
            if (got_chk == expected_chk && disk_.writeSector(pending_write_sector_, write_buf_)) {
                rx_queue_.push_back('A');
                rx_queue_.push_back('C');
            } else {
                rx_queue_.push_back('N');
            }
            rx_timer_ = cycles_per_sio_byte_;
            state_ = State::SENDING_RESPONSE;
            write_buf_.clear();
        }
    }
}

void SioBus::processCommandFrame() {
    if (cmd_buf_.size() < 5) {
        state_ = State::IDLE;
        return;
    }

    const u8 dev  = cmd_buf_[0];
    const u8 cmd  = cmd_buf_[1];
    const u8 aux1 = cmd_buf_[2];
    const u8 aux2 = cmd_buf_[3];
    const u8 chk  = cmd_buf_[4];
    cmd_buf_.clear();

    u8 hdr[4] = { dev, cmd, aux1, aux2 };
    if (computeChecksum(hdr, 4) != chk) {
        state_ = State::IDLE;
        return;
    }

    // Respond only to D1: ($31) when a disk is mounted
    if (dev != 0x31 || !disk_.isLoaded()) {
        state_ = State::IDLE;
        return;
    }

    const u16 sector = static_cast<u16>(aux1 | (static_cast<u16>(aux2) << 8));
    rx_queue_.clear();

    switch (cmd) {
        case 0x52: { // 'R' Read sector
            std::vector<u8> sec;
            if (disk_.readSector(sector, sec)) {
                rx_queue_.push_back('A'); // ACK
                rx_queue_.push_back('C'); // COMPLETE
                enqueueFrame(sec);
            } else {
                rx_queue_.push_back('A');
                rx_queue_.push_back('E'); // ERROR
            }
            rx_timer_ = cycles_per_sio_byte_;
            state_ = State::SENDING_RESPONSE;
            break;
        }
        case 0x53: { // 'S' Status
            rx_queue_.push_back('A');
            rx_queue_.push_back('C');
            std::vector<u8> st = {
                static_cast<u8>(disk_.sectorSize() == 256 ? 0x20 : 0x00),
                0xFF, 0xE0, 0x00
            };
            enqueueFrame(st);
            rx_timer_ = cycles_per_sio_byte_;
            state_ = State::SENDING_RESPONSE;
            break;
        }
        case 0x4E: { // 'N' Read PERCOM block (12 bytes)
            rx_queue_.push_back('A');
            rx_queue_.push_back('C');
            u16 ssz = disk_.sectorSize();
            std::vector<u8> percom = {
                40, 0, 0, 18, 0,
                static_cast<u8>(ssz == 256 ? 4 : 0),
                static_cast<u8>(ssz >> 8),
                static_cast<u8>(ssz & 0xFF),
                0xFF, 0, 0, 0
            };
            enqueueFrame(percom);
            rx_timer_ = cycles_per_sio_byte_;
            state_ = State::SENDING_RESPONSE;
            break;
        }
        case 0x57: // 'W' Write sector with verify
        case 0x50: // 'P' Put sector without verify
            rx_queue_.push_back('A');
            rx_timer_ = cycles_per_sio_byte_;
            pending_write_sector_ = sector;
            expected_write_bytes_ = (sector <= 3) ? 128 : disk_.sectorSize();
            write_buf_.clear();
            state_ = State::WAIT_WRITE_DATA;
            break;
        default:
            rx_queue_.push_back('N'); // NAK
            rx_timer_ = cycles_per_sio_byte_;
            state_ = State::SENDING_RESPONSE;
            break;
    }
}

void SioBus::tickCycle() {
    const bool cmd_active = pia_.commandLineAsserted();
    if (cmd_active && !prev_cmd_asserted_) {
        cmd_buf_.clear();
        state_ = State::RECV_CMD;
    }
    prev_cmd_asserted_ = cmd_active;

    // 1. Stream pending disk SIO response bytes at 19200 baud
    if (!rx_queue_.empty()) {
        if (--rx_timer_ <= 0) {
            u8 b = rx_queue_.front();
            rx_queue_.pop_front();
            pokey_.receiveSerialByte(b);
            rx_timer_ = cycles_per_sio_byte_;
            if (rx_queue_.empty() && state_ == State::SENDING_RESPONSE) {
                state_ = State::IDLE;
            }
        }
        return;
    }

    // 2. Stream .CAS cassette data when PIA MOTOR line is ON
    if (pia_.motorLineOn() && tape_.isLoaded() && cas_rec_idx_ < tape_.recordCount()) {
        const auto& rec = tape_.records()[cas_rec_idx_];
        if (cas_in_irg_) {
            if (cas_timer_ <= 0) {
                cas_timer_ = static_cast<int>((cpu_hz_ * static_cast<double>(rec.irg_ms)) / 1000.0);
                if (cas_timer_ <= 0) cas_in_irg_ = false;
            } else if (--cas_timer_ <= 0) {
                cas_in_irg_ = false;
            }
        } else {
            if (--cas_timer_ <= 0) {
                if (cas_byte_idx_ < rec.data.size()) {
                    pokey_.receiveSerialByte(rec.data[cas_byte_idx_++]);
                    int baud = std::max<int>(rec.baud, 300);
                    cas_timer_ = static_cast<int>((cpu_hz_ * 10.0) / static_cast<double>(baud));
                } else {
                    ++cas_rec_idx_;
                    cas_byte_idx_ = 0;
                    cas_in_irg_ = true;
                    cas_timer_ = 0;
                }
            }
        }
    }
}

} // namespace atari
