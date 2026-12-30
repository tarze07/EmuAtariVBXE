#include "app/debug_ui.hpp"
#include "core/debug/disasm6502.hpp"
#include "core/debug/vbxe_inspector.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#ifdef ENABLE_DEBUG_UI
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#endif

namespace atari {

#ifdef ENABLE_DEBUG_UI
namespace {

std::string lowerExt(const std::filesystem::path& p) {
    std::string ext = p.extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

bool parseHex16(const char* s, u16& out) {
    if (!s || !*s) return false;
    while (*s == ' ' || *s == '$') ++s;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!*s) return false;
    unsigned v = 0;
    if (std::sscanf(s, "%x", &v) != 1 || v > 0xFFFFu) return false;
    out = static_cast<u16>(v);
    return true;
}

} // namespace
#endif

DebugUi::~DebugUi() {
    shutdown();
}

bool DebugUi::init(SDL_Window* window, SDL_Renderer* renderer) {
#ifdef ENABLE_DEBUG_UI
    if (initialized_) return true;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);
    renderer_ = renderer;
    std::error_code ec;
    browser_dir_ = std::filesystem::current_path(ec);
    initialized_ = true;
    return true;
#else
    (void)window;
    (void)renderer;
    return false;
#endif
}

void DebugUi::shutdown() {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_) return;
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
#endif
}

void DebugUi::processEvent(const SDL_Event& ev) {
#ifdef ENABLE_DEBUG_UI
    if (initialized_ && (menu_visible_ || debug_visible_ || browser_open_)) {
        ImGui_ImplSDL2_ProcessEvent(&ev);
    }
#else
    (void)ev;
#endif
}

bool DebugUi::wantsKeyboard() const {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_ || (!menu_visible_ && !debug_visible_ && !browser_open_)) return false;
    return ImGui::GetIO().WantCaptureKeyboard || browser_open_;
#else
    return false;
#endif
}

bool DebugUi::wantsMouse() const {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_ || (!menu_visible_ && !debug_visible_ && !browser_open_)) return false;
    return ImGui::GetIO().WantCaptureMouse;
#else
    return false;
#endif
}

void DebugUi::openFileBrowser(FileActionKind kind, const char* title, std::vector<std::string> exts) {
    browser_open_ = true;
    browser_kind_ = kind;
    browser_title_ = title;
    browser_exts_ = std::move(exts);
    if (browser_dir_.empty()) {
        std::error_code ec;
        browser_dir_ = std::filesystem::current_path(ec);
    }
    std::snprintf(browser_path_buf_, sizeof(browser_path_buf_), "%s", browser_dir_.string().c_str());
}

void DebugUi::renderFileBrowser(DebugActions& actions) {
#ifdef ENABLE_DEBUG_UI
    if (!browser_open_) return;

    ImGui::SetNextWindowSize(ImVec2(560, 420), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(browser_title_.c_str(), &browser_open_)) {
        ImGui::SetNextItemWidth(-90.0f);
        if (ImGui::InputText("##Path", browser_path_buf_, sizeof(browser_path_buf_),
                             ImGuiInputTextFlags_EnterReturnsTrue)) {
            std::filesystem::path p(browser_path_buf_);
            std::error_code ec;
            if (std::filesystem::is_directory(p, ec)) {
                browser_dir_ = p;
            } else if (std::filesystem::is_regular_file(p, ec)) {
                actions.pending_file_kind = browser_kind_;
                actions.pending_file_path = p.string();
                browser_open_ = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Up (..)")) {
            if (browser_dir_.has_parent_path()) {
                browser_dir_ = browser_dir_.parent_path();
                std::snprintf(browser_path_buf_, sizeof(browser_path_buf_), "%s", browser_dir_.string().c_str());
            }
        }

        ImGui::Separator();
        ImGui::BeginChild("FileListScroll", ImVec2(0, -32), true);

        std::vector<std::filesystem::directory_entry> dirs;
        std::vector<std::filesystem::directory_entry> files;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(browser_dir_, ec)) {
            std::error_code sec;
            if (entry.is_directory(sec)) {
                dirs.push_back(entry);
            } else if (entry.is_regular_file(sec)) {
                if (browser_exts_.empty()) {
                    files.push_back(entry);
                } else {
                    std::string ext = lowerExt(entry.path());
                    if (std::find(browser_exts_.begin(), browser_exts_.end(), ext) != browser_exts_.end()) {
                        files.push_back(entry);
                    }
                }
            }
        }

        auto byName = [](const std::filesystem::directory_entry& a, const std::filesystem::directory_entry& b) {
            return a.path().filename().string() < b.path().filename().string();
        };
        std::sort(dirs.begin(), dirs.end(), byName);
        std::sort(files.begin(), files.end(), byName);

        for (const auto& d : dirs) {
            std::string label = "[DIR] " + d.path().filename().string();
            if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                if (ImGui::IsMouseDoubleClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
                    browser_dir_ = d.path();
                    std::snprintf(browser_path_buf_, sizeof(browser_path_buf_), "%s", browser_dir_.string().c_str());
                }
            }
        }
        for (const auto& f : files) {
            std::string label = f.path().filename().string();
            if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick)) {
                std::snprintf(browser_path_buf_, sizeof(browser_path_buf_), "%s", f.path().string().c_str());
                if (ImGui::IsMouseDoubleClicked(0)) {
                    actions.pending_file_kind = browser_kind_;
                    actions.pending_file_path = f.path().string();
                    browser_open_ = false;
                }
            }
        }
        ImGui::EndChild();

        if (ImGui::Button("Open")) {
            std::filesystem::path p(browser_path_buf_);
            std::error_code fec;
            if (std::filesystem::is_regular_file(p, fec)) {
                actions.pending_file_kind = browser_kind_;
                actions.pending_file_path = p.string();
                browser_open_ = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            browser_open_ = false;
        }
    }
    ImGui::End();
