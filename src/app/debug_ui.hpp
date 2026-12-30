#pragma once

#include <SDL.h>
#include <filesystem>
#include <string>
#include <vector>
#include "core/system/atari_system.hpp"

namespace atari {

enum class FileActionKind : u8 {
    None = 0,
    OpenXex,
    MountAtr,
    MountCas,
    InsertCart,
    LoadOsRom,
    LoadBasicRom,
    LoadState
};

struct DebugActions {
    bool paused = false;
    bool step_instruction = false;
    bool step_scanline = false;
    bool step_frame = false;
    bool cold_reset = false;
    bool warm_reset = false;
    bool save_screenshot = false;
    bool save_state = false;
    bool load_state = false;
    bool toggle_wav_rec = false;
    bool wav_recording = false;
    bool save_config = false;
    bool toggle_fullscreen = false;
    bool apply_video_settings = false;
    bool apply_system_config = false;
    bool quit_requested = false;

    // Pending file selected via built-in ImGui file browser
    FileActionKind pending_file_kind = FileActionKind::None;
    std::string pending_file_path;

    // Status toast message shown briefly in menu bar
    std::string status_message;
};

class DebugUi {
public:
    DebugUi() = default;
    ~DebugUi();

    bool init(SDL_Window* window, SDL_Renderer* renderer);
    void shutdown();

    void processEvent(const SDL_Event& ev);
    void render(AtariSystem& sys, DebugActions& actions, double current_fps);

    bool isVisible() const { return debug_visible_; }
    void setVisible(bool v) { debug_visible_ = v; }
    void toggle() { debug_visible_ = !debug_visible_; }

    bool isRamHexVisible() const { return ram_hex_visible_; }
    void setRamHexVisible(bool v) { ram_hex_visible_ = v; }

    bool isMenuVisible() const { return menu_visible_; }
    void setMenuVisible(bool v) { menu_visible_ = v; }
    void toggleMenu() { menu_visible_ = !menu_visible_; }

    bool wantsKeyboard() const;
    bool wantsMouse() const;

private:
    SDL_Renderer* renderer_ = nullptr;
    bool initialized_ = false;
    bool menu_visible_ = true;
    bool debug_visible_ = false;
    bool ram_hex_visible_ = false;
    int selected_palette_ = 1;
    u32 vram_view_addr_ = 0x00000;

    // 64 KB RAM Hex Editor state
    u16 ram_view_addr_ = 0x2000;
    u16 ram_edit_addr_ = 0x2000;
    u8 ram_edit_val_ = 0x00;

    // Breakpoint / Watchpoint input state
    char bp_addr_buf_[16] = "2000";
    char wp_addr_buf_[16] = "D640";
    bool wp_on_read_ = false;
    bool wp_on_write_ = true;

    // Cross-platform ImGui file browser state
    bool browser_open_ = false;
    FileActionKind browser_kind_ = FileActionKind::None;
    std::string browser_title_;
    std::vector<std::string> browser_exts_;
    std::filesystem::path browser_dir_;
    char browser_path_buf_[512] = {};

    void openFileBrowser(FileActionKind kind, const char* title, std::vector<std::string> exts);
    void renderFileBrowser(DebugActions& actions);
    void renderRamHexEditor(AtariSystem& sys);
};

} // namespace atari
