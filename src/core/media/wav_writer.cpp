#include "core/media/wav_writer.hpp"

namespace atari {

namespace {

void putU16(u8* p, u16 v) {
    p[0] = static_cast<u8>(v & 0xFF);
    p[1] = static_cast<u8>((v >> 8) & 0xFF);
}

void putU32(u8* p, u32 v) {
    p[0] = static_cast<u8>(v & 0xFF);
    p[1] = static_cast<u8>((v >> 8) & 0xFF);
    p[2] = static_cast<u8>((v >> 16) & 0xFF);
    p[3] = static_cast<u8>((v >> 24) & 0xFF);
}

} // namespace

WavWriter::~WavWriter() {
    close();
}

bool WavWriter::open(const std::string& path, int sample_rate, int channels) {
    close();
    file_ = std::fopen(path.c_str(), "wb");
    if (!file_) return false;
    path_ = path;
    sample_rate_ = sample_rate;
    channels_ = channels;
    data_bytes_ = 0;
    writeHeader();
    return true;
}

void WavWriter::writeHeader() {
    if (!file_) return;
    u8 hdr[44]{};
    hdr[0] = 'R'; hdr[1] = 'I'; hdr[2] = 'F'; hdr[3] = 'F';
    putU32(hdr + 4, 36u + data_bytes_);
    hdr[8] = 'W'; hdr[9] = 'A'; hdr[10] = 'V'; hdr[11] = 'E';
    hdr[12] = 'f'; hdr[13] = 'm'; hdr[14] = 't'; hdr[15] = ' ';
    putU32(hdr + 16, 16u); // PCM fmt chunk size
    putU16(hdr + 20, 1u);  // AudioFormat = PCM
    putU16(hdr + 22, static_cast<u16>(channels_));
    putU32(hdr + 24, static_cast<u32>(sample_rate_));
    u32 byte_rate = static_cast<u32>(sample_rate_ * channels_ * 2);
    putU32(hdr + 28, byte_rate);
    putU16(hdr + 32, static_cast<u16>(channels_ * 2)); // BlockAlign
    putU16(hdr + 34, 16u);                             // BitsPerSample
    hdr[36] = 'd'; hdr[37] = 'a'; hdr[38] = 't'; hdr[39] = 'a';
    putU32(hdr + 40, data_bytes_);

    std::fseek(file_, 0, SEEK_SET);
    std::fwrite(hdr, 1, sizeof(hdr), file_);
}

void WavWriter::writeSamples(const i16* samples, std::size_t count) {
    if (!file_ || !samples || count == 0) return;
    std::fwrite(samples, sizeof(i16), count, file_);
    data_bytes_ += static_cast<u32>(count * sizeof(i16));
}

void WavWriter::close() {
    if (!file_) return;
    writeHeader();
    std::fclose(file_);
    file_ = nullptr;
}

} // namespace atari
