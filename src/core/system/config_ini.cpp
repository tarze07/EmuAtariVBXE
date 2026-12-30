#include "core/system/config_ini.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace atari {

namespace {

std::string trim(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool parseBool(const std::string& v) {
    std::string l = toLower(v);
    return l == "1" || l == "true" || l == "yes" || l == "on";
}

} // namespace

bool loadConfigIni(const std::string& path, SystemConfig& cfg) {
    std::ifstream f(path);
    if (!f) return false;

    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') {
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = toLower(trim(line.substr(0, eq)));
        std::string val = trim(line.substr(eq + 1));

        if (key == "video_standard") {
            cfg.video_standard = (toLower(val) == "ntsc") ? VideoStandard::NTSC : VideoStandard::PAL;
        } else if (key == "vbxe_enabled") {
            cfg.vbxe_enabled = parseBool(val);
        } else if (key == "vbxe_version") {
            cfg.vbxe_version = (val == "1.24") ? VbxeVersion::FX_1_24 : VbxeVersion::FX_1_26;
        } else if (key == "vbxe_base") {
            std::string lv = toLower(val);
            cfg.vbxe_base = (lv == "d740" || lv == "0xd740") ? VbxeBase::D740 : VbxeBase::D640;
        } else if (key == "vbxe_rambo_core") {
            cfg.vbxe_rambo_core = parseBool(val);
        } else if (key == "memory_config") {
            std::string lv = toLower(val);
            if (lv == "64k" || lv == "xl_64k") cfg.memory_config = MemoryConfig::XL_64K;
            else if (lv == "128k" || lv == "xe_128k") cfg.memory_config = MemoryConfig::XE_128K;
            else if (lv == "rambo_320k" || lv == "320k") cfg.memory_config = MemoryConfig::RAMBO_320K;
            else if (lv == "compy_320k") cfg.memory_config = MemoryConfig::COMPY_320K;
            else if (lv == "rambo_576k" || lv == "576k") cfg.memory_config = MemoryConfig::RAMBO_576K;
        } else if (key == "basic_enabled") {
            cfg.basic_enabled = parseBool(val);
        } else if (key == "stereo_pokey") {
            cfg.stereo_pokey = parseBool(val);
        } else if (key == "hle_sio") {
            cfg.hle_sio = parseBool(val);
        } else if (key == "covox_enabled") {
            cfg.covox_enabled = parseBool(val);
        } else if (key == "rtime8_enabled") {
            cfg.rtime8_enabled = parseBool(val);
        } else if (key == "mouse_paddle") {
            cfg.mouse_paddle = parseBool(val);
        } else if (key == "scale") {
            try { cfg.scale = std::clamp(std::stoi(val), 1, 4); } catch (...) {}
        } else if (key == "fullscreen") {
            cfg.fullscreen = parseBool(val);
        } else if (key == "crt_scanlines") {
            cfg.crt_scanlines = parseBool(val);
        } else if (key == "scanline_alpha") {
            try { cfg.scanline_alpha = std::clamp(std::stoi(val), 0, 220); } catch (...) {}
        } else if (key == "linear_filter") {
            cfg.linear_filter = parseBool(val);
        } else if (key == "os_rom_path") {
            cfg.os_rom_path = val;
        } else if (key == "basic_rom_path") {
            cfg.basic_rom_path = val;
        }
    }
    return true;
}

bool saveConfigIni(const std::string& path, const SystemConfig& cfg) {
    std::ofstream f(path);
    if (!f) return false;

    auto memStr = [&](MemoryConfig m) -> const char* {
        switch (m) {
            case MemoryConfig::XL_64K:     return "64k";
            case MemoryConfig::XE_128K:    return "128k";
            case MemoryConfig::RAMBO_320K: return "rambo_320k";
            case MemoryConfig::COMPY_320K: return "compy_320k";
            case MemoryConfig::RAMBO_576K: return "rambo_576k";
        }
        return "128k";
    };

    f << "# EmuAtariVBXE Configuration\n\n";
    f << "[system]\n";
    f << "video_standard = " << (cfg.video_standard == VideoStandard::NTSC ? "ntsc" : "pal") << "\n";
    f << "memory_config = " << memStr(cfg.memory_config) << "\n";
    f << "basic_enabled = " << (cfg.basic_enabled ? "true" : "false") << "\n";
    f << "stereo_pokey = " << (cfg.stereo_pokey ? "true" : "false") << "\n";
    f << "hle_sio = " << (cfg.hle_sio ? "true" : "false") << "\n";
    f << "covox_enabled = " << (cfg.covox_enabled ? "true" : "false") << "\n";
    f << "rtime8_enabled = " << (cfg.rtime8_enabled ? "true" : "false") << "\n";
    f << "mouse_paddle = " << (cfg.mouse_paddle ? "true" : "false") << "\n\n";

    f << "[vbxe]\n";
    f << "vbxe_enabled = " << (cfg.vbxe_enabled ? "true" : "false") << "\n";
    f << "vbxe_version = " << (cfg.vbxe_version == VbxeVersion::FX_1_24 ? "1.24" : "1.26") << "\n";
    f << "vbxe_base = " << (cfg.vbxe_base == VbxeBase::D740 ? "d740" : "d640") << "\n";
    f << "vbxe_rambo_core = " << (cfg.vbxe_rambo_core ? "true" : "false") << "\n\n";

    f << "[video]\n";
    f << "scale = " << cfg.scale << "\n";
    f << "fullscreen = " << (cfg.fullscreen ? "true" : "false") << "\n";
    f << "crt_scanlines = " << (cfg.crt_scanlines ? "true" : "false") << "\n";
    f << "scanline_alpha = " << cfg.scanline_alpha << "\n";
    f << "linear_filter = " << (cfg.linear_filter ? "true" : "false") << "\n\n";

    f << "[roms]\n";
    f << "os_rom_path = " << cfg.os_rom_path << "\n";
    f << "basic_rom_path = " << cfg.basic_rom_path << "\n";
    return f.good();
}

} // namespace atari
