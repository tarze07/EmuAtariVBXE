#pragma once

#include <cstdio>
#include <string>
#include <vector>
#include "core/types.hpp"

namespace atari {

// Zero-dependency 16-bit PCM Stereo/Mono RIFF WAVE recorder.
class WavWriter {
public:
    WavWriter() = default;
    ~WavWriter();

    bool open(const std::string& path, int sample_rate = 44100, int channels = 2);
    void writeSamples(const i16* samples, std::size_t count);
    void writeSamples(const std::vector<i16>& samples) { writeSamples(samples.data(), samples.size()); }
    void close();

    bool isOpen() const { return file_ != nullptr; }
    u32 dataBytesWritten() const { return data_bytes_; }
    const std::string& path() const { return path_; }

private:
    std::FILE* file_ = nullptr;
    std::string path_;
    int sample_rate_ = 44100;
    int channels_ = 2;
    u32 data_bytes_ = 0;

    void writeHeader();
};

} // namespace atari
