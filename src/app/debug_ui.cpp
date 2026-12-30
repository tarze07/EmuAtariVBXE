#include "app/debug_ui.hpp"
#include "core/debug/disasm6502.hpp"
#include "core/debug/vbxe_inspector.hpp"
#include <cstdio>

#ifdef ENABLE_DEBUG_UI
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#endif

namespace atari {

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
    if (initialized_ && visible_) {
        ImGui_ImplSDL2_ProcessEvent(&ev);
    }
#else
    (void)ev;
#endif
}

bool DebugUi::wantsKeyboard() const {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_ || !visible_) return false;
    return ImGui::GetIO().WantCaptureKeyboard;
#else
    return false;
#endif
}

void DebugUi::render(AtariSystem& sys, DebugActions& actions, double current_fps) {
#ifdef ENABLE_DEBUG_UI
    if (!initialized_ || !visible_) return;

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    // 1. CPU & Execution Control Window
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330, 420), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("6502C Debugger & Control")) {
        if (ImGui::Button(actions.paused ? "Resume (F6)" : "Pause (F6)")) {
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
        if (ImGui::Button("PPM (F11)")) actions.save_screenshot = true;

        if (ImGui::Button("Save State (F1)")) actions.save_state = true;
        ImGui::SameLine();
        if (ImGui::Button("Load State (F10)")) actions.load_state = true;
        ImGui::SameLine();
        if (ImGui::Button(actions.wav_recording ? "Stop WAV" : "Rec WAV")) {
            actions.toggle_wav_rec = true;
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
        ImGui::TextUnformatted("Disassembly:");
        ImGui::BeginChild("DisasmScroll", ImVec2(0, 0), true);
        u16 addr = cpu.pc();
        auto peek = [&](u16 a) -> u8 { return sys.peekMemory(a); };
        for (int i = 0; i < 16; ++i) {
            DisasmLine dl = disassemble6502(addr, peek);
            char bytes_str[16]{};
            if (dl.length == 1) std::snprintf(bytes_str, sizeof(bytes_str), "%02X      ", dl.bytes[0]);
            else if (dl.length == 2) std::snprintf(bytes_str, sizeof(bytes_str), "%02X %02X   ", dl.bytes[0], dl.bytes[1]);
            else std::snprintf(bytes_str, sizeof(bytes_str), "%02X %02X %02X", dl.bytes[0], dl.bytes[1], dl.bytes[2]);

            if (i == 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.2f, 1.0f), "> $%04X: %s  %s",
                                   dl.addr, bytes_str, dl.text.c_str());
            } else {
                ImGui::Text("  $%04X: %s  %s", dl.addr, bytes_str, dl.text.c_str());
            }
            addr = static_cast<u16>(addr + dl.length);
        }
        ImGui::EndChild();
    }
    ImGui::End();

    // 2. VBXE Live Inspector Window
    ImGui::SetNextWindowPos(ImVec2(356, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520, 460), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("VBXE FX 1.24 / 1.26 Inspector")) {
        const auto st = sys.vbxe().debugState();
        if (!st.enabled) {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "VBXE is disabled (--no-vbxe)");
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

    ImGui::Render();
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
#else
    (void)sys;
    (void)actions;
    (void)current_fps;
#endif
}

} // namespace atari
