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
#include "core/media/cartridge.hpp"
#include "core/sio/sio_bus.hpp"
#include "core/audio/covox.hpp"
#include "core/rtc/rtime8.hpp"

namespace atari {

class AtariSystem {
public:
    AtariSystem();

    bool initialize(const SystemConfig& cfg, std::string* error_out = nullptr);
    void applyRuntimeConfig(const SystemConfig& cfg);
    void reset(bool cold = true);

    // Step execution
    void tickCycle();
    void stepInstruction();
    void stepScanline();
    void runFrame();
    void runCycles(u64 cycles);

    // Side-effect-free memory peek/poke for disassembler and 64 KB RAM hex editor
    u8 peekMemory(u16 addr) const;
    void pokeMemory(u16 addr, u8 val);

    // 6502 execution breakpoints & memory read/write watchpoints
    void addBreakpoint(u16 addr);
    void removeBreakpoint(u16 addr);
    void toggleBreakpoint(u16 addr);
    void clearAllBreakpoints();
    bool hasBreakpoint(u16 addr) const { return breakpoints_[addr] != 0; }
    std::vector<u16> listBreakpoints() const;

    void setWatchpoint(u16 addr, bool on_read, bool on_write) { bus_.setWatchpoint(addr, on_read, on_write); }
    void clearWatchpoint(u16 addr) { bus_.clearWatchpoint(addr); }
    void clearAllWatchpoints() { bus_.clearAllWatchpoints(); }
    std::vector<std::pair<u16, u8>> listWatchpoints() const { return bus_.listWatchpoints(); }

    bool hasDebugTrap() const { return last_trap_.kind != DebugTrapKind::None; }
    DebugTrapEvent lastDebugTrap() const { return last_trap_; }
    void clearDebugTrap();

    // Controller helpers (2 joysticks + 4 paddles)
    void setJoystick(int port, u8 dir_mask_active_low, bool fire);
    void setPaddle(int idx, u8 value, bool fire);

    // Media loading & export
    bool loadXex(const std::string& path);
    bool loadXexBytes(const std::vector<u8>& bytes);
    bool loadAtr(const std::string& path);
    bool loadAtrBytes(const std::vector<u8>& bytes);
    bool loadCas(const std::string& path);
    bool loadCasBytes(const std::vector<u8>& bytes);
    bool loadCart(const std::string& path, std::string* error_out = nullptr);
    bool loadCartBytes(const std::vector<u8>& bytes, std::string* error_out = nullptr);
    bool loadOsRom(const std::string& path);
    bool loadBasicRom(const std::string& path);
    bool saveFramebufferPpm(const std::string& path, bool crop_visible = true) const;

    // Cycle-exact binary Save States (.avxs)
    void saveStateToBytes(std::vector<u8>& out) const;
    bool loadStateFromBytes(const std::vector<u8>& bytes);
    bool saveStateFile(const std::string& path) const;
    bool loadStateFile(const std::string& path);

    // Install a self-contained 6502 + VBXE FX demo into RAM (used when no OS/XEX supplied)
    void installBuiltInVbxeDemo();

    // Output accessors
    const std::vector<u32>& framebuffer() const { return framebuffer_; }
    void consumeAudioSamples(std::vector<i16>& out) { pokey_.consumeAudioSamples(out); }
    void consumeStereoAudioSamples(std::vector<i16>& out_interleaved);
    double targetFps() const;

    // Subsystem accessors
    const SystemConfig& config() const { return cfg_; }
    SystemConfig& mutableConfig() { return cfg_; }
    MemoryBus& bus() { return bus_; }
    Mos6502C& cpu() { return cpu_; }
    Antic& antic() { return antic_; }
    Gtia& gtia() { return gtia_; }
    Pokey& pokey() { return pokey_; }
    Pokey& pokeyRight() { return pokey_right_; }
    Pia6520& pia() { return pia_; }
    VbxeCore& vbxe() { return vbxe_; }
    Cartridge& cart() { return cart_; }
    AtrDisk& disk() { return disk_; }
    CasTape& tape() { return tape_; }
    SioBus& sio() { return sio_; }
    Covox& covox() { return covox_; }
    RTime8& rtime8() { return rtime8_; }
    u64 frameCount() const { return frame_count_; }
    bool isBootOptionHeld() const { return boot_option_held_; }

private:
    SystemConfig cfg_{};

    MemoryBus bus_;
    Gtia gtia_;
    Pokey pokey_;
    Pokey pokey_right_;
    Pia6520 pia_;
    VbxeCore vbxe_;
    Cartridge cart_;
    AtrDisk disk_;
    CasTape tape_;
    SioBus sio_;
    Covox covox_;
    RTime8 rtime8_;
    Antic antic_;
    Mos6502C cpu_;

    std::vector<u32> framebuffer_;
    std::vector<u8> breakpoints_;
    u32 breakpoint_count_ = 0;
    DebugTrapEvent last_trap_{};
    bool ignore_bp_once_ = false;
    u64 frame_count_ = 0;

    // .XEX binary loader in progress (an INIT routine is running between segments)
    XexImage xex_;
    std::size_t xex_next_segment_ = 0;
    bool xex_loading_ = false;
    bool boot_option_held_ = false;

    bool handleHleSio();
    bool runUntilDiskBoot(int max_frames);
    void enableInterruptsForXex();
    void continueXexLoad();
    void endFrame();
};

} // namespace atari
