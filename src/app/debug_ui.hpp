#pragma once

#include <SDL.h>
#include "core/system/atari_system.hpp"

namespace atari {

struct DebugActions {
    bool paused = false;
    bool step_instruction = false;
    bool step_scanline = false;
    bool step_frame = false;
    bool cold_reset = false;
    bool save_screenshot = false;
    bool save_state = false;
    bool load_state = false;
    bool toggle_wav_rec = false;
    bool wav_recording = false;
};

class DebugUi {
public:
    DebugUi() = default;
    ~DebugUi();

    bool init(SDL_Window* window, SDL_Renderer* renderer);
    void shutdown();

    void processEvent(const SDL_Event& ev);
    void render(AtariSystem& sys, DebugActions& actions, double current_fps);

    bool isVisible() const { return visible_; }
    void setVisible(bool v) { visible_ = v; }
    void toggle() { visible_ = !visible_; }
    bool wantsKeyboard() const;

private:
    SDL_Renderer* renderer_ = nullptr;
    bool initialized_ = false;
    bool visible_ = false;
    int selected_palette_ = 1;
    u32 vram_view_addr_ = 0x00000;
};

} // namespace atari