#else
    (void)actions;
#endif
}

void DebugUi::renderRamHexEditor(AtariSystem& sys) {
#ifdef ENABLE_DEBUG_UI
    if (!ram_hex_visible_) return;

    ImGui::SetNextWindowPos(ImVec2(12, 470), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(660, 320), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("64 KB RAM Hex Editor", &ram_hex_visible_)) {
        if (ImGui::Button("ZP"))    ram_view_addr_ = 0x0000;
        ImGui::SameLine();
        if (ImGui::Button("Stack")) ram_view_addr_ = 0x0100;
        ImGui::SameLine();
        if (ImGui::Button("$0200")) ram_view_addr_ = 0x0200;
        ImGui::SameLine();
        if (ImGui::Button("$2000")) ram_view_addr_ = 0x2000;
        ImGui::SameLine();
        if (ImGui::Button("$4000")) ram_view_addr_ = 0x4000;
        ImGui::SameLine();
        if (ImGui::Button("$A000")) ram_view_addr_ = 0xA000;
        ImGui::SameLine();
        if (ImGui::Button("<<")) ram_view_addr_ = static_cast<u16>(ram_view_addr_ - 0x100);
        ImGui::SameLine();
        if (ImGui::Button(">>")) ram_view_addr_ = static_cast<u16>(ram_view_addr_ + 0x100);
        ImGui::SameLine();
        int view_i = static_cast<int>(ram_view_addr_);
        ImGui::SetNextItemWidth(76.0f);
        if (ImGui::InputInt("Addr", &view_i, 0, 0, ImGuiInputTextFlags_CharsHexadecimal)) {
            ram_view_addr_ = static_cast<u16>(view_i & 0xFFF0);
        }

        // Quick Poke bar
        int edit_a = static_cast<int>(ram_edit_addr_);
        int edit_v = static_cast<int>(ram_edit_val_);
        ImGui::SetNextItemWidth(76.0f);
        if (ImGui::InputInt("Poke $", &edit_a, 0, 0, ImGuiInputTextFlags_CharsHexadecimal)) {
            ram_edit_addr_ = static_cast<u16>(edit_a & 0xFFFF);
            ram_edit_val_ = sys.peekMemory(ram_edit_addr_);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(54.0f);
        if (ImGui::InputInt("Val $", &edit_v, 0, 0, ImGuiInputTextFlags_CharsHexadecimal)) {
            ram_edit_val_ = static_cast<u8>(edit_v & 0xFF);
        }
        ImGui::SameLine();
        if (ImGui::Button("Write Byte")) {
            sys.pokeMemory(ram_edit_addr_, ram_edit_val_);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(click any byte below to select)");

        ImGui::Separator();
        ImGui::BeginChild("RamHexGrid", ImVec2(0, 0), true);
        for (int row = 0; row < 16; ++row) {
            u16 row_base = static_cast<u16>(ram_view_addr_ + row * 16);
            ImGui::Text("$%04X:", row_base);
            char ascii[17]{};
            for (int col = 0; col < 16; ++col) {
                u16 a = static_cast<u16>(row_base + col);
                u8 b = sys.peekMemory(a);
                ascii[col] = (b >= 32 && b < 127) ? static_cast<char>(b) : '.';

                ImGui::SameLine(0.0f, (col == 8) ? 10.0f : 4.0f);
                char btn[16];
                std::snprintf(btn, sizeof(btn), "%02X##r%04X", b, a);
                bool selected = (a == ram_edit_addr_);
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.9f, 0.2f, 1.0f));
                }
                if (ImGui::Selectable(btn, selected, 0, ImVec2(18.0f, 0.0f))) {
                    ram_edit_addr_ = a;
                    ram_edit_val_ = b;
                }
                if (selected) ImGui::PopStyleColor();
            }
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::TextDisabled("|%s|", ascii);
        }
        ImGui::EndChild();
    }
    ImGui::End();
