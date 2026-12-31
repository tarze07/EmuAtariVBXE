#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <cctype>
#include <SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include "core/system/atari_system.hpp"
#include "core/system/config_ini.hpp"
#include "core/media/wav_writer.hpp"
#include "app/debug_ui.hpp"

namespace {

void printUsage(const char* prog) {
    std::cout
        << "EmuAtariVBXE - Atari XL/XE + VBXE (FX 1.24 / FX 1.26) Emulator\n"
        << "Usage: " << prog << " [options]\n\n"
        << "Options:\n"
        << "  --config <file>         Load/save INI config file (default: emu_atari_vbxe.ini)\n"
        << "  --os <file>             Load 16 KB Atari XL/XE OS ROM (or AltirraOS)\n"
        << "  --basic <file>          Load 8 KB Atari BASIC ROM\n"
        << "  --xex <file>            Load Atari .XEX executable\n"
        << "  --atr <file>            Mount Atari .ATR disk image (D1:)\n"
        << "  --cas <file>            Mount Atari .CAS cassette tape\n"
        << "  --cart <file>           Insert Atari .CAR or 8KB/16KB .ROM cartridge\n"
        << "  --load-state <file>     Restore saved emulator state (.avxs) on startup\n"
        << "  --save-state <file>     Save state (.avxs) after --headless run (or F1 path)\n"
        << "  --pal                   PAL video standard (default, 49.86 Hz)\n"
        << "  --ntsc                  NTSC video standard (59.92 Hz)\n"
        << "  --stereo                Enable Stereo POKEY ($D210-$D21F right channel)\n"
        << "  --no-hle-sio            Disable HLE SIO ($E459), use hardware 19200 baud SIO only\n"
        << "  --no-covox              Disable 4-channel stereo Covox DAC ($D600-$D603)\n"
        << "  --no-rtime8             Disable R-Time 8 RTC ($D5B8-$D5BF)\n"
        << "  --mouse-paddle          Map host mouse X + LMB to Paddle 0 (POT0)\n"
        << "  --vbxe-ver <1.24|1.26>  VBXE FX core revision (default: 1.26)\n"
        << "  --vbxe-base <d640|d740> VBXE register base address (default: d640)\n"
        << "  --rambo                 Enable VBXE RAMBO A-core (256 KB shared VRAM)\n"
        << "  --memory <size>         RAM: 64k, 128k, 320k (RAMBO), compy320k, 576k (RAMBO 512K)\n"
        << "  --no-vbxe               Disable VBXE hardware\n"
        << "  --basic-on              Enable BASIC on boot (do not hold Option)\n"
        << "  --scale <1..4>          Window scale factor (default: 2)\n"
        << "  --fullscreen            Start in fullscreen mode (Alt+Enter toggles)\n"
        << "  --scanlines             Enable CRT scanlines overlay\n"
        << "  --debug                 Open with live 6502/VBXE debugger windows visible\n"
        << "  --headless <frames>     Run N frames headless and print framebuffer hash\n"
        << "  --dump-ppm <file>       Save final framebuffer as PPM image\n"
        << "  --dump-wav <file>       Record 16-bit 44.1 kHz stereo POKEY audio to WAV\n"
        << "  --help                  Show this help message\n\n"
        << "Controls:\n"
        << "  Arrows + R-Ctrl / Pad 1 Joystick 0 + Fire\n"
        << "  Numpad 8/2/4/6 + 0 / P2 Joystick 1 + Fire\n"
        << "  Mouse X + LMB           Paddle 0 (when Mouse as Paddle 0 enabled)\n"
        << "  Alt+Enter / Alt+M       Toggle Fullscreen / Toggle Menu Bar\n"
        << "  F1 / F10                Quick Save / Quick Load state (.avxs)\n"
        << "  F2 / F3 / F4            START / SELECT / OPTION\n"
        << "  F5                      Cold Reset\n"
        << "  F6 / F7 / F8 / F9       Pause / Step Op / Step Line / Step Frame\n"
        << "  F11                     Save screenshot (screenshot.ppm)\n"
        << "  F12                     Toggle live 6502 + VBXE Inspector (Dear ImGui)\n"
        << "  ESC                     Quit\n";
}

atari::u32 fnv1aHash(const atari::u32* data, std::size_t count) {
    atari::u32 h = 2166136261u;
    for (std::size_t i = 0; i < count; ++i) {
        atari::u32 v = data[i];
        h ^= (v & 0xFFu);         h *= 16777619u;
        h ^= ((v >> 8) & 0xFFu);  h *= 16777619u;
        h ^= ((v >> 16) & 0xFFu); h *= 16777619u;
        h ^= ((v >> 24) & 0xFFu); h *= 16777619u;
    }
    return h;
}

atari::u8 sdlToAtariScancode(SDL_Keycode key) {
    switch (key) {
        case SDLK_l: return 0x00;
        case SDLK_j: return 0x01;
        case SDLK_SEMICOLON: return 0x02;
        case SDLK_k: return 0x05;
        case SDLK_o: return 0x08;
        case SDLK_p: return 0x0A;
        case SDLK_u: return 0x0B;
        case SDLK_RETURN: return 0x0C;
        case SDLK_i: return 0x0D;
        case SDLK_MINUS: return 0x0E;
        case SDLK_EQUALS: return 0x0F;
        case SDLK_v: return 0x10;
        case SDLK_c: return 0x12;
        case SDLK_b: return 0x15;
        case SDLK_x: return 0x16;
        case SDLK_z: return 0x17;
        case SDLK_4: return 0x18;
        case SDLK_3: return 0x1A;
        case SDLK_6: return 0x1B;
        case SDLK_5: return 0x1D;
        case SDLK_2: return 0x1E;
        case SDLK_1: return 0x1F;
        case SDLK_COMMA: return 0x20;
        case SDLK_SPACE: return 0x21;
        case SDLK_PERIOD: return 0x22;
        case SDLK_n: return 0x23;
        case SDLK_m: return 0x25;
        case SDLK_SLASH: return 0x26;
        case SDLK_r: return 0x28;
        case SDLK_e: return 0x2A;
        case SDLK_y: return 0x2B;
        case SDLK_TAB: return 0x2C;
        case SDLK_t: return 0x2D;
        case SDLK_w: return 0x2E;
        case SDLK_q: return 0x2F;
        case SDLK_9: return 0x30;
        case SDLK_0: return 0x32;
        case SDLK_7: return 0x33;
        case SDLK_BACKSPACE: return 0x34;
        case SDLK_8: return 0x35;
        case SDLK_f: return 0x38;
        case SDLK_h: return 0x39;
        case SDLK_d: return 0x3A;
        case SDLK_g: return 0x3D;
        case SDLK_s: return 0x3E;
        case SDLK_a: return 0x3F;
        default: return 0xFF;
    }
}

void refreshGamepads(std::array<SDL_GameController*, 2>& pads) {
    for (auto*& p : pads) {
        if (p) {
            SDL_GameControllerClose(p);
            p = nullptr;
        }
    }
    int slot = 0;
    for (int i = 0; i < SDL_NumJoysticks() && slot < 2; ++i) {
        if (SDL_IsGameController(i)) {
            if (SDL_GameController* gc = SDL_GameControllerOpen(i)) {
                pads[slot++] = gc;
            }
        }
    }
}

std::string buildWindowTitle(const atari::SystemConfig& cfg) {
    std::string title = "EmuAtariVBXE - Atari XL/XE";
    if (cfg.vbxe_enabled) {
        title += (cfg.vbxe_version == atari::VbxeVersion::FX_1_26) ? " + VBXE FX 1.26" : " + VBXE FX 1.24";
        if (cfg.vbxe_rambo_core) title += " (RAMBO)";
    }
    if (cfg.stereo_pokey) title += " [Stereo]";
    title += (cfg.video_standard == atari::VideoStandard::PAL) ? " [PAL]" : " [NTSC]";
    return title;
}

SDL_Texture* createScanlineTexture(SDL_Renderer* renderer) {
    constexpr int kScanH = atari::FB_HEIGHT * 2; // 480 lines: alternating transparent & dark scanline
    SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STATIC, 2, kScanH);
    if (!tex) return nullptr;
    std::vector<atari::u32> pixels(2 * kScanH, 0x00000000u);
    for (int y = 0; y < kScanH; ++y) {
        atari::u32 c = (y & 1) ? 0xFF000000u : 0x00000000u;
        pixels[y * 2 + 0] = c;
        pixels[y * 2 + 1] = c;
    }
    SDL_UpdateTexture(tex, nullptr, pixels.data(), 2 * static_cast<int>(sizeof(atari::u32)));
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}

} // namespace

