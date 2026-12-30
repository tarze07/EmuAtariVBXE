#include "core/media/media.hpp"
#include <fstream>
#include <algorithm>

namespace atari {

bool readBinaryFile(const std::string& path, std::vector<u8>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    auto sz = f.tellg();
    if (sz < 0) return false;
    out.resize(static_cast<std::size_t>(sz));
    f.seekg(0, std::ios::beg);
    if (sz > 0 && !f.read(reinterpret_cast<char*>(out.data()), sz)) {
        return false;
    }
    return true;
}

bool parseXexBytes(const std::vector<u8>& bytes, XexImage& out) {
    out = XexImage{};
    if (bytes.size() < 6) return false;
    if (bytes[0] != 0xFF || bytes[1] != 0xFF) return false;

    std::size_t pos = 0;
    while (pos < bytes.size()) {
        // Optional $FFFF header before any segment
        if (pos + 2 <= bytes.size() && bytes[pos] == 0xFF && bytes[pos + 1] == 0xFF) {
            pos += 2;
            if (pos >= bytes.size()) break;
        }
        if (pos + 4 > bytes.size()) return false;

        u16 start = static_cast<u16>(bytes[pos] | (static_cast<u16>(bytes[pos + 1]) << 8));
        u16 end   = static_cast<u16>(bytes[pos + 2] | (static_cast<u16>(bytes[pos + 3]) << 8));
        pos += 4;
        if (end < start) return false;

        std::size_t len = static_cast<std::size_t>(end - start) + 1;
        if (pos + len > bytes.size()) return false;

        XexSegment seg;
        seg.start_addr = start;
        seg.end_addr = end;
        seg.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                        bytes.begin() + static_cast<std::ptrdiff_t>(pos + len));
        pos += len;

        // Track RUNAD ($02E0-$02E1)
        if (start <= 0x02E0 && end >= 0x02E1) {
            std::size_t off = 0x02E0 - start;
            out.run_addr = static_cast<u16>(seg.data[off] | (static_cast<u16>(seg.data[off + 1]) << 8));
            out.has_run_addr = true;
        }

        out.segments.push_back(std::move(seg));
    }
    return !out.segments.empty();
}

bool loadXexFile(const std::string& path, XexImage& out) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) return false;
    return parseXexBytes(bytes, out);
}

bool AtrDisk::loadFromFile(const std::string& path) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) return false;
    return loadFromBytes(bytes);
}

bool AtrDisk::loadFromBytes(const std::vector<u8>& bytes) {
    loaded_ = false;
    if (bytes.size() < 16) return false;
    // Nick Kennedy ATR magic $0296 (little-endian: 0x96, 0x02)
    if (bytes[0] != 0x96 || bytes[1] != 0x02) return false;

    u32 paras = static_cast<u32>(bytes[2]) |
                (static_cast<u32>(bytes[3]) << 8) |
                (static_cast<u32>(bytes[6]) << 16);
    u16 sec_sz = static_cast<u16>(bytes[4] | (static_cast<u16>(bytes[5]) << 8));
    if (sec_sz != 128 && sec_sz != 256) return false;

    std::size_t data_bytes = static_cast<std::size_t>(paras) * 16u;
    if (bytes.size() < 16 + data_bytes) {
        data_bytes = bytes.size() - 16;
    }

    image_.assign(bytes.begin() + 16, bytes.begin() + static_cast<std::ptrdiff_t>(16 + data_bytes));
    sector_size_ = sec_sz;

    // First 3 boot sectors are always 128 bytes in standard ATR images
    if (sec_sz == 128) {
        sector_count_ = static_cast<u32>(image_.size() / 128);
    } else {
        if (image_.size() >= 3 * 128) {
            sector_count_ = 3 + static_cast<u32>((image_.size() - 3 * 128) / 256);
        } else {
            sector_count_ = static_cast<u32>(image_.size() / 128);
        }
    }

    loaded_ = sector_count_ > 0;
    return loaded_;
}

bool AtrDisk::readSector(u16 sector_num, std::vector<u8>& out) const {
    if (!loaded_ || sector_num == 0 || sector_num > sector_count_) return false;
    std::size_t offset = 0;
    std::size_t len = 128;

    if (sector_num <= 3 || sector_size_ == 128) {
        offset = static_cast<std::size_t>(sector_num - 1) * 128u;
        len = 128;
    } else {
        offset = 3u * 128u + static_cast<std::size_t>(sector_num - 4) * 256u;
        len = 256;
    }

    if (offset + len > image_.size()) return false;
    out.assign(image_.begin() + static_cast<std::ptrdiff_t>(offset),
               image_.begin() + static_cast<std::ptrdiff_t>(offset + len));
    return true;
}

bool AtrDisk::writeSector(u16 sector_num, const std::vector<u8>& data) {
    if (!loaded_ || sector_num == 0 || sector_num > sector_count_) return false;
    std::size_t offset = 0;
    std::size_t len = 128;

    if (sector_num <= 3 || sector_size_ == 128) {
        offset = static_cast<std::size_t>(sector_num - 1) * 128u;
        len = 128;
    } else {
        offset = 3u * 128u + static_cast<std::size_t>(sector_num - 4) * 256u;
        len = 256;
    }

    if (data.size() < len || offset + len > image_.size()) return false;
    std::copy_n(data.begin(), len, image_.begin() + static_cast<std::ptrdiff_t>(offset));
    return true;
}

bool CasTape::loadFromFile(const std::string& path) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) return false;
    return loadFromBytes(bytes);
}

bool CasTape::loadFromBytes(const std::vector<u8>& bytes) {
    records_.clear();
    if (bytes.size() < 8) return false;
    if (!(bytes[0] == 'F' && bytes[1] == 'U' && bytes[2] == 'J' && bytes[3] == 'I')) {
        return false;
    }

    u16 cur_baud = 600;
    std::size_t pos = 0;
    while (pos + 8 <= bytes.size()) {
        char id[5] = {
            static_cast<char>(bytes[pos + 0]),
            static_cast<char>(bytes[pos + 1]),
            static_cast<char>(bytes[pos + 2]),
            static_cast<char>(bytes[pos + 3]),
            '\0'
        };
        u16 len = static_cast<u16>(bytes[pos + 4] | (static_cast<u16>(bytes[pos + 5]) << 8));
        u16 aux = static_cast<u16>(bytes[pos + 6] | (static_cast<u16>(bytes[pos + 7]) << 8));
        pos += 8;
        if (pos + len > bytes.size()) break;

        if (id[0] == 'b' && id[1] == 'a' && id[2] == 'u' && id[3] == 'd') {
            if (aux > 0) cur_baud = aux;
        } else if (id[0] == 'd' && id[1] == 'a' && id[2] == 't' && id[3] == 'a') {
            CasRecord rec;
            rec.baud = cur_baud;
            rec.irg_ms = aux;
            rec.data.assign(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                            bytes.begin() + static_cast<std::ptrdiff_t>(pos + len));
            records_.push_back(std::move(rec));
        }
        pos += len;
    }
    return !records_.empty();
}

void CasTape::unload() {
    records_.clear();
}

void CasTape::rewind() {
    // Cursor is maintained in SioBus; helper kept for API symmetry
}

} // namespace atari