#else
    (void)sys;
#endif
}

void DebugUi::render(AtariSystem& sys, DebugActions& actions, double current_fps) {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_ || (!menu_visible_ && !debug_visible_ && !ram_hex_visible_ && !browser_open_)) return;

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    SystemConfig& cfg = sys.mutableConfig();

    // 0. Main Top Menu Bar (File / System / VBXE / Video / Debug)
    if (menu_visible_ && ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Open Executable (.XEX)...")) {
                openFileBrowser(FileActionKind::OpenXex, "Open Atari Executable (.XEX)", {".xex", ".exe", ".com", ".obx"});
            }
            if (ImGui::MenuItem("Mount Disk D1: (.ATR)...")) {
                openFileBrowser(FileActionKind::MountAtr, "Mount Atari Disk (.ATR)", {".atr"});
            }
            if (ImGui::MenuItem("Mount Cassette (.CAS)...")) {
                openFileBrowser(FileActionKind::MountCas, "Mount Atari Cassette (.CAS)", {".cas"});
            }
            if (ImGui::MenuItem("Insert Cartridge (.CAR/.ROM)...")) {
                openFileBrowser(FileActionKind::InsertCart, "Insert Atari Cartridge (.CAR/.ROM)", {".car", ".rom", ".bin"});
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Load OS ROM (Atari XL / AltirraOS)...")) {
                openFileBrowser(FileActionKind::LoadOsRom, "Load 16 KB OS ROM", {".rom", ".bin"});
            }
            if (ImGui::MenuItem("Load BASIC ROM (8 KB)...")) {
                openFileBrowser(FileActionKind::LoadBasicRom, "Load 8 KB BASIC ROM", {".rom", ".bin"});
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Quick Save State", "F1")) actions.save_state = true;
            if (ImGui::MenuItem("Quick Load State", "F10")) actions.load_state = true;
            if (ImGui::MenuItem("Load State (.avxs)...")) {
                openFileBrowser(FileActionKind::LoadState, "Load Save State (.avxs)", {".avxs"});
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save Screenshot (.PPM)", "F11")) actions.save_screenshot = true;
            if (ImGui::MenuItem(actions.wav_recording ? "Stop WAV Recording" : "Start WAV Recording")) {
                actions.toggle_wav_rec = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save Config (emu_atari_vbxe.ini)")) actions.save_config = true;
            if (ImGui::MenuItem("Quit", "ESC")) actions.quit_requested = true;
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("System")) {
            if (ImGui::MenuItem("Cold Reset", "F5")) actions.cold_reset = true;
            if (ImGui::MenuItem("Warm Reset")) actions.warm_reset = true;
            if (ImGui::MenuItem(actions.paused ? "Resume" : "Pause", "F6")) {
                if (actions.paused) sys.clearDebugTrap();
                actions.paused = !actions.paused;
            }
            ImGui::Separator();
            bool is_pal = (cfg.video_standard == VideoStandard::PAL);
            if (ImGui::MenuItem("PAL (49.86 Hz)", nullptr, is_pal)) {
                cfg.video_standard = VideoStandard::PAL;
                actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("NTSC (59.92 Hz)", nullptr, !is_pal)) {
                cfg.video_standard = VideoStandard::NTSC;
                actions.apply_system_config = true;
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Memory")) {
                if (ImGui::MenuItem("64 KB (XL)", nullptr, cfg.memory_config == MemoryConfig::XL_64K)) {
                    cfg.memory_config = MemoryConfig::XL_64K; actions.apply_system_config = true;
                }
                if (ImGui::MenuItem("128 KB (130XE)", nullptr, cfg.memory_config == MemoryConfig::XE_128K)) {
                    cfg.memory_config = MemoryConfig::XE_128K; actions.apply_system_config = true;
                }
                if (ImGui::MenuItem("320 KB (RAMBO)", nullptr, cfg.memory_config == MemoryConfig::RAMBO_320K)) {
                    cfg.memory_config = MemoryConfig::RAMBO_320K; actions.apply_system_config = true;
                }
                if (ImGui::MenuItem("320 KB (CompyShop)", nullptr, cfg.memory_config == MemoryConfig::COMPY_320K)) {
                    cfg.memory_config = MemoryConfig::COMPY_320K; actions.apply_system_config = true;
                }
                if (ImGui::MenuItem("576 KB (RAMBO 512K)", nullptr, cfg.memory_config == MemoryConfig::RAMBO_576K)) {
                    cfg.memory_config = MemoryConfig::RAMBO_576K; actions.apply_system_config = true;
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Stereo POKEY ($D210)", nullptr, &cfg.stereo_pokey)) {
                actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("Covox 4-ch DAC ($D600)", nullptr, &cfg.covox_enabled)) {
                actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("R-Time 8 RTC ($D5B8)", nullptr, &cfg.rtime8_enabled)) {
                actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("BASIC Enabled on Boot", nullptr, &cfg.basic_enabled)) {
                actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("Fast HLE SIO ($E459)", nullptr, &cfg.hle_sio)) {
                actions.apply_system_config = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Mouse as Paddle 0 (POT0)", nullptr, &cfg.mouse_paddle)) {
                actions.apply_system_config = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("VBXE")) {
            if (ImGui::MenuItem("VBXE Enabled", nullptr, &cfg.vbxe_enabled)) {
                actions.apply_system_config = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("FX 1.26 Core", nullptr, cfg.vbxe_version == VbxeVersion::FX_1_26)) {
                cfg.vbxe_version = VbxeVersion::FX_1_26; actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("FX 1.24 Core", nullptr, cfg.vbxe_version == VbxeVersion::FX_1_24)) {
                cfg.vbxe_version = VbxeVersion::FX_1_24; actions.apply_system_config = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Base $D640", nullptr, cfg.vbxe_base == VbxeBase::D640)) {
                cfg.vbxe_base = VbxeBase::D640; actions.apply_system_config = true;
            }
            if (ImGui::MenuItem("Base $D740", nullptr, cfg.vbxe_base == VbxeBase::D740)) {
                cfg.vbxe_base = VbxeBase::D740; actions.apply_system_config = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("RAMBO A-core (256 KB VRAM)", nullptr, &cfg.vbxe_rambo_core)) {
                if (cfg.vbxe_rambo_core) cfg.memory_config = MemoryConfig::RAMBO_320K;
                actions.apply_system_config = true;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Video")) {
            if (ImGui::MenuItem("Fullscreen", "Alt+Enter", cfg.fullscreen)) {
                actions.toggle_fullscreen = true;
            }
            if (ImGui::MenuItem("CRT Scanlines", nullptr, &cfg.crt_scanlines)) {
                actions.apply_video_settings = true;
            }
            if (cfg.crt_scanlines) {
                ImGui::SetNextItemWidth(140.0f);
                if (ImGui::SliderInt("Scanline Opacity", &cfg.scanline_alpha, 20, 200)) {
                    actions.apply_video_settings = true;
                }
            }
            if (ImGui::MenuItem("Smooth Linear Filter", nullptr, &cfg.linear_filter)) {
                actions.apply_video_settings = true;
            }
            ImGui::Separator();
            for (int s = 1; s <= 4; ++s) {
                char lbl[16];
                std::snprintf(lbl, sizeof(lbl), "Scale %dx", s);
                if (ImGui::MenuItem(lbl, nullptr, cfg.scale == s)) {
                    cfg.scale = s;
                    actions.apply_video_settings = true;
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Hide Menu Bar", "Alt+M")) {
                menu_visible_ = false;
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Debug")) {
            if (ImGui::MenuItem("6502 & VBXE Inspector", "F12", &debug_visible_)) {}
            if (ImGui::MenuItem("64 KB RAM Hex Editor", nullptr, &ram_hex_visible_)) {}
            ImGui::Separator();
            if (ImGui::MenuItem("Step Instruction", "F7")) { actions.paused = true; actions.step_instruction = true; }
            if (ImGui::MenuItem("Step Scanline", "F8")) { actions.paused = true; actions.step_scanline = true; }
            if (ImGui::MenuItem("Step Frame", "F9")) { actions.paused = true; actions.step_frame = true; }
            ImGui::EndMenu();
        }

        if (!actions.status_message.empty()) {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1.0f), "%s", actions.status_message.c_str());
        }
        ImGui::EndMainMenuBar();
    }

    renderFileBrowser(actions);
    renderRamHexEditor(sys);

    if (debug_visible_) {
        // 1. CPU & Execution Control Window
        ImGui::SetNextWindowPos(ImVec2(12, 30), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(345, 455), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("6502C Debugger & Control", &debug_visible_)) {
            if (ImGui::Button(actions.paused ? "Resume (F6)" : "Pause (F6)")) {
                if (actions.paused) sys.clearDebugTrap();
                actions.paused = !actions.paused;
            }
            ImGui::SameLine();
            if (ImGui::Button("Step Op")) actions.step_instruction = true;
            ImGui::SameLine();
            if (ImGui::Button("Line")) actions.step_scanline = true;
            ImGui::SameLine();
            if (ImGui::Button("Frame")) actions.step_frame = true;

            if (ImGui::Button("Cold Reset (F5)")) actions.cold_reset = true;
            ImGui::SameLine();
            if (ImGui::Button("RAM Hex")) ram_hex_visible_ = !ram_hex_visible_;
            ImGui::SameLine();
            if (ImGui::Button("PPM (F11)")) actions.save_screenshot = true;

            if (ImGui::Button("Save State (F1)")) actions.save_state = true;
            ImGui::SameLine();
            if (ImGui::Button("Load State (F10)")) actions.load_state = true;
            ImGui::SameLine();
            if (ImGui::Button(actions.wav_recording ? "Stop WAV" : "Rec WAV")) {
                actions.toggle_wav_rec = true;
            }

            if (sys.hasDebugTrap()) {
                const auto tr = sys.lastDebugTrap();
                ImGui::Separator();
                if (tr.kind == DebugTrapKind::Breakpoint) {
                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "TRAP: Breakpoint @ $%04X", tr.addr);
                } else {
                    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), "TRAP: Watch %s @ $%04X = $%02X (PC=$%04X)",
                                       tr.kind == DebugTrapKind::WatchpointWrite ? "WRITE" : "READ",
                                       tr.addr, tr.value, tr.pc);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Clear")) {
                    sys.clearDebugTrap();
                }
            }

            ImGui::Separator();
            const auto& cpu = sys.cpu();
            const u8 p = cpu.p();
            ImGui::Text("FPS: %.1f | Frame: %llu | Line: %3d Cyc: %3d",
                        current_fps, static_cast<unsigned long long>(sys.frameCount()),
                        sys.antic().scanline(), sys.antic().cycle());
            ImGui::Text("PC:$%04X  A:$%02X  X:$%02X  Y:$%02X  SP:$%02X",
                        cpu.pc(), cpu.a(), cpu.x(), cpu.y(), cpu.sp());
            ImGui::Text("P: $%02X  [%c%c-%c%c%c%c%c]  %s",
                        p,
                        (p & 0x80) ? 'N' : '.', (p & 0x40) ? 'V' : '.',
                        (p & 0x10) ? 'B' : '.', (p & 0x08) ? 'D' : '.',
                        (p & 0x04) ? 'I' : '.', (p & 0x02) ? 'Z' : '.',
                        (p & 0x01) ? 'C' : '.',
                        cpu.isHalted() ? "HALT" : (cpu.isJammed() ? "JAM" : "RUN"));

            ImGui::Separator();
            if (ImGui::BeginTabBar("CpuDebugTabs")) {
                if (ImGui::BeginTabItem("Disassembly")) {
                    ImGui::TextDisabled("Click line to toggle breakpoint");
                    ImGui::BeginChild("DisasmScroll", ImVec2(0, 0), true);
                    u16 addr = cpu.pc();
                    auto peek = [&](u16 a) -> u8 { return sys.peekMemory(a); };
                    for (int i = 0; i < 16; ++i) {
                        DisasmLine dl = disassemble6502(addr, peek);
                        char bytes_str[16]{};
                        if (dl.length == 1) std::snprintf(bytes_str, sizeof(bytes_str), "%02X      ", dl.bytes[0]);
                        else if (dl.length == 2) std::snprintf(bytes_str, sizeof(bytes_str), "%02X %02X   ", dl.bytes[0], dl.bytes[1]);
                        else std::snprintf(bytes_str, sizeof(bytes_str), "%02X %02X %02X", dl.bytes[0], dl.bytes[1], dl.bytes[2]);

                        bool has_bp = sys.hasBreakpoint(dl.addr);
                        char row_buf[128]{};
                        std::snprintf(row_buf, sizeof(row_buf), "%c%c$%04X: %s  %s##d%d",
                                      has_bp ? '*' : ' ',
                                      (i == 0) ? '>' : ' ',
                                      dl.addr, bytes_str, dl.text.c_str(), i);
                        if (has_bp) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
                        } else if (i == 0) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.9f, 0.2f, 1.0f));
                        }
                        if (ImGui::Selectable(row_buf, false)) {
                            sys.toggleBreakpoint(dl.addr);
                        }
                        if (has_bp || i == 0) ImGui::PopStyleColor();
                        addr = static_cast<u16>(addr + dl.length);
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Break / Watch")) {
                    ImGui::TextUnformatted("Execution Breakpoint (PC):");
                    ImGui::SetNextItemWidth(76.0f);
                    ImGui::InputText("##bp_addr", bp_addr_buf_, sizeof(bp_addr_buf_), ImGuiInputTextFlags_CharsHexadecimal);
                    ImGui::SameLine();
                    if (ImGui::Button("Add BP")) {
                        u16 a = 0;
                        if (parseHex16(bp_addr_buf_, a)) sys.addBreakpoint(a);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Clear BPs")) sys.clearAllBreakpoints();

                    auto bps = sys.listBreakpoints();
                    for (u16 b : bps) {
                        ImGui::Text("  BP $%04X", b);
                        ImGui::SameLine();
                        char del[24];
                        std::snprintf(del, sizeof(del), "X##bp%04X", b);
                        if (ImGui::SmallButton(del)) sys.removeBreakpoint(b);
                    }

                    ImGui::Separator();
                    ImGui::TextUnformatted("Memory Watchpoint:");
                    ImGui::SetNextItemWidth(76.0f);
                    ImGui::InputText("##wp_addr", wp_addr_buf_, sizeof(wp_addr_buf_), ImGuiInputTextFlags_CharsHexadecimal);
                    ImGui::SameLine();
                    ImGui::Checkbox("R", &wp_on_read_);
                    ImGui::SameLine();
                    ImGui::Checkbox("W", &wp_on_write_);
                    ImGui::SameLine();
                    if (ImGui::Button("Add WP")) {
                        u16 a = 0;
                        if (parseHex16(wp_addr_buf_, a) && (wp_on_read_ || wp_on_write_)) {
                            sys.setWatchpoint(a, wp_on_read_, wp_on_write_);
                        }
                    }
                    if (ImGui::SmallButton("Clear WPs")) sys.clearAllWatchpoints();

                    auto wps = sys.listWatchpoints();
                    for (const auto& [wa, wf] : wps) {
                        ImGui::Text("  WP $%04X [%c%c]", wa,
                                    (wf & MemoryBus::WATCH_READ) ? 'R' : '-',
                                    (wf & MemoryBus::WATCH_WRITE) ? 'W' : '-');
                        ImGui::SameLine();
                        char del[24];
                        std::snprintf(del, sizeof(del), "X##wp%04X", wa);
                        if (ImGui::SmallButton(del)) sys.clearWatchpoint(wa);
                    }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();

        // 2. VBXE Live Inspector Window
        ImGui::SetNextWindowPos(ImVec2(360, 30), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(520, 460), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("VBXE FX 1.24 / 1.26 Inspector", &debug_visible_)) {
            const auto st = sys.vbxe().debugState();
            if (!st.enabled) {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "VBXE is disabled (enable in VBXE menu)");
            } else if (ImGui::BeginTabBar("VbxeTabs")) {
                if (ImGui::BeginTabItem("Regs & MEMAC")) {
                    ImGui::Text("Core: FX 1.%02X%s | Base: $%04X",
                                static_cast<unsigned>(st.version),
                                st.rambo_core ? " (RAMBO A-core)" : "",
                                static_cast<unsigned>(st.base));
                    ImGui::Text("VIDEO_CONTROL: $%02X  [XDL:%d(latched:%d) XCOLOR:%d NO_TRANS:%d TRANS15:%d]",
                                st.video_control,
                                st.video_control & 1, st.xdl_enabled_latched ? 1 : 0,
                                (st.video_control >> 1) & 1,
                                (st.video_control >> 2) & 1,
                                (st.video_control >> 3) & 1);
                    ImGui::Text("XDL_ADR: $%05X | BL_ADR: $%05X | BLT_BUSY: %d",
                                st.xdl_adr, st.bl_adr, st.blt_active ? 1 : 0);
                    ImGui::Text("COLMASK: $%02X | COLDETECT: $%02X | BLT_COL: $%02X | IRQ: en=%d st=%d",
                                st.colmask, st.coldetect, st.blt_collision_code, st.irq_control, st.irq_status);
                    ImGui::Text("Priorities: P0=$%02X  P1=$%02X  P2=$%02X  P3=$%02X",
                                st.pri_regs[0], st.pri_regs[1], st.pri_regs[2], st.pri_regs[3]);

                    ImGui::Separator();
                    auto mem = decodeVbxeMemac(st);
                    ImGui::Text("MEMAC A: %s (CTRL=$%02X BANK=$%02X)",
                                mem.memac_a_active ? "ACTIVE" : "OFF", st.memac_control, st.memac_bank_sel);
                    if (mem.memac_a_active) {
                        ImGui::Text("  Atari $%04X-$%04X (%u KB) -> VRAM $%05X [CPU:%d ANTIC:%d]",
                                    mem.memac_a_base,
                                    static_cast<unsigned>(mem.memac_a_base + mem.memac_a_size - 1),
                                    mem.memac_a_size / 1024,
                                    mem.memac_a_vram_base,
                                    mem.memac_a_cpu ? 1 : 0, mem.memac_a_antic ? 1 : 0);
                    }
                    ImGui::Text("MEMAC B: $4000-$7FFF (16 KB) -> VRAM $%05X [CPU:%d ANTIC:%d] (REG=$%02X)",
                                mem.memac_b_vram_base,
                                mem.memac_b_cpu ? 1 : 0, mem.memac_b_antic ? 1 : 0,
                                st.memac_b_control);

                    ImGui::Separator();
                    ImGui::Text("ANTIC: DMACTL=$%02X DLIST=$%04X CHBASE=$%02X PMBASE=$%02X NMIEN=$%02X NMIST=$%02X",
                                sys.antic().dmactl(), sys.antic().dlist(), sys.antic().chbase(),
                                sys.antic().pmbase(), sys.antic().nmien(), sys.antic().nmist());
                    ImGui::Text("GTIA:  PRIOR=$%02X COLBK=$%02X PF=[%02X %02X %02X %02X] PM=[%02X %02X %02X %02X]",
                                sys.gtia().prior(), sys.gtia().colbk(),
                                sys.gtia().colpf(0), sys.gtia().colpf(1), sys.gtia().colpf(2), sys.gtia().colpf(3),
                                sys.gtia().colpm(0), sys.gtia().colpm(1), sys.gtia().colpm(2), sys.gtia().colpm(3));
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("XDL")) {
                    auto entries = decodeVbxeXdl(sys.vbxe(), 64);
                    ImGui::Text("XDL entries from $%05X (%zu decoded):", st.xdl_adr, entries.size());
                    ImGui::BeginChild("XdlList", ImVec2(0, 0), true);
                    for (std::size_t i = 0; i < entries.size(); ++i) {
                        const auto& e = entries[i];
                        ImGui::Text("#%02zu @$%05X [%04X] %-18s %s",
                                    i, e.vram_addr, e.xdlc, e.flags.c_str(), e.details.c_str());
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Blitter BCB")) {
                    auto bcbs = decodeVbxeBcbList(sys.vbxe(), 32);
                    ImGui::Text("Blitter list from $%05X (%zu BCBs):", st.bl_adr, bcbs.size());
                    ImGui::BeginChild("BcbList", ImVec2(0, 0), true);
                    for (std::size_t i = 0; i < bcbs.size(); ++i) {
                        const auto& b = bcbs[i];
                        ImGui::Text("#%02zu @$%05X %s %ux%u Z(%ux%u) %s",
                                    i, b.vram_addr, b.mode_name.c_str(),
                                    b.width, b.height, b.zoom_x, b.zoom_y,
                                    b.has_next ? "-> NEXT" : "[END]");
                        ImGui::Text("    SRC=$%05X(sx=%d,sy=%d) DST=$%05X(dx=%d,dy=%d) AND=$%02X XOR=$%02X COL=$%02X",
                                    b.src_adr, b.src_step_x, b.src_step_y,
                                    b.dst_adr, b.dst_step_x, b.dst_step_y,
                                    b.and_mask, b.xor_mask, b.col_mask);
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Palettes")) {
                    ImGui::RadioButton("Pal 0 (Atari)", &selected_palette_, 0); ImGui::SameLine();
                    ImGui::RadioButton("Pal 1 (OV)", &selected_palette_, 1); ImGui::SameLine();
                    ImGui::RadioButton("Pal 2", &selected_palette_, 2); ImGui::SameLine();
                    ImGui::RadioButton("Pal 3", &selected_palette_, 3);

                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    ImVec2 origin = ImGui::GetCursorScreenPos();
                    constexpr float cell = 18.0f;
                    for (int r = 0; r < 16; ++r) {
                        for (int c = 0; c < 16; ++c) {
                            int idx = r * 16 + c;
                            u32 argb = sys.vbxe().paletteColor(selected_palette_, idx);
                            u8 cr = static_cast<u8>((argb >> 16) & 0xFF);
                            u8 cg = static_cast<u8>((argb >> 8) & 0xFF);
                            u8 cb = static_cast<u8>(argb & 0xFF);
                            ImVec2 p0(origin.x + c * cell, origin.y + r * cell);
                            ImVec2 p1(p0.x + cell - 1, p0.y + cell - 1);
                            dl->AddRectFilled(p0, p1, IM_COL32(cr, cg, cb, 255));
                            if (ImGui::IsMouseHoveringRect(p0, p1)) {
                                ImGui::SetTooltip("Pal %d[$%02X]: RGB(%u, %u, %u)",
                                                  selected_palette_, idx, cr, cg, cb);
                            }
                        }
                    }
                    ImGui::Dummy(ImVec2(16 * cell, 16 * cell));
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("VRAM Hex")) {
                    int addr_i = static_cast<int>(vram_view_addr_);
                    if (ImGui::InputInt("VRAM Addr (hex)", &addr_i, 0x100, 0x1000, ImGuiInputTextFlags_CharsHexadecimal)) {
                        vram_view_addr_ = static_cast<u32>(addr_i) & 0x7FFF0u;
                    }
                    ImGui::BeginChild("VramHexScroll", ImVec2(0, 0), true);
                    for (u32 row = 0; row < 16; ++row) {
                        u32 base = (vram_view_addr_ + row * 16) & 0x7FFFFu;
                        char line[128]{};
                        int pos = std::snprintf(line, sizeof(line), "$%05X: ", base);
                        for (u32 col = 0; col < 16; ++col) {
                            u8 b = sys.vbxe().readVram(base + col);
                            pos += std::snprintf(line + pos, sizeof(line) - pos, "%02X ", b);
                        }
                        ImGui::TextUnformatted(line);
                    }
                    ImGui::EndChild();
                    ImGui::EndTabItem();
                }

                ImGui::EndTabBar();
            }
        }
        ImGui::End();
    }

    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
#else
    (void)sys;
    (void)actions;
    (void)current_fps;
#endif
}

} // namespace atari
