#pragma once

#include <string>
#include <vector>
#include "core/types.hpp"

namespace atari {

struct XexSegment {
    u16 start_addr = 0;
    u16 end_addr = 0;
    std::vector<u8> data;
};

struct XexImage {
    std::vector<XexSegment> segments;
    bool has_run_addr = false;
    u16 run_addr = 0;
};

class AtrDisk {
public:
    bool loadFromFile(const std::string& path);
    bool loadFromBytes(const std::vector<u8>& bytes);

    bool isLoaded() const { return loaded_; }
    u16 sectorSize() const { return sector_size_; }
    u32 sectorCount() const { return sector_count_; }

    // 1-based Atari sector read
    bool readSector(u16 sector_num, std::vector<u8>& out) const;
    bool writeSector(u16 sector_num, const std::vector<u8>& data);

private:
    bool loaded_ = false;
    u16 sector_size_ = 128;
    u32 sector_count_ = 0;
    std::vector<u8> image_;
};

struct CasRecord {
    u16 baud = 600;
    u16 irg_ms = 0;
    std::vector<u8> data;
};

// Atari 8-bit cassette image (.CAS) parser (FUJI / baud / data chunks).
class CasTape {
public:
    bool loadFromFile(const std::string& path);
    bool loadFromBytes(const std::vector<u8>& bytes);
    void unload();
    void rewind();

    bool isLoaded() const { return !records_.empty(); }
    const std::vector<CasRecord>& records() const { return records_; }
    std::size_t recordCount() const { return records_.size(); }

private:
    std::vector<CasRecord> records_;
};

// File & format helpers
bool readBinaryFile(const std::string& path, std::vector<u8>& out);
bool parseXexBytes(const std::vector<u8>& bytes, XexImage& out);
bool loadXexFile(const std::string& path, XexImage& out);

} // namespace atari
