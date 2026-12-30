#pragma once

#include <string>
#include "core/types.hpp"

namespace atari {

// Simple INI persistence for SystemConfig (emu_atari_vbxe.ini).
bool loadConfigIni(const std::string& path, SystemConfig& cfg);
bool saveConfigIni(const std::string& path, const SystemConfig& cfg);

} // namespace atari
