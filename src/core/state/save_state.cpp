#include "core/state/serializer.hpp"
#include "core/cpu/mos6502.hpp"
#include "core/pia/pia.hpp"
#include "core/gtia/gtia.hpp"
#include "core/pokey/pokey.hpp"
#include "core/antic/antic.hpp"
#include "core/vbxe/vbxe.hpp"
#include "core/media/cartridge.hpp"
#include "core/bus/memory_bus.hpp"
#include "core/system/atari_system.hpp"
#include "core/media/media.hpp"
#include <cstdio>

namespace atari {

// ==================== Mos6502C ====================
void Mos6502C::saveState(StateWriter& w) const {
    w.writeU8(a_); w.writeU8(x_); w.writeU8(y_); w.writeU8(sp_); w.writeU8(p_);
    w.writeU16(pc_);
    w.writeU8(static_cast<u8>(state_));
    w.writeU8(t_);
    w.writeU8(opcode_);
    w.writeU16(eff_addr_);
    w.writeU16(ptr_addr_);
    w.writeU8(tmp_data_);
    w.writeBool(page_crossed_);
    w.writeBool(branch_taken_);
    w.writeBool(halted_);
    w.writeBool(jammed_);
    w.writeBool(irq_line_);
    w.writeBool(nmi_line_);
    w.writeBool(nmi_pending_);
    w.writeBool(prev_irq_pending_);
    w.writeBool(prev_nmi_pending_);
    w.writeBool(in_brk_);
    w.writeU64(total_cycles_);
}

bool Mos6502C::loadState(StateReader& r) {
    a_ = r.readU8(); x_ = r.readU8(); y_ = r.readU8(); sp_ = r.readU8(); p_ = r.readU8();
    pc_ = r.readU16();
    state_ = static_cast<State>(r.readU8());
    t_ = r.readU8();
    opcode_ = r.readU8();
    eff_addr_ = r.readU16();
    ptr_addr_ = r.readU16();
    tmp_data_ = r.readU8();
    page_crossed_ = r.readBool();
    branch_taken_ = r.readBool();
    halted_ = r.readBool();
    jammed_ = r.readBool();
    irq_line_ = r.readBool();
    nmi_line_ = r.readBool();
    nmi_pending_ = r.readBool();
    prev_irq_pending_ = r.readBool();
    prev_nmi_pending_ = r.readBool();
    in_brk_ = r.readBool();
    total_cycles_ = r.readU64();
    return r.ok();
}

// ==================== Pia6520 ====================
void Pia6520::saveState(StateWriter& w) const {
    w.writeU8(ora_); w.writeU8(orb_);
    w.writeU8(ddra_); w.writeU8(ddrb_);
    w.writeU8(pactl_); w.writeU8(pbctl_);
    w.writeU8(joy0_); w.writeU8(joy1_);
}

bool Pia6520::loadState(StateReader& r) {
    ora_ = r.readU8(); orb_ = r.readU8();
    ddra_ = r.readU8(); ddrb_ = r.readU8();
    pactl_ = r.readU8(); pbctl_ = r.readU8();
    joy0_ = r.readU8(); joy1_ = r.readU8();
    return r.ok();
}

// ==================== Gtia ====================
void Gtia::saveState(StateWriter& w) const {
    w.writeBytes(hposp_.data(), hposp_.size());
    w.writeBytes(hposm_.data(), hposm_.size());
    w.writeBytes(sizep_.data(), sizep_.size());
    w.writeU8(sizem_);
    w.writeBytes(grafp_.data(), grafp_.size());
    w.writeBytes(grafp_delay_.data(), grafp_delay_.size());
    w.writeU8(grafm_); w.writeU8(grafm_delay_);
    w.writeBytes(colpm_.data(), colpm_.size());
    w.writeBytes(colpf_.data(), colpf_.size());
    w.writeU8(colbk_); w.writeU8(prior_); w.writeU8(vdelay_);
    w.writeU8(gractl_); w.writeU8(consol_out_);
    w.writeBytes(m_pf_.data(), m_pf_.size());
    w.writeBytes(p_pf_.data(), p_pf_.size());
    w.writeBytes(m_pl_.data(), m_pl_.size());
    w.writeBytes(p_pl_.data(), p_pl_.size());
    w.writeBytes(trig_.data(), trig_.size());
    w.writeBytes(trig_latched_.data(), trig_latched_.size());
    w.writeU8(consol_keys_);
    w.writeU8(gtia_latch_);
    w.writeBool(gtia_latch_phase_);
}

bool Gtia::loadState(StateReader& r) {
    r.readBytes(hposp_.data(), hposp_.size());
    r.readBytes(hposm_.data(), hposm_.size());
    r.readBytes(sizep_.data(), sizep_.size());
    sizem_ = r.readU8();
    r.readBytes(grafp_.data(), grafp_.size());
    r.readBytes(grafp_delay_.data(), grafp_delay_.size());
    grafm_ = r.readU8(); grafm_delay_ = r.readU8();
    r.readBytes(colpm_.data(), colpm_.size());
    r.readBytes(colpf_.data(), colpf_.size());
    colbk_ = r.readU8(); prior_ = r.readU8(); vdelay_ = r.readU8();
    gractl_ = r.readU8(); consol_out_ = r.readU8();
    r.readBytes(m_pf_.data(), m_pf_.size());
    r.readBytes(p_pf_.data(), p_pf_.size());
    r.readBytes(m_pl_.data(), m_pl_.size());
    r.readBytes(p_pl_.data(), p_pl_.size());
    r.readBytes(trig_.data(), trig_.size());
    r.readBytes(trig_latched_.data(), trig_latched_.size());
    consol_keys_ = r.readU8();
    gtia_latch_ = r.readU8();
    gtia_latch_phase_ = r.readBool();
    return r.ok();
}

// ==================== Pokey ====================
void Pokey::saveState(StateWriter& w) const {
    for (const auto& c : ch_) {
        w.writeU8(c.audf); w.writeU8(c.audc);
        w.writeI32(c.counter);
        w.writeU8(c.output); w.writeU8(c.hp_latch);
    }
    w.writeU8(audctl_); w.writeU8(irqen_); w.writeU8(irqst_);
    w.writeU8(skctl_); w.writeU8(kbcode_);
    w.writeBool(key_down_); w.writeBool(shift_down_);
    w.writeBytes(pot_target_.data(), pot_target_.size());
    w.writeBytes(pot_count_.data(), pot_count_.size());
    w.writeU8(allpot_); w.writeBool(pot_scanning_); w.writeI32(pot_cycle_div_);
    w.writeI32(div64_); w.writeI32(div15_);
    w.writeU32(poly4_); w.writeU32(poly5_); w.writeU32(poly9_); w.writeU32(poly17_);
    w.writeDouble(sample_accum_cycles_);
    w.writeDouble(sample_sum_);
    w.writeI32(sample_count_);
    w.writeDouble(dc_prev_in_);
    w.writeDouble(dc_prev_out_);
}

bool Pokey::loadState(StateReader& r) {
    for (auto& c : ch_) {
        c.audf = r.readU8(); c.audc = r.readU8();
        c.counter = r.readI32();
        c.output = r.readU8(); c.hp_latch = r.readU8();
    }
    audctl_ = r.readU8(); irqen_ = r.readU8(); irqst_ = r.readU8();
    skctl_ = r.readU8(); kbcode_ = r.readU8();
    key_down_ = r.readBool(); shift_down_ = r.readBool();
    r.readBytes(pot_target_.data(), pot_target_.size());
    r.readBytes(pot_count_.data(), pot_count_.size());
    allpot_ = r.readU8(); pot_scanning_ = r.readBool(); pot_cycle_div_ = r.readI32();
    div64_ = r.readI32(); div15_ = r.readI32();
    poly4_ = r.readU32(); poly5_ = r.readU32(); poly9_ = r.readU32(); poly17_ = r.readU32();
    sample_accum_cycles_ = r.readDouble();
    sample_sum_ = r.readDouble();
    sample_count_ = r.readI32();
    dc_prev_in_ = r.readDouble();
    dc_prev_out_ = r.readDouble();
    audio_buf_.clear();
    return r.ok();
}

// ==================== Antic ====================
void Antic::saveState(StateWriter& w) const {
    w.writeU8(dmactl_); w.writeU8(chactl_); w.writeU16(dlist_);
    w.writeU8(hscrol_); w.writeU8(vscrol_); w.writeU8(pmbase_); w.writeU8(chbase_);
    w.writeU8(nmien_); w.writeU8(nmist_); w.writeU8(penh_); w.writeU8(penv_);
    w.writeI32(scanline_); w.writeI32(cycle_);
    w.writeBool(frame_completed_); w.writeBool(wsync_halt_);
    w.writeU8(ir_); w.writeU16(msc_);
    w.writeI32(mode_line_); w.writeI32(mode_height_);
    w.writeBool(in_vscrol_); w.writeBool(jvb_wait_); w.writeBool(need_dl_fetch_);
    w.writeBytes(pf_line_buf_.data(), pf_line_buf_.size());
    w.writeBytes(ch_data_buf_.data(), ch_data_buf_.size());
    w.writeBytes(scanline_an_.data(), scanline_an_.size());
    w.writeBytes(dma_steal_map_.data(), dma_steal_map_.size());
    w.writeBool(scanline_hires_);
}

bool Antic::loadState(StateReader& r) {
    dmactl_ = r.readU8(); chactl_ = r.readU8(); dlist_ = r.readU16();
    hscrol_ = r.readU8(); vscrol_ = r.readU8(); pmbase_ = r.readU8(); chbase_ = r.readU8();
    nmien_ = r.readU8(); nmist_ = r.readU8(); penh_ = r.readU8(); penv_ = r.readU8();
    scanline_ = r.readI32(); cycle_ = r.readI32();
    frame_completed_ = r.readBool(); wsync_halt_ = r.readBool();
    ir_ = r.readU8(); msc_ = r.readU16();
    mode_line_ = r.readI32(); mode_height_ = r.readI32();
    in_vscrol_ = r.readBool(); jvb_wait_ = r.readBool(); need_dl_fetch_ = r.readBool();
    r.readBytes(pf_line_buf_.data(), pf_line_buf_.size());
    r.readBytes(ch_data_buf_.data(), ch_data_buf_.size());
    r.readBytes(scanline_an_.data(), scanline_an_.size());
    r.readBytes(dma_steal_map_.data(), dma_steal_map_.size());
    scanline_hires_ = r.readBool();
    return r.ok();
}

// ==================== VbxeCore ====================
void VbxeCore::saveState(StateWriter& w) const {
    w.writeBytes(vram_.data(), vram_.size());
    for (int p = 0; p < 4; ++p) {
        for (int i = 0; i < 256; ++i) {
            w.writeU32(palettes_[p][i]);
        }
    }
    w.writeU8(csel_); w.writeU8(psel_);
    w.writeU8(video_control_); w.writeBool(xdl_enabled_latched_);
    w.writeU32(xdl_adr_); w.writeU8(colmask_); w.writeU8(coldetect_);
    w.writeU32(bl_adr_); w.writeU8(blt_collision_code_); w.writeBool(blt_active_);
    w.writeU8(irq_control_); w.writeU8(irq_status_);
    w.writeBytes(pri_regs_.data(), pri_regs_.size());
    w.writeU8(memac_b_control_); w.writeU8(memac_control_); w.writeU8(memac_bank_sel_);
    w.writeI32(vram_cycles_stolen_);

    // XDL live state
    w.writeBool(xdl_.xdl_active); w.writeBool(xdl_.xdl_ended);
    w.writeU32(xdl_.xdl_ptr); w.writeI32(xdl_.rptl_remaining);
    w.writeU8(static_cast<u8>(xdl_.ov_mode));
    w.writeU32(xdl_.ov_adr); w.writeU16(xdl_.ov_step);
    w.writeU8(xdl_.ov_hscrl); w.writeU8(xdl_.ov_vscrl);
    w.writeI32(xdl_.ov_text_row); w.writeU8(xdl_.chbase);
    w.writeBool(xdl_.map_on); w.writeU32(xdl_.map_adr); w.writeU16(xdl_.map_step);
    w.writeU8(xdl_.map_hscrl); w.writeU8(xdl_.map_vscrl);
    w.writeU8(xdl_.map_width); w.writeU8(xdl_.map_height); w.writeI32(xdl_.map_row);
    w.writeU8(xdl_.width_mode); w.writeU8(xdl_.ov_palette); w.writeU8(xdl_.pf_palette);
    w.writeU8(xdl_.ov_pri);

    // Blitter live state
    w.writeU32(blt_.bcb_adr);
    w.writeU32(blt_.src_row_adr); w.writeU32(blt_.src_cur_adr);
    w.writeI16(blt_.src_step_y); w.writeI8(blt_.src_step_x);
    w.writeU32(blt_.dst_row_adr); w.writeU32(blt_.dst_cur_adr);
    w.writeI16(blt_.dst_step_y); w.writeI8(blt_.dst_step_x);
    w.writeU16(blt_.width); w.writeU16(blt_.height);
    w.writeU8(blt_.and_mask); w.writeU8(blt_.xor_mask); w.writeU8(blt_.col_mask);
    w.writeU8(blt_.zoom_x); w.writeU8(blt_.zoom_y);
    w.writeBool(blt_.pattern_en); w.writeU8(blt_.pattern_w);
    w.writeU8(blt_.mode); w.writeBool(blt_.has_next);
    w.writeBool(blt_.need_bcb_load);
    w.writeU16(blt_.cur_y); w.writeU8(blt_.cur_zy);
    w.writeU16(blt_.cur_x); w.writeU8(blt_.cur_zx);
    w.writeU8(blt_.cur_pat_x); w.writeU8(blt_.latched_src); w.writeBool(blt_.src_fetched);
}

bool VbxeCore::loadState(StateReader& r) {
    r.readBytes(vram_.data(), vram_.size());
    for (int p = 0; p < 4; ++p) {
        for (int i = 0; i < 256; ++i) {
            palettes_[p][i] = r.readU32();
        }
    }
    csel_ = r.readU8(); psel_ = r.readU8();
    video_control_ = r.readU8(); xdl_enabled_latched_ = r.readBool();
    xdl_adr_ = r.readU32(); colmask_ = r.readU8(); coldetect_ = r.readU8();
    bl_adr_ = r.readU32(); blt_collision_code_ = r.readU8(); blt_active_ = r.readBool();
    irq_control_ = r.readU8(); irq_status_ = r.readU8();
    r.readBytes(pri_regs_.data(), pri_regs_.size());
    memac_b_control_ = r.readU8(); memac_control_ = r.readU8(); memac_bank_sel_ = r.readU8();
    vram_cycles_stolen_ = r.readI32();

    xdl_.xdl_active = r.readBool(); xdl_.xdl_ended = r.readBool();
    xdl_.xdl_ptr = r.readU32(); xdl_.rptl_remaining = r.readI32();
    xdl_.ov_mode = static_cast<XdlState::OvMode>(r.readU8());
    xdl_.ov_adr = r.readU32(); xdl_.ov_step = r.readU16();
    xdl_.ov_hscrl = r.readU8(); xdl_.ov_vscrl = r.readU8();
    xdl_.ov_text_row = r.readI32(); xdl_.chbase = r.readU8();
    xdl_.map_on = r.readBool(); xdl_.map_adr = r.readU32(); xdl_.map_step = r.readU16();
    xdl_.map_hscrl = r.readU8(); xdl_.map_vscrl = r.readU8();
    xdl_.map_width = r.readU8(); xdl_.map_height = r.readU8(); xdl_.map_row = r.readI32();
    xdl_.width_mode = r.readU8(); xdl_.ov_palette = r.readU8(); xdl_.pf_palette = r.readU8();
    xdl_.ov_pri = r.readU8();

    blt_.bcb_adr = r.readU32();
    blt_.src_row_adr = r.readU32(); blt_.src_cur_adr = r.readU32();
    blt_.src_step_y = r.readI16(); blt_.src_step_x = r.readI8();
    blt_.dst_row_adr = r.readU32(); blt_.dst_cur_adr = r.readU32();
    blt_.dst_step_y = r.readI16(); blt_.dst_step_x = r.readI8();
    blt_.width = r.readU16(); blt_.height = r.readU16();
    blt_.and_mask = r.readU8(); blt_.xor_mask = r.readU8(); blt_.col_mask = r.readU8();
    blt_.zoom_x = r.readU8(); blt_.zoom_y = r.readU8();
    blt_.pattern_en = r.readBool(); blt_.pattern_w = r.readU8();
    blt_.mode = r.readU8(); blt_.has_next = r.readBool();
    blt_.need_bcb_load = r.readBool();
    blt_.cur_y = r.readU16(); blt_.cur_zy = r.readU8();
    blt_.cur_x = r.readU16(); blt_.cur_zx = r.readU8();
    blt_.cur_pat_x = r.readU8(); blt_.latched_src = r.readU8(); blt_.src_fetched = r.readBool();
    return r.ok();
}

// ==================== Cartridge ====================
void Cartridge::saveState(StateWriter& w) const {
    w.writeI32(bank_);
    w.writeBool(enabled_);
    w.writeU8(sic_ctrl_);
}

bool Cartridge::loadState(StateReader& r) {
    bank_ = r.readI32();
    enabled_ = r.readBool();
    sic_ctrl_ = r.readU8();
    return r.ok();
}

// ==================== MemoryBus ====================
void MemoryBus::saveState(StateWriter& w) const {
    w.writeBytes(base_ram_.data(), base_ram_.size());
    w.writeU32(static_cast<u32>(ext_ram_.size()));
    if (!ext_ram_.empty()) {
        w.writeBytes(ext_ram_.data(), ext_ram_.size());
    }
}

bool MemoryBus::loadState(StateReader& r) {
    r.readBytes(base_ram_.data(), base_ram_.size());
    u32 ext_sz = r.readU32();
    if (!r.ok() || ext_sz > 1024 * 1024) return false;
    ext_ram_.resize(ext_sz);
    if (ext_sz > 0) {
        r.readBytes(ext_ram_.data(), ext_sz);
    }
    return r.ok();
}

// ==================== Covox ====================
void Covox::saveState(StateWriter& w) const {
    w.writeBytes(ch_.data(), ch_.size());
    w.writeBool(active_);
}

bool Covox::loadState(StateReader& r) {
    r.readBytes(ch_.data(), ch_.size());
    active_ = r.readBool();
    return r.ok();
}

// ==================== RTime8 ====================
void RTime8::saveState(StateWriter& w) const {
    w.writeU8(static_cast<u8>(state_));
    w.writeU8(reg_);
    w.writeU8(latched_byte_);
    w.writeU8(write_hi_);
    w.writeBytes(ram_.data(), ram_.size());
}

bool RTime8::loadState(StateReader& r) {
    state_ = static_cast<State>(r.readU8());
    reg_ = r.readU8();
    latched_byte_ = r.readU8();
    write_hi_ = r.readU8();
    r.readBytes(ram_.data(), ram_.size());
    return r.ok();
}

// ==================== AtariSystem ====================
void AtariSystem::saveStateToBytes(std::vector<u8>& out) const {
    out.clear();
    out.reserve(600 * 1024);
    StateWriter w(out);

    // Header: "AVXS" + format version 2
    w.writeU8('A'); w.writeU8('V'); w.writeU8('X'); w.writeU8('S');
    w.writeU32(2);
    w.writeU64(frame_count_);

    cpu_.saveState(w);
    pia_.saveState(w);
    gtia_.saveState(w);
    pokey_.saveState(w);
    pokey_right_.saveState(w);
    antic_.saveState(w);
    vbxe_.saveState(w);
    cart_.saveState(w);
    bus_.saveState(w);
    covox_.saveState(w);
    rtime8_.saveState(w);
}

bool AtariSystem::loadStateFromBytes(const std::vector<u8>& bytes) {
    if (bytes.size() < 16) return false;
    StateReader r(bytes.data(), bytes.size());

    if (r.readU8() != 'A' || r.readU8() != 'V' || r.readU8() != 'X' || r.readU8() != 'S') {
        return false;
    }
    // A saved state does not include a pending .XEX load: drop it
    xex_loading_ = false;
    xex_ = XexImage{};
    u32 version = r.readU32();
    if (version != 1 && version != 2) {
        return false;
    }

    frame_count_ = r.readU64();
    if (!cpu_.loadState(r)) return false;
    if (!pia_.loadState(r)) return false;
    if (!gtia_.loadState(r)) return false;
    if (!pokey_.loadState(r)) return false;
    if (!pokey_right_.loadState(r)) return false;
    if (!antic_.loadState(r)) return false;
    if (!vbxe_.loadState(r)) return false;
    if (!cart_.loadState(r)) return false;
    if (!bus_.loadState(r)) return false;
    if (version >= 2) {
        if (!covox_.loadState(r)) return false;
        if (!rtime8_.loadState(r)) return false;
    } else {
        covox_.reset();
        rtime8_.reset();
    }
    return r.ok();
}

bool AtariSystem::saveStateFile(const std::string& path) const {
    std::vector<u8> bytes;
    saveStateToBytes(bytes);
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = (std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    std::fclose(f);
    return ok;
}

bool AtariSystem::loadStateFile(const std::string& path) {
    std::vector<u8> bytes;
    if (!readBinaryFile(path, bytes)) return false;
    return loadStateFromBytes(bytes);
}

} // namespace atari
