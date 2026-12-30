#pragma once

#include <array>
#include <string>
#include <vector>
#include "core/types.hpp"
#include "core/bus/memory_bus.hpp"
#include "core/cpu/mos6502.hpp"
#include "core/antic/antic.hpp"
#include "core/gtia/gtia.hpp"
#include "core/pokey/pokey.hpp"
#include "core/pia/pia.hpp"
#include "core/vbxe/vbxe.hpp"
#include "core/media/media.hpp"

namespace atari {

class AtariSystem {
public:
    AtariSystem();

    bool initialize(const SystemConfig& cfg, std::string* error_out = nullptr);
    void reset(bool cold = true);

    // Step execution
    void tickCycle();
    void stepInstruction();
    void stepScanline();
    void runFrame();
    void runCycles(u64 cycles);

    // Side-effect-free memory peek for disassembler/debugger
    u8 peekMemory(u16 addr) const;

    // Media loading & export
    bool loadXex(const std::string& path);
    bool loadXexBytes(const std::vector<u8>& bytes);
    bool loadAtr(const std::string& path);
    bool loadOsRom(const std::string& path);
    bool loadBasicRom(const std::string& path);
    bool saveFramebufferPpm(const std::string& path, bool crop_visible = true) const;

    // Install a self-contained 6502 + VBXE FX demo into RAM (used when no OS/XEX supplied)
    void installBuiltInVbxeDemo();

    // Output accessors
    const std::array<u32, FB_WIDTH * FB_HEIGHT>& framebuffer() const { return framebuffer_; }
    void consumeAudioSamples(std::vector<i16>& out) { pokey_.consumeAudioSamples(out); }
    double targetFps() const;

    // Subsystem accessors
    const SystemConfig& config() const { return cfg_; }
    MemoryBus& bus() { return bus_; }
    Mos6502C& cpu() { return cpu_; }
    Antic& antic() { return antic_; }
    Gtia& gtia() { return gtia_; }
    Pokey& pokey() { return pokey_; }
    Pia6520& pia() { return pia_; }
    VbxeCore& vbxe() { return vbxe_; }
    u64 frameCount() const { return frame_count_; }

private:
    SystemConfig cfg_{};

    MemoryBus bus_;
    Gtia gtia_;
    Pokey pokey_;
    Pia6520 pia_;
    VbxeCore vbxe_;
    Antic antic_;
    Mos6502C cpu_;
    AtrDisk disk_;

    std::array<u32, FB_WIDTH * FB_HEIGHT> framebuffer_{};
    u64 frame_count_ = 0;

    bool handleHleSio();
};

} // namespace atari
