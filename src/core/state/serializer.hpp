#pragma once

#include <array>
#include <cstring>
#include <vector>
#include "core/types.hpp"

namespace atari {

class StateWriter {
public:
    explicit StateWriter(std::vector<u8>& buf) : buf_(buf) {}

    void writeU8(u8 v) { buf_.push_back(v); }
    void writeI8(i8 v) { writeU8(static_cast<u8>(v)); }
    void writeBool(bool v) { writeU8(v ? 1 : 0); }

    void writeU16(u16 v) {
        buf_.push_back(static_cast<u8>(v & 0xFF));
        buf_.push_back(static_cast<u8>((v >> 8) & 0xFF));
    }
    void writeI16(i16 v) { writeU16(static_cast<u16>(v)); }

    void writeU32(u32 v) {
        buf_.push_back(static_cast<u8>(v & 0xFF));
        buf_.push_back(static_cast<u8>((v >> 8) & 0xFF));
        buf_.push_back(static_cast<u8>((v >> 16) & 0xFF));
        buf_.push_back(static_cast<u8>((v >> 24) & 0xFF));
    }
    void writeI32(i32 v) { writeU32(static_cast<u32>(v)); }

    void writeU64(u64 v) {
        for (int i = 0; i < 8; ++i) {
            buf_.push_back(static_cast<u8>((v >> (i * 8)) & 0xFF));
        }
    }

    void writeDouble(double v) {
        u64 bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        writeU64(bits);
    }

    void writeBytes(const u8* data, std::size_t len) {
        buf_.insert(buf_.end(), data, data + len);
    }

private:
    std::vector<u8>& buf_;
};

class StateReader {
public:
    StateReader(const u8* data, std::size_t size) : data_(data), size_(size) {}

    bool ok() const { return ok_; }
    std::size_t remaining() const { return (pos_ <= size_) ? (size_ - pos_) : 0; }

    u8 readU8() {
        if (pos_ + 1 > size_) { ok_ = false; return 0; }
        return data_[pos_++];
    }
    i8 readI8() { return static_cast<i8>(readU8()); }
    bool readBool() { return readU8() != 0; }

    u16 readU16() {
        u16 lo = readU8();
        u16 hi = readU8();
        return static_cast<u16>(lo | (hi << 8));
    }
    i16 readI16() { return static_cast<i16>(readU16()); }

    u32 readU32() {
        u32 b0 = readU8();
        u32 b1 = readU8();
        u32 b2 = readU8();
        u32 b3 = readU8();
        return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
    }
    i32 readI32() { return static_cast<i32>(readU32()); }

    u64 readU64() {
        u64 v = 0;
        for (int i = 0; i < 8; ++i) {
            v |= static_cast<u64>(readU8()) << (i * 8);
        }
        return v;
    }

    double readDouble() {
        u64 bits = readU64();
        double v = 0.0;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

    void readBytes(u8* dst, std::size_t len) {
        if (pos_ + len > size_) {
            ok_ = false;
            return;
        }
        std::memcpy(dst, data_ + pos_, len);
        pos_ += len;
    }

private:
    const u8* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace atari