int main(int argc, char* argv[]) {
    std::string config_path = "emu_atari_vbxe.ini";
    // Pre-scan for --config so INI loads before CLI overrides
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--config") {
            config_path = argv[i + 1];
        }
    }

    atari::SystemConfig cfg;
    atari::loadConfigIni(config_path, cfg);

    int headless_frames = 0;
    bool start_debug = false;
    std::string dump_ppm_path;
    std::string dump_wav_path;
    std::string load_state_path;
    std::string save_state_path = "quicksave.avxs";
    bool explicit_save_state = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto needVal = [&](const std::string& flag) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << flag << "\n";
                std::exit(1);
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "--config") {
            config_path = needVal(arg);
        } else if (arg == "--os") {
            cfg.os_rom_path = needVal(arg);
        } else if (arg == "--basic") {
            cfg.basic_rom_path = needVal(arg);
        } else if (arg == "--xex") {
            cfg.xex_path = needVal(arg);
        } else if (arg == "--atr") {
            cfg.atr_path = needVal(arg);
        } else if (arg == "--cas") {
            cfg.cas_path = needVal(arg);
        } else if (arg == "--cart") {
            cfg.cart_path = needVal(arg);
        } else if (arg == "--load-state") {
            load_state_path = needVal(arg);
        } else if (arg == "--save-state") {
            save_state_path = needVal(arg);
            explicit_save_state = true;
        } else if (arg == "--pal") {
            cfg.video_standard = atari::VideoStandard::PAL;
        } else if (arg == "--ntsc") {
            cfg.video_standard = atari::VideoStandard::NTSC;
        } else if (arg == "--stereo") {
            cfg.stereo_pokey = true;
        } else if (arg == "--no-hle-sio") {
            cfg.hle_sio = false;
        } else if (arg == "--no-covox") {
            cfg.covox_enabled = false;
        } else if (arg == "--no-rtime8") {
            cfg.rtime8_enabled = false;
        } else if (arg == "--mouse-paddle") {
            cfg.mouse_paddle = true;
        } else if (arg == "--vbxe-ver") {
            std::string v = needVal(arg);
            if (v == "1.24") cfg.vbxe_version = atari::VbxeVersion::FX_1_24;
            else if (v == "1.26") cfg.vbxe_version = atari::VbxeVersion::FX_1_26;
            else {
                std::cerr << "Unknown VBXE version: " << v << " (expected 1.24 or 1.26)\n";
                return 1;
            }
        } else if (arg == "--vbxe-base") {
            std::string b = needVal(arg);
            if (b == "d640" || b == "D640" || b == "0xd640") cfg.vbxe_base = atari::VbxeBase::D640;
            else if (b == "d740" || b == "D740" || b == "0xd740") cfg.vbxe_base = atari::VbxeBase::D740;
            else {
                std::cerr << "Unknown VBXE base: " << b << " (expected d640 or d740)\n";
                return 1;
            }
        } else if (arg == "--memory") {
            std::string m = needVal(arg);
            for (auto& ch : m) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (m == "64k") cfg.memory_config = atari::MemoryConfig::XL_64K;
            else if (m == "128k") cfg.memory_config = atari::MemoryConfig::XE_128K;
            else if (m == "320k") cfg.memory_config = atari::MemoryConfig::RAMBO_320K;
            else if (m == "compy320k") cfg.memory_config = atari::MemoryConfig::COMPY_320K;
            else if (m == "576k") cfg.memory_config = atari::MemoryConfig::RAMBO_576K;
            else {
                std::cerr << "Unknown memory size: " << m << " (expected 64k, 128k, 320k, compy320k or 576k)\n";
                return 1;
            }
        } else if (arg == "--rambo") {
            cfg.vbxe_rambo_core = true;
            cfg.memory_config = atari::MemoryConfig::RAMBO_320K;
        } else if (arg == "--no-vbxe") {
            cfg.vbxe_enabled = false;
        } else if (arg == "--basic-on") {
            cfg.basic_enabled = true;
        } else if (arg == "--scale") {
            cfg.scale = std::clamp(std::stoi(needVal(arg)), 1, 4);
        } else if (arg == "--fullscreen") {
            cfg.fullscreen = true;
        } else if (arg == "--scanlines") {
            cfg.crt_scanlines = true;
        } else if (arg == "--debug") {
            start_debug = true;
        } else if (arg == "--headless") {
            headless_frames = std::max(1, std::stoi(needVal(arg)));
        } else if (arg == "--dump-ppm") {
            dump_ppm_path = needVal(arg);
        } else if (arg == "--dump-wav") {
            dump_wav_path = needVal(arg);
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        }
    }

    atari::AtariSystem sys;
    std::string err;
    if (!sys.initialize(cfg, &err)) {
        std::cerr << "Initialization error: " << err << "\n";
        return 1;
    }

    if (!load_state_path.empty()) {
        if (!sys.loadStateFile(load_state_path)) {
            std::cerr << "Failed to load state file: " << load_state_path << "\n";
            return 1;
        }
    }

    if (headless_frames > 0) {
        atari::WavWriter wav;
        if (!dump_wav_path.empty() && !wav.open(dump_wav_path, 44100, 2)) {
            std::cerr << "Failed to open WAV output: " << dump_wav_path << "\n";
            return 1;
        }

        std::vector<atari::i16> stereo_buf;
        auto t0 = std::chrono::steady_clock::now();
        for (int f = 0; f < headless_frames; ++f) {
            sys.runFrame();
            if (wav.isOpen()) {
                stereo_buf.clear();
                sys.consumeStereoAudioSamples(stereo_buf);
                wav.writeSamples(stereo_buf);
            }
        }
        auto t1 = std::chrono::steady_clock::now();
        if (wav.isOpen()) {
            wav.close();
            std::cout << "Saved stereo WAV to: " << dump_wav_path << "\n";
        }

        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        const auto& fb = sys.framebuffer();
        atari::u32 hash = fnv1aHash(fb.data(), fb.size());
        std::cout << "Headless run complete: " << headless_frames << " frames in "
                  << ms << " ms (" << (headless_frames * 1000.0 / std::max(ms, 0.001)) << " FPS)\n"
                  << "CPU cycles: " << sys.cpu().totalCycles()
                  << " | Framebuffer FNV1a: 0x" << std::hex << hash << std::dec << "\n";

        if (!dump_ppm_path.empty()) {
            if (sys.saveFramebufferPpm(dump_ppm_path)) {
                std::cout << "Saved PPM frame to: " << dump_ppm_path << "\n";
            } else {
                std::cerr << "Failed to save PPM frame to: " << dump_ppm_path << "\n";
                return 1;
            }
        }
        if (explicit_save_state) {
            if (sys.saveStateFile(save_state_path)) {
                std::cout << "Saved state to: " << save_state_path << "\n";
            } else {
                std::cerr << "Failed to save state to: " << save_state_path << "\n";
                return 1;
            }
        }
        return 0;
    }

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    std::array<SDL_GameController*, 2> gamepads{nullptr, nullptr};
    refreshGamepads(gamepads);

    constexpr int kCropX = 48;
    constexpr int kCropW = 672;
    constexpr int kCropH = atari::FB_HEIGHT;

    const int win_w = kCropW * sys.config().scale;
    const int win_h = kCropH * 2 * sys.config().scale;

    Uint32 win_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN;
    if (sys.config().fullscreen) {
        win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_Window* window = SDL_CreateWindow(
        buildWindowTitle(sys.config()).c_str(),
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        win_w, win_h,
        win_flags
    );
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        for (auto* p : gamepads) if (p) SDL_GameControllerClose(p);
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }

    SDL_Texture* texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        atari::FB_WIDTH,
        atari::FB_HEIGHT
    );
    SDL_SetTextureScaleMode(texture, sys.config().linear_filter ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);

    SDL_Texture* scanline_tex = createScanlineTexture(renderer);

    atari::DebugUi debug_ui;
    debug_ui.init(window, renderer);
    debug_ui.setVisible(start_debug);
    debug_ui.setMenuVisible(!sys.config().fullscreen);
    atari::DebugActions dbg_actions{};

    atari::WavWriter wav_rec;
    if (!dump_wav_path.empty()) {
        if (wav_rec.open(dump_wav_path, 44100, 2)) {
            dbg_actions.wav_recording = true;
        }
    }

    SDL_AudioSpec want{}, have{};
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    SDL_AudioDeviceID audio_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audio_dev != 0) {
        SDL_PauseAudioDevice(audio_dev, 0);
    }

    double measured_fps = sys.targetFps();
    std::vector<atari::i16> audio_samples;
    bool running = true;

    while (running) {
        auto frame_start = std::chrono::steady_clock::now();
        const double frame_ms = 1000.0 / sys.targetFps();

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            debug_ui.processEvent(ev);
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED || ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                refreshGamepads(gamepads);
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode sym = ev.key.keysym.sym;
                bool alt_held = (ev.key.keysym.mod & KMOD_ALT) != 0;
                if (alt_held && (sym == SDLK_RETURN || sym == SDLK_KP_ENTER)) {
                    dbg_actions.toggle_fullscreen = true;
                } else if (alt_held && sym == SDLK_m) {
                    debug_ui.toggleMenu();
                } else if (sym == SDLK_ESCAPE && !debug_ui.wantsKeyboard()) {
                    running = false;
                } else if (sym == SDLK_F1) {
                    dbg_actions.save_state = true;
                } else if (sym == SDLK_F10) {
                    dbg_actions.load_state = true;
                } else if (sym == SDLK_F12) {
                    debug_ui.toggle();
                    if (debug_ui.isVisible()) debug_ui.setMenuVisible(true);
                } else if (sym == SDLK_F5) {
                    dbg_actions.cold_reset = true;
                } else if (sym == SDLK_F6) {
                    if (dbg_actions.paused) sys.clearDebugTrap();
                    dbg_actions.paused = !dbg_actions.paused;
                } else if (sym == SDLK_F7) {
                    dbg_actions.paused = true;
                    dbg_actions.step_instruction = true;
                } else if (sym == SDLK_F8) {
                    dbg_actions.paused = true;
                    dbg_actions.step_scanline = true;
                } else if (sym == SDLK_F9) {
                    dbg_actions.paused = true;
                    dbg_actions.step_frame = true;
                } else if (sym == SDLK_F11) {
                    dbg_actions.save_screenshot = true;
                } else if (!debug_ui.wantsKeyboard()) {
                    atari::u8 sc = sdlToAtariScancode(sym);
                    if (sc != 0xFF) {
                        bool sh = (ev.key.keysym.mod & KMOD_SHIFT) != 0;
                        bool ct = (ev.key.keysym.mod & KMOD_CTRL) != 0;
                        sys.pokey().keyDown(sc, sh, ct);
                    }
                }
            } else if (ev.type == SDL_KEYUP && !debug_ui.wantsKeyboard()) {
                sys.pokey().keyUp();
            }
        }

        if (dbg_actions.quit_requested) {
            running = false;
            break;
        }

        // Handle file opened via built-in ImGui File Browser
        if (dbg_actions.pending_file_kind != atari::FileActionKind::None) {
            const std::string p = dbg_actions.pending_file_path;
            bool ok = false;
            switch (dbg_actions.pending_file_kind) {
                case atari::FileActionKind::OpenXex:
                    ok = sys.loadXex(p);
                    dbg_actions.status_message = ok ? "Loaded XEX" : "Failed to load XEX";
                    break;
                case atari::FileActionKind::MountAtr:
                    ok = sys.loadAtr(p);
                    dbg_actions.status_message = ok ? "Mounted ATR (D1:)" : "Failed to mount ATR";
                    break;
                case atari::FileActionKind::MountCas:
                    ok = sys.loadCas(p);
                    dbg_actions.status_message = ok ? "Mounted CAS tape" : "Failed to mount CAS";
                    break;
                case atari::FileActionKind::InsertCart:
                    ok = sys.loadCart(p);
                    if (ok) sys.reset(true);
                    dbg_actions.status_message = ok ? "Inserted Cartridge" : "Unsupported CAR/ROM";
                    break;
                case atari::FileActionKind::LoadOsRom:
                    ok = sys.loadOsRom(p);
                    if (ok) sys.reset(true);
                    dbg_actions.status_message = ok ? "Loaded OS ROM" : "Invalid 16KB OS ROM";
                    break;
                case atari::FileActionKind::LoadBasicRom:
                    ok = sys.loadBasicRom(p);
                    if (ok) sys.reset(true);
                    dbg_actions.status_message = ok ? "Loaded BASIC ROM" : "Invalid 8KB BASIC ROM";
                    break;
                case atari::FileActionKind::LoadState:
                    ok = sys.loadStateFile(p);
                    dbg_actions.status_message = ok ? "Loaded Save State" : "Invalid .avxs file";
                    break;
                default:
                    break;
            }
            dbg_actions.pending_file_kind = atari::FileActionKind::None;
            dbg_actions.pending_file_path.clear();
        }

        if (dbg_actions.apply_system_config) {
            sys.applyRuntimeConfig(sys.config());
            SDL_SetWindowTitle(window, buildWindowTitle(sys.config()).c_str());
            dbg_actions.apply_system_config = false;
        }
        if (dbg_actions.toggle_fullscreen) {
            bool fs = !sys.config().fullscreen;
            sys.mutableConfig().fullscreen = fs;
            SDL_SetWindowFullscreen(window, fs ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            debug_ui.setMenuVisible(!fs);
            dbg_actions.toggle_fullscreen = false;
        }
        if (dbg_actions.apply_video_settings) {
            SDL_SetTextureScaleMode(texture, sys.config().linear_filter ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
            if (!sys.config().fullscreen) {
                SDL_SetWindowSize(window, kCropW * sys.config().scale, kCropH * 2 * sys.config().scale);
            }
            dbg_actions.apply_video_settings = false;
        }
        if (dbg_actions.save_config) {
            bool ok = atari::saveConfigIni(config_path, sys.config());
            dbg_actions.status_message = ok ? ("Saved " + config_path) : "Failed to save INI";
            dbg_actions.save_config = false;
        }
        if (dbg_actions.cold_reset) {
            sys.reset(true);
            dbg_actions.status_message = "Cold Reset";
            dbg_actions.cold_reset = false;
        }
        if (dbg_actions.warm_reset) {
            sys.reset(false);
            dbg_actions.status_message = "Warm Reset";
            dbg_actions.warm_reset = false;
        }
        if (dbg_actions.save_state) {
            bool ok = sys.saveStateFile(save_state_path);
            dbg_actions.status_message = ok ? ("Saved " + save_state_path) : "Save State failed";
            dbg_actions.save_state = false;
        }
        if (dbg_actions.load_state) {
            bool ok = sys.loadStateFile(save_state_path);
            dbg_actions.status_message = ok ? ("Loaded " + save_state_path) : "Load State failed";
            dbg_actions.load_state = false;
        }
        if (dbg_actions.toggle_wav_rec) {
            if (wav_rec.isOpen()) {
                wav_rec.close();
                dbg_actions.wav_recording = false;
                dbg_actions.status_message = "WAV Recording stopped";
            } else {
                const std::string wp = dump_wav_path.empty() ? "recording.wav" : dump_wav_path;
                dbg_actions.wav_recording = wav_rec.open(wp, 44100, 2);
                dbg_actions.status_message = dbg_actions.wav_recording ? ("Recording " + wp) : "WAV open failed";
            }
            dbg_actions.toggle_wav_rec = false;
        }
        if (dbg_actions.save_screenshot) {
            const std::string out_path = dump_ppm_path.empty() ? "screenshot.ppm" : dump_ppm_path;
            bool ok = sys.saveFramebufferPpm(out_path);
            dbg_actions.status_message = ok ? ("Saved " + out_path) : "Screenshot failed";
            dbg_actions.save_screenshot = false;
        }

        if (!debug_ui.wantsKeyboard()) {
            const Uint8* ks = SDL_GetKeyboardState(nullptr);
            bool start_btn  = ks[SDL_SCANCODE_F2] != 0;
            bool select_btn = ks[SDL_SCANCODE_F3] != 0;
            bool option_btn = ks[SDL_SCANCODE_F4] != 0;

            // Joystick 0: Arrow keys + Right Ctrl (+ Gamepad 0)
            atari::u8 joy0 = 0x0F;
            if (ks[SDL_SCANCODE_UP])    joy0 &= ~0x01;
            if (ks[SDL_SCANCODE_DOWN])  joy0 &= ~0x02;
            if (ks[SDL_SCANCODE_LEFT])  joy0 &= ~0x04;
            if (ks[SDL_SCANCODE_RIGHT]) joy0 &= ~0x08;
            bool fire0 = ks[SDL_SCANCODE_RCTRL] != 0;

            // Joystick 1: Numpad 8/2/4/6 + Numpad 0 (+ Gamepad 1)
            atari::u8 joy1 = 0x0F;
            if (ks[SDL_SCANCODE_KP_8]) joy1 &= ~0x01;
            if (ks[SDL_SCANCODE_KP_2]) joy1 &= ~0x02;
            if (ks[SDL_SCANCODE_KP_4]) joy1 &= ~0x04;
            if (ks[SDL_SCANCODE_KP_6]) joy1 &= ~0x08;
            bool fire1 = ks[SDL_SCANCODE_KP_0] != 0;

            auto readGamepad = [&](SDL_GameController* gp, atari::u8& joy, bool& fire, bool map_console) {
                if (!gp) return;
                constexpr int kDeadzone = 10000;
                int ax = SDL_GameControllerGetAxis(gp, SDL_CONTROLLER_AXIS_LEFTX);
                int ay = SDL_GameControllerGetAxis(gp, SDL_CONTROLLER_AXIS_LEFTY);
                if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -kDeadzone)
                    joy &= ~0x01;
                if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > kDeadzone)
                    joy &= ~0x02;
                if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -kDeadzone)
                    joy &= ~0x04;
                if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > kDeadzone)
                    joy &= ~0x08;
                if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_A) ||
                    SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_B))
                    fire = true;
                if (map_console) {
                    if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_START)) start_btn = true;
                    if (SDL_GameControllerGetButton(gp, SDL_CONTROLLER_BUTTON_BACK))  select_btn = true;
                }
            };
            readGamepad(gamepads[0], joy0, fire0, true);
            readGamepad(gamepads[1], joy1, fire1, false);

            sys.gtia().setConsoleKeys(start_btn, select_btn, option_btn || sys.isBootOptionHeld());
            sys.setJoystick(0, joy0, fire0);
            sys.setJoystick(1, joy1, fire1);
        }

        // Optional Mouse -> Paddle 0 (POT0 + Paddle 0 fire on PORTA bit 2)
        if (sys.config().mouse_paddle && !debug_ui.wantsMouse()) {
            int mx = 0, my = 0, ww = 1, wh = 1;
            Uint32 mbtn = SDL_GetMouseState(&mx, &my);
            SDL_GetWindowSize(window, &ww, &wh);
            int clamped_x = std::clamp(mx, 0, std::max(ww - 1, 1));
            atari::u8 pot0 = static_cast<atari::u8>(228 - (clamped_x * 228) / std::max(ww - 1, 1));
            bool pfire0 = (mbtn & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0;
            sys.setPaddle(0, pot0, pfire0);
        } else {
            sys.pia().setPaddleFire(0, false);
        }

        if (!dbg_actions.paused) {
            sys.runFrame();
        } else if (dbg_actions.step_frame) {
            sys.clearDebugTrap();
            sys.runFrame();
            dbg_actions.step_frame = false;
        } else if (dbg_actions.step_scanline) {
            sys.stepScanline();
            dbg_actions.step_scanline = false;
        } else if (dbg_actions.step_instruction) {
            sys.stepInstruction();
            dbg_actions.step_instruction = false;
        }

        // Auto-pause and surface debugger when a 6502 breakpoint or memory watchpoint fires
        if (sys.hasDebugTrap() && !dbg_actions.paused) {
            dbg_actions.paused = true;
            debug_ui.setVisible(true);
            debug_ui.setMenuVisible(true);
            const auto tr = sys.lastDebugTrap();
            char msg[96];
            if (tr.kind == atari::DebugTrapKind::Breakpoint) {
                std::snprintf(msg, sizeof(msg), "BP hit @ $%04X", tr.addr);
            } else {
                std::snprintf(msg, sizeof(msg), "WP %s @ $%04X = $%02X",
                              tr.kind == atari::DebugTrapKind::WatchpointWrite ? "W" : "R",
                              tr.addr, tr.value);
            }
            dbg_actions.status_message = msg;
        }

        audio_samples.clear();
        sys.consumeStereoAudioSamples(audio_samples);
        if (!dbg_actions.paused && !audio_samples.empty()) {
            if (wav_rec.isOpen()) {
                wav_rec.writeSamples(audio_samples);
            }
            if (audio_dev != 0 && SDL_GetQueuedAudioSize(audio_dev) < static_cast<Uint32>(44100 * 4 / 15)) {
                SDL_QueueAudio(audio_dev, audio_samples.data(),
                               static_cast<Uint32>(audio_samples.size() * sizeof(atari::i16)));
            }
        }

        const auto& fb = sys.framebuffer();
        SDL_UpdateTexture(texture, nullptr, fb.data(), atari::FB_WIDTH * static_cast<int>(sizeof(atari::u32)));
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        int rw = 0, rh = 0;
        SDL_GetRendererOutputSize(renderer, &rw, &rh);
        const int top_margin = debug_ui.isMenuVisible() ? 20 : 0;
        const int avail_h = std::max(rh - top_margin, 1);

        double target_aspect = static_cast<double>(kCropW) / static_cast<double>(kCropH * 2);
        SDL_Rect dst_rect{};
        if (static_cast<double>(rw) / static_cast<double>(avail_h) > target_aspect) {
            dst_rect.h = avail_h;
            dst_rect.w = static_cast<int>(avail_h * target_aspect);
            dst_rect.x = (rw - dst_rect.w) / 2;
            dst_rect.y = top_margin;
        } else {
            dst_rect.w = rw;
            dst_rect.h = static_cast<int>(rw / target_aspect);
            dst_rect.x = 0;
            dst_rect.y = top_margin + (avail_h - dst_rect.h) / 2;
        }
        SDL_Rect src_rect{kCropX, 0, kCropW, kCropH};
        SDL_RenderCopy(renderer, texture, &src_rect, &dst_rect);

        if (sys.config().crt_scanlines && scanline_tex) {
            SDL_SetTextureAlphaMod(scanline_tex, static_cast<Uint8>(std::clamp(sys.config().scanline_alpha, 0, 220)));
            SDL_RenderCopy(renderer, scanline_tex, nullptr, &dst_rect);
        }

        debug_ui.render(sys, dbg_actions, measured_fps);
        SDL_RenderPresent(renderer);

        auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frame_start).count();
        if (elapsed < frame_ms) {
            std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(frame_ms - elapsed));
        }
        double total_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frame_start).count();
        if (total_ms > 0.1) {
            measured_fps = 0.9 * measured_fps + 0.1 * (1000.0 / total_ms);
        }
    }

    wav_rec.close();
    debug_ui.shutdown();
    if (scanline_tex) SDL_DestroyTexture(scanline_tex);
    for (auto* p : gamepads) if (p) SDL_GameControllerClose(p);
    if (audio_dev != 0) SDL_CloseAudioDevice(audio_dev);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
