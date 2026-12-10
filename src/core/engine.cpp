// SPDX-License-Identifier: MIT
#include "engine.h"
#include "renderer.h"
#include "math_util.h"

namespace mq {

namespace {

// Mirrored (Quest for Groove) physical pad (0..15) -> canonical Standard kit slot (0..15)
constexpr uint8_t kMirroredPhysicalToKit[kNumPads] = {
    0,  1,  1,  0,  // Row 1 (Cyan):  P1 Kick(L), P2 Snare(L), P3 Snare(R), P4 Kick(R)
    2,  5,  2,  3,  // Row 2 (Amber): P5 ClHat(L), P6 Clap(L), P7 ClHat(R), P8 OpHat(R)
    8,  9, 10,  7,  // Row 3 (Mag):   P9 LoTom, P10 Rim, P11 HiTom, P12 Ride
    12, 13, 14, 15, // Row 4 (Lime):  P13-16 Chords 1-4
};

constexpr uint8_t kKitToMirPrimary[kNumPads] = {
    0,  1,  6,  7,
    0,  5,  4, 11,
    8,  9, 10, 11,
    12, 13, 14, 15,
};

constexpr int8_t kKitToMirAlt[kNumPads] = {
    3,  2,  4, -1,
    3, -1,  6, -1,
    -1, -1, -1, -1,
    -1, -1, -1, -1,
};

// Anatomically accurate piano finger numbers (1=Thumb, 2=Index, 3=Middle, 4=Ring, 5=Pinky)
// Finger indices: 0=L5, 1=L4, 2=L3, 3=L2, 4=L1, 5=R1, 6=R2, 7=R3, 8=R4, 9=R5
constexpr const char* kFingerLabels[10] = {
    "L5", "L4", "L3", "L2", "L1",
    "R1", "R2", "R3", "R4", "R5",
};

// Standard Layout (Akai / Melodics):
// Row 0: L1(4) Thumb on P1 Kick so L2(3) Index hits P6 Clap simultaneously; R2/R3 on Hats!
constexpr uint8_t kStdPadFinger[kNumPads] = {
    4, 3, 6, 7, // Row 0 (P1-P4): L1(4) Kick, L2(3) Snare, R2(6) ClHat, R3(7) OpHat
    2, 3, 6, 7, // Row 1 (P5-P8): L3(2) 808, L2(3) Clap, R2(6) AltHat, R3(7) Ride
    2, 3, 6, 7, // Row 2 (P9-P12): L3 LoTom, L2 Rim, R2 HiTom, R3 Perc
    2, 3, 6, 7, // Row 3 (P13-P16): L3 Dm9, L2 G13, R2 Cmaj9, R3 A7
};

// Mirrored Layout (Quest for Groove): Symmetric thumbs inner (P2=L1, P3=R1)
constexpr uint8_t kMirPadFinger[kNumPads] = {
    3, 4, 5, 6, // Row 0 (P1-P4): L2(3) Kick(L), L1(4) Snare(L), R1(5) Snare(R), R2(6) Kick(R)
    2, 3, 6, 7, // Row 1 (P5-P8): L3(2) Hat(L), L2(3) Clap, R2(6) Hat(R), R3(7) OpHat(R)
    2, 3, 6, 7, // Row 2 (P9-P12)
    2, 3, 6, 7, // Row 3 (P13-P16)
};

bool hub_to_mode(ChallengeHub hub, LessonMode& out) {
    switch (hub) {
        case ChallengeHub::BeatHighway:  out = LessonMode::BeatHighway; return true;
        case ChallengeHub::EarDetective: out = LessonMode::EarEcho; return true;
        case ChallengeHub::BeatBuilder:  out = LessonMode::LayerBuilder; return true;
        case ChallengeHub::ShortcutDojo: out = LessonMode::ShortcutDojo; return true;
        case ChallengeHub::KnobLab:      out = LessonMode::KnobLab; return true;
        case ChallengeHub::ChopLab:      out = LessonMode::ChopLab; return true;
        case ChallengeHub::ScaleLab:     out = LessonMode::ScaleLab; return true;
        default: return false;
    }
}

uint8_t dojo_stage_for_step(const ShortcutStep& st) {
    if (st.time_limit_s <= 0.01f) return 0;
    if (st.time_limit_s <= 4.75f) return 2;
    return 1;
}

} // namespace

void Engine::init() {
    audio_.init();
    mem_zero(&staging_cart_, sizeof(staging_cart_));
    mem_zero(&save_, sizeof(save_));
    mem_zero(&stats_, sizeof(stats_));
    mem_zero(&seq_, sizeof(seq_));
    mem_zero(&ear_, sizeof(ear_));
    mem_zero(&dojo_, sizeof(dojo_));
    mem_zero(&klab_, sizeof(klab_));
    mem_zero(&clab_, sizeof(clab_));
    mem_zero(&slab_, sizeof(slab_));
    mem_zero(cart_reg_, sizeof(cart_reg_));
    cart_reg_count_ = 0;
    active_cart_idx_ = 0;
    requested_cart_idx_ = -1;
    export_requested_ = false;
    export_done_for_run_ = false;
    toast_timer_ = 0.0f;
    toast_is_error_ = false;
    toast_line1_[0] = '\0';
    toast_line2_[0] = '\0';
    stage_base_score_ = 0;
    stage_base_combo_ = 0;
    stage_base_max_combo_ = 0;
    load_builtin_cartridge(cart_);
    audio_.ensure_synth_fallbacks(cart_.pads);

    screen_ = Screen::Boot;
    prev_screen_ = Screen::ModeSelect;
    active_hub_ = ChallengeHub::BeatHighway;
    layout_ = PadLayout::Standard;
    theme_ = UiTheme::NightDeck;
    font_ = UiFont::ModernSans;
    settings_cursor_ = 0;
    settings_reset_confirm_ = false;
    power_cursor_ = 1; // Default highlight: Launch MPC App (B1=STAY, B2=POWER OFF confirm, B3=Selected)
    power_confirm_ = false;
    builder_strict_ = true;
    save_.builder_strict = 1;
    knob_blind_ = true;
    save_.knob_blind = 1;
    save_.theme = 0;
    save_.font = 0;
    paused_ = false;
    selected_lesson_ = 0;

    watch_mode_ = false;
    loop_section_ = false;
    loop_start_beat_ = 0.0f;
    speed_idx_ = 2;
    ghost_mix_ = 0.0f;
    backing_vol_ = 0.78f;
    filter_cutoff_ = 1.0f;
    main_vol_ = 0.85f;

    mix_saved_ = false;
    saved_ghost_mix_ = ghost_mix_;
    saved_backing_vol_ = backing_vol_;
    saved_filter_cutoff_ = filter_cutoff_;
    raw_knobs_[0] = 108;
    raw_knobs_[1] = 0;
    raw_knobs_[2] = 99;
    raw_knobs_[3] = 127;
    raw_knobs_[4] = 127;

    shift_held_ = false;
    erase_held_ = false;
    erase_used_ = false;
    note_repeat_held_ = false;
    nr_div_ = NoteRepeatDiv::Sixteenth;
    held_pad_mask_ = 0;
    mem_zero(pad_pressure_, sizeof(pad_pressure_));
    nr_accum_beats_ = 0.0f;
    active_pad_fx_ = PadFxMode::None;
    mem_zero(tap_times_, sizeof(tap_times_));
    tap_count_ = 0;
    last_tap_time_ = -10.0f;
    loop_score_frozen_ = false;
    dojo_stage_manual_ = false;
    b2_held_ = false;
    b2_hold_time_ = 0.0f;
    exit_action_ = ExitAction::None;
    save_dirty_ = false;

    time_sec_ = 0.0f;
    boot_timer_ = 0.0f;
    transition_timer_ = 0.0f;
    song_beat_ = 0.0f;
    last_click_beat_ = -999;

    lab_warmup_active_ = false;
    lab_beat_ = 0.0f;
    lab_last_step_ = -1;

    mem_zero(lane_flash_, sizeof(lane_flash_));
    mem_zero(lane_flash_color_, sizeof(lane_flash_color_));
    mem_zero(pad_flash_, sizeof(pad_flash_));
    mem_zero(pad_flash_grade_, sizeof(pad_flash_grade_));
    mem_zero(finger_anim_, sizeof(finger_anim_));
    mem_zero(pad_leds_255_, sizeof(pad_leds_255_));
    mem_zero(btn_leds_, sizeof(btn_leds_));

    audio_.set_master_volume(main_vol_);
    audio_.set_filter(filter_cutoff_, 0.16f);
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    update_leds();
}

void Engine::skip_boot() {
    if (screen_ == Screen::Boot) {
        boot_timer_ = kBootDuration;
        set_screen(Screen::ModeSelect);
    }
}

void Engine::set_screen(Screen next) {
    if (screen_ != next) {
        if (next == Screen::LessonIntro &&
            selected_lesson_ >= 0 && selected_lesson_ < cart_.lesson_count) {
            const LessonDef& l = cart_.lessons[selected_lesson_];
            if (l.mode == LessonMode::ShortcutDojo) {
                mem_zero(&dojo_, sizeof(dojo_));
                dojo_.hearts = 3;
                dojo_.study_mode = true; // Default to calm Explanation Cards first!
                dojo_stage_manual_ = false;
                if (l.sub_count > 0 && l.sub_offset < cart_.dojo_pool_count) {
                    dojo_.stage = dojo_stage_for_step(cart_.dojo_pool[l.sub_offset]);
                }
            } else if (l.mode == LessonMode::KnobLab) {
                mem_zero(&klab_, sizeof(klab_));
                klab_.explore_mode = true; // Default to calm FX Sandbox first!
                klab_.blind_mode = knob_blind_; // Respect user's saved Blind Ear preference!
            }
        }
        screen_ = next;
        transition_timer_ = kTransitionDuration;
        update_leds();
    }
}

int Engine::physical_to_kit_slot(int physical_pad) const {
    if (physical_pad < 0 || physical_pad >= kNumPads) return 0;
    return (layout_ == PadLayout::Mirrored) ? kMirroredPhysicalToKit[physical_pad] : physical_pad;
}

int Engine::studio_bass_slot() const {
    for (int s = 16; s < kTotalSampleSlots; ++s) {
        if (cart_.pads[s].choke_group == 3 && audio_.is_pad_loaded(s) && !audio_.is_loop_slot(s)) {
            return s;
        }
    }
    for (int s = 16; s < kTotalSampleSlots; ++s) {
        if (audio_.is_pad_loaded(s) && !audio_.is_loop_slot(s)) {
            return s;
        }
    }
    return 12;
}

const char* Engine::physical_pad_label(int physical_pad) const {
    return cart_.pads[physical_to_kit_slot(physical_pad)].name;
}

int Engine::physical_pad_finger_idx(int physical_pad) const {
    if (physical_pad < 0 || physical_pad >= kNumPads) return 3;
    return (layout_ == PadLayout::Mirrored) ? kMirPadFinger[physical_pad] : kStdPadFinger[physical_pad];
}

const char* Engine::physical_pad_finger(int physical_pad) const {
    return kFingerLabels[physical_pad_finger_idx(physical_pad)];
}

void Engine::trigger_finger_anim_for_pad(int physical_pad) {
    int fi = physical_pad_finger_idx(physical_pad);
    if (fi >= 0 && fi < 10) finger_anim_[fi] = 1.0f;
}

uint16_t Engine::lesson_physical_mask(const LessonDef& l) const {
    if (l.mode == LessonMode::LayerBuilder) {
        uint16_t m = 0;
        for (int ly = 0; ly < kSeqLayers; ++ly) {
            m |= builder_layer_allowed_phys_mask(l.sample_first, ly);
        }
        return m;
    }
    if (l.mode == LessonMode::ShortcutDojo) {
        uint16_t m = 0;
        for (uint16_t i = 0; i < l.sub_count; ++i) {
            uint16_t idx = static_cast<uint16_t>(l.sub_offset + i);
            if (idx >= cart_.dojo_pool_count) break;
            const ShortcutStep& st = cart_.dojo_pool[idx];
            if (st.btn == Button::Count && st.pad >= 0 && st.pad < kNumPads) {
                m |= static_cast<uint16_t>(1u << st.pad);
            }
        }
        return m;
    }
    if (l.mode == LessonMode::KnobLab) {
        return 0;
    }
    if (l.mode == LessonMode::ChopLab) {
        int sc = 0;
        if (l.sub_offset < cart_.chop_pool_count) {
            sc = clampi(static_cast<int>(cart_.chop_pool[l.sub_offset].slice_count), 0, 8);
        }
        return (sc > 0) ? static_cast<uint16_t>((1u << sc) - 1u) : 0u;
    }
    if (l.mode == LessonMode::ScaleLab) {
        return 0xFFFFu;
    }
    uint16_t mask = 0;
    for (uint16_t i = 0; i < l.note_count; ++i) {
        if (l.notes[i].display_pad < kNumPads) {
            mask |= static_cast<uint16_t>(1u << l.notes[i].display_pad);
        }
    }
    return mask;
}

void Engine::remap_lesson_pads(LessonDef& l) {
    float last_beat_for_kit[kNumPads];
    bool alt_toggle[kNumPads];
    for (int i = 0; i < kNumPads; ++i) {
        last_beat_for_kit[i] = -99.0f;
        alt_toggle[i] = false;
    }

    for (uint16_t i = 0; i < l.note_count; ++i) {
        uint8_t kit = l.notes[i].pad;
        if (kit >= kNumPads) kit = 0;
        if (layout_ == PadLayout::Standard ||
            l.mode == LessonMode::ChopLab ||
            l.mode == LessonMode::ScaleLab) {
            l.notes[i].display_pad = kit;
        } else {
            uint8_t prim = kKitToMirPrimary[kit];
            int8_t alt = kKitToMirAlt[kit];
            if (alt >= 0 && (l.notes[i].beat - last_beat_for_kit[kit]) <= 0.55f) {
                alt_toggle[kit] = !alt_toggle[kit];
            } else {
                alt_toggle[kit] = false;
            }
            last_beat_for_kit[kit] = l.notes[i].beat;
            l.notes[i].display_pad = alt_toggle[kit] ? static_cast<uint8_t>(alt) : prim;
        }
    }
}

void Engine::set_layout(PadLayout layout) {
    if (layout_ == layout) return;
    layout_ = layout;
    save_.layout = static_cast<uint8_t>(layout_);
    save_dirty_ = true;
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    update_leds();
}

void Engine::toggle_layout() {
    set_layout(layout_ == PadLayout::Standard ? PadLayout::Mirrored : PadLayout::Standard);
    show_toast(layout_ == PadLayout::Mirrored ? "PAD LAYOUT: MIRRORED (2-HAND)" : "PAD LAYOUT: STANDARD (AKAI)",
               layout_ == PadLayout::Mirrored ? "P1/P4 KICK, P2/P3 SNARE, P5/P7 HATS" : "P1 KICK, P2 SNARE, P3/P4 HATS",
               false, 2.2f);
    audio_.trigger_click(true, 0.3f);
}

const char* Engine::theme_name(UiTheme t) {
    switch (t) {
        case UiTheme::NightDeck:    return "NIGHT DECK";
        case UiTheme::MpcClassic:   return "MPC CLASSIC";
        case UiTheme::StudioDay:    return "STUDIO DAY";
        case UiTheme::VintageLcd:   return "VINTAGE LCD";
        case UiTheme::Synthwave:    return "SYNTHWAVE";
        case UiTheme::HighContrast: return "HI-CONTRAST";
        default:                    return "NIGHT DECK";
    }
}

const char* Engine::font_name(UiFont f) {
    switch (f) {
        case UiFont::ModernSans:  return "MODERN SANS";
        case UiFont::BoldDisplay: return "BOLD DISPLAY";
        case UiFont::RetroPixel:  return "RETRO PIXEL";
        default:                  return "MODERN SANS";
    }
}

void Engine::set_theme(UiTheme theme) {
    int idx = clampi(static_cast<int>(theme), 0, static_cast<int>(UiTheme::Count) - 1);
    theme_ = static_cast<UiTheme>(idx);
    save_.theme = static_cast<uint8_t>(idx);
    save_dirty_ = true;
}

void Engine::set_font(UiFont font) {
    int idx = clampi(static_cast<int>(font), 0, static_cast<int>(UiFont::Count) - 1);
    font_ = static_cast<UiFont>(idx);
    save_.font = static_cast<uint8_t>(idx);
    save_dirty_ = true;
}

void Engine::cycle_theme(int delta) {
    int n = static_cast<int>(UiTheme::Count);
    int cur = static_cast<int>(theme_);
    int next = (cur + (delta >= 0 ? 1 : -1) + n) % n;
    set_theme(static_cast<UiTheme>(next));
    audio_.trigger_click(true, 0.28f);
}

void Engine::cycle_font(int delta) {
    int n = static_cast<int>(UiFont::Count);
    int cur = static_cast<int>(font_);
    int next = (cur + (delta >= 0 ? 1 : -1) + n) % n;
    set_font(static_cast<UiFont>(next));
    audio_.trigger_click(true, 0.28f);
}

void Engine::reset_progress() {
    uint8_t keep_layout = save_.layout;
    uint8_t keep_strict = save_.builder_strict;
    uint8_t keep_blind = save_.knob_blind;
    uint8_t keep_theme = save_.theme;
    uint8_t keep_font = save_.font;
    mem_zero(&save_, sizeof(save_));
    save_.layout = keep_layout;
    save_.builder_strict = keep_strict;
    save_.knob_blind = keep_blind;
    save_.theme = keep_theme;
    save_.font = keep_font;
    save_dirty_ = true;
    settings_reset_confirm_ = false;
    audio_.trigger_click(true, 0.42f);
}

void Engine::restore_mix_for_exit() {
    if (mix_saved_) {
        ghost_mix_ = saved_ghost_mix_;
        backing_vol_ = saved_backing_vol_;
        filter_cutoff_ = saved_filter_cutoff_;
        mix_saved_ = false;
    }
    audio_.reset_fx();
    audio_.set_filter(filter_cutoff_, 0.18f);
}

void Engine::execute_power_selection() {
    if (power_cursor_ == 0) {
        power_confirm_ = false;
        set_screen(prev_screen_);
        audio_.trigger_click(false, 0.28f);
    } else if (power_cursor_ == 1) {
        restore_mix_for_exit();
        power_confirm_ = false;
        exit_action_ = ExitAction::LaunchMpcApp;
    } else if (power_cursor_ == 2) {
        restore_mix_for_exit();
        power_confirm_ = false;
        exit_action_ = ExitAction::ReturnToSelector;
    } else if (power_cursor_ == 3) {
        if (!power_confirm_) {
            power_confirm_ = true;
            audio_.trigger_click(true, 0.35f);
        } else {
            restore_mix_for_exit();
            power_confirm_ = false;
            exit_action_ = ExitAction::Reboot;
        }
    } else if (power_cursor_ == 4) {
        if (!power_confirm_) {
            power_confirm_ = true;
            audio_.trigger_click(true, 0.35f);
        } else {
            restore_mix_for_exit();
            power_confirm_ = false;
            exit_action_ = ExitAction::PowerOff;
        }
    }
}

void Engine::activate_settings_row(int dir) {
    if (settings_cursor_ != 8) settings_reset_confirm_ = false;
    switch (settings_cursor_) {
        case 0:
            if (cart_reg_count_ > 1) {
                int base = (requested_cart_idx_ >= 0 && requested_cart_idx_ < cart_reg_count_)
                               ? requested_cart_idx_
                               : active_cart_idx_;
                int next = (base + (dir >= 0 ? 1 : -1) + cart_reg_count_) % cart_reg_count_;
                request_cartridge_switch(next);
            } else {
                audio_.trigger_click(false, 0.25f);
            }
            break;
        case 1:
            cycle_theme(dir);
            break;
        case 2:
            cycle_font(dir);
            break;
        case 3:
            toggle_layout();
            break;
        case 4:
            builder_strict_ = !builder_strict_;
            save_.builder_strict = builder_strict_ ? 1 : 0;
            save_dirty_ = true;
            audio_.trigger_click(true, 0.28f);
            break;
        case 5:
            knob_blind_ = !knob_blind_;
            save_.knob_blind = knob_blind_ ? 1 : 0;
            save_dirty_ = true;
            audio_.trigger_click(true, 0.28f);
            break;
        case 6:
            set_screen(Screen::HelpOverlay);
            audio_.trigger_click(true, 0.32f);
            break;
        case 7:
            power_cursor_ = 1;
            power_confirm_ = false;
            set_screen(Screen::PowerMenu);
            audio_.trigger_click(true, 0.32f);
            break;
        case 8:
            if (!settings_reset_confirm_) {
                settings_reset_confirm_ = true;
                audio_.trigger_click(false, 0.35f);
            } else {
                reset_progress();
            }
            break;
        default:
            break;
    }
}

bool Engine::prepare_cartridge_json(const char* json, size_t len) {
    return parse_cartridge_json(json, len, staging_cart_);
}

void Engine::commit_prepared_cartridge() {
    if (staging_cart_.lesson_count == 0) return;
    if (mix_saved_) {
        ghost_mix_ = saved_ghost_mix_;
        backing_vol_ = saved_backing_vol_;
        filter_cutoff_ = saved_filter_cutoff_;
        mix_saved_ = false;
    }
    audio_.reset_fx();
    audio_.set_filter(filter_cutoff_, 0.18f);
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    cart_ = staging_cart_;
    audio_.reset_samples();
    selected_lesson_ = 0;
    paused_ = false;
    erase_held_ = false;
    erase_used_ = false;
    b2_held_ = false;
    b2_hold_time_ = 0.0f;
    export_requested_ = false;
    export_done_for_run_ = false;
    mem_zero(&clab_, sizeof(clab_));
    mem_zero(&slab_, sizeof(slab_));
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    if (active_hub_ != ChallengeHub::PostureLab && hub_lesson_count() == 0 && cart_.lesson_count > 0) {
        switch (cart_.lessons[0].mode) {
            case LessonMode::BeatHighway:  active_hub_ = ChallengeHub::BeatHighway; break;
            case LessonMode::EarEcho:      active_hub_ = ChallengeHub::EarDetective; break;
            case LessonMode::LayerBuilder: active_hub_ = ChallengeHub::BeatBuilder; break;
            case LessonMode::ShortcutDojo: active_hub_ = ChallengeHub::ShortcutDojo; break;
            case LessonMode::KnobLab:      active_hub_ = ChallengeHub::KnobLab; break;
            case LessonMode::ChopLab:      active_hub_ = ChallengeHub::ChopLab; break;
            case LessonMode::ScaleLab:     active_hub_ = ChallengeHub::ScaleLab; break;
        }
    }
    if (screen_ == Screen::Settings) {
        prev_screen_ = Screen::ModeSelect;
    } else if (screen_ != Screen::Boot && screen_ != Screen::ModeSelect && screen_ != Screen::PostureLab) {
        prev_screen_ = Screen::ModeSelect;
        set_screen(Screen::ModeSelect);
    }
    update_leds();
}

bool Engine::load_cartridge_json(const char* json, size_t len) {
    if (!prepare_cartridge_json(json, len)) return false;
    commit_prepared_cartridge();
    return true;
}

void Engine::clear_cartridge_registry() {
    mem_zero(cart_reg_, sizeof(cart_reg_));
    cart_reg_count_ = 0;
    active_cart_idx_ = 0;
    requested_cart_idx_ = -1;
}

bool Engine::register_cartridge_info(const CartridgeInfo& info) {
    if (cart_reg_count_ >= kMaxCartridges) return false;
    cart_reg_[cart_reg_count_++] = info;
    return true;
}

void Engine::set_active_cartridge_index(int idx) {
    if (cart_reg_count_ <= 0) {
        active_cart_idx_ = 0;
        return;
    }
    active_cart_idx_ = clampi(idx, 0, cart_reg_count_ - 1);
}

void Engine::request_cartridge_switch(int idx) {
    if (idx < 0 || idx >= cart_reg_count_) return;
    requested_cart_idx_ = idx;
    audio_.trigger_click(true, 0.30f);
}

void Engine::show_toast(const char* line1, const char* line2, bool is_error, float duration) {
    str_copy(toast_line1_, sizeof(toast_line1_), line1 ? line1 : "");
    str_copy(toast_line2_, sizeof(toast_line2_), line2 ? line2 : "");
    toast_is_error_ = is_error;
    toast_timer_ = clampf(duration, 0.0f, 10.0f);
}

void Engine::notify_export_complete(bool ok, const char* path_label) {
    export_done_for_run_ = ok;
    if (ok) {
        show_toast("EXPORTED TO MPC SANDBOX! (WAV+XPM)",
                   (path_label && path_label[0]) ? path_label : "MPC-Quest/exports/",
                   false, 3.5f);
        audio_.trigger_click(true, 0.45f);
    } else {
        show_toast("EXPORT FAILED! CHECK STORAGE",
                   (path_label && path_label[0]) ? path_label : "UNABLE TO WRITE WAV/XPM",
                   true, 3.5f);
        audio_.trigger_click(false, 0.40f);
    }
}

bool Engine::load_pad_wav(int slot, const uint8_t* data, size_t size) {
    return audio_.load_wav(slot, data, size);
}

void Engine::finalize_kit_audio() {
    audio_.ensure_synth_fallbacks(cart_.pads);
}

bool Engine::load_save_json(const char* json, size_t len) {
    SaveData tmp;
    bool ok = parse_save_json(json, len, tmp);
    if (ok) {
        save_ = tmp;
        layout_ = (save_.layout == 1) ? PadLayout::Mirrored : PadLayout::Standard;
        builder_strict_ = (save_.builder_strict != 0);
        knob_blind_ = (save_.knob_blind != 0);
        theme_ = static_cast<UiTheme>(clampi(save_.theme, 0, static_cast<int>(UiTheme::Count) - 1));
        font_ = static_cast<UiFont>(clampi(save_.font, 0, static_cast<int>(UiFont::Count) - 1));
        for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
        update_leds();
    }
    return ok;
}

size_t Engine::export_save_json(char* out, size_t cap) const {
    return serialize_save_json(save_, out, cap);
}

bool Engine::consume_save_dirty() {
    bool d = save_dirty_;
    save_dirty_ = false;
    return d;
}

int Engine::hub_lesson_count_for(ChallengeHub hub) const {
    LessonMode want = LessonMode::BeatHighway;
    if (!hub_to_mode(hub, want)) return 0;

    int count = 0;
    for (int i = 0; i < cart_.lesson_count; ++i) {
        if (cart_.lessons[i].mode == want) ++count;
    }
    return count;
}

int Engine::hub_cleared_count_for(ChallengeHub hub) const {
    LessonMode want = LessonMode::BeatHighway;
    if (!hub_to_mode(hub, want)) return 0;

    int cleared = 0;
    for (int i = 0; i < cart_.lesson_count; ++i) {
        if (cart_.lessons[i].mode != want) continue;
        const LessonProgress* lp = progress_for_lesson(i);
        if (lp && lp->clears > 0) ++cleared;
    }
    return cleared;
}

int Engine::hub_lesson_count() const {
    return hub_lesson_count_for(active_hub_);
}

int Engine::hub_lesson_at(int list_pos) const {
    if (list_pos < 0) return -1;
    LessonMode want = LessonMode::BeatHighway;
    if (!hub_to_mode(active_hub_, want)) return -1;

    int seen = 0;
    for (int i = 0; i < cart_.lesson_count; ++i) {
        if (cart_.lessons[i].mode == want) {
            if (seen == list_pos) return i;
            ++seen;
        }
    }
    return -1;
}

bool Engine::is_lesson_unlocked(int idx) const {
    return idx >= 0 && idx < cart_.lesson_count;
}

const LessonProgress* Engine::progress_for_lesson(int idx) const {
    if (idx < 0 || idx >= cart_.lesson_count) return nullptr;
    const char* lid = cart_.lessons[idx].id;
    int cnt = clampi(static_cast<int>(save_.lesson_count), 0, kMaxSaveLessons);

    if (lid[0] != '\0') {
        for (int i = 0; i < cnt; ++i) {
            if (save_.lessons[i].id[0] != '\0' && str_eq(save_.lessons[i].id, lid)) {
                return &save_.lessons[i];
            }
        }
    }

    // Legacy v0.1-v0.3 save fallback (records without "id")
    if (idx < cnt && save_.lessons[idx].id[0] == '\0') {
        return &save_.lessons[idx];
    }
    return nullptr;
}

LessonProgress& Engine::get_or_create_progress(const char* lesson_id, int fallback_idx) {
    int cnt = clampi(static_cast<int>(save_.lesson_count), 0, kMaxSaveLessons);

    if (lesson_id && lesson_id[0] != '\0') {
        for (int i = 0; i < cnt; ++i) {
            if (save_.lessons[i].id[0] != '\0' && str_eq(save_.lessons[i].id, lesson_id)) {
                return save_.lessons[i];
            }
        }
    }

    // Migrate legacy v0.1-v0.3 entry at fallback_idx if its id is blank
    if (fallback_idx >= 0 && fallback_idx < cnt && save_.lessons[fallback_idx].id[0] == '\0') {
        if (lesson_id && lesson_id[0] != '\0') {
            str_copy(save_.lessons[fallback_idx].id, sizeof(save_.lessons[fallback_idx].id), lesson_id);
        }
        return save_.lessons[fallback_idx];
    }

    if (cnt < kMaxSaveLessons) {
        LessonProgress& lp = save_.lessons[cnt];
        mem_zero(&lp, sizeof(lp));
        if (lesson_id && lesson_id[0] != '\0') {
            str_copy(lp.id, sizeof(lp.id), lesson_id);
        }
        save_.lesson_count = static_cast<uint8_t>(cnt + 1);
        return lp;
    }

    // Table full: reuse an empty legacy slot if available, else fallback_idx
    for (int i = 0; i < kMaxSaveLessons; ++i) {
        if (save_.lessons[i].id[0] == '\0' && save_.lessons[i].best_score == 0 &&
            save_.lessons[i].clears == 0 && save_.lessons[i].best_rank == Rank::None) {
            if (lesson_id && lesson_id[0] != '\0') {
                str_copy(save_.lessons[i].id, sizeof(save_.lessons[i].id), lesson_id);
            }
            return save_.lessons[i];
        }
    }

    int safe_idx = clampi(fallback_idx, 0, kMaxSaveLessons - 1);
    return save_.lessons[safe_idx];
}

void Engine::enter_hub(ChallengeHub hub) {
    if (hub == ChallengeHub::PostureLab) {
        active_hub_ = hub;
        lab_warmup_active_ = false;
        lab_beat_ = 0.0f;
        lab_last_step_ = -1;
        set_screen(Screen::PostureLab);
        return;
    }

    ChallengeHub prev_hub = active_hub_;
    active_hub_ = hub;
    int cnt = hub_lesson_count();
    int first = hub_lesson_at(0);
    if (cnt == 0 || first < 0) {
        active_hub_ = prev_hub;
        audio_.trigger_click(false, 0.3f);
        update_leds();
        return;
    }
    selected_lesson_ = first;
    set_screen(Screen::CampaignMap);
}

int Engine::combo_multiplier(uint16_t combo) {
    if (combo >= 50) return 4;
    if (combo >= 25) return 3;
    if (combo >= 10) return 2;
    return 1;
}

uint8_t Engine::compute_accuracy(uint16_t perfect, uint16_t good, uint16_t total) {
    if (total == 0) return 100;
    uint32_t weighted = static_cast<uint32_t>(perfect) * 100u + static_cast<uint32_t>(good) * 70u;
    uint32_t pct = (weighted + total / 2u) / total;
    return static_cast<uint8_t>(clampi(static_cast<int>(pct), 0, 100));
}

Rank Engine::compute_rank(uint16_t perfect, uint16_t good, uint16_t miss, uint16_t total) {
    if (total == 0) return Rank::S;
    uint8_t acc = compute_accuracy(perfect, good, total);
    if (acc >= 94 && miss <= 1) return Rank::S;
    if (acc >= 84) return Rank::A;
    if (acc >= 68) return Rank::B;
    return Rank::C;
}

uint8_t Engine::current_run_accuracy() const {
    uint8_t acc = compute_accuracy(stats_.perfect_count, stats_.good_count, stats_.total_notes);
    LessonMode m = cart_.lessons[selected_lesson_].mode;
    if (m == LessonMode::BeatHighway && stats_.stray_hits > 3) {
        int pen = static_cast<int>(stats_.stray_hits - 3) * 4;
        acc = static_cast<uint8_t>(clampi(static_cast<int>(acc) - pen, 0, 100));
    } else if (m == LessonMode::EarEcho && stats_.stray_hits > 2) {
        int pen = static_cast<int>(stats_.stray_hits - 2) * 5;
        acc = static_cast<uint8_t>(clampi(static_cast<int>(acc) - pen, 0, 100));
    } else if (m == LessonMode::ShortcutDojo && stats_.stray_hits > 1) {
        int pen = static_cast<int>(stats_.stray_hits - 1) * 5;
        acc = static_cast<uint8_t>(clampi(static_cast<int>(acc) - pen, 0, 100));
    }
    return acc;
}

Rank Engine::current_run_rank() const {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    uint8_t acc = current_run_accuracy();
    Rank r = Rank::C;
    if (acc >= 94 && stats_.miss_count <= 1) r = Rank::S;
    else if (acc >= 84) r = Rank::A;
    else if (acc >= 68) r = Rank::B;

    if (l.mode == LessonMode::EarEcho) {
        Rank cap = (ear_.hint_level == 0) ? Rank::S :
                   (ear_.hint_level == 1) ? Rank::A :
                   (ear_.hint_level == 2) ? Rank::B : Rank::C;
        if (static_cast<int>(r) > static_cast<int>(cap)) r = cap;
    } else if (l.mode == LessonMode::KnobLab && !klab_.blind_mode) {
        if (static_cast<int>(r) > static_cast<int>(Rank::A)) r = Rank::A;
    }
    return r;
}

const char* Engine::button_short_name(Button btn) {
    switch (btn) {
        case Button::B1:            return "B1";
        case Button::B2:            return "B2";
        case Button::B3:            return "B3";
        case Button::Play:          return "PLAY";
        case Button::Stop:          return "STOP";
        case Button::Shift:         return "SHIFT";
        case Button::Minus:         return "MINUS";
        case Button::Plus:          return "PLUS";
        case Button::WheelPush:     return "WHEEL";
        case Button::PadFx:         return "PAD FX";
        case Button::KnobFx:        return "KNOB FX";
        case Button::Sample:        return "SAMPLE";
        case Button::Seq:           return "SEQ";
        case Button::Erase:         return "ERASE";
        case Button::NoteRepeat:    return "REPEAT";
        case Button::PadBank:       return "PAD BNK";
        case Button::Chop:          return "CHOP";
        case Button::Mute:          return "MUTE";
        case Button::Loop:          return "LOOP";
        case Button::SixteenLevels: return "16 LVL";
        case Button::SampleSelect:  return "SMP SEL";
        case Button::TapTempo:      return "TAP BPM";
        case Button::SampleRecord:  return "SMP REC";
        case Button::SeqRecord:     return "SEQ REC";
        case Button::Power:         return "POWER";
        case Button::Count:
        default:                    return "PAD";
    }
}

const char* Engine::fx_param_name(KnobFxParam fx) {
    switch (fx) {
        case KnobFxParam::LowPass:   return "LPF CUT";
        case KnobFxParam::Resonance: return "RESO Q";
        case KnobFxParam::HighPass:  return "HPF CUT";
        case KnobFxParam::Pan:       return "PAN L/R";
        case KnobFxParam::GateRate:  return "GATE HZ";
        case KnobFxParam::GateDepth: return "GATE DP";
        default:                     return "FX";
    }
}

const char* Engine::fx_full_name(KnobFxParam fx) {
    switch (fx) {
        case KnobFxParam::LowPass:   return "LOW-PASS FILTER (LPF)";
        case KnobFxParam::Resonance: return "FILTER RESONANCE (Q)";
        case KnobFxParam::HighPass:  return "HIGH-PASS FILTER (HPF)";
        case KnobFxParam::Pan:       return "STEREO PANNER (L/R)";
        case KnobFxParam::GateRate:  return "GATE SLICER RATE";
        case KnobFxParam::GateDepth: return "GATE CHOP DEPTH";
        default:                     return "SOUND FX";
    }
}

const char* Engine::fx_what_desc(KnobFxParam fx) {
    switch (fx) {
        case KnobFxParam::LowPass:
            return "Cuts bright high frequencies while keeping deep warm bass.";
        case KnobFxParam::Resonance:
            return "Boosts a sharp peak right at the filter cutoff frequency.";
        case KnobFxParam::HighPass:
            return "Removes heavy low bass while letting crisp highs pass.";
        case KnobFxParam::Pan:
            return "Moves the sound left or right across stereo speakers.";
        case KnobFxParam::GateRate:
            return "Controls how fast the rhythmic volume chopper slices audio.";
        case KnobFxParam::GateDepth:
            return "Controls how deeply each rhythmic slice dips to silence.";
        default:
            return "Shapes the tone and movement of your mix in real time.";
    }
}

const char* Engine::fx_sound_desc(KnobFxParam fx) {
    switch (fx) {
        case KnobFxParam::LowPass:
            return "Left = muffled underwater vibe. Right = crisp and open.";
        case KnobFxParam::Resonance:
            return "Low = smooth roll-off. High = whistling acid 303 bite.";
        case KnobFxParam::HighPass:
            return "Left = full punchy sub. Right = thin radio tension build.";
        case KnobFxParam::Pan:
            return "Left = left ear. Center = balanced. Right = right ear.";
        case KnobFxParam::GateRate:
            return "Left = slow pulsing wave. Right = fast 1/16 stutter.";
        case KnobFxParam::GateDepth:
            return "Left = solid uncut sound. Right = sharp gated chop.";
        default:
            return "Twist the active knob to hear the effect sweep live.";
    }
}

int Engine::knob_lab_unique_fx(const LessonDef& l, Knob out_knob[3], KnobFxParam out_fx[3]) const {
    int count = 0;
    auto push_unique = [&](Knob k, KnobFxParam fx) {
        if (k == Knob::Count || count >= 3) return;
        for (int i = 0; i < count; ++i) {
            if (out_fx[i] == fx) return;
        }
        out_knob[count] = k;
        out_fx[count] = fx;
        ++count;
    };
    for (uint16_t s = 0; s < l.sub_count; ++s) {
        uint16_t pidx = static_cast<uint16_t>(l.sub_offset + s);
        if (pidx >= cart_.knob_pool_count) break;
        const KnobTarget& kt = cart_.knob_pool[pidx];
        push_unique(kt.knob, kt.fx);
        if (kt.knob2 != Knob::Count) push_unique(kt.knob2, kt.fx2);
    }
    return count;
}

void Engine::format_scale_note(const char* root_name, int semitones, char* out, size_t cap) {
    if (!out || cap == 0) return;
    if (!root_name || !root_name[0]) root_name = "C3";

    char c0 = to_upper_ascii(root_name[0]);
    int pc = 0;
    switch (c0) {
        case 'C': pc = 0; break;
        case 'D': pc = 2; break;
        case 'E': pc = 4; break;
        case 'F': pc = 5; break;
        case 'G': pc = 7; break;
        case 'A': pc = 9; break;
        case 'B': pc = 11; break;
        default:  pc = 0; break;
    }

    size_t pos = 1;
    if (root_name[pos] == '#') {
        pc += 1;
        ++pos;
    } else if (root_name[pos] == 'b') {
        pc -= 1;
        ++pos;
    }

    int oct = 3;
    if (root_name[pos] == '-' || (root_name[pos] >= '0' && root_name[pos] <= '9')) {
        bool neg = false;
        if (root_name[pos] == '-') { neg = true; ++pos; }
        int v = 0;
        bool any = false;
        while (root_name[pos] >= '0' && root_name[pos] <= '9') {
            v = v * 10 + (root_name[pos] - '0');
            ++pos;
            any = true;
        }
        if (any) oct = neg ? -v : v;
    }

    int midi = (oct + 1) * 12 + pc + semitones;
    int out_pc = ((midi % 12) + 12) % 12;
    int out_oct = (midi - out_pc) / 12 - 1;

    static const char* kNoteNames[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    str_copy(out, cap, kNoteNames[out_pc]);
    str_append_int(out, cap, out_oct);
}

const char* Engine::scale_degree_label(int semitones) {
    static const char* kDegrees[12] = {
        "R", "b2", "2", "b3", "3", "4", "b5", "5", "b6", "6", "b7", "7"
    };
    int idx = ((semitones % 12) + 12) % 12;
    return kDegrees[idx];
}

const char* Engine::pad_fx_name(PadFxMode m) {
    switch (m) {
        case PadFxMode::Repeat8:   return "1/8 STUTTER";
        case PadFxMode::Repeat16:  return "1/16 ROLL";
        case PadFxMode::Repeat32:  return "1/32 BUZZ";
        case PadFxMode::TapeStop:  return "TAPE STOP";
        case PadFxMode::DubThrow:  return "DUB THROW";
        case PadFxMode::Lofi12Bit: return "SP-1200 12B";
        default:                   return "OFF";
    }
}

const char* Engine::note_repeat_name(NoteRepeatDiv d) {
    switch (d) {
        case NoteRepeatDiv::Eighth:       return "1/8";
        case NoteRepeatDiv::Sixteenth:    return "1/16";
        case NoteRepeatDiv::Triplet16:    return "1/16T";
        case NoteRepeatDiv::ThirtySecond: return "1/32";
        default:                          return "1/16";
    }
}

const char* Engine::knob_hud_label(int k_idx_0_2) const {
    if (k_idx_0_2 < 0 || k_idx_0_2 > 2) return "---";
    if (screen_ == Screen::Playing &&
        selected_lesson_ >= 0 && selected_lesson_ < cart_.lesson_count) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        if (l.mode == LessonMode::LayerBuilder) {
            static const char* kStudio[3] = {"K1 SWING", "K2 SPACE", "K3 FILT"};
            return kStudio[k_idx_0_2];
        }
        if (l.mode == LessonMode::KnobLab) {
            Knob k = (k_idx_0_2 == 0) ? Knob::K1 : (k_idx_0_2 == 1) ? Knob::K2 : Knob::K3;
            if (klab_.explore_mode) {
                Knob uk[3] = {Knob::Count, Knob::Count, Knob::Count};
                KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::LowPass, KnobFxParam::LowPass};
                int ucnt = knob_lab_unique_fx(l, uk, ufx);
                for (int i = 0; i < ucnt; ++i) {
                    if (uk[i] == k) return fx_param_name(ufx[i]);
                }
                return "---";
            }
            if (klab_.stage_idx < l.sub_count) {
                uint16_t pool_idx = static_cast<uint16_t>(l.sub_offset + klab_.stage_idx);
                if (pool_idx < cart_.knob_pool_count) {
                    const KnobTarget& kt = cart_.knob_pool[pool_idx];
                    if (kt.knob == k) return fx_param_name(kt.fx);
                    if (kt.knob2 != Knob::Count && kt.knob2 == k) return fx_param_name(kt.fx2);
                    return "---";
                }
            }
        }
    }
    static const char* kDefault[3] = {"K1 GHOST", "K2 BACK", "K3 FILT"};
    return kDefault[k_idx_0_2];
}

int Engine::builder_layer_role(bool sample_first, int layer) {
    int ly = clampi(layer, 0, 3);
    if (sample_first) {
        static const int kSFRoles[4] = {3, 1, 0, 2}; // 0->Chord(3), 1->Snare(1), 2->Kick(0), 3->Hat(2)
        return kSFRoles[ly];
    }
    static const int kDFRoles[4] = {0, 1, 2, 3}; // 0->Kick(0), 1->Snare(1), 2->Hat(2), 3->Chord(3)
    return kDFRoles[ly];
}

Rgb Engine::builder_layer_color(bool sample_first, int layer) {
    return kInstrumentColors[builder_layer_role(sample_first, layer)];
}

uint16_t Engine::builder_layer_allowed_phys_mask(bool sample_first, int layer) const {
    int role = builder_layer_role(sample_first, layer);
    if (layout_ == PadLayout::Mirrored) {
        switch (role) {
            case 0: return (1u << 0) | (1u << 3);                             // P1 | P4
            case 1: return (1u << 1) | (1u << 2);                             // P2 | P3
            case 2: return (1u << 4) | (1u << 6);                             // P5 | P7
            case 3: return (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15); // P13-P16
            default: return 0;
        }
    }
    switch (role) {
        case 0: return (1u << 0);                                         // P1
        case 1: return (1u << 1);                                         // P2
        case 2: return (1u << 2);                                         // P3
        case 3: return (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15); // P13-P16
        default: return 0;
    }
}

const char* Engine::builder_layer_name(bool sample_first, int layer) {
    if (sample_first) {
        static const char* kSF[4] = {"1: CHORDS", "2: SNARE", "3: KICKS", "4: HI-HATS"};
        return kSF[clampi(layer, 0, 3)];
    }
    static const char* kDF[4] = {"1: KICKS", "2: SNARE", "3: HI-HATS", "4: CHORDS"};
    return kDF[clampi(layer, 0, 3)];
}

const char* Engine::builder_layer_prompt(bool sample_first, int layer) {
    if (sample_first) {
        static const char* kSF[4] = {
            "FLIP RHODES CHORDS (P13-P16) FIRST!",
            "LOCK THE BACKBEAT SNARE ON 2 & 4!",
            "FIT KICKS UNDER THE CHORDS!",
            "GLUE THE GROOVE WITH HI-HATS!",
        };
        return kSF[clampi(layer, 0, 3)];
    }
    static const char* kDF[4] = {
        "RECORD KICKS FOR THE HEARTBEAT!",
        "ADD SNARE ON BEATS 2 & 4!",
        "ADD HI-HATS FOR STEADY ENERGY!",
        "FLIP RHODES CHORDS (P13-P16) ON TOP!",
    };
    return kDF[clampi(layer, 0, 3)];
}

int Engine::kit_slot_to_builder_layer(bool sample_first, int kit_slot) const {
    bool is_kick = (kit_slot == 0 || kit_slot == 4);
    bool is_snare = (kit_slot == 1 || kit_slot == 5 || kit_slot == 9);
    bool is_hat = (kit_slot == 2 || kit_slot == 3 || kit_slot == 6 || kit_slot == 7);
    bool is_chord = (kit_slot >= 12 && kit_slot <= 15);
    if (sample_first) {
        if (is_chord) return 0;
        if (is_snare) return 1;
        if (is_kick) return 2;
        if (is_hat) return 3;
    } else {
        if (is_kick) return 0;
        if (is_snare) return 1;
        if (is_hat) return 2;
        if (is_chord) return 3;
    }
    return seq_.active_layer;
}

void Engine::build_recipe_targets(const LessonDef& l) {
    mem_zero(seq_.target_mask, sizeof(seq_.target_mask));
    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        int step = static_cast<int>(floorf_mq(n.beat * 4.0f + 0.5f)) % kSeqSteps;
        if (step < 0) continue;
        int ly = kit_slot_to_builder_layer(l.sample_first, n.pad);
        int role = builder_layer_role(l.sample_first, ly);
        uint16_t mask = static_cast<uint16_t>(1u << n.pad);
        if (role == 0) mask |= (1u << 0);
        else if (role == 1) mask |= (1u << 1);
        else if (role == 2) mask |= (1u << 2);
        else if (role == 3) mask |= 0xF000u; // Any chord pad (P13-P16) satisfies dotted chord step!
        seq_.target_mask[ly][step] |= mask;
    }
}

bool Engine::builder_layer_recipe_complete(int layer) const {
    if (layer < 0 || layer >= kSeqLayers) return true;
    int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
    for (int s = 0; s < sc; ++s) {
        if (seq_.target_mask[layer][s] != 0 &&
            (seq_.steps[layer][s] & seq_.target_mask[layer][s]) == 0) {
            return false;
        }
    }
    return true;
}

void Engine::builder_undo() {
    uint8_t ly = seq_.active_layer;
    if (ly >= kSeqLayers) return;
    while (seq_.undo_len[ly] > 0) {
        UndoEntry u = seq_.undo[ly][--seq_.undo_len[ly]];
        if (u.step < kSeqMaxSteps && u.slot < kNumPads) {
            uint16_t bit = static_cast<uint16_t>(1u << u.slot);
            if (seq_.steps[ly][u.step] & bit) {
                seq_.steps[ly][u.step] &= static_cast<uint16_t>(~bit);
                if (seq_.layer_hits[ly] > 0) seq_.layer_hits[ly]--;
                if (seq_.redo_len[ly] >= kUndoCap) {
                    for (int i = 0; i < kUndoCap - 1; ++i) seq_.redo[ly][i] = seq_.redo[ly][i + 1];
                    seq_.redo_len[ly] = kUndoCap - 1;
                }
                seq_.redo[ly][seq_.redo_len[ly]++] = u;
                update_studio_mentor();
                str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "UNDO LAST");
                seq_.feedback_timer = 0.6f;
                audio_.trigger_click(false, 0.3f);
                return;
            }
        }
    }
}

void Engine::builder_redo() {
    uint8_t ly = seq_.active_layer;
    if (ly >= kSeqLayers) return;
    while (seq_.redo_len[ly] > 0) {
        UndoEntry r = seq_.redo[ly][--seq_.redo_len[ly]];
        if (r.step < kSeqMaxSteps && r.slot < kNumPads) {
            uint16_t bit = static_cast<uint16_t>(1u << r.slot);
            if ((seq_.steps[ly][r.step] & bit) == 0) {
                seq_.steps[ly][r.step] |= bit;
                if (seq_.step_vel[ly][r.step] == 0) seq_.step_vel[ly][r.step] = 108;
                seq_.layer_hits[ly]++;
                if (seq_.undo_len[ly] >= kUndoCap) {
                    for (int i = 0; i < kUndoCap - 1; ++i) seq_.undo[ly][i] = seq_.undo[ly][i + 1];
                    seq_.undo_len[ly] = kUndoCap - 1;
                }
                seq_.undo[ly][seq_.undo_len[ly]++] = r;
                update_studio_mentor();
                str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "REDO STEP");
                seq_.feedback_timer = 0.6f;
                audio_.trigger_click(true, 0.3f);
                return;
            }
        }
    }
}

void Engine::builder_clear_layer(uint8_t ly) {
    if (seq_.bass_16lvl) {
        for (int s = 0; s < kSeqMaxSteps; ++s) {
            seq_.bass_semi[s] = -127;
            seq_.bass_vel[s] = 0;
        }
        update_studio_mentor();
        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "BASS LINE CLEARED");
        seq_.feedback_timer = 0.8f;
        audio_.trigger_click(false, 0.38f);
        return;
    }
    if (ly >= kSeqLayers) return;
    for (int s = 0; s < kSeqMaxSteps; ++s) {
        seq_.steps[ly][s] = 0;
        seq_.step_vel[ly][s] = 0;
    }
    seq_.layer_hits[ly] = 0;
    seq_.undo_len[ly] = 0;
    seq_.redo_len[ly] = 0;
    update_studio_mentor();
    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "LAYER CLEARED");
    seq_.feedback_timer = 0.8f;
    audio_.trigger_click(false, 0.38f);
}

void Engine::double_studio_sequence() {
    if (seq_.step_count >= kSeqMaxSteps) {
        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "ALREADY 4 BARS (64 STEPS)");
        seq_.feedback_timer = 1.1f;
        audio_.trigger_click(false, 0.25f);
        return;
    }
    for (int ly = 0; ly < kSeqLayers; ++ly) {
        for (int s = 0; s < kSeqSteps; ++s) {
            seq_.steps[ly][s + kSeqSteps] = seq_.steps[ly][s];
            seq_.step_vel[ly][s + kSeqSteps] = seq_.step_vel[ly][s];
            seq_.target_mask[ly][s + kSeqSteps] = seq_.target_mask[ly][s];
        }
        seq_.layer_hits[ly] = static_cast<uint16_t>(seq_.layer_hits[ly] * 2);
    }
    for (int s = 0; s < kSeqSteps; ++s) {
        seq_.bass_semi[s + kSeqSteps] = seq_.bass_semi[s];
        seq_.bass_vel[s + kSeqSteps] = seq_.bass_vel[s];
    }
    seq_.step_count = kSeqMaxSteps;
    update_studio_mentor();
    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "4-BAR EXPANDED! ADD BAR-4 FILL");
    seq_.feedback_timer = 1.6f;
    audio_.trigger_click(true, 0.45f);
}

void Engine::update_studio_mentor() {
    int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
    bool has_backbeat = false;
    bool has_kick_1 = false;
    bool has_kick_sync = false;
    int hat_or_chord = 0;
    uint8_t min_v = 255, max_v = 0;

    for (int ly = 0; ly < kSeqLayers; ++ly) {
        for (int s = 0; s < sc; ++s) {
            uint16_t m = seq_.steps[ly][s];
            if (!m) continue;
            uint8_t v = seq_.step_vel[ly][s];
            if (v > 0) {
                if (v < min_v) min_v = v;
                if (v > max_v) max_v = v;
            }
            if ((m & ((1u << 1) | (1u << 5) | (1u << 9))) != 0 && (s % 8 == 4)) {
                has_backbeat = true;
            }
            if ((m & ((1u << 0) | (1u << 4))) != 0) {
                if ((s % 16) == 0) has_kick_1 = true;
                if ((s % 4) != 0) has_kick_sync = true;
            }
            if ((m & ((1u << 2) | (1u << 3) | (1u << 6) | (1u << 7) | 0xF000u)) != 0) {
                hat_or_chord++;
            }
        }
    }
    for (int s = 0; s < sc; ++s) {
        if (seq_.bass_semi[s] >= 0) hat_or_chord++;
    }
    uint8_t mask = 0;
    if (has_backbeat) mask |= 0x01u;
    if (has_kick_1 && has_kick_sync) mask |= 0x02u;
    if (hat_or_chord >= 4 || (max_v > min_v && (max_v - min_v) >= 20)) mask |= 0x04u;
    if (seq_.swing_pct >= 54.0f || seq_.step_count >= kSeqMaxSteps || seq_.lofi_mode || active_pad_fx_ != PadFxMode::None) {
        mask |= 0x08u;
    }
    seq_.mentor_mask = mask;
}

void Engine::handle_tap_tempo() {
    if (time_sec_ - last_tap_time_ > 2.2f) {
        tap_count_ = 0;
    }
    last_tap_time_ = time_sec_;
    if (tap_count_ < 4) {
        tap_times_[tap_count_++] = time_sec_;
    } else {
        for (int i = 0; i < 3; ++i) tap_times_[i] = tap_times_[i + 1];
        tap_times_[3] = time_sec_;
    }
    audio_.trigger_click(true, 0.32f);
    if (tap_count_ >= 2) {
        float span = tap_times_[tap_count_ - 1] - tap_times_[0];
        if (span > 0.15f) {
            float avg_s = span / static_cast<float>(tap_count_ - 1);
            float bpm = clampf(60.0f / avg_s, 60.0f, 190.0f);
            seq_.studio_bpm = floorf_mq(bpm + 0.5f);
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "TAP TEMPO: ");
            str_append_int(seq_.feedback_msg, sizeof(seq_.feedback_msg), static_cast<int>(seq_.studio_bpm));
            str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), " BPM");
            seq_.feedback_timer = 1.2f;
        }
    } else {
        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "TAP AGAIN FOR BPM...");
        seq_.feedback_timer = 1.0f;
    }
}

void Engine::trigger_kit_slot(int slot, uint8_t velocity, float extra_gain) {
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    const PadDef& p = cart_.pads[slot];
    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
    // Backing loops (> 2s) scale smoothly with practice tempo so 60%/80% never drift,
    // while chord/lead one-shots on slots 20..23 stay strictly in pitch!
    float rate = (audio_.is_loop_slot(slot) && screen_ == Screen::Playing) ? speed_scale() : 1.0f;
    if (rate != 1.0f) {
        audio_.trigger_pad_ex(slot, vel, p.gain * extra_gain, p.pan, p.choke_group, rate, 0, 0, false);
    } else {
        audio_.trigger_pad(slot, vel, p.gain * extra_gain, p.pan, p.choke_group);
    }
}

void Engine::trigger_backing_window(float prev_beat, float cur_beat, float gain_override) {
    float g = (gain_override >= 0.0f) ? gain_override : (backing_vol_ * 0.72f);
    if (g <= 0.02f || cur_beat < 0.0f) return;
    const LessonDef& l = cart_.lessons[selected_lesson_];
    for (uint16_t i = 0; i < l.backing_count; ++i) {
        const NoteEvent& b = l.backing[i];
        if (b.beat > prev_beat && b.beat <= cur_beat) {
            trigger_kit_slot(b.pad, b.velocity, g);
        } else if (prev_beat < 0.0f && b.beat == 0.0f && cur_beat >= 0.0f) {
            trigger_kit_slot(b.pad, b.velocity, g);
        }
    }
}

float Engine::get_knob_lab_fx_val(KnobFxParam fx) const {
    switch (fx) {
        case KnobFxParam::LowPass:   return klab_.cur_lpf;
        case KnobFxParam::Resonance: return klab_.cur_reso;
        case KnobFxParam::HighPass:  return klab_.cur_hpf;
        case KnobFxParam::Pan:       return klab_.cur_pan;
        case KnobFxParam::GateRate:  return klab_.cur_gate_rate;
        case KnobFxParam::GateDepth: return klab_.cur_gate_depth;
        default:                     return 0.0f;
    }
}

void Engine::set_knob_lab_fx_val(KnobFxParam fx, float norm) {
    float v = clampf(norm, 0.0f, 1.0f);
    switch (fx) {
        case KnobFxParam::LowPass:   klab_.cur_lpf = v; break;
        case KnobFxParam::Resonance: klab_.cur_reso = v; break;
        case KnobFxParam::HighPass:  klab_.cur_hpf = v; break;
        case KnobFxParam::Pan:       klab_.cur_pan = v; break;
        case KnobFxParam::GateRate:  klab_.cur_gate_rate = v; break;
        case KnobFxParam::GateDepth: klab_.cur_gate_depth = v; break;
        default: break;
    }
}

void Engine::apply_knob_lab_fx(bool use_target_preview) {
    float lpf = klab_.cur_lpf;
    float reso = klab_.cur_reso;
    float hpf = klab_.cur_hpf;
    float pan = klab_.cur_pan;
    float gr = klab_.cur_gate_rate;
    float gd = klab_.cur_gate_depth;

    if (use_target_preview && selected_lesson_ >= 0 && selected_lesson_ < cart_.lesson_count) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        if (klab_.stage_idx < l.sub_count) {
            uint16_t pidx = static_cast<uint16_t>(l.sub_offset + klab_.stage_idx);
            if (pidx < cart_.knob_pool_count) {
                const KnobTarget& kt = cart_.knob_pool[pidx];
                auto override_fx = [&](KnobFxParam fx, float val) {
                    switch (fx) {
                        case KnobFxParam::LowPass:   lpf = val; break;
                        case KnobFxParam::Resonance: reso = val; break;
                        case KnobFxParam::HighPass:  hpf = val; break;
                        case KnobFxParam::Pan:       pan = val; break;
                        case KnobFxParam::GateRate:  gr = val; break;
                        case KnobFxParam::GateDepth: gd = val; break;
                        default: break;
                    }
                };
                override_fx(kt.fx, kt.target);
                if (kt.knob2 != Knob::Count) {
                    override_fx(kt.fx2, kt.target2);
                }
            }
        }
    }

    audio_.set_filter(lpf, reso);
    audio_.set_highpass(hpf);
    audio_.set_master_pan(pan * 2.0f - 1.0f);
    audio_.set_slicer(1.0f + gr * 15.0f, gd);
}

void Engine::init_knob_stage(uint16_t stage_idx) {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    if (stage_idx >= l.sub_count ||
        static_cast<uint32_t>(l.sub_offset) + stage_idx >= cart_.knob_pool_count) {
        finish_lesson();
        return;
    }

    klab_.stage_idx = stage_idx;
    klab_.explore_mode = false;
    klab_.peek_info = false;
    klab_.peeking_target = false;
    klab_.peek_timer = 0.0f;
    klab_.reveal_active = false;
    klab_.reveal_passed = false;
    klab_.reveal_timer = 0.0f;
    klab_.tries_left = 3;
    klab_.lock_timer = 0.0f;

    const KnobTarget& kt = cart_.knob_pool[l.sub_offset + stage_idx];
    klab_.cur_lpf = kt.init_lpf;
    klab_.cur_reso = kt.init_reso;
    klab_.cur_hpf = kt.init_hpf;
    klab_.cur_pan = kt.init_pan;
    klab_.cur_gate_rate = kt.init_gate_rate;
    klab_.cur_gate_depth = kt.init_gate_depth;

    for (int i = 0; i < 3; ++i) {
        klab_.start_raw[i] = raw_knobs_[1 + i];
        klab_.travel_raw[i] = 0;
        klab_.hooked[i] = false;
    }
    apply_knob_lab_fx(false);
}

void Engine::init_knob_explore(uint8_t fx_idx) {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    Knob uk[3] = {Knob::K1, Knob::K2, Knob::K3};
    KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::Resonance, KnobFxParam::HighPass};
    int ucnt = knob_lab_unique_fx(l, uk, ufx);
    if (ucnt <= 0) ucnt = 1;

    klab_.explore_mode = true;
    klab_.explore_fx_idx = static_cast<uint8_t>(fx_idx % ucnt);
    klab_.explore_swept = false;
    klab_.peek_info = false;
    klab_.peeking_target = false;
    klab_.reveal_active = false;
    klab_.lock_timer = 0.0f;

    // Neutral defaults, plus acoustic context so Resonance & Gate are immediately audible!
    klab_.cur_lpf = 1.0f;
    klab_.cur_reso = 0.14f;
    klab_.cur_hpf = 0.0f;
    klab_.cur_pan = 0.5f;
    klab_.cur_gate_rate = 0.55f;
    klab_.cur_gate_depth = 0.0f;

    KnobFxParam focus = ufx[klab_.explore_fx_idx];
    if (focus == KnobFxParam::Resonance) {
        klab_.cur_lpf = 0.44f; // Mid cutoff so Resonance Q peak rings clearly!
        klab_.cur_reso = 0.20f;
    } else if (focus == KnobFxParam::GateRate) {
        klab_.cur_gate_depth = 0.80f; // Deep chop so turning Rate is unmistakably audible!
        klab_.cur_gate_rate = 0.35f;
    } else if (focus == KnobFxParam::GateDepth) {
        klab_.cur_gate_rate = 0.65f; // Crisp 1/16 rate so raising Depth slices clearly!
        klab_.cur_gate_depth = 0.25f;
    }

    for (int i = 0; i < 3; ++i) {
        klab_.start_raw[i] = raw_knobs_[1 + i];
        klab_.travel_raw[i] = 0;
        klab_.hooked[i] = true; // Smooth instant response in Sandbox!
    }
    apply_knob_lab_fx(false);
}

void Engine::start_knob_challenge() {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    bool use_blind = klab_.blind_mode;
    mem_zero(&stats_, sizeof(stats_));
    stats_.total_notes = l.sub_count;
    mem_zero(&klab_, sizeof(klab_));
    klab_.explore_mode = false;
    klab_.blind_mode = use_blind;
    song_beat_ = -0.001f;
    last_click_beat_ = -1;
    init_knob_stage(0);
    audio_.trigger_click(true, 0.36f);
    update_leds();
}

void Engine::submit_knob_lock_in() {
    if (klab_.explore_mode || klab_.reveal_active) return;
    const LessonDef& l = cart_.lessons[selected_lesson_];
    if (klab_.stage_idx >= l.sub_count ||
        static_cast<uint32_t>(l.sub_offset) + klab_.stage_idx >= cart_.knob_pool_count) {
        finish_lesson();
        return;
    }

    const KnobTarget& kt = cart_.knob_pool[l.sub_offset + klab_.stage_idx];
    int k1_idx = static_cast<int>(kt.knob) - static_cast<int>(Knob::K1);
    bool k1_hooked = (k1_idx >= 0 && k1_idx < 3) ? klab_.hooked[k1_idx] : false;
    bool k2_hooked = true;
    if (kt.knob2 != Knob::Count) {
        int k2_idx = static_cast<int>(kt.knob2) - static_cast<int>(Knob::K1);
        k2_hooked = (k2_idx >= 0 && k2_idx < 3) ? klab_.hooked[k2_idx] : false;
    }
    if (!k1_hooked || !k2_hooked) {
        str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg), "TWIST THE ACTIVE KNOB FIRST!");
        klab_.feedback_timer = 1.4f;
        audio_.trigger_click(false, 0.32f);
        return;
    }

    // Stop target preview so user hears their own locked mix
    if (klab_.peeking_target) {
        klab_.peeking_target = false;
        klab_.peek_timer = 0.0f;
        apply_knob_lab_fx(false);
    }

    float base_tol = (kt.tolerance > 0.02f) ? kt.tolerance : 0.09f;
    float eff_tol = klab_.blind_mode ? (base_tol + 0.02f) : base_tol;
    float v1 = get_knob_lab_fx_val(kt.fx);
    float diff1 = v1 - kt.target;
    bool ok1 = fabsf_mq(diff1) <= eff_tol;

    bool ok2 = true;
    float diff2 = 0.0f;
    if (kt.knob2 != Knob::Count) {
        float v2 = get_knob_lab_fx_val(kt.fx2);
        diff2 = v2 - kt.target2;
        ok2 = fabsf_mq(diff2) <= eff_tol;
    }

    if (ok1 && ok2) {
        audio_.trigger_click(true, 0.55f);
        save_.total_hits++;
        if (klab_.tries_left >= 3) {
            stats_.perfect_count++;
            stats_.last_grade = HitGrade::Perfect;
        } else {
            stats_.good_count++;
            stats_.last_grade = HitGrade::Good;
        }
        stats_.combo++;
        if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
        stats_.score += static_cast<uint32_t>((klab_.tries_left >= 3 ? 250 : 160) * combo_multiplier(stats_.combo));
        stats_.grade_timer = 0.8f;
        str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg),
                 (klab_.tries_left >= 3) ? "NAILED IT! GREAT EAR!" : "MATCHED! GOOD ADJUSTMENT!");
        klab_.feedback_timer = 1.5f;
        klab_.reveal_active = true;
        klab_.reveal_passed = true;
        klab_.reveal_timer = 1.30f;
        return;
    }

    // Missed: give musical directional coaching so their ear learns!
    if (klab_.tries_left > 0) klab_.tries_left--;
    KnobFxParam miss_fx = !ok1 ? kt.fx : kt.fx2;
    float miss_diff = !ok1 ? diff1 : diff2;
    const char* coach = "LISTEN TO TARGET (B2) & ADJUST!";
    switch (miss_fx) {
        case KnobFxParam::LowPass:
            coach = (miss_diff > 0.0f) ? "TOO BRIGHT! CUT MORE HIGHS (LEFT)"
                                       : "TOO MUFFLED! OPEN HIGHS (RIGHT)";
            break;
        case KnobFxParam::Resonance:
            coach = (miss_diff < 0.0f) ? "TOO SMOOTH! ADD RESO BITE (RIGHT)"
                                       : "TOO SHARP! LOWER RESO BITE (LEFT)";
            break;
        case KnobFxParam::HighPass:
            coach = (miss_diff < 0.0f) ? "TOO BASSY! THIN LOWS MORE (RIGHT)"
                                       : "TOO THIN! BRING BASS BACK (LEFT)";
            break;
        case KnobFxParam::Pan:
            coach = (miss_diff < 0.0f) ? "TOO FAR LEFT! PAN MORE RIGHT"
                                       : "TOO FAR RIGHT! PAN MORE LEFT";
            break;
        case KnobFxParam::GateRate:
            coach = (miss_diff < 0.0f) ? "TOO SLOW! SPEED UP GATE (RIGHT)"
                                       : "TOO FAST! SLOW DOWN GATE (LEFT)";
            break;
        case KnobFxParam::GateDepth:
            coach = (miss_diff < 0.0f) ? "TOO SUBTLE! DEEPEN CHOP (RIGHT)"
                                       : "TOO CHOPPY! SOFTEN GATE (LEFT)";
            break;
    }
    str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg), coach);
    klab_.feedback_timer = 2.0f;
    audio_.trigger_click(false, 0.38f);

    if (klab_.tries_left == 0) {
        stats_.miss_count++;
        stats_.combo = 0;
        stats_.last_grade = HitGrade::Miss;
        stats_.grade_timer = 0.8f;
        klab_.reveal_active = true;
        klab_.reveal_passed = false;
        klab_.reveal_timer = 1.85f;
    }
}

void Engine::start_lesson(int idx, bool watch_only) {
    if (idx < 0 || idx >= cart_.lesson_count) return;
    uint8_t intro_dojo_stage = dojo_.stage;
    bool intro_dojo_study = dojo_.study_mode;
    bool preserve_intro_stage = ((screen_ == Screen::LessonIntro || screen_ == Screen::Playing) &&
                                 idx == selected_lesson_);
    bool prev_dojo_manual = dojo_stage_manual_;

    selected_lesson_ = idx;
    LessonDef& l = cart_.lessons[idx];
    watch_mode_ = (l.mode == LessonMode::BeatHighway) ? watch_only : false;
    loop_section_ = false;
    loop_start_beat_ = 0.0f;
    paused_ = false;
    erase_held_ = false;
    erase_used_ = false;
    b2_held_ = false;
    b2_hold_time_ = 0.0f;
    export_requested_ = false;
    export_done_for_run_ = false;
    remap_lesson_pads(l);

    for (uint16_t i = 0; i < l.note_count; ++i) {
        l.notes[i].hit = false;
        l.notes[i].missed = false;
        l.notes[i].ghost_played = false;
    }

    mem_zero(&stats_, sizeof(stats_));
    stats_.total_notes = l.note_count;
    stage_base_score_ = 0;
    stage_base_combo_ = 0;
    stage_base_max_combo_ = 0;

    mem_zero(&seq_, sizeof(seq_));
    for (int s = 0; s < kSeqMaxSteps; ++s) {
        seq_.bass_semi[s] = -127;
        seq_.bass_vel[s] = 0;
    }
    seq_.phase = BuilderPhase::Recording;
    seq_.strict_mode = builder_strict_;
    seq_.step_count = kSeqSteps;
    seq_.last_step = -1;
    seq_.edit_cursor = -1;
    seq_.swing_pct = (l.bpm < 116.0f) ? 56.0f : 50.0f;
    seq_.studio_bpm = (l.bpm >= 40.0f) ? l.bpm : 92.0f;
    seq_.reverb_send = 0.24f;
    seq_.delay_send = 0.0f;
    seq_.pad_fx_view = false;
    seq_.bass_16lvl = false;
    seq_.lofi_mode = false;
    seq_.mentor_mask = 0;
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    loop_score_frozen_ = false;
    if (l.mode == LessonMode::LayerBuilder) {
        build_recipe_targets(l);
        audio_.set_studio_fx(seq_.reverb_send, seq_.delay_send, 0.0f, seq_.studio_bpm);
        audio_.set_pad_fx(PadFxMode::None, seq_.studio_bpm);
    } else {
        audio_.set_studio_fx(0.22f, 0.0f, 0.0f, l.bpm);
        audio_.set_pad_fx(PadFxMode::None, l.bpm);
    }

    mem_zero(&ear_, sizeof(ear_));
    ear_.phase = EarPhase::Listen;
    ear_.hint_level = 0;

    mem_zero(&dojo_, sizeof(dojo_));
    dojo_.hearts = 3;
    if (l.mode == LessonMode::ShortcutDojo) {
        stats_.total_notes = l.sub_count;
        dojo_.study_mode = preserve_intro_stage ? intro_dojo_study : true;
        if (preserve_intro_stage && prev_dojo_manual) {
            dojo_.stage = clampi(intro_dojo_stage, 0, 2);
            dojo_stage_manual_ = true;
        } else {
            dojo_stage_manual_ = false;
            if (l.sub_count > 0 && l.sub_offset < cart_.dojo_pool_count) {
                dojo_.stage = dojo_stage_for_step(cart_.dojo_pool[l.sub_offset]);
            }
        }
    } else {
        dojo_stage_manual_ = false;
    }

    mem_zero(&clab_, sizeof(clab_));
    if (l.mode == LessonMode::ChopLab) {
        clab_.phase = ChopPhase::Snipe;
        clab_.cur_slice = 0;
        if (l.sub_offset < cart_.chop_pool_count) {
            const ChopLabMeta& cm = cart_.chop_pool[l.sub_offset];
            clab_.source_slot = cm.source_slot;
            int sc = clampi(static_cast<int>(cm.slice_count), 0, 8);
            if (static_cast<int>(cm.slice_offset) + sc > static_cast<int>(cart_.chop_slice_count)) {
                sc = clampi(static_cast<int>(cart_.chop_slice_count) - static_cast<int>(cm.slice_offset), 0, 8);
            }
            clab_.slice_count = static_cast<uint8_t>(sc);
            for (int i = 0; i < sc; ++i) {
                const ChopSliceDef& sl = cart_.chop_slices[cm.slice_offset + i];
                float max_start = (sl.end_ms > 40.0f) ? (sl.end_ms - 40.0f) : 0.0f;
                clab_.marker_ms[i] = clampf(sl.target_ms + sl.init_offset_ms, 0.0f, max_start);
                clab_.end_ms[i] = sl.end_ms;
                clab_.slice_grade[i] = 0;
            }
            stats_.total_notes = static_cast<uint16_t>(sc + l.note_count);
        }
    }

    mem_zero(&slab_, sizeof(slab_));
    if (l.mode == LessonMode::ScaleLab) {
        slab_.stage = ScaleStage::Root;
        slab_.last_grounded_bar = -1;
        slab_.last_pressed_pad = -1;
        stats_.total_notes = static_cast<uint16_t>(4 + l.note_count);
    }

    if (l.mode == LessonMode::KnobLab) {
        bool intro_explore = preserve_intro_stage ? klab_.explore_mode : true;
        bool intro_blind = preserve_intro_stage ? klab_.blind_mode : knob_blind_;
        if (!mix_saved_) {
            saved_ghost_mix_ = ghost_mix_;
            saved_backing_vol_ = backing_vol_;
            saved_filter_cutoff_ = filter_cutoff_;
            mix_saved_ = true;
        }
        mem_zero(&klab_, sizeof(klab_));
        klab_.blind_mode = intro_blind;
        klab_.explore_mode = intro_explore;
        stats_.total_notes = l.sub_count;
        song_beat_ = -0.001f;
        last_click_beat_ = -1;
        if (l.sub_count == 0) return;
        if (klab_.explore_mode) {
            init_knob_explore(0);
        } else {
            init_knob_stage(0);
        }
        set_screen(Screen::Playing);
        return;
    } else {
        if (mix_saved_) {
            ghost_mix_ = saved_ghost_mix_;
            backing_vol_ = saved_backing_vol_;
            filter_cutoff_ = saved_filter_cutoff_;
            mix_saved_ = false;
        }
        audio_.reset_fx();
        audio_.set_filter(filter_cutoff_, 0.18f);
    }

    if (l.mode == LessonMode::EarEcho ||
        l.mode == LessonMode::ShortcutDojo ||
        l.mode == LessonMode::ChopLab ||
        l.mode == LessonMode::ScaleLab) {
        song_beat_ = -0.001f;
        last_click_beat_ = -1;
    } else {
        song_beat_ = -static_cast<float>(l.count_in_beats);
        last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
    }
    set_screen(Screen::Playing);
}

void Engine::leave_playing_to_map() {
    if (mix_saved_) {
        ghost_mix_ = saved_ghost_mix_;
        backing_vol_ = saved_backing_vol_;
        filter_cutoff_ = saved_filter_cutoff_;
        mix_saved_ = false;
    }
    audio_.reset_fx();
    audio_.set_filter(filter_cutoff_, 0.18f);
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    if (cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo) {
        audio_.set_filter(filter_cutoff_, 0.18f);
        audio_.set_slicer(4.0f, 0.0f);
    }
    audio_.set_pad_fx(PadFxMode::None, 100.0f);
    audio_.set_studio_fx(0.22f, 0.0f, 0.0f, 100.0f);
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    loop_score_frozen_ = false;
    paused_ = false;
    erase_held_ = false;
    erase_used_ = false;
    b2_held_ = false;
    b2_hold_time_ = 0.0f;
    set_screen(Screen::CampaignMap);
}

void Engine::finish_lesson() {
    if (mix_saved_) {
        ghost_mix_ = saved_ghost_mix_;
        backing_vol_ = saved_backing_vol_;
        filter_cutoff_ = saved_filter_cutoff_;
        mix_saved_ = false;
    }
    audio_.reset_fx();
    audio_.set_filter(filter_cutoff_, 0.18f);
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    if (cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo) {
        audio_.set_filter(filter_cutoff_, 0.18f);
        audio_.set_slicer(4.0f, 0.0f);
    }
    audio_.set_pad_fx(PadFxMode::None, 100.0f);
    audio_.set_studio_fx(0.22f, 0.0f, 0.0f, 100.0f);
    active_pad_fx_ = PadFxMode::None;
    note_repeat_held_ = false;
    held_pad_mask_ = 0;
    loop_score_frozen_ = false;
    paused_ = false;
    erase_held_ = false;
    erase_used_ = false;
    b2_held_ = false;
    b2_hold_time_ = 0.0f;

    if (watch_mode_) {
        watch_mode_ = false;
    loop_section_ = false;
    loop_start_beat_ = 0.0f;
        set_screen(Screen::LessonIntro);
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];

    if (l.mode == LessonMode::LayerBuilder) {
        uint16_t built = 0, total_rec = 0, extra = 0;
        int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
        for (int ly = 0; ly < kSeqLayers; ++ly) {
            bool has_targets = false;
            for (int s = 0; s < sc; ++s) {
                if (seq_.target_mask[ly][s] != 0) { has_targets = true; break; }
            }
            if (seq_.strict_mode && has_targets) {
                if (builder_layer_recipe_complete(ly)) built++;
            } else if (seq_.layer_hits[ly] > 0) {
                built++;
            }
            total_rec += seq_.layer_hits[ly];
            if (seq_.strict_mode) {
                for (int s = 0; s < sc; ++s) {
                    if (seq_.steps[ly][s] != 0 && seq_.target_mask[ly][s] == 0) extra++;
                }
            }
        }
        for (int s = 0; s < sc; ++s) {
            if (seq_.bass_semi[s] >= 0) total_rec++;
        }
        stats_.total_notes = 4;
        stats_.perfect_count = built;
        stats_.good_count = 0;
        stats_.miss_count = static_cast<uint16_t>(4 - built);
        if (seq_.strict_mode && extra > 2 && stats_.perfect_count > 0) {
            stats_.perfect_count--;
            stats_.good_count++;
        }
        stats_.score = static_cast<uint32_t>(built * 1000 + total_rec * 50);
        stats_.max_combo = total_rec;
    } else if (l.mode == LessonMode::ShortcutDojo) {
        uint16_t answered = static_cast<uint16_t>(stats_.perfect_count + stats_.good_count + stats_.miss_count);
        if (stats_.total_notes > answered) {
            stats_.miss_count += static_cast<uint16_t>(stats_.total_notes - answered);
        }
    } else if (l.mode == LessonMode::KnobLab) {
        uint16_t answered = static_cast<uint16_t>(stats_.perfect_count + stats_.good_count + stats_.miss_count);
        if (stats_.total_notes > answered) {
            stats_.miss_count += static_cast<uint16_t>(stats_.total_notes - answered);
        }
    } else if (l.mode == LessonMode::ChopLab) {
        for (uint8_t s = 0; s < clab_.slice_count && s < 8; ++s) {
            if (clab_.slice_grade[s] == 0) {
                stats_.miss_count++;
            }
        }
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!l.notes[i].hit && !l.notes[i].missed) {
                l.notes[i].missed = true;
                stats_.miss_count++;
            }
        }
    } else if (l.mode == LessonMode::ScaleLab) {
        if (slab_.root_locks < 4) {
            stats_.miss_count += static_cast<uint16_t>(4 - slab_.root_locks);
        }
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!l.notes[i].hit && !l.notes[i].missed) {
                l.notes[i].missed = true;
                stats_.miss_count++;
            }
        }
    } else {
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!l.notes[i].hit && !l.notes[i].missed) {
                l.notes[i].missed = true;
                stats_.miss_count++;
            }
        }
    }

    export_requested_ = false;
    export_done_for_run_ = false;

    Rank r = current_run_rank();
    uint8_t acc = current_run_accuracy();

    LessonProgress& lp = get_or_create_progress(l.id, selected_lesson_);
    bool was_cleared = lp.clears > 0;
    stats_.new_best = (stats_.score > lp.best_score) || (static_cast<int>(r) > static_cast<int>(lp.best_rank));
    if (stats_.score > lp.best_score) lp.best_score = stats_.score;
    if (acc > lp.best_accuracy) lp.best_accuracy = acc;
    if (static_cast<int>(r) > static_cast<int>(lp.best_rank)) lp.best_rank = r;
    if (stats_.max_combo > save_.best_combo) save_.best_combo = stats_.max_combo;

    bool passed = (acc >= 50) && (stats_.total_notes > 0);
    if (passed) {
        lp.clears++;
        if (!was_cleared) {
            for (int i = selected_lesson_ + 1; i < cart_.lesson_count; ++i) {
                if (cart_.lessons[i].mode == l.mode) {
                    stats_.unlocked_next = true;
                    break;
                }
            }
        }
    }
    save_dirty_ = true;
    set_screen(Screen::Results);
}

void Engine::handle_pad_hit_highway(int physical_pad, uint8_t velocity) {
    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    trigger_finger_anim_for_pad(physical_pad);

    int lane = pad_col(physical_pad);
    uint32_t rcol = rgb32(kRowColors[pad_row(physical_pad)].r,
                          kRowColors[pad_row(physical_pad)].g,
                          kRowColors[pad_row(physical_pad)].b);
    lane_flash_[lane] = 1.0f;
    lane_flash_color_[lane] = rcol;

    if (watch_mode_) {
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    int best_idx = -1;
    float best_abs_ms = 1e9f;
    float best_signed_ms = 0.0f;

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit || n.missed || n.pad != kit_slot) continue;
        float dt_ms = (song_beat_ - n.beat) * ms_per_beat;
        float abs_ms = fabsf_mq(dt_ms);
        if (abs_ms <= kGoodWindowMs && abs_ms < best_abs_ms) {
            best_abs_ms = abs_ms;
            best_signed_ms = dt_ms;
            best_idx = static_cast<int>(i);
        }
    }

    if (best_idx >= 0) {
        l.notes[best_idx].hit = true;
        save_.total_hits++;
        if (!loop_score_frozen_) {
            stats_.combo++;
            if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
            int mult = combo_multiplier(stats_.combo);

            if (best_abs_ms <= kPerfectWindowMs) {
                stats_.perfect_count++;
                stats_.score += static_cast<uint32_t>(100 * mult);
                stats_.last_grade = HitGrade::Perfect;
                pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            } else {
                stats_.good_count++;
                stats_.score += static_cast<uint32_t>(60 * mult);
                stats_.last_grade = HitGrade::Good;
                pad_flash_grade_[physical_pad] = HitGrade::Good;
            }
        } else {
            stats_.last_grade = (best_abs_ms <= kPerfectWindowMs) ? HitGrade::Perfect : HitGrade::Good;
            pad_flash_grade_[physical_pad] = stats_.last_grade;
        }
        stats_.last_offset_ms = best_signed_ms;
        stats_.grade_timer = 0.65f;
        pad_flash_[physical_pad] = 1.0f;
    } else if (song_beat_ >= -0.25f) {
        if (!loop_score_frozen_) {
            stats_.stray_hits++;
        }
        pad_flash_[physical_pad] = 0.7f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
    }
}

void Engine::handle_pad_hit_ear_detective(int physical_pad, uint8_t velocity) {
    if (time_sec_ - ear_.last_hit_time[physical_pad] < 0.05f) return;
    ear_.last_hit_time[physical_pad] = time_sec_;

    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    if (ear_.phase == EarPhase::Listen || song_beat_ < -0.25f) return;

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    int best_idx = -1;
    float best_abs_ms = 1e9f;
    float best_signed_ms = 0.0f;

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit || n.missed || n.pad != kit_slot) continue;
        float dt_ms = (song_beat_ - n.beat) * ms_per_beat;
        float abs_ms = fabsf_mq(dt_ms);
        if (abs_ms <= kEarGoodWindowMs && abs_ms < best_abs_ms) {
            best_abs_ms = abs_ms;
            best_signed_ms = dt_ms;
            best_idx = static_cast<int>(i);
        }
    }

    if (best_idx >= 0) {
        l.notes[best_idx].hit = true;
        save_.total_hits++;
        stats_.combo++;
        if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
        int mult = combo_multiplier(stats_.combo);

        if (best_abs_ms <= kEarPerfectWindowMs) {
            stats_.perfect_count++;
            stats_.score += static_cast<uint32_t>(120 * mult);
            stats_.last_grade = HitGrade::Perfect;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
        } else {
            stats_.good_count++;
            stats_.score += static_cast<uint32_t>(75 * mult);
            stats_.last_grade = HitGrade::Good;
            pad_flash_grade_[physical_pad] = HitGrade::Good;
        }
        stats_.last_offset_ms = best_signed_ms;
        stats_.grade_timer = 0.65f;
    } else if (song_beat_ >= 0.0f) {
        stats_.stray_hits++;
    }
}

void Engine::handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity) {
    // 1. Live PAD FX Performance Deck (Fred Again / SP-404 style Stutter, Tape Stop, Dub Throw, SP-1200!)
    if (seq_.pad_fx_view) {
        if (physical_pad >= 0 && physical_pad <= 5) {
            static const PadFxMode kFxMap[6] = {
                PadFxMode::Repeat8, PadFxMode::Repeat16, PadFxMode::Repeat32,
                PadFxMode::TapeStop, PadFxMode::DubThrow, PadFxMode::Lofi12Bit,
            };
            active_pad_fx_ = kFxMap[physical_pad];
            audio_.set_pad_fx(active_pad_fx_, seq_.studio_bpm * speed_scale());
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::None;
            update_studio_mentor();
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "PAD FX: ");
            str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), pad_fx_name(active_pad_fx_));
            seq_.feedback_timer = 0.9f;
            return;
        }
        if (physical_pad >= 8 && physical_pad <= 11) {
            int ly = physical_pad - 8;
            seq_.layer_muted[ly] = !seq_.layer_muted[ly];
            audio_.trigger_click(!seq_.layer_muted[ly], 0.35f);
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                     seq_.layer_muted[ly] ? "LAYER MUTED" : "LAYER ACTIVE");
            seq_.feedback_timer = 0.7f;
            return;
        }
        // Row 4 chords & remaining pads stay live for Dub Delay throws!
        trigger_kit_slot(physical_to_kit_slot(physical_pad), velocity, 1.0f);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    // 2. Live 16-Levels In-Key Bass/Melody Keyboard right inside Studio (auditions AND records!)
    if (seq_.bass_16lvl) {
        static const int8_t kMinPent[16] = {
            0, 3, 5, 7, 10, 12, 15, 17, 19, 22, 24, 27, 29, 31, 34, 36
        };
        int8_t semi = kMinPent[clampi(physical_pad, 0, 15)];
        int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
        if (erase_held_) {
            erase_used_ = true;
            bool erased_any = false;
            for (int s = 0; s < sc; ++s) {
                if (seq_.bass_semi[s] == semi) {
                    seq_.bass_semi[s] = -127;
                    seq_.bass_vel[s] = 0;
                    erased_any = true;
                }
            }
            update_studio_mentor();
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                     erased_any ? "BASS NOTE ERASED" : "NO MATCHING BASS");
            seq_.feedback_timer = 0.7f;
            audio_.trigger_click(false, 0.32f);
            return;
        }
        int base_slot = studio_bass_slot();
        float rate = semitones_to_rate(static_cast<float>(semi));
        float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
        audio_.trigger_pad_ex(base_slot, vel, cart_.pads[base_slot].gain, 0.0f, 3, rate, 0, 0, true);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        if (seq_.phase == BuilderPhase::Recording && song_beat_ >= -0.06f) {
            float loop_beats = static_cast<float>(sc) * 0.25f;
            int step = 0;
            if (song_beat_ >= 0.0f) {
                float loop_beat = song_beat_;
                while (loop_beat >= loop_beats) loop_beat -= loop_beats;
                step = static_cast<int>(floorf_mq(loop_beat * 4.0f + 0.5f)) % sc;
            }
            bool was_empty = (seq_.bass_semi[step] < 0);
            seq_.bass_semi[step] = semi;
            seq_.bass_vel[step] = velocity;
            if (was_empty) {
                save_.total_hits++;
                stats_.score += 50;
            }
            update_studio_mentor();
        }
        return;
    }

    if (seq_.phase == BuilderPhase::MuteJam) {
        if (physical_pad >= 8 && physical_pad <= 11) {
            int ly = physical_pad - 8;
            seq_.layer_muted[ly] = !seq_.layer_muted[ly];
            audio_.trigger_click(!seq_.layer_muted[ly], 0.35f);
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                     seq_.layer_muted[ly] ? "LAYER MUTED" : "LAYER ACTIVE");
            seq_.feedback_timer = 0.7f;
            return;
        }
        trigger_kit_slot(physical_to_kit_slot(physical_pad), velocity, 1.0f);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    const LessonDef& l = cart_.lessons[selected_lesson_];
    uint8_t ly = seq_.active_layer;
    // In Free Studio (!strict_mode), ALL 16 pads are unlocked (808, Clap, Open Hat, Rim, Toms, Chords)!
    uint16_t allowed = seq_.strict_mode ? builder_layer_allowed_phys_mask(l.sample_first, ly) : 0xFFFFu;
    int kit_slot = physical_to_kit_slot(physical_pad);
    uint16_t bit = static_cast<uint16_t>(1u << kit_slot);
    int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;

    // Hold ERASE + tap pad -> erase all notes for that pad on active layer
    if (erase_held_) {
        erase_used_ = true;
        if ((allowed & (1u << physical_pad)) != 0) {
            bool erased_any = false;
            for (int s = 0; s < sc; ++s) {
                if (seq_.steps[ly][s] & bit) {
                    seq_.steps[ly][s] &= static_cast<uint16_t>(~bit);
                    if (seq_.steps[ly][s] == 0) seq_.step_vel[ly][s] = 0;
                    if (seq_.layer_hits[ly] > 0) seq_.layer_hits[ly]--;
                    erased_any = true;
                }
            }
            update_studio_mentor();
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                     erased_any ? "PAD ERASED" : "NONE ON LAYER");
            seq_.feedback_timer = 0.7f;
            audio_.trigger_click(false, 0.32f);
        } else {
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "USE LIT PAD!");
            seq_.feedback_timer = 0.8f;
            audio_.trigger_click(false, 0.25f);
        }
        return;
    }

    // In Strict mode, disallowed pads stay dark and do NOT record
    if ((allowed & (1u << physical_pad)) == 0) {
        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "USE LIT PAD!");
        seq_.feedback_timer = 0.85f;
        audio_.trigger_click(false, 0.25f);
        return;
    }

    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    if (song_beat_ < -0.06f) return;

    float loop_beats = static_cast<float>(sc) * 0.25f;
    int step = 0;
    if (song_beat_ >= 0.0f) {
        float loop_beat = song_beat_;
        while (loop_beat >= loop_beats) loop_beat -= loop_beats;
        step = static_cast<int>(floorf_mq(loop_beat * 4.0f + 0.5f)) % sc;
    }

    // Strict mode 1-step magnetic snap onto adjacent unfilled recipe target
    if (seq_.strict_mode && seq_.target_mask[ly][step] == 0) {
        int prev_s = (step + sc - 1) % sc;
        int next_s = (step + 1) % sc;
        if (seq_.target_mask[ly][prev_s] != 0 &&
            (seq_.steps[ly][prev_s] & seq_.target_mask[ly][prev_s]) == 0) {
            step = prev_s;
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "SNAP!");
            seq_.feedback_timer = 0.65f;
        } else if (seq_.target_mask[ly][next_s] != 0 &&
                   (seq_.steps[ly][next_s] & seq_.target_mask[ly][next_s]) == 0) {
            step = next_s;
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "SNAP!");
            seq_.feedback_timer = 0.65f;
        }
    }

    // Record hit AND preserve real pad velocity (ghost notes vs accents!)
    if ((seq_.steps[ly][step] & bit) == 0) {
        seq_.steps[ly][step] |= bit;
        seq_.step_vel[ly][step] = velocity;
        seq_.layer_hits[ly]++;
        save_.total_hits++;
        stats_.score += 50;
        if (seq_.undo_len[ly] >= kUndoCap) {
            for (int i = 0; i < kUndoCap - 1; ++i) seq_.undo[ly][i] = seq_.undo[ly][i + 1];
            seq_.undo_len[ly] = kUndoCap - 1;
        }
        seq_.undo[ly][seq_.undo_len[ly]++] = {static_cast<uint8_t>(step), static_cast<uint8_t>(kit_slot)};
        seq_.redo_len[ly] = 0;
        update_studio_mentor();
    } else {
        // Re-tapping an existing step updates its velocity live!
        seq_.step_vel[ly][step] = velocity;
        update_studio_mentor();
    }
}

void Engine::trigger_dojo_payoff(uint8_t payoff_fx) {
    switch (payoff_fx) {
        case 0: // punch / Full Level
            trigger_kit_slot(0, 127, 1.00f);
            trigger_kit_slot(1, 127, 0.96f);
            break;
        case 1: // trim
            trigger_kit_slot(9, 127, 1.00f);
            trigger_kit_slot(0, 120, 0.96f);
            break;
        case 2: // erase / choke
            trigger_kit_slot(2, 120, 1.00f);
            audio_.trigger_click(true, 0.45f);
            break;
        case 3: // roll / Note Repeat
            audio_.set_slicer(16.0f, 0.65f);
            trigger_kit_slot(2, 122, 1.00f);
            trigger_kit_slot(1, 115, 0.90f);
            break;
        case 4: // chop
            trigger_kit_slot(12, 122, 1.00f);
            trigger_kit_slot(14, 112, 0.95f);
            break;
        case 5: // bass / 16 Levels
            trigger_kit_slot(studio_bass_slot(), 127, 1.00f);
            trigger_kit_slot(4, 120, 0.92f);
            break;
        case 6: // mute
            trigger_kit_slot(11, 115, 1.00f);
            audio_.trigger_click(true, 0.42f);
            break;
        case 7: // filter
            audio_.set_filter(0.32f, 0.72f);
            trigger_kit_slot(12, 122, 1.00f);
            break;
        case 8: // sample select
            trigger_kit_slot(5, 118, 1.00f);
            trigger_kit_slot(13, 110, 0.95f);
            break;
        case 9: // project save
            trigger_kit_slot(14, 116, 1.00f);
            audio_.trigger_click(true, 0.40f);
            break;
        case 10: // quantize / time correct
            trigger_kit_slot(0, 122, 1.00f);
            trigger_kit_slot(1, 120, 0.96f);
            break;
        case 11: // double sequence
            trigger_kit_slot(12, 114, 1.00f);
            trigger_kit_slot(15, 116, 1.00f);
            break;
        case 12: // resample / flatten
            audio_.set_filter(0.45f, 0.45f);
            trigger_kit_slot(0, 124, 1.00f);
            trigger_kit_slot(12, 120, 0.96f);
            break;
        default:
            audio_.trigger_click(true, 0.45f);
            break;
    }
}

void Engine::start_dojo_drill(bool reset_stage_auto) {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    uint8_t keep_stage = dojo_.stage;
    mem_zero(&stats_, sizeof(stats_));
    stats_.total_notes = l.sub_count;
    mem_zero(&dojo_, sizeof(dojo_));
    dojo_.hearts = 3;
    dojo_.study_mode = false;
    dojo_.peek_card = false;
    if (reset_stage_auto && !dojo_stage_manual_) {
        if (l.sub_count > 0 && l.sub_offset < cart_.dojo_pool_count) {
            dojo_.stage = dojo_stage_for_step(cart_.dojo_pool[l.sub_offset]);
        }
    } else {
        dojo_.stage = clampi(keep_stage, 0, 2);
    }
    audio_.set_filter(filter_cutoff_, 0.18f);
    audio_.set_slicer(4.0f, 0.0f);
    song_beat_ = -0.001f;
    last_click_beat_ = -1;
    audio_.trigger_click(true, 0.35f);
    update_leds();
}

void Engine::handle_dojo_input(Button btn, int physical_pad) {
    if (dojo_.payoff_active && !dojo_.study_mode && dojo_.stage > 0) return;
    const LessonDef& l = cart_.lessons[selected_lesson_];
    if (dojo_.step_idx >= l.sub_count) {
        if (!dojo_.study_mode) finish_lesson();
        return;
    }
    uint16_t pool_idx = static_cast<uint16_t>(l.sub_offset + dojo_.step_idx);
    if (pool_idx >= cart_.dojo_pool_count) {
        if (!dojo_.study_mode) finish_lesson();
        return;
    }
    const ShortcutStep& st = cart_.dojo_pool[pool_idx];

    bool is_pad = (physical_pad >= 0);
    // Grade SHIFT + Pad X using RAW physical pad 0..15 (never Mirrored remapped!)
    bool target_match = is_pad
        ? (st.btn == Button::Count && physical_pad == st.pad)
        : (st.btn != Button::Count && st.btn == btn);
    bool match = target_match && (shift_held_ == st.needs_shift);

    // Interactive hands-on pad play while effect_live is active (Study Card OR Studio Practice)!
    if (dojo_.effect_live && is_pad && !match) {
        if (st.payoff_fx == 5) {
            // 16 Levels live pitch rainbow: every pad P1..P16 plays pitched bass!
            int semi = physical_pad - 5; // -5..+10 semitones
            float rate = semitones_to_rate(semi);
            int bslot = studio_bass_slot();
            audio_.trigger_pad_ex(bslot, 0.95f, cart_.pads[bslot].gain, 0.0f, 3, rate, 0, 0, true);
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            return;
        } else if (st.payoff_fx == 0) {
            // Full Level live demo: every tap slams at max 127 velocity!
            trigger_kit_slot(physical_to_kit_slot(physical_pad), 127, 1.22f);
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            return;
        } else if (st.payoff_fx == 4) {
            // Chop live demo: P1..P4 play 4 chopped Rhodes chords!
            int cslot = 12 + (physical_pad & 3);
            trigger_kit_slot(cslot, 118, 1.05f);
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            return;
        } else if (st.payoff_fx == 3) {
            // Note Repeat live demo: rhythmic slicer roll on hat/pad!
            audio_.set_slicer(16.0f, 0.72f);
            trigger_kit_slot(physical_to_kit_slot(physical_pad), 120, 1.05f);
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            return;
        } else if (st.payoff_fx == 6) {
            // Mute live demo: tapping P1..P4 toggles backing mute on/off!
            dojo_.mute_active = !dojo_.mute_active;
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg),
                     dojo_.mute_active ? "DRUMS MUTED! TAP AGAIN TO UNMUTE" : "DRUMS BACK IN! TAP MUTE AGAIN");
            dojo_.feedback_timer = 1.8f;
            audio_.trigger_click(!dojo_.mute_active, 0.35f);
            return;
        } else {
            trigger_kit_slot(physical_to_kit_slot(physical_pad), 112, 1.0f);
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = HitGrade::None;
            return;
        }
    }

    if (dojo_.study_mode) {
        if (match) {
            if (dojo_.step_idx < 32) {
                dojo_.tried_mask |= (1u << dojo_.step_idx);
            }
            if (is_pad) {
                pad_flash_[physical_pad] = 1.0f;
                pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            }
            dojo_.effect_live = true;
            if (st.payoff_fx == 6) dojo_.mute_active = !dojo_.mute_active;
            trigger_dojo_payoff(st.payoff_fx);
            dojo_.payoff_active = true;
            dojo_.payoff_timer = 2.0f;
            if (st.payoff_fx == 5) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "16 LEVELS ON! TAP ANY PAD P1-P16!");
            } else if (st.payoff_fx == 6) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg),
                         dojo_.mute_active ? "MUTE ON! HEAR THE BREAKDOWN!" : "UNMUTED! BEAT BACK IN!");
            } else if (st.payoff_fx == 4) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "CHOPPED! TAP P1-P4 TO FLIP SLICES!");
            } else if (st.payoff_fx == 0) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "FULL LEVEL! TAP PADS FOR MAX PUNCH!");
            } else {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "EFFECT LIVE! TEST IT OR B2: NEXT!");
            }
            dojo_.feedback_timer = 2.5f;
        } else {
            if (target_match && st.needs_shift && !shift_held_) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "HOLD SHIFT FIRST!");
            } else if (target_match && !st.needs_shift && shift_held_) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "RELEASE SHIFT FIRST!");
            } else {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "TRY: ");
                str_append(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), st.hint);
            }
            dojo_.feedback_timer = 1.4f;
            audio_.trigger_click(false, 0.28f);
        }
        return;
    }

    // In Studio Practice (stage == 0), if effect_live is already active and user re-presses the shortcut, let them test it again!
    if (dojo_.stage == 0 && dojo_.effect_live && match) {
        if (st.payoff_fx == 6) dojo_.mute_active = !dojo_.mute_active;
        trigger_dojo_payoff(st.payoff_fx);
        str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg),
                 (st.payoff_fx == 6 && !dojo_.mute_active) ? "UNMUTED! PRESS B3 WHEN READY ->"
                                                           : "NICELY DONE! PRESS B3: NEXT ->");
        dojo_.feedback_timer = 2.0f;
        return;
    }

    if (match) {
        dojo_.peek_card = false;
        save_.total_hits++;
        stats_.combo++;
        if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
        int mult = combo_multiplier(stats_.combo);

        if (dojo_.stage == 0 || dojo_.step_timer <= 3.5f) {
            stats_.perfect_count++;
            stats_.score += static_cast<uint32_t>(150 * mult);
            stats_.last_grade = HitGrade::Perfect;
        } else {
            stats_.good_count++;
            stats_.score += static_cast<uint32_t>(90 * mult);
            stats_.last_grade = HitGrade::Good;
        }
        stats_.grade_timer = 0.65f;

        if (is_pad) {
            pad_flash_[physical_pad] = 1.0f;
            pad_flash_grade_[physical_pad] = stats_.last_grade;
        }

        trigger_dojo_payoff(st.payoff_fx);
        dojo_.payoff_active = true;
        if (dojo_.stage == 0) {
            // Self-paced Studio Practice: keep effect LIVE and wait for B3: NEXT ->!
            dojo_.effect_live = true;
            if (st.payoff_fx == 6) dojo_.mute_active = true;
            dojo_.payoff_timer = 0.0f; // Manual advance via B3!
            if (st.payoff_fx == 5) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "PLAY P1-P16 BASS! READY? B3:NEXT");
            } else if (st.payoff_fx == 6) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "DRUMS MUTED! TAP MUTE OR B3:NEXT");
            } else {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "GOT IT! PRACTICE MORE OR B3:NEXT");
            }
            dojo_.feedback_timer = 3.0f;
        } else {
            dojo_.effect_live = true;
            if (st.payoff_fx == 6) dojo_.mute_active = true;
            dojo_.payoff_timer = 1.35f;
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "LOCKED! ");
            str_append(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), st.feature);
            dojo_.feedback_timer = 1.45f;
        }
    } else {
        if (dojo_.peek_card) {
            if (target_match && st.needs_shift && !shift_held_) {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "HOLD SHIFT FIRST!");
            } else {
                str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "TRY: ");
                str_append(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), st.hint);
            }
            dojo_.feedback_timer = 1.2f;
            audio_.trigger_click(false, 0.28f);
            return;
        }

        stats_.combo = 0;
        stats_.stray_hits++;
        stats_.last_grade = HitGrade::Miss;
        stats_.grade_timer = 0.55f;

        if (target_match && st.needs_shift && !shift_held_) {
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "HOLD SHIFT FIRST!");
        } else if (target_match && !st.needs_shift && shift_held_) {
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "RELEASE SHIFT!");
        } else {
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "TRY: ");
            str_append(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), st.hint);
        }
        dojo_.feedback_timer = 1.4f;
        audio_.trigger_click(false, 0.35f);
        if (is_pad) {
            pad_flash_[physical_pad] = 0.85f;
            pad_flash_grade_[physical_pad] = HitGrade::Miss;
        }

        if (dojo_.stage == 2) {
            if (dojo_.hearts > 0) dojo_.hearts--;
            if (dojo_.hearts == 0) {
                stats_.miss_count++;
                finish_lesson();
            }
        }
    }
}

void Engine::on_aftertouch(int pad, uint8_t pressure_0_127) {
    uint8_t p = (pressure_0_127 < 20) ? 20 : pressure_0_127;
    if (pad >= 0 && pad < kNumPads) {
        pad_pressure_[pad] = p;
    } else if (pad == -1) {
        for (int i = 0; i < kNumPads; ++i) {
            if (held_pad_mask_ & (1u << i)) pad_pressure_[i] = p;
        }
    }
}

void Engine::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads) return;

    if (!pressed) {
        held_pad_mask_ &= static_cast<uint16_t>(~(1u << pad));
        pad_pressure_[pad] = 0;
        // Release momentary PAD FX cleanly when FX pad is lifted!
        if (active_pad_fx_ != PadFxMode::None && seq_.pad_fx_view && (held_pad_mask_ & 0x003Fu) == 0) {
            active_pad_fx_ = PadFxMode::None;
            audio_.set_pad_fx(PadFxMode::None, seq_.studio_bpm * speed_scale());
            update_leds();
        }
        return;
    }

    if (velocity == 0) velocity = 100;
    held_pad_mask_ |= static_cast<uint16_t>(1u << pad);
    pad_pressure_[pad] = velocity;
    if (note_repeat_held_) {
        nr_accum_beats_ = 0.0f;
    }

    if (screen_ == Screen::Boot) {
        skip_boot();
        return;
    }

    // SHIFT + Pad 3 (DOUBLE SEQ) inside Studio Lab expands 2 bars -> 4 bars!
    if (shift_held_ && pad == 2 && screen_ == Screen::Playing &&
        !paused_ &&
        cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder) {
        if (seq_.phase == BuilderPhase::Recording && !seq_.pad_fx_view && !seq_.bass_16lvl) {
            double_studio_sequence();
        } else {
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "EXIT FX/16-LVL TO DOUBLE!");
            seq_.feedback_timer = 1.0f;
            audio_.trigger_click(false, 0.25f);
        }
        update_leds();
        return;
    }

    // SHIFT + Pad 16 (Project / System Settings) opens Settings from anywhere except Shortcut Dojo drills
    if (shift_held_ && pad == 15) {
        bool in_dojo = (screen_ == Screen::Playing &&
                        cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo);
        if (!in_dojo) {
            if (screen_ == Screen::Settings) {
                settings_reset_confirm_ = false;
                set_screen(prev_screen_);
            } else {
                if (screen_ != Screen::PowerMenu && screen_ != Screen::HelpOverlay) {
                    prev_screen_ = screen_;
                }
                settings_reset_confirm_ = false;
                set_screen(Screen::Settings);
            }
            audio_.trigger_click(true, 0.32f);
            update_leds();
            return;
        }
    }

    switch (screen_) {
        case Screen::ModeSelect:
            if (pad < static_cast<int>(ChallengeHub::Count)) {
                ChallengeHub target = static_cast<ChallengeHub>(pad);
                if (active_hub_ == target) {
                    Screen prev = screen_;
                    enter_hub(target);
                    if (screen_ != prev) {
                        audio_.trigger_click(true, 0.35f);
                    } else if (cart_reg_count_ > 1) {
                        request_cartridge_switch((active_cart_idx_ + 1) % cart_reg_count_);
                    }
                } else {
                    active_hub_ = target;
                    audio_.trigger_click(false, 0.24f);
                }
            }
            break;

        case Screen::CampaignMap: {
            int lidx = hub_lesson_at(pad);
            if (lidx >= 0) {
                if (lidx == selected_lesson_ && is_lesson_unlocked(lidx)) {
                    set_screen(Screen::LessonIntro);
                    audio_.trigger_click(true, 0.35f);
                } else {
                    selected_lesson_ = lidx;
                    audio_.trigger_click(false, 0.28f);
                }
            }
            break;
        }

        case Screen::LessonIntro:
            if (cart_.lessons[selected_lesson_].mode == LessonMode::ChopLab &&
                cart_.lessons[selected_lesson_].sub_offset < cart_.chop_pool_count) {
                const ChopLabMeta& cm = cart_.chop_pool[cart_.lessons[selected_lesson_].sub_offset];
                if (pad < cm.slice_count && static_cast<uint16_t>(cm.slice_offset + pad) < cart_.chop_slice_count) {
                    const ChopSliceDef& sd = cart_.chop_slices[cm.slice_offset + pad];
                    uint32_t sf = static_cast<uint32_t>(clampf(sd.target_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                    uint32_t ef = static_cast<uint32_t>(clampf(sd.end_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
                    audio_.trigger_pad_ex(cm.source_slot, vel, cart_.pads[cm.source_slot].gain, 0.0f, 4, 1.0f, sf, ef, true);
                } else {
                    trigger_kit_slot(physical_to_kit_slot(pad), velocity, 1.0f);
                }
            } else if (cart_.lessons[selected_lesson_].mode == LessonMode::ScaleLab &&
                       cart_.lessons[selected_lesson_].sub_offset < cart_.scale_pool_count) {
                const ScaleLabMeta& sm = cart_.scale_pool[cart_.lessons[selected_lesson_].sub_offset];
                float rate = semitones_to_rate(static_cast<float>(clampi(sm.semitones[pad], -36, 36)));
                float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
                audio_.trigger_pad_ex(sm.base_slot, vel, cart_.pads[sm.base_slot].gain, 0.0f, sm.monophonic ? 3 : -1, rate, 0, 0, true);
            } else {
                trigger_kit_slot(physical_to_kit_slot(pad), velocity, 1.0f);
            }
            trigger_finger_anim_for_pad(pad);
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;

        case Screen::PostureLab:
            trigger_kit_slot(physical_to_kit_slot(pad), velocity, 1.0f);
            trigger_finger_anim_for_pad(pad);
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;

        case Screen::Playing: {
            if (paused_) break;
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (m == LessonMode::EarEcho) {
                handle_pad_hit_ear_detective(pad, velocity);
            } else if (m == LessonMode::LayerBuilder) {
                handle_pad_hit_layer_builder(pad, velocity);
            } else if (m == LessonMode::ShortcutDojo) {
                handle_dojo_input(Button::Count, pad);
            } else if (m == LessonMode::KnobLab) {
                trigger_kit_slot(physical_to_kit_slot(pad), velocity, 0.9f);
                trigger_finger_anim_for_pad(pad);
                pad_flash_[pad] = 1.0f;
                pad_flash_grade_[pad] = HitGrade::None;
            } else if (m == LessonMode::ChopLab) {
                handle_pad_hit_chop_lab(pad, velocity);
            } else if (m == LessonMode::ScaleLab) {
                handle_pad_hit_scale_lab(pad, velocity);
            } else {
                handle_pad_hit_highway(pad, velocity);
            }
            break;
        }

        case Screen::Results: {
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (m == LessonMode::ChopLab && pad < clab_.slice_count) {
                trigger_chop_slice(pad, velocity, clab_.slice_grade[pad] == 1);
            } else if (m == LessonMode::ScaleLab && cart_.lessons[selected_lesson_].sub_offset < cart_.scale_pool_count) {
                trigger_scale_pad(pad, velocity, false);
            } else {
                trigger_kit_slot(physical_to_kit_slot(pad), velocity, 0.9f);
            }
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;
        }

        case Screen::Settings:
            if (pad >= 0 && pad < 9) {
                if (settings_cursor_ == pad) {
                    activate_settings_row(1);
                } else {
                    settings_cursor_ = pad;
                    settings_reset_confirm_ = false;
                    audio_.trigger_click(false, 0.22f);
                }
            }
            break;

        case Screen::HelpOverlay:
            set_screen(prev_screen_);
            break;

        case Screen::PowerMenu:
            if (power_confirm_) {
                power_confirm_ = false;
                audio_.trigger_click(false, 0.25f);
            } else {
                set_screen(prev_screen_);
            }
            break;

        case Screen::Boot:
            break;
    }
    update_leds();
}

void Engine::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) {
        shift_held_ = pressed;
        update_leds();
        return;
    }

    // Track B2 hold for Clear Layer in Beat Builder (tap = Undo Last, hold > 0.6s = Clear Layer)
    if (btn == Button::B2) {
        if (!pressed) {
            bool was_short = b2_held_ && (b2_hold_time_ < 0.6f);
            b2_held_ = false;
            b2_hold_time_ = 0.0f;
            if (was_short && screen_ == Screen::Playing &&
                cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder &&
                seq_.phase == BuilderPhase::Recording) {
                builder_undo();
                update_leds();
            }
            return;
        }
        b2_held_ = true;
        b2_hold_time_ = 0.0f;
    }

    if (!pressed) {
        if (btn == Button::NoteRepeat) {
            note_repeat_held_ = false;
            nr_accum_beats_ = 0.0f;
            update_leds();
        } else if (btn == Button::Erase) {
            bool should_undo = erase_held_ && !erase_used_ &&
                               screen_ == Screen::Playing &&
                               cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder &&
                               seq_.phase == BuilderPhase::Recording &&
                               !paused_;
            erase_held_ = false;
            erase_used_ = false;
            if (should_undo) builder_undo();
            update_leds();
        }
        return;
    }

    if (screen_ == Screen::Boot) {
        skip_boot();
        return;
    }

    // Physical Power button or SHIFT+STOP / SHIFT+WHEEL opens (or closes) the Power/System Modal
    // (Guard SHIFT+STOP / SHIFT+WHEEL inside Shortcut Dojo drills so it never hijacks a drill!)
    bool in_dojo_play = (screen_ == Screen::Playing &&
                         cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo);
    if (btn == Button::Power || (!in_dojo_play && shift_held_ && (btn == Button::Stop || btn == Button::WheelPush))) {
        if (screen_ == Screen::PowerMenu) {
            if (power_confirm_) {
                power_confirm_ = false;
                audio_.trigger_click(false, 0.28f);
            } else {
                set_screen(prev_screen_);
                audio_.trigger_click(false, 0.28f);
            }
        } else {
            if (screen_ != Screen::Settings && screen_ != Screen::HelpOverlay) {
                prev_screen_ = screen_;
            }
            power_cursor_ = 1; // Default highlight: Launch MPC App (B1=STAY, B2=POWER OFF confirm)
            power_confirm_ = false;
            set_screen(Screen::PowerMenu);
            audio_.trigger_click(true, 0.35f);
        }
        update_leds();
        return;
    }

    // In Shortcut Dojo Playing: clean Study Cards browsing OR Drill execution!
    if (screen_ == Screen::Playing &&
        cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        if (btn == Button::B1) {
            leave_playing_to_map();
            return;
        }
        if (dojo_.study_mode) {
            if (btn == Button::B2 || btn == Button::Plus) {
                if (l.sub_count > 0) {
                    dojo_.step_idx = static_cast<uint16_t>((dojo_.step_idx + 1) % l.sub_count);
                    dojo_.payoff_active = false;
                    dojo_.effect_live = false;
                    dojo_.mute_active = false;
                    dojo_.payoff_timer = 0.0f;
                    dojo_.feedback_timer = 0.0f;
                    dojo_.feedback_msg[0] = '\0';
                    audio_.set_filter(filter_cutoff_, 0.18f);
                    audio_.set_slicer(4.0f, 0.0f);
                    audio_.trigger_click(false, 0.24f);
                }
                update_leds();
                return;
            }
            if (btn == Button::Minus) {
                if (l.sub_count > 0) {
                    dojo_.step_idx = static_cast<uint16_t>((dojo_.step_idx + l.sub_count - 1) % l.sub_count);
                    dojo_.payoff_active = false;
                    dojo_.effect_live = false;
                    dojo_.mute_active = false;
                    dojo_.payoff_timer = 0.0f;
                    dojo_.feedback_timer = 0.0f;
                    dojo_.feedback_msg[0] = '\0';
                    audio_.set_filter(filter_cutoff_, 0.18f);
                    audio_.set_slicer(4.0f, 0.0f);
                    audio_.trigger_click(false, 0.24f);
                }
                update_leds();
                return;
            }
            if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
                start_dojo_drill(true);
                return;
            }
            handle_dojo_input(btn, -1);
            update_leds();
            return;
        }

        // Drill mode
        if (btn == Button::Play && !(dojo_.stage == 0 && dojo_.effect_live)) {
            paused_ = !paused_;
            audio_.trigger_click(!paused_, 0.30f);
            update_leds();
            return;
        }
        if (btn == Button::B2) {
            if ((!dojo_.payoff_active || dojo_.stage == 0) && dojo_.step_idx < l.sub_count &&
                static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx < cart_.dojo_pool_count) {
                dojo_.peek_card = !dojo_.peek_card;
                dojo_.feedback_timer = 0.0f;
                dojo_.feedback_msg[0] = '\0';
                audio_.trigger_click(dojo_.peek_card, 0.28f);
            }
            update_leds();
            return;
        }
        if (btn == Button::B3 || (dojo_.stage == 0 && dojo_.effect_live && (btn == Button::WheelPush || btn == Button::Play))) {
            if (dojo_.peek_card || (dojo_.stage == 0 && dojo_.effect_live)) {
                dojo_.peek_card = false;
                dojo_.payoff_active = false;
                dojo_.effect_live = false;
                dojo_.mute_active = false;
                dojo_.payoff_timer = 0.0f;
                audio_.set_filter(filter_cutoff_, 0.18f);
                audio_.set_slicer(4.0f, 0.0f);
                dojo_.step_idx++;
                dojo_.step_timer = 0.0f;
                dojo_.feedback_timer = 0.0f;
                dojo_.feedback_msg[0] = '\0';
                if (dojo_.step_idx >= l.sub_count) {
                    finish_lesson();
                    return;
                }
                if (!dojo_stage_manual_) {
                    uint8_t next_stage = dojo_stage_for_step(cart_.dojo_pool[l.sub_offset + dojo_.step_idx]);
                    if (next_stage > dojo_.stage) dojo_.stage = next_stage;
                }
                audio_.trigger_click(true, 0.30f);
                update_leds();
                return;
            }
            start_dojo_drill(false);
            return;
        }
        handle_dojo_input(btn, -1);
        update_leds();
        return;
    }

    if (btn == Button::PadBank) {
        toggle_layout();
        return;
    }

    if (btn == Button::Minus) {
        if (screen_ == Screen::Settings) {
            activate_settings_row(-1);
            update_leds();
        } else if (screen_ == Screen::PowerMenu && !power_confirm_) {
            power_cursor_ = (power_cursor_ + 4) % 5;
            audio_.trigger_click(false, 0.22f);
            update_leds();
        } else if (screen_ == Screen::ModeSelect) {
            int n = static_cast<int>(ChallengeHub::Count);
            int cur = static_cast<int>(active_hub_);
            active_hub_ = static_cast<ChallengeHub>((cur + n - 1) % n);
            audio_.trigger_click(false, 0.22f);
            update_leds();
        } else if (shift_held_ && screen_ == Screen::Playing &&
            cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder &&
            seq_.phase == BuilderPhase::Recording) {
            builder_undo();
            update_leds();
        } else {
            if (speed_idx_ > 0) speed_idx_--;
            audio_.trigger_click(false, 0.25f);
        }
        return;
    }
    if (btn == Button::Plus) {
        if (screen_ == Screen::Settings) {
            activate_settings_row(1);
            update_leds();
        } else if (screen_ == Screen::PowerMenu && !power_confirm_) {
            power_cursor_ = (power_cursor_ + 1) % 5;
            audio_.trigger_click(false, 0.22f);
            update_leds();
        } else if (screen_ == Screen::ModeSelect) {
            int n = static_cast<int>(ChallengeHub::Count);
            int cur = static_cast<int>(active_hub_);
            active_hub_ = static_cast<ChallengeHub>((cur + 1) % n);
            audio_.trigger_click(false, 0.22f);
            update_leds();
        } else if (shift_held_ && screen_ == Screen::Playing &&
            cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder &&
            seq_.phase == BuilderPhase::Recording) {
            builder_redo();
            update_leds();
        } else {
            if (speed_idx_ < 2) speed_idx_++;
            audio_.trigger_click(true, 0.25f);
        }
        return;
    }

    switch (screen_) {
        case Screen::ModeSelect:
            if (btn == Button::B1) {
                prev_screen_ = Screen::ModeSelect;
                settings_reset_confirm_ = false;
                set_screen(Screen::Settings);
                audio_.trigger_click(true, 0.30f);
            } else if (btn == Button::B2) {
                if (cart_reg_count_ > 1) {
                    int base = (requested_cart_idx_ >= 0 && requested_cart_idx_ < cart_reg_count_)
                                   ? requested_cart_idx_
                                   : active_cart_idx_;
                    request_cartridge_switch((base + 1) % cart_reg_count_);
                } else {
                    prev_screen_ = Screen::ModeSelect;
                    settings_reset_confirm_ = false;
                    set_screen(Screen::Settings);
                    audio_.trigger_click(true, 0.30f);
                }
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                Screen prev = screen_;
                enter_hub(active_hub_);
                if (screen_ != prev) {
                    audio_.trigger_click(true, 0.35f);
                } else if (cart_reg_count_ > 1) {
                    request_cartridge_switch((active_cart_idx_ + 1) % cart_reg_count_);
                }
            } else if (btn == Button::SampleSelect) {
                if (cart_reg_count_ > 1) {
                    int base = (requested_cart_idx_ >= 0 && requested_cart_idx_ < cart_reg_count_)
                                   ? requested_cart_idx_
                                   : active_cart_idx_;
                    request_cartridge_switch((base + 1) % cart_reg_count_);
                } else {
                    audio_.trigger_click(false, 0.25f);
                }
            }
            break;

        case Screen::CampaignMap:
            if (btn == Button::B1 || btn == Button::Stop) {
                set_screen(Screen::ModeSelect);
            } else if (btn == Button::B2) {
                prev_screen_ = Screen::CampaignMap;
                settings_reset_confirm_ = false;
                set_screen(Screen::Settings);
                audio_.trigger_click(true, 0.30f);
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                if (hub_lesson_count() > 0 && is_lesson_unlocked(selected_lesson_)) {
                    set_screen(Screen::LessonIntro);
                    audio_.trigger_click(true, 0.35f);
                }
            }
            break;

        case Screen::LessonIntro: {
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (btn == Button::B1 || btn == Button::Stop) {
                set_screen(Screen::CampaignMap);
            } else if (btn == Button::B2) {
                if (m == LessonMode::BeatHighway) {
                    watch_mode_ = !watch_mode_;
                    audio_.trigger_click(false, 0.3f);
                } else if (m == LessonMode::LayerBuilder) {
                    builder_strict_ = !builder_strict_;
                    save_.builder_strict = builder_strict_ ? 1 : 0;
                    save_dirty_ = true;
                    audio_.trigger_click(true, 0.3f);
                } else if (m == LessonMode::KnobLab) {
                    if (klab_.explore_mode) {
                        klab_.explore_mode = false;
                        klab_.blind_mode = true;
                        knob_blind_ = true;
                    } else if (klab_.blind_mode) {
                        klab_.blind_mode = false;
                        knob_blind_ = false;
                    } else {
                        klab_.explore_mode = true;
                        klab_.blind_mode = true;
                        knob_blind_ = true;
                    }
                    save_.knob_blind = knob_blind_ ? 1 : 0;
                    save_dirty_ = true;
                    audio_.trigger_click(true, 0.3f);
                } else if (m == LessonMode::ShortcutDojo) {
                    if (dojo_.study_mode) {
                        dojo_.study_mode = false;
                        dojo_.stage = 0;
                        dojo_stage_manual_ = true;
                    } else if (dojo_.stage < 2) {
                        dojo_.stage++;
                        dojo_stage_manual_ = true;
                    } else {
                        dojo_.study_mode = true;
                        dojo_stage_manual_ = false;
                    }
                    audio_.trigger_click(true, 0.3f);
                } else {
                    toggle_layout();
                }
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                start_lesson(selected_lesson_, watch_mode_);
            }
            break;
        }

        case Screen::PostureLab:
            if (btn == Button::B1 || btn == Button::Stop) {
                lab_warmup_active_ = false;
                set_screen(Screen::ModeSelect);
            } else if (btn == Button::B2) {
                toggle_layout();
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                lab_warmup_active_ = !lab_warmup_active_;
                lab_beat_ = 0.0f;
                lab_last_step_ = -1;
                audio_.trigger_click(true, 0.32f);
            }
            break;

        case Screen::Playing: {
            LessonDef& l = cart_.lessons[selected_lesson_];
            LessonMode m = l.mode;

            if (btn == Button::B1) {
                if (m == LessonMode::LayerBuilder && seq_.phase == BuilderPhase::MuteJam) {
                    seq_.phase = BuilderPhase::Recording;
                    b2_held_ = false;
                    b2_hold_time_ = 0.0f;
                    audio_.trigger_click(false, 0.3f);
                } else if (m == LessonMode::ChopLab &&
                           (clab_.phase == ChopPhase::Flip || clab_.phase == ChopPhase::Jam)) {
                    clab_.phase = ChopPhase::Snipe;
                    clab_.cur_slice = 0;
                    clab_.ab_sloppy_mode = false;
                    clab_.demo_flip = false;
                    paused_ = false;
                    mem_zero(&stats_, sizeof(stats_));
                    stats_.total_notes = static_cast<uint16_t>(clab_.slice_count + l.note_count);
                    mem_zero(clab_.slice_grade, sizeof(clab_.slice_grade));
                    stage_base_score_ = 0;
                    stage_base_combo_ = 0;
                    stage_base_max_combo_ = 0;
                    song_beat_ = -0.001f;
                    last_click_beat_ = -1;
                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "RE-CHOP MODE");
                    clab_.feedback_timer = 1.0f;
                    audio_.trigger_click(false, 0.30f);
                } else {
                    leave_playing_to_map();
                }
                break;
            }

            if (btn == Button::Play) {
                paused_ = !paused_;
                audio_.trigger_click(!paused_, 0.3f);
                break;
            }

            if (btn == Button::Stop) {
                if (paused_ || song_beat_ < 0.0f) {
                    leave_playing_to_map();
                } else {
                    paused_ = true;
                    if (m == LessonMode::BeatHighway) {
                        for (uint16_t i = 0; i < l.note_count; ++i) {
                            l.notes[i].hit = false;
                            l.notes[i].missed = false;
                            l.notes[i].ghost_played = false;
                        }
                        if (loop_section_) {
                            song_beat_ = loop_start_beat_;
                            last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
                        } else {
                            mem_zero(&stats_, sizeof(stats_));
                            stats_.total_notes = l.note_count;
                            song_beat_ = -static_cast<float>(l.count_in_beats);
                            last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
                        }
                    } else if (m == LessonMode::EarEcho) {
                        for (uint16_t i = 0; i < l.note_count; ++i) {
                            l.notes[i].hit = false;
                            l.notes[i].missed = false;
                            l.notes[i].ghost_played = false;
                        }
                        if (ear_.phase == EarPhase::ProveIt) {
                            mem_zero(&stats_, sizeof(stats_));
                            stats_.total_notes = l.note_count;
                        }
                        song_beat_ = (ear_.phase == EarPhase::ProveIt) ? -4.0f : -0.001f;
                        last_click_beat_ = (ear_.phase == EarPhase::ProveIt) ? -5 : -1;
                    } else if (m == LessonMode::LayerBuilder) {
                        song_beat_ = -0.001f;
                        last_click_beat_ = -1;
                        seq_.last_step = -1;
                    } else if (m == LessonMode::KnobLab) {
                        song_beat_ = -0.001f;
                        last_click_beat_ = -1;
                    } else if (m == LessonMode::ChopLab) {
                        if (clab_.phase == ChopPhase::Flip) {
                            for (uint16_t i = 0; i < l.note_count; ++i) {
                                l.notes[i].hit = false;
                                l.notes[i].missed = false;
                                l.notes[i].ghost_played = false;
                            }
                            stats_.score = stage_base_score_;
                            stats_.combo = stage_base_combo_;
                            stats_.max_combo = stage_base_max_combo_;
                            stats_.perfect_count = 0;
                            stats_.good_count = 0;
                            stats_.miss_count = 0;
                            for (uint8_t s = 0; s < clab_.slice_count && s < 8; ++s) {
                                if (clab_.slice_grade[s] == 3) stats_.perfect_count++;
                                else if (clab_.slice_grade[s] == 2) stats_.good_count++;
                                else if (clab_.slice_grade[s] == 1) stats_.miss_count++;
                            }
                            song_beat_ = -4.0f;
                            last_click_beat_ = -5;
                        } else {
                            song_beat_ = -0.001f;
                            last_click_beat_ = -1;
                        }
                    } else if (m == LessonMode::ScaleLab) {
                        if (slab_.stage == ScaleStage::Phrase) {
                            for (uint16_t i = 0; i < l.note_count; ++i) {
                                l.notes[i].hit = false;
                                l.notes[i].missed = false;
                                l.notes[i].ghost_played = false;
                            }
                            stats_.score = stage_base_score_;
                            stats_.combo = stage_base_combo_;
                            stats_.max_combo = stage_base_max_combo_;
                            stats_.perfect_count = slab_.root_locks;
                            stats_.good_count = 0;
                            stats_.miss_count = 0;
                            song_beat_ = -4.0f;
                            last_click_beat_ = -5;
                        } else {
                            song_beat_ = -0.001f;
                            last_click_beat_ = -1;
                            slab_.last_grounded_bar = -1;
                        }
                    }
                    audio_.trigger_click(false, 0.32f);
                }
                break;
            }

            if (m == LessonMode::LayerBuilder) {
                if (btn == Button::PadFx) {
                    seq_.pad_fx_view = !seq_.pad_fx_view;
                    if (seq_.pad_fx_view) seq_.bass_16lvl = false;
                    else {
                        active_pad_fx_ = PadFxMode::None;
                        audio_.set_pad_fx(PadFxMode::None, seq_.studio_bpm * speed_scale());
                    }
                    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                             seq_.pad_fx_view ? "PAD FX: P1-P6 HOLD FX!" : "PAD FX DECK OFF");
                    seq_.feedback_timer = 1.3f;
                    audio_.trigger_click(seq_.pad_fx_view, 0.35f);
                } else if (btn == Button::SixteenLevels) {
                    seq_.bass_16lvl = !seq_.bass_16lvl;
                    if (seq_.bass_16lvl) {
                        seq_.pad_fx_view = false;
                        active_pad_fx_ = PadFxMode::None;
                        audio_.set_pad_fx(PadFxMode::None, seq_.studio_bpm * speed_scale());
                    }
                    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                             seq_.bass_16lvl ? "16-LVL BASS KEYBOARD ON!" : "DRUM & CHORD KIT");
                    seq_.feedback_timer = 1.2f;
                    audio_.trigger_click(seq_.bass_16lvl, 0.35f);
                } else if (btn == Button::KnobFx) {
                    seq_.lofi_mode = !seq_.lofi_mode;
                    audio_.set_studio_fx(seq_.reverb_send, seq_.delay_send,
                                         seq_.lofi_mode ? 0.85f : 0.0f, seq_.studio_bpm * speed_scale());
                    update_studio_mentor();
                    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg),
                             seq_.lofi_mode ? "SP-1200 12-BIT CRUNCH ON!" : "CLEAN HI-FI BUS");
                    seq_.feedback_timer = 1.2f;
                    audio_.trigger_click(seq_.lofi_mode, 0.35f);
                } else if (btn == Button::NoteRepeat) {
                    if (shift_held_) {
                        nr_div_ = static_cast<NoteRepeatDiv>((static_cast<int>(nr_div_) + 1) % 4);
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "REPEAT RATE: ");
                        str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), note_repeat_name(nr_div_));
                        seq_.feedback_timer = 1.0f;
                        audio_.trigger_click(true, 0.30f);
                    } else {
                        note_repeat_held_ = true;
                        nr_accum_beats_ = 0.0f;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "HOLD PAD FOR ");
                        str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), note_repeat_name(nr_div_));
                        str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), " ROLL!");
                        seq_.feedback_timer = 0.9f;
                    }
                } else if (btn == Button::TapTempo) {
                    handle_tap_tempo();
                } else if (btn == Button::Mute) {
                    b2_held_ = false;
                    b2_hold_time_ = 0.0f;
                    erase_held_ = false;
                    paused_ = false;
                    seq_.pad_fx_view = false;
                    seq_.bass_16lvl = false;
                    if (seq_.phase == BuilderPhase::Recording) {
                        seq_.phase = BuilderPhase::MuteJam;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "P9-P12 MUTE LAYERS!");
                        seq_.feedback_timer = 1.4f;
                        audio_.trigger_click(true, 0.45f);
                    } else {
                        seq_.phase = BuilderPhase::Recording;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "RECORDING MODE");
                        seq_.feedback_timer = 0.8f;
                        audio_.trigger_click(false, 0.35f);
                    }
                } else if (seq_.phase == BuilderPhase::MuteJam) {
                    if (btn == Button::B2) {
                        for (int ly = 0; ly < kSeqLayers; ++ly) seq_.layer_muted[ly] = false;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "ALL LAYERS ON");
                        seq_.feedback_timer = 0.7f;
                        audio_.trigger_click(true, 0.35f);
                    } else if (btn == Button::B3 || btn == Button::WheelPush) {
                        finish_lesson();
                    }
                } else {
                    if (btn == Button::Erase) {
                        if (shift_held_) {
                            builder_redo();
                        } else {
                            erase_held_ = true;
                            erase_used_ = false;
                        }
                    } else if (btn == Button::WheelPush) {
                        uint8_t ly = seq_.active_layer;
                        int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
                        if (seq_.edit_cursor < 0) {
                            seq_.edit_cursor = (song_beat_ >= 0.0f)
                                ? (static_cast<int>(floorf_mq(song_beat_ * 4.0f)) % sc)
                                : 0;
                        }
                        int step = seq_.edit_cursor % sc;
                        if (seq_.steps[ly][step] != 0) {
                            uint16_t mask = seq_.steps[ly][step];
                            for (int slot = 0; slot < kNumPads; ++slot) {
                                if ((mask & (1u << slot)) && seq_.layer_hits[ly] > 0) {
                                    seq_.layer_hits[ly]--;
                                }
                            }
                            seq_.steps[ly][step] = 0;
                            seq_.step_vel[ly][step] = 0;
                            update_studio_mentor();
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "STEP DELETED");
                            seq_.feedback_timer = 0.7f;
                            audio_.trigger_click(false, 0.32f);
                        } else {
                            int role = builder_layer_role(l.sample_first, ly);
                            int slot = (role == 0) ? 0 : (role == 1) ? 1 : (role == 2) ? 2 : 12;
                            if (role == 3 && (seq_.target_mask[ly][step] & 0xF000u) != 0) {
                                for (int cs = 12; cs <= 15; ++cs) {
                                    if (seq_.target_mask[ly][step] & (1u << cs)) { slot = cs; break; }
                                }
                            }
                            seq_.steps[ly][step] |= static_cast<uint16_t>(1u << slot);
                            seq_.step_vel[ly][step] = 108;
                            seq_.layer_hits[ly]++;
                            save_.total_hits++;
                            if (seq_.undo_len[ly] >= kUndoCap) {
                                for (int i = 0; i < kUndoCap - 1; ++i) seq_.undo[ly][i] = seq_.undo[ly][i + 1];
                                seq_.undo_len[ly] = kUndoCap - 1;
                            }
                            seq_.undo[ly][seq_.undo_len[ly]++] = {static_cast<uint8_t>(step), static_cast<uint8_t>(slot)};
                            seq_.redo_len[ly] = 0;
                            update_studio_mentor();
                            trigger_kit_slot(slot, 108, 0.9f);
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "STEP ADDED");
                            seq_.feedback_timer = 0.7f;
                        }
                    } else if (btn == Button::B3) {
                        paused_ = false;
                        b2_held_ = false;
                        b2_hold_time_ = 0.0f;
                        erase_held_ = false;
                        if (seq_.strict_mode && !builder_layer_recipe_complete(seq_.active_layer)) {
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "FILL DOTTED STEPS!");
                            seq_.feedback_timer = 1.0f;
                            audio_.trigger_click(false, 0.4f);
                        } else if (seq_.active_layer + 1 < kSeqLayers) {
                            seq_.active_layer++;
                            seq_.edit_cursor = -1;
                            audio_.trigger_click(true, 0.4f);
                        } else {
                            seq_.phase = BuilderPhase::MuteJam;
                            seq_.edit_cursor = -1;
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "P9-P12 MUTE LAYERS!");
                            seq_.feedback_timer = 1.4f;
                            audio_.trigger_click(true, 0.45f);
                        }
                    }
                }
            } else if (m == LessonMode::EarEcho) {
                if (ear_.phase == EarPhase::Listen) {
                    if (btn == Button::B2) {
                        if (ear_.hint_level < 3) ear_.hint_level++;
                        audio_.trigger_click(true, 0.3f);
                    } else if (btn == Button::B3 || btn == Button::WheelPush) {
                        paused_ = false;
                        for (uint16_t i = 0; i < l.note_count; ++i) {
                            l.notes[i].hit = false;
                            l.notes[i].missed = false;
                            l.notes[i].ghost_played = false;
                        }
                        mem_zero(&stats_, sizeof(stats_));
                        stats_.total_notes = l.note_count;
                        ear_.phase = EarPhase::ProveIt;
                        song_beat_ = -4.0f;
                        last_click_beat_ = -5;
                        audio_.trigger_click(true, 0.4f);
                    }
                } else {
                    if (btn == Button::B2) {
                        paused_ = false;
                        ear_.phase = EarPhase::Listen;
                        song_beat_ = -0.001f;
                        last_click_beat_ = -1;
                        for (uint16_t i = 0; i < l.note_count; ++i) l.notes[i].ghost_played = false;
                    } else if (btn == Button::B3) {
                        paused_ = false;
                        for (uint16_t i = 0; i < l.note_count; ++i) {
                            l.notes[i].hit = false;
                            l.notes[i].missed = false;
                        }
                        mem_zero(&stats_, sizeof(stats_));
                        stats_.total_notes = l.note_count;
                        song_beat_ = -4.0f;
                        last_click_beat_ = -5;
                    }
                }
            } else if (m == LessonMode::KnobLab) {
                if (klab_.explore_mode) {
                    if (btn == Button::B2) {
                        klab_.explore_beat = !klab_.explore_beat;
                        song_beat_ = -0.001f;
                        last_click_beat_ = -1;
                        str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg),
                                 klab_.explore_beat ? "SOUND: FULL BEAT LOOP" : "SOUND: CLEAN CHORD");
                        klab_.feedback_timer = 1.2f;
                        audio_.trigger_click(klab_.explore_beat, 0.30f);
                    } else if (btn == Button::B3 || btn == Button::WheelPush) {
                        start_knob_challenge();
                    }
                } else if (klab_.peek_info) {
                    if (btn == Button::B2 || btn == Button::B3 || btn == Button::WheelPush) {
                        klab_.peek_info = false;
                        audio_.trigger_click(false, 0.28f);
                    }
                } else {
                    if (btn == Button::B2) {
                        if (paused_ || klab_.reveal_active) break;
                        klab_.peeking_target = !klab_.peeking_target;
                        klab_.peek_timer = klab_.peeking_target ? 2.5f : 0.0f;
                        apply_knob_lab_fx(klab_.peeking_target);
                        str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg),
                                 klab_.peeking_target ? "HEARING TARGET (B)..." : "BACK TO YOUR MIX (A)");
                        klab_.feedback_timer = 1.0f;
                        audio_.trigger_click(klab_.peeking_target, 0.35f);
                    } else if (btn == Button::B3 || btn == Button::WheelPush) {
                        if (paused_) break;
                        if (klab_.reveal_active) {
                            klab_.reveal_active = false;
                            klab_.reveal_timer = 0.0f;
                            init_knob_stage(static_cast<uint16_t>(klab_.stage_idx + 1));
                        } else {
                            submit_knob_lock_in();
                        }
                    }
                }
            } else if (m == LessonMode::ChopLab) {
                if (clab_.phase == ChopPhase::Snipe) {
                    if (btn == Button::B2) {
                        if (paused_) break;
                        clab_.ab_sloppy_mode = !clab_.ab_sloppy_mode;
                        uint8_t si = clab_.cur_slice;
                        if (si < clab_.slice_count && l.sub_offset < cart_.chop_pool_count) {
                            const ChopLabMeta& cm = cart_.chop_pool[l.sub_offset];
                            uint16_t sidx = static_cast<uint16_t>(cm.slice_offset + si);
                            if (sidx < cart_.chop_slice_count) {
                                const ChopSliceDef& sdef = cart_.chop_slices[sidx];
                                int slot = clab_.source_slot;
                                const SampleSlot& ss = audio_.slot_info(slot);
                                uint32_t ef = static_cast<uint32_t>(
                                    clampf(sdef.end_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                                if (ss.loaded && ss.length > 0 && (ef == 0 || ef > ss.length)) ef = ss.length;

                                if (clab_.ab_sloppy_mode) {
                                    // Audition YOUR actual placed chop marker so A/B compares YOUR ear vs Clean Target!
                                    float your_ms = clab_.marker_ms[si];
                                    uint32_t sf = static_cast<uint32_t>(
                                        clampf(your_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                                    if (ef > 64 && sf >= ef) sf = ef - 64;
                                    bool close = (fabsf_mq(your_ms - sdef.target_ms) <= 18.0f);
                                    audio_.trigger_pad_ex(slot, 0.90f, cart_.pads[slot].gain, 0.0f, 4, 1.0f, sf, ef, close);
                                    clab_.preview_start_ms = your_ms;
                                    clab_.preview_len_ms = (sdef.end_ms > your_ms) ? (sdef.end_ms - your_ms) : 200.0f;
                                    clab_.preview_timer = clampf(clab_.preview_len_ms * 0.001f, 0.05f, 2.0f);
                                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "B: HEARING YOUR CHOP");
                                } else {
                                    uint32_t tf = static_cast<uint32_t>(
                                        clampf(sdef.target_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                                    uint32_t sf = audio_.find_zero_crossing(slot, tf, 66);
                                    if (ef > 64 && sf >= ef) sf = ef - 64;
                                    audio_.trigger_pad_ex(slot, 0.90f, cart_.pads[slot].gain, 0.0f, 4, 1.0f, sf, ef, true);
                                    float clean_ms = (static_cast<float>(sf) * 1000.0f) / static_cast<float>(kSampleRate);
                                    clab_.preview_start_ms = clean_ms;
                                    clab_.preview_len_ms = (sdef.end_ms > clean_ms) ? (sdef.end_ms - clean_ms) : 200.0f;
                                    clab_.preview_timer = clampf(clab_.preview_len_ms * 0.001f, 0.05f, 2.0f);
                                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "A: CLEAN ZERO-X TARGET");
                                }
                                clab_.feedback_timer = 1.6f;
                            }
                        }
                    } else if (btn == Button::B3 || btn == Button::Chop || btn == Button::WheelPush) {
                        paused_ = false;
                        uint8_t si = clab_.cur_slice;
                        if (si < clab_.slice_count && l.sub_offset < cart_.chop_pool_count) {
                            const ChopLabMeta& cm = cart_.chop_pool[l.sub_offset];
                            uint16_t sidx = static_cast<uint16_t>(cm.slice_offset + si);
                            if (sidx < cart_.chop_slice_count) {
                                const ChopSliceDef& sdef = cart_.chop_slices[sidx];
                                float err = clab_.marker_ms[si] - sdef.target_ms;
                                float abs_err = fabsf_mq(err);

                                uint8_t old_grade = clab_.slice_grade[si];
                                if (old_grade == 3 && stats_.perfect_count > 0) stats_.perfect_count--;
                                else if (old_grade == 2 && stats_.good_count > 0) stats_.good_count--;
                                else if (old_grade == 1 && stats_.miss_count > 0) stats_.miss_count--;

                                uint8_t new_grade = 1;
                                if (abs_err <= 12.0f) {
                                    new_grade = 3;
                                    stats_.perfect_count++;
                                    stats_.combo++;
                                    if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
                                    stats_.score += static_cast<uint32_t>(100 * combo_multiplier(stats_.combo));
                                    stats_.last_grade = HitGrade::Perfect;
                                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "PERFECT! ZERO-X LOCK");
                                } else if (abs_err <= 22.0f) {
                                    new_grade = 2;
                                    stats_.good_count++;
                                    stats_.combo++;
                                    if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
                                    stats_.score += static_cast<uint32_t>(75 * combo_multiplier(stats_.combo));
                                    stats_.last_grade = HitGrade::Good;
                                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "GOOD! ZERO-X SNAPPED");
                                } else {
                                    new_grade = 1;
                                    stats_.miss_count++;
                                    stats_.combo = 0;
                                    stats_.last_grade = HitGrade::Miss;
                                    str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg),
                                             (err < 0.0f) ? "EARLY: DEAD AIR" : "LATE: CUT ATTACK");
                                }
                                clab_.slice_grade[si] = new_grade;
                                stats_.last_offset_ms = err;
                                stats_.grade_timer = 0.85f;
                                clab_.feedback_timer = 1.1f;

                                if (new_grade >= 2) {
                                    uint32_t frame = static_cast<uint32_t>(
                                        clampf(clab_.marker_ms[si], 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                                    uint32_t zc = audio_.find_zero_crossing(clab_.source_slot, frame, 66);
                                    clab_.marker_ms[si] = (static_cast<float>(zc) * 1000.0f) / static_cast<float>(kSampleRate);
                                }
                                save_.total_hits++;
                                trigger_chop_slice(si, 115, new_grade == 1);
                                pad_flash_[si] = 1.0f;
                                pad_flash_grade_[si] = stats_.last_grade;
                            }
                        }

                        if (clab_.cur_slice + 1 < clab_.slice_count) {
                            clab_.cur_slice++;
                            clab_.ab_sloppy_mode = false;
                        } else {
                            clab_.phase = ChopPhase::Flip;
                            clab_.ab_sloppy_mode = false;
                            clab_.demo_flip = false;
                            stage_base_score_ = stats_.score;
                            stage_base_combo_ = stats_.combo;
                            stage_base_max_combo_ = stats_.max_combo;
                            for (uint16_t i = 0; i < l.note_count; ++i) {
                                l.notes[i].hit = false;
                                l.notes[i].missed = false;
                                l.notes[i].ghost_played = false;
                            }
                            stats_.perfect_count = 0;
                            stats_.good_count = 0;
                            stats_.miss_count = 0;
                            for (uint8_t s = 0; s < clab_.slice_count && s < 8; ++s) {
                                if (clab_.slice_grade[s] == 3) stats_.perfect_count++;
                                else if (clab_.slice_grade[s] == 2) stats_.good_count++;
                                else if (clab_.slice_grade[s] == 1) stats_.miss_count++;
                            }
                            stats_.total_notes = static_cast<uint16_t>(clab_.slice_count + l.note_count);
                            song_beat_ = -4.0f;
                            last_click_beat_ = -5;
                            str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "FLIP YOUR CHOPS! 4-IN");
                            clab_.feedback_timer = 1.4f;
                        }
                    }
                } else {
                    if (btn == Button::B2) {
                        if (paused_) break;
                        clab_.demo_flip = !clab_.demo_flip;
                        if (clab_.phase == ChopPhase::Flip) {
                            if (clab_.demo_flip) {
                                for (uint16_t i = 0; i < l.note_count; ++i) {
                                    l.notes[i].ghost_played = (l.notes[i].beat < song_beat_);
                                }
                                if (song_beat_ < 0.0f) {
                                    song_beat_ = -0.001f;
                                    last_click_beat_ = -1;
                                }
                            } else {
                                for (uint16_t i = 0; i < l.note_count; ++i) {
                                    l.notes[i].hit = false;
                                    l.notes[i].missed = false;
                                    l.notes[i].ghost_played = false;
                                }
                                stats_.score = stage_base_score_;
                                stats_.combo = stage_base_combo_;
                                stats_.max_combo = stage_base_max_combo_;
                                stats_.perfect_count = 0;
                                stats_.good_count = 0;
                                stats_.miss_count = 0;
                                for (uint8_t s = 0; s < clab_.slice_count && s < 8; ++s) {
                                    if (clab_.slice_grade[s] == 3) stats_.perfect_count++;
                                    else if (clab_.slice_grade[s] == 2) stats_.good_count++;
                                    else if (clab_.slice_grade[s] == 1) stats_.miss_count++;
                                }
                                song_beat_ = -4.0f;
                                last_click_beat_ = -5;
                            }
                        } else {
                            for (uint16_t i = 0; i < l.note_count; ++i) {
                                l.notes[i].ghost_played = (l.notes[i].beat < song_beat_);
                            }
                        }
                        str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg),
                                 clab_.demo_flip ? "DEMO FLIP ON" : "DEMO FLIP OFF");
                        clab_.feedback_timer = 1.0f;
                        audio_.trigger_click(clab_.demo_flip, 0.32f);
                    } else if (btn == Button::B3) {
                        paused_ = false;
                        if (clab_.phase == ChopPhase::Flip) {
                            clab_.phase = ChopPhase::Jam;
                            clab_.demo_flip = false;
                            if (song_beat_ < 0.0f) {
                                song_beat_ = -0.001f;
                                last_click_beat_ = -1;
                            }
                            str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "CHOP JAM! B3:FINISH");
                            clab_.feedback_timer = 1.4f;
                            audio_.trigger_click(true, 0.38f);
                        } else {
                            finish_lesson();
                        }
                    }
                }
            } else if (m == LessonMode::ScaleLab) {
                if (btn == Button::SixteenLevels) {
                    slab_.show_degrees = !slab_.show_degrees;
                    str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg),
                             slab_.show_degrees ? "VIEW: DEGREES" : "VIEW: NOTE NAMES");
                    slab_.feedback_timer = 1.0f;
                    audio_.trigger_click(true, 0.30f);
                } else if (btn == Button::B2) {
                    if (paused_) break;
                    if (slab_.stage == ScaleStage::Jam) {
                        slab_.show_degrees = !slab_.show_degrees;
                        str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg),
                                 slab_.show_degrees ? "VIEW: DEGREES" : "VIEW: NOTE NAMES");
                        slab_.feedback_timer = 1.0f;
                        audio_.trigger_click(true, 0.30f);
                    } else {
                        slab_.demo_playing = !slab_.demo_playing;
                        slab_.chord_guide = slab_.demo_playing;
                        if (slab_.stage == ScaleStage::Root) {
                            if (slab_.demo_playing && l.sub_offset < cart_.scale_pool_count) {
                                const ScaleLabMeta& sm = cart_.scale_pool[l.sub_offset];
                                for (int p = 0; p < kNumPads; ++p) {
                                    if (sm.root_mask & (1u << p)) {
                                        trigger_scale_pad(p, 112, false);
                                        pad_flash_[p] = 0.9f;
                                        break;
                                    }
                                }
                            }
                            str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg),
                                     slab_.demo_playing ? "DEMO: ROOT ON BEAT 1" : "FIND ROOT ON BEAT 1");
                        } else {
                            if (slab_.demo_playing) {
                                for (uint16_t i = 0; i < l.note_count; ++i) {
                                    l.notes[i].ghost_played = false;
                                }
                                if (song_beat_ < 0.0f) {
                                    song_beat_ = -0.001f;
                                    last_click_beat_ = -1;
                                }
                                str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "DEMO PHRASE ON");
                            } else {
                                for (uint16_t i = 0; i < l.note_count; ++i) {
                                    l.notes[i].hit = false;
                                    l.notes[i].missed = false;
                                    l.notes[i].ghost_played = false;
                                }
                                stats_.score = stage_base_score_;
                                stats_.combo = stage_base_combo_;
                                stats_.max_combo = stage_base_max_combo_;
                                stats_.perfect_count = slab_.root_locks;
                                stats_.good_count = 0;
                                stats_.miss_count = 0;
                                song_beat_ = -4.0f;
                                last_click_beat_ = -5;
                                str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "YOUR TURN! 4-BEAT IN");
                            }
                        }
                        slab_.feedback_timer = 1.1f;
                        audio_.trigger_click(slab_.demo_playing, 0.30f);
                    }
                } else if (btn == Button::B3) {
                    paused_ = false;
                    slab_.demo_playing = false;
                    slab_.chord_guide = false;
                    slab_.last_grounded_bar = -1;
                    if (slab_.stage == ScaleStage::Root) {
                        slab_.stage = ScaleStage::Phrase;
                        stage_base_score_ = stats_.score;
                        stage_base_combo_ = stats_.combo;
                        stage_base_max_combo_ = stats_.max_combo;
                        for (uint16_t i = 0; i < l.note_count; ++i) {
                            l.notes[i].hit = false;
                            l.notes[i].missed = false;
                            l.notes[i].ghost_played = false;
                        }
                        song_beat_ = -4.0f;
                        last_click_beat_ = -5;
                        str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "STAGE 2: PHRASE!");
                        slab_.feedback_timer = 1.2f;
                        audio_.trigger_click(true, 0.38f);
                    } else if (slab_.stage == ScaleStage::Phrase) {
                        slab_.stage = ScaleStage::Jam;
                        if (song_beat_ < 0.0f) {
                            song_beat_ = -0.001f;
                            last_click_beat_ = -1;
                        }
                        str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "STAGE 3: FREE JAM!");
                        slab_.feedback_timer = 1.2f;
                        audio_.trigger_click(true, 0.38f);
                    } else {
                        finish_lesson();
                    }
                }
            } else {
                if (btn == Button::Loop) {
                    loop_section_ = !loop_section_;
                    loop_score_frozen_ = loop_section_;
                    if (loop_section_) {
                        int bar_pair = (song_beat_ >= 0.0f) ? (static_cast<int>(floorf_mq(song_beat_ / 8.0f)) * 8) : 0;
                        int max_start = (l.bars > 2) ? ((l.bars - 2) * 4) : 0;
                        loop_start_beat_ = static_cast<float>(clampi(bar_pair, 0, max_start));
                        show_toast("PRACTICE LOOP ON (2 BARS)", "PRESS LOOP AGAIN TO FINISH SONG", false, 1.8f);
                    } else {
                        show_toast("PRACTICE LOOP OFF", "PLAY TO THE END TO SCORE!", false, 1.5f);
                    }
                    audio_.trigger_click(loop_section_, 0.32f);
                } else if (btn == Button::B2) start_lesson(selected_lesson_, !watch_mode_);
                else if (btn == Button::B3) start_lesson(selected_lesson_, watch_mode_);
            }
            break;
        }

        case Screen::Results:
            if (btn == Button::B1 || btn == Button::Stop) {
                set_screen(Screen::CampaignMap);
            } else if (btn == Button::B2) {
                LessonMode m = cart_.lessons[selected_lesson_].mode;
                bool can_export = (m == LessonMode::LayerBuilder ||
                                   m == LessonMode::ChopLab ||
                                   m == LessonMode::ScaleLab);
                if (can_export && !export_done_for_run_) {
                    export_requested_ = true;
                    audio_.trigger_click(true, 0.35f);
                } else {
                    start_lesson(selected_lesson_, false);
                }
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                int cnt = hub_lesson_count();
                int next_l = -1;
                for (int i = 0; i < cnt; ++i) {
                    if (hub_lesson_at(i) == selected_lesson_ && i + 1 < cnt) {
                        int cand = hub_lesson_at(i + 1);
                        if (is_lesson_unlocked(cand)) next_l = cand;
                        break;
                    }
                }
                if (next_l >= 0) {
                    selected_lesson_ = next_l;
                    set_screen(Screen::LessonIntro);
                } else {
                    set_screen(Screen::CampaignMap);
                }
            }
            break;

        case Screen::Settings:
            if (btn == Button::B1 || btn == Button::Stop) {
                settings_reset_confirm_ = false;
                set_screen(prev_screen_);
                audio_.trigger_click(false, 0.25f);
            } else if (btn == Button::B2) {
                settings_reset_confirm_ = false;
                power_cursor_ = 1;
                power_confirm_ = false;
                set_screen(Screen::PowerMenu);
                audio_.trigger_click(true, 0.32f);
            } else if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
                activate_settings_row(1);
            }
            break;

        case Screen::HelpOverlay:
            if (btn == Button::B1 || btn == Button::B3 || btn == Button::Stop || btn == Button::WheelPush) {
                set_screen(prev_screen_);
            } else if (btn == Button::B2) {
                toggle_layout();
            }
            break;

        case Screen::PowerMenu:
            if (power_confirm_) {
                if (btn == Button::B1 || btn == Button::Stop) {
                    power_confirm_ = false;
                    audio_.trigger_click(false, 0.25f);
                } else if (btn == Button::B3 || btn == Button::WheelPush) {
                    execute_power_selection();
                }
            } else {
                if (btn == Button::B1 || btn == Button::Stop) {
                    set_screen(prev_screen_);
                    audio_.trigger_click(false, 0.25f);
                } else if (btn == Button::B2) {
                    power_cursor_ = 4; // Power Off with confirmation!
                    power_confirm_ = true;
                    audio_.trigger_click(true, 0.35f);
                } else if (btn == Button::B3 || btn == Button::WheelPush || btn == Button::Play) {
                    execute_power_selection();
                }
            }
            break;

        case Screen::Boot:
            break;
    }
    update_leds();
}

void Engine::on_knob(Knob knob, uint8_t value_0_127) {
    int kslot = static_cast<int>(knob);
    if (kslot < 0 || kslot >= 5) return;

    uint8_t prev_raw = raw_knobs_[kslot];
    raw_knobs_[kslot] = value_0_127;
    float norm = clampf(static_cast<float>(value_0_127) / 127.0f, 0.0f, 1.0f);

    if (knob == Knob::MainVolume) {
        main_vol_ = norm * norm;
        audio_.set_master_volume(main_vol_);
        return;
    }

    if (screen_ == Screen::Playing &&
        selected_lesson_ >= 0 && selected_lesson_ < cart_.lesson_count &&
        cart_.lessons[selected_lesson_].mode == LessonMode::KnobLab) {
        if (knob != Knob::K1 && knob != Knob::K2 && knob != Knob::K3) return;
        int ki = kslot - static_cast<int>(Knob::K1);
        const LessonDef& l = cart_.lessons[selected_lesson_];

        if (klab_.explore_mode) {
            Knob uk[3] = {Knob::K1, Knob::K2, Knob::K3};
            KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::Resonance, KnobFxParam::HighPass};
            int ucnt = knob_lab_unique_fx(l, uk, ufx);
            int cur = (ucnt > 0) ? (klab_.explore_fx_idx % ucnt) : 0;
            bool matched = false;
            if (ucnt > 0 && uk[cur] == knob) {
                set_knob_lab_fx_val(ufx[cur], norm);
                klab_.explore_swept = true;
                matched = true;
            } else {
                for (int i = 0; i < ucnt; ++i) {
                    if (uk[i] == knob) {
                        klab_.explore_fx_idx = static_cast<uint8_t>(i);
                        set_knob_lab_fx_val(ufx[i], norm);
                        klab_.explore_swept = true;
                        matched = true;
                        break;
                    }
                }
            }
            if (matched) {
                apply_knob_lab_fx(false);
            } else {
                str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg), "TWIST THE ACTIVE KNOB ABOVE!");
                klab_.feedback_timer = 0.9f;
            }
            return;
        }

        if (klab_.reveal_active) return;

        // Absolute hardware pot catch-up guard: ignore 1-tick jitter, require >= 4 ticks travel to hook
        if (!klab_.hooked[ki]) {
            int delta = static_cast<int>(value_0_127) - static_cast<int>(prev_raw);
            if (delta < 0) delta = -delta;
            int dist = static_cast<int>(value_0_127) - static_cast<int>(klab_.start_raw[ki]);
            if (dist < 0) dist = -dist;
            if (delta >= 2) {
                klab_.travel_raw[ki] = static_cast<uint16_t>(klab_.travel_raw[ki] + static_cast<uint16_t>(delta));
            }
            if (static_cast<uint16_t>(dist) > klab_.travel_raw[ki]) {
                klab_.travel_raw[ki] = static_cast<uint16_t>(dist);
            }
            if (klab_.travel_raw[ki] < 4) return;
            klab_.hooked[ki] = true;
        }

        if (klab_.stage_idx < l.sub_count &&
            static_cast<uint32_t>(l.sub_offset) + klab_.stage_idx < cart_.knob_pool_count) {
            const KnobTarget& kt = cart_.knob_pool[l.sub_offset + klab_.stage_idx];
            if (kt.knob == knob) {
                set_knob_lab_fx_val(kt.fx, norm);
                apply_knob_lab_fx(klab_.peeking_target);
            } else if (kt.knob2 != Knob::Count && kt.knob2 == knob) {
                set_knob_lab_fx_val(kt.fx2, norm);
                apply_knob_lab_fx(klab_.peeking_target);
            } else {
                str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg), "USE ACTIVE KNOB!");
                klab_.feedback_timer = 0.7f;
            }
        }
        return;
    }

    // Live Studio Lab macro knobs: K1 = MPC Swing (50-72%), K2 = Space (Reverb+Dub), K3/Fader = Master Filter!
    if (screen_ == Screen::Playing &&
        selected_lesson_ >= 0 && selected_lesson_ < cart_.lesson_count &&
        cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder) {
        if (knob == Knob::K1) {
            seq_.swing_pct = 50.0f + floorf_mq(norm * 22.0f + 0.5f);
            update_studio_mentor();
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "MPC SWING: ");
            str_append_int(seq_.feedback_msg, sizeof(seq_.feedback_msg), static_cast<int>(seq_.swing_pct));
            str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), "%");
            seq_.feedback_timer = 0.8f;
            return;
        }
        if (knob == Knob::K2) {
            seq_.reverb_send = norm * 0.72f;
            seq_.delay_send = (norm > 0.45f) ? ((norm - 0.45f) * 0.75f) : 0.0f;
            audio_.set_studio_fx(seq_.reverb_send, seq_.delay_send,
                                 seq_.lofi_mode ? 0.85f : 0.0f, seq_.studio_bpm * speed_scale());
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "STUDIO SPACE: ");
            str_append_int(seq_.feedback_msg, sizeof(seq_.feedback_msg), static_cast<int>(norm * 100.0f + 0.5f));
            str_append(seq_.feedback_msg, sizeof(seq_.feedback_msg), "%");
            seq_.feedback_timer = 0.7f;
            return;
        }
        if (knob == Knob::K3 || knob == Knob::Fader) {
            filter_cutoff_ = norm;
            audio_.set_filter(filter_cutoff_, 0.22f);
            return;
        }
    }

    switch (knob) {
        case Knob::K1:
            ghost_mix_ = norm;
            break;
        case Knob::K2:
            backing_vol_ = norm;
            break;
        case Knob::K3:
        case Knob::Fader:
            filter_cutoff_ = norm;
            audio_.set_filter(filter_cutoff_, 0.18f);
            break;
        default:
            break;
    }
}

void Engine::on_encoder(int delta) {
    if (delta == 0) return;
    if (screen_ == Screen::Settings) {
        int next = clampi(settings_cursor_ + (delta > 0 ? 1 : -1), 0, 8);
        if (next != settings_cursor_) {
            settings_cursor_ = next;
            settings_reset_confirm_ = false;
            audio_.trigger_click(false, 0.20f);
            update_leds();
        }
    } else if (screen_ == Screen::PowerMenu) {
        if (!power_confirm_) {
            int next = clampi(power_cursor_ + (delta > 0 ? 1 : -1), 0, 4);
            if (next != power_cursor_) {
                power_cursor_ = next;
                audio_.trigger_click(false, 0.20f);
                update_leds();
            }
        }
    } else if (screen_ == Screen::ModeSelect) {
        int n = static_cast<int>(ChallengeHub::Count);
        int cur = static_cast<int>(active_hub_);
        int step = (delta > 0) ? 1 : -1;
        active_hub_ = static_cast<ChallengeHub>((cur + step + n) % n);
        audio_.trigger_click(false, 0.22f);
        update_leds();
    } else if (screen_ == Screen::CampaignMap) {
        int cnt = hub_lesson_count();
        if (cnt <= 0) return;
        int pos = 0;
        for (int i = 0; i < cnt; ++i) {
            if (hub_lesson_at(i) == selected_lesson_) { pos = i; break; }
        }
        int next_pos = clampi(pos + (delta > 0 ? 1 : -1), 0, cnt - 1);
        int next_idx = hub_lesson_at(next_pos);
        if (next_idx >= 0 && next_idx != selected_lesson_) {
            selected_lesson_ = next_idx;
            audio_.trigger_click(false, 0.22f);
            update_leds();
        }
    } else if (screen_ == Screen::Playing &&
               cart_.lessons[selected_lesson_].mode == LessonMode::LayerBuilder &&
               seq_.phase == BuilderPhase::Recording) {
        int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
        int dir = (delta > 0) ? 1 : -1;
        if (seq_.edit_cursor < 0) {
            seq_.edit_cursor = (dir > 0) ? 0 : (sc - 1);
        } else {
            int d = delta % sc;
            seq_.edit_cursor = (seq_.edit_cursor + d + sc) % sc;
        }
        audio_.trigger_click(false, 0.20f);
    } else if (screen_ == Screen::Playing &&
               cart_.lessons[selected_lesson_].mode == LessonMode::ChopLab &&
               clab_.phase == ChopPhase::Snipe && !paused_) {
        if (clab_.cur_slice < clab_.slice_count) {
            uint8_t si = clab_.cur_slice;
            float step_ms = shift_held_ ? 10.0f : 2.0f;
            float max_ms = (clab_.end_ms[si] > 40.0f) ? (clab_.end_ms[si] - 40.0f) : 0.0f;
            clab_.marker_ms[si] = clampf(clab_.marker_ms[si] + static_cast<float>(delta) * step_ms, 0.0f, max_ms);

            bool far_from_target = true;
            const LessonDef& l = cart_.lessons[selected_lesson_];
            if (l.sub_offset < cart_.chop_pool_count) {
                const ChopLabMeta& cm = cart_.chop_pool[l.sub_offset];
                uint16_t sidx = static_cast<uint16_t>(cm.slice_offset + si);
                if (sidx < cart_.chop_slice_count) {
                    far_from_target = (fabsf_mq(clab_.marker_ms[si] - cart_.chop_slices[sidx].target_ms) > 22.0f);
                }
            }
            trigger_chop_slice(si, 112, far_from_target);
            update_leds();
        }
    } else if (screen_ == Screen::Playing &&
               cart_.lessons[selected_lesson_].mode == LessonMode::ScaleLab &&
               slab_.stage == ScaleStage::Jam && !paused_) {
        int next_oct = clampi(static_cast<int>(slab_.octave_shift) + (delta > 0 ? 1 : -1), -1, 1);
        if (next_oct != slab_.octave_shift) {
            slab_.octave_shift = static_cast<int8_t>(next_oct);
            str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg),
                     (next_oct < 0) ? "OCTAVE: -1" : (next_oct > 0 ? "OCTAVE: +1" : "OCTAVE: 0"));
            slab_.feedback_timer = 0.9f;
            audio_.trigger_click(next_oct >= 0, 0.28f);
        }
    } else if (screen_ == Screen::LessonIntro &&
               cart_.lessons[selected_lesson_].mode == LessonMode::KnobLab) {
        int m_idx = klab_.explore_mode ? 0 : (klab_.blind_mode ? 1 : 2);
        m_idx = (m_idx + (delta > 0 ? 1 : 2)) % 3;
        if (m_idx == 0) {
            klab_.explore_mode = true;
            klab_.blind_mode = true;
            knob_blind_ = true;
        } else if (m_idx == 1) {
            klab_.explore_mode = false;
            klab_.blind_mode = true;
            knob_blind_ = true;
        } else {
            klab_.explore_mode = false;
            klab_.blind_mode = false;
            knob_blind_ = false;
        }
        save_.knob_blind = knob_blind_ ? 1 : 0;
        save_dirty_ = true;
        audio_.trigger_click(true, 0.24f);
        update_leds();
    } else if (screen_ == Screen::Playing &&
               cart_.lessons[selected_lesson_].mode == LessonMode::KnobLab) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        if (klab_.explore_mode) {
            Knob uk[3] = {Knob::K1, Knob::K2, Knob::K3};
            KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::Resonance, KnobFxParam::HighPass};
            int ucnt = knob_lab_unique_fx(l, uk, ufx);
            if (ucnt > 1) {
                int next = (static_cast<int>(klab_.explore_fx_idx) + (delta > 0 ? 1 : -1) + ucnt) % ucnt;
                init_knob_explore(static_cast<uint8_t>(next));
                audio_.trigger_click(false, 0.24f);
            }
        } else if (!klab_.reveal_active) {
            klab_.peek_info = !klab_.peek_info;
            audio_.trigger_click(klab_.peek_info, 0.24f);
        }
        update_leds();
    } else if (screen_ == Screen::LessonIntro &&
               cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo) {
        int mode_idx = dojo_.study_mode ? 0 : (1 + clampi(dojo_.stage, 0, 2));
        mode_idx = (mode_idx + (delta > 0 ? 1 : 3)) % 4;
        if (mode_idx == 0) {
            dojo_.study_mode = true;
            dojo_stage_manual_ = false;
        } else {
            dojo_.study_mode = false;
            dojo_.stage = static_cast<uint8_t>(mode_idx - 1);
            dojo_stage_manual_ = true;
        }
        audio_.trigger_click(true, 0.24f);
        update_leds();
    } else if (screen_ == Screen::Playing &&
               cart_.lessons[selected_lesson_].mode == LessonMode::ShortcutDojo) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        if (dojo_.study_mode && l.sub_count > 0) {
            int step = (delta > 0) ? 1 : -1;
            dojo_.step_idx = static_cast<uint16_t>((static_cast<int>(dojo_.step_idx) + step + l.sub_count) % l.sub_count);
            dojo_.payoff_active = false;
            dojo_.effect_live = false;
            dojo_.mute_active = false;
            dojo_.payoff_timer = 0.0f;
            dojo_.feedback_timer = 0.0f;
            dojo_.feedback_msg[0] = '\0';
            audio_.set_filter(filter_cutoff_, 0.18f);
            audio_.set_slicer(4.0f, 0.0f);
            audio_.trigger_click(false, 0.22f);
            update_leds();
        } else if (!dojo_.study_mode && (!dojo_.payoff_active || dojo_.stage == 0)) {
            dojo_.peek_card = !dojo_.peek_card;
            audio_.trigger_click(dojo_.peek_card, 0.24f);
            update_leds();
        }
    } else if (screen_ == Screen::LessonIntro || screen_ == Screen::Playing) {
        int next = clampi(speed_idx_ + (delta > 0 ? 1 : -1), 0, 2);
        if (next != speed_idx_) {
            speed_idx_ = next;
            audio_.trigger_click(true, 0.22f);
        }
    }
}

void Engine::update_playing_highway(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    // Hardware LOOP button repeats a 2-bar section seamlessly until player un-loops!
    if (loop_section_ && song_beat_ >= loop_start_beat_ + 8.0f) {
        float loop_end = loop_start_beat_ + 8.0f;
        trigger_backing_window(prev_beat, loop_end - 0.0005f);
        song_beat_ = loop_start_beat_ + (song_beat_ - loop_end);
        prev_beat = loop_start_beat_ - 0.001f;
        last_click_beat_ = static_cast<int>(floorf_mq(loop_start_beat_)) - 1;
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (l.notes[i].beat >= loop_start_beat_ - 0.05f && l.notes[i].beat < loop_end + 0.05f) {
                l.notes[i].hit = false;
                l.notes[i].missed = false;
                l.notes[i].ghost_played = false;
            }
        }
    }
    trigger_backing_window(prev_beat, song_beat_);

    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        audio_.trigger_click(accent, song_beat_ < 0.0f ? (accent ? 0.52f : 0.36f) : (accent ? 0.20f : 0.12f));
    }

    for (uint16_t i = 0; i < l.note_count; ++i) {
        NoteEvent& n = l.notes[i];
        if (!n.ghost_played && song_beat_ >= n.beat) {
            n.ghost_played = true;
            if (watch_mode_) {
                trigger_kit_slot(n.pad, n.velocity, 1.0f);
                uint8_t dp = n.display_pad;
                int lane = pad_col(dp);
                lane_flash_[lane] = 0.85f;
                lane_flash_color_[lane] = rgb32(kRowColors[pad_row(dp)].r, kRowColors[pad_row(dp)].g, kRowColors[pad_row(dp)].b);
                pad_flash_[dp] = 1.0f;
                pad_flash_grade_[dp] = HitGrade::None;
                n.hit = true;
            } else if (!n.hit && ghost_mix_ > 0.04f) {
                trigger_kit_slot(n.pad, n.velocity, ghost_mix_ * 0.55f);
            }
        }
        if (!watch_mode_ && !n.hit && !n.missed) {
            float late_ms = (song_beat_ - n.beat) * ms_per_beat;
            if (late_ms > kMissWindowMs) {
                n.missed = true;
                if (!loop_score_frozen_) {
                    stats_.miss_count++;
                    stats_.combo = 0;
                }
                stats_.last_grade = HitGrade::Miss;
                stats_.last_offset_ms = late_ms;
                stats_.grade_timer = 0.65f;
                pad_flash_[n.display_pad] = 1.0f;
                pad_flash_grade_[n.display_pad] = HitGrade::Miss;
            }
        }
    }

    if (song_beat_ >= static_cast<float>(l.bars * 4) + 1.0f) {
        finish_lesson();
    }
}

void Engine::update_playing_ear_detective(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 8.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    if (ear_.phase == EarPhase::Listen) {
        if (song_beat_ >= loop_beats) {
            trigger_backing_window(prev_beat, loop_beats);
            song_beat_ -= loop_beats;
            prev_beat = -0.001f;
            last_click_beat_ = -1;
            for (uint16_t i = 0; i < l.note_count; ++i) l.notes[i].ghost_played = false;
        }
        trigger_backing_window(prev_beat, song_beat_);

        int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
        if (cur_int_beat > last_click_beat_) {
            last_click_beat_ = cur_int_beat;
            bool accent = ((cur_int_beat % 4) == 0);
            audio_.trigger_click(accent, accent ? 0.18f : 0.10f);
        }

        for (uint16_t i = 0; i < l.note_count; ++i) {
            NoteEvent& n = l.notes[i];
            if (!n.ghost_played && song_beat_ >= n.beat) {
                n.ghost_played = true;
                trigger_kit_slot(n.pad, n.velocity, 1.0f);
                if (ear_.hint_level >= 2) {
                    pad_flash_[n.display_pad] = 0.95f;
                    pad_flash_grade_[n.display_pad] = HitGrade::None;
                }
            }
        }
    } else {
        trigger_backing_window(prev_beat, song_beat_);

        int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
        if (cur_int_beat > last_click_beat_) {
            last_click_beat_ = cur_int_beat;
            bool accent = ((cur_int_beat % 4) == 0);
            audio_.trigger_click(accent, song_beat_ < 0.0f ? (accent ? 0.54f : 0.38f) : (accent ? 0.24f : 0.14f));
        }

        for (uint16_t i = 0; i < l.note_count; ++i) {
            NoteEvent& n = l.notes[i];
            if (!n.hit && !n.missed) {
                float late_ms = (song_beat_ - n.beat) * ms_per_beat;
                if (late_ms > kEarMissWindowMs) {
                    n.missed = true;
                    stats_.miss_count++;
                    stats_.combo = 0;
                    stats_.last_grade = HitGrade::Miss;
                    stats_.last_offset_ms = late_ms;
                    stats_.grade_timer = 0.65f;
                    pad_flash_[n.display_pad] = 1.0f;
                    pad_flash_grade_[n.display_pad] = HitGrade::Miss;
                }
            }
        }

        if (song_beat_ >= loop_beats + 0.75f) {
            finish_lesson();
        }
    }
}

void Engine::update_playing_layer_builder(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = (seq_.studio_bpm >= 40.0f ? seq_.studio_bpm : l.bpm) * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    int sc = (seq_.step_count >= kSeqSteps && seq_.step_count <= kSeqMaxSteps) ? seq_.step_count : kSeqSteps;
    float loop_beats = static_cast<float>(sc) * 0.25f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    if (song_beat_ >= loop_beats) {
        // Trigger remaining backing events up to wrap (modulo 8.0 beats for 2-bar backing tracks)
        float pb_mod = prev_beat;
        while (pb_mod >= 8.0f) pb_mod -= 8.0f;
        trigger_backing_window(pb_mod, 7.9995f);
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
        last_click_beat_ = -1;
        seq_.last_step = -1;
    }

    // Wrap backing cleanly every 8 beats (2 bars) even when sequence is expanded to 4 bars (16 beats)!
    if (song_beat_ >= 0.0f) {
        int prev_2bar = (prev_beat >= 0.0f) ? static_cast<int>(floorf_mq(prev_beat / 8.0f)) : -1;
        int cur_2bar = static_cast<int>(floorf_mq(song_beat_ / 8.0f));
        float cur_mod = song_beat_ - static_cast<float>(cur_2bar) * 8.0f;
        if (prev_2bar != cur_2bar) {
            if (prev_2bar >= 0) {
                float pm = prev_beat - static_cast<float>(prev_2bar) * 8.0f;
                trigger_backing_window(pm, 7.9995f);
            }
            trigger_backing_window(-0.001f, cur_mod);
        } else {
            float pm = (prev_beat >= 0.0f) ? (prev_beat - static_cast<float>(cur_2bar) * 8.0f) : prev_beat;
            trigger_backing_window(pm, cur_mod);
        }
    }

    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        if (seq_.phase != BuilderPhase::MuteJam && !seq_.pad_fx_view) {
            bool accent = ((cur_int_beat % 4) == 0);
            audio_.trigger_click(accent, song_beat_ < 0.0f ? 0.48f : (accent ? 0.16f : 0.08f));
        }
    }

    // Real Held NOTE REPEAT with live Poly-Aftertouch velocity swells!
    if (note_repeat_held_ && held_pad_mask_ != 0 &&
        seq_.phase == BuilderPhase::Recording && !erase_held_ &&
        !seq_.pad_fx_view && !seq_.bass_16lvl) {
        static const float kNrBeats[4] = {0.5f, 0.25f, 0.166667f, 0.125f};
        float div_b = kNrBeats[clampi(static_cast<int>(nr_div_), 0, 3)];
        nr_accum_beats_ += dt * beats_per_sec;
        if (nr_accum_beats_ >= div_b) {
            nr_accum_beats_ -= div_b;
            for (int p = 0; p < kNumPads; ++p) {
                if (held_pad_mask_ & (1u << p)) {
                    uint8_t vel = (pad_pressure_[p] >= 20) ? pad_pressure_[p] : 104;
                    handle_pad_hit_layer_builder(p, vel);
                }
            }
        }
    }

    if (song_beat_ >= 0.0f) {
        // Authentic Roger Linn / MPC Swing (50% = straight, 56-66% = delayed odd 16ths!)
        float swing_frac = clampf(seq_.swing_pct, 50.0f, 72.0f) * 0.01f; // 0.50 .. 0.72
        float eighth_pos = song_beat_ * 2.0f; // 1 unit = one 8th note (2 sixteenth steps)
        int eighth_idx = static_cast<int>(floorf_mq(eighth_pos));
        float in_eighth = eighth_pos - static_cast<float>(eighth_idx);
        int sub = (in_eighth >= swing_frac) ? 1 : 0;
        int cur_step = (eighth_idx * 2 + sub) % sc;

        if (cur_step != seq_.last_step) {
            seq_.last_step = cur_step;
            // Live erase while holding ERASE as playhead sweeps across active layer (or 16-LVL bass!)
            if (erase_held_ && seq_.phase == BuilderPhase::Recording) {
                if (seq_.bass_16lvl) {
                    if (seq_.bass_semi[cur_step] >= 0) {
                        seq_.bass_semi[cur_step] = -127;
                        seq_.bass_vel[cur_step] = 0;
                        erase_used_ = true;
                        update_studio_mentor();
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "ERASING BASS...");
                        seq_.feedback_timer = 0.4f;
                    }
                } else {
                    uint8_t aly = seq_.active_layer;
                    uint16_t m = seq_.steps[aly][cur_step];
                    if (m != 0) {
                        for (int slot = 0; slot < kNumPads; ++slot) {
                            if ((m & (1u << slot)) && seq_.layer_hits[aly] > 0) seq_.layer_hits[aly]--;
                        }
                        seq_.steps[aly][cur_step] = 0;
                        seq_.step_vel[aly][cur_step] = 0;
                        erase_used_ = true;
                        update_studio_mentor();
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "ERASING...");
                        seq_.feedback_timer = 0.4f;
                    }
                }
            }
            for (int ly = 0; ly < kSeqLayers; ++ly) {
                if (seq_.layer_muted[ly]) continue;
                uint16_t mask = seq_.steps[ly][cur_step];
                if (!mask) continue;
                uint8_t vel = (seq_.step_vel[ly][cur_step] >= 12) ? seq_.step_vel[ly][cur_step] : 108;
                for (int slot = 0; slot < kNumPads; ++slot) {
                    if (mask & (1u << slot)) {
                        trigger_kit_slot(slot, vel, 0.96f);
                    }
                }
            }
            // Play recorded 16-Levels pitched bass line in sync with Swing & layer 4 mute!
            if (!seq_.layer_muted[3] && seq_.bass_semi[cur_step] >= 0) {
                int bslot = studio_bass_slot();
                float rate = semitones_to_rate(static_cast<float>(seq_.bass_semi[cur_step]));
                uint8_t bvel_u8 = (seq_.bass_vel[cur_step] >= 12) ? seq_.bass_vel[cur_step] : 104;
                float bvel = clampf(static_cast<float>(bvel_u8) / 127.0f, 0.04f, 1.0f);
                audio_.trigger_pad_ex(bslot, bvel, cart_.pads[bslot].gain * 0.94f, 0.0f, 3, rate, 0, 0, true);
            }
        }
    }
}

void Engine::update_playing_dojo(float dt) {
    const LessonDef& l = cart_.lessons[selected_lesson_];

    if (dojo_.feedback_timer > 0.0f) {
        dojo_.feedback_timer = clampf(dojo_.feedback_timer - dt, 0.0f, 4.0f);
    }

    // Calm Study Cards mode: auto-play backing on MUTE card so pressing MUTE actually drops the beat out!
    if (dojo_.study_mode) {
        bool is_mute_card = false;
        if (dojo_.step_idx < l.sub_count &&
            static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx < cart_.dojo_pool_count) {
            is_mute_card = (cart_.dojo_pool[l.sub_offset + dojo_.step_idx].payoff_fx == 6);
        }
        if (dojo_.effect_live || is_mute_card) {
            float eff_bpm = l.bpm * speed_scale();
            float beats_per_sec = eff_bpm / 60.0f;
            float loop_beats = static_cast<float>(l.bars * 4);
            if (loop_beats < 4.0f) loop_beats = 8.0f;
            float prev_beat = song_beat_;
            song_beat_ += dt * beats_per_sec;
            if (song_beat_ >= loop_beats) {
                if (!dojo_.mute_active) trigger_backing_window(prev_beat, loop_beats - 0.0005f, 0.72f);
                song_beat_ -= loop_beats;
                prev_beat = -0.001f;
            }
            if (!dojo_.mute_active) trigger_backing_window(prev_beat, song_beat_, 0.72f);
        }
        if (dojo_.payoff_active) {
            dojo_.payoff_timer -= dt;
            if (dojo_.payoff_timer <= 0.0f) {
                dojo_.payoff_active = false;
                dojo_.payoff_timer = 0.0f;
            }
        }
        return;
    }

    // Inline Explanation Card peek during Drill pauses both backing loop and step timer!
    if (dojo_.peek_card) {
        return;
    }

    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 8.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;
    if (song_beat_ >= loop_beats) {
        if (!dojo_.mute_active) trigger_backing_window(prev_beat, loop_beats);
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
    }
    if (!dojo_.mute_active) trigger_backing_window(prev_beat, song_beat_);

    if (dojo_.payoff_active) {
        // Studio Practice (stage == 0) is self-paced: stay live on the looping bar until B3: NEXT ->!
        if (dojo_.stage == 0 && dojo_.effect_live) {
            return;
        }
        dojo_.payoff_timer -= dt;
        if (dojo_.payoff_timer <= 0.0f) {
            dojo_.payoff_active = false;
            dojo_.effect_live = false;
            dojo_.mute_active = false;
            dojo_.payoff_timer = 0.0f;
            audio_.set_filter(filter_cutoff_, 0.18f);
            audio_.set_slicer(4.0f, 0.0f);
            dojo_.step_idx++;
            dojo_.step_timer = 0.0f;
            if (dojo_.step_idx >= l.sub_count ||
                static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx >= cart_.dojo_pool_count) {
                finish_lesson();
                return;
            }
            if (!dojo_stage_manual_) {
                uint8_t next_stage = dojo_stage_for_step(cart_.dojo_pool[l.sub_offset + dojo_.step_idx]);
                if (next_stage > dojo_.stage) dojo_.stage = next_stage;
            }
        }
        return;
    }

    if (dojo_.step_idx >= l.sub_count ||
        static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx >= cart_.dojo_pool_count) {
        finish_lesson();
        return;
    }

    const ShortcutStep& st = cart_.dojo_pool[l.sub_offset + dojo_.step_idx];
    dojo_.step_timer += dt;

    if (dojo_.stage > 0) {
        float limit = (dojo_.stage == 2)
            ? ((st.time_limit_s > 0.1f && st.time_limit_s <= 6.0f) ? (st.time_limit_s + 1.5f) : 6.0f)
            : 10.0f;
        if (dojo_.step_timer >= limit) {
            stats_.combo = 0;
            stats_.last_grade = HitGrade::Miss;
            stats_.grade_timer = 0.65f;
            str_copy(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), "REPEAT! TRY: ");
            str_append(dojo_.feedback_msg, sizeof(dojo_.feedback_msg), st.hint);
            dojo_.feedback_timer = 2.0f;
            audio_.trigger_click(false, 0.4f);

            if (dojo_.stage == 2) {
                stats_.miss_count++;
                if (dojo_.hearts > 0) dojo_.hearts--;
                if (dojo_.hearts == 0) {
                    finish_lesson();
                    return;
                }
                dojo_.step_idx++;
                dojo_.step_timer = 0.0f;
                if (dojo_.step_idx >= l.sub_count ||
                    static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx >= cart_.dojo_pool_count) {
                    finish_lesson();
                    return;
                }
            } else {
                // Reflex mode repeats the step until you nail it (no forced skip!)
                dojo_.step_timer = 0.0f;
            }
        }
    }
}

void Engine::update_playing_knob_lab(float dt) {
    const LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 8.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    if (klab_.feedback_timer > 0.0f) {
        klab_.feedback_timer = clampf(klab_.feedback_timer - dt, 0.0f, 2.5f);
    }

    // FX Sandbox mode: clean sustained Rhodes chords (or full beat via B2) with zero timer/target!
    if (klab_.explore_mode) {
        if (klab_.explore_beat) {
            if (song_beat_ >= loop_beats) {
                trigger_backing_window(prev_beat, loop_beats, 0.85f);
                song_beat_ -= loop_beats;
                prev_beat = -0.001f;
            }
            trigger_backing_window(prev_beat, song_beat_, 0.85f);
        } else {
            if (song_beat_ >= 8.0f) {
                song_beat_ -= 8.0f;
                prev_beat = -0.001f;
            }
            // Warm sustained chords every 4 beats (Dm9 on Beat 1, Cmaj9 on Beat 5) so FX changes stand out!
            if ((prev_beat < 0.0f && song_beat_ >= 0.0f)) {
                trigger_kit_slot(12, 108, 0.92f);
                trigger_kit_slot(studio_bass_slot(), 94, 0.78f);
            } else if (prev_beat < 4.0f && song_beat_ >= 4.0f) {
                trigger_kit_slot(14, 106, 0.92f);
                int b2 = studio_bass_slot();
                if (b2 + 2 < kTotalSampleSlots && cart_.pads[b2 + 2].choke_group == 3 && !audio_.is_loop_slot(b2 + 2)) {
                    b2 += 2;
                }
                trigger_kit_slot(b2, 92, 0.78f);
            }
        }
        return;
    }

    if (song_beat_ >= loop_beats) {
        trigger_backing_window(prev_beat, loop_beats, 0.85f);
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
    }
    trigger_backing_window(prev_beat, song_beat_, 0.85f);

    if (klab_.peeking_target) {
        klab_.peek_timer -= dt;
        if (klab_.peek_timer <= 0.0f) {
            klab_.peeking_target = false;
            klab_.peek_timer = 0.0f;
            apply_knob_lab_fx(false);
        }
    }

    if (klab_.reveal_active) {
        klab_.reveal_timer -= dt;
        if (klab_.reveal_timer <= 0.0f) {
            klab_.reveal_active = false;
            klab_.reveal_timer = 0.0f;
            init_knob_stage(static_cast<uint16_t>(klab_.stage_idx + 1));
        }
        return;
    }

    if (klab_.peek_info) {
        klab_.lock_timer = 0.0f;
        return;
    }

    if (klab_.stage_idx >= l.sub_count ||
        static_cast<uint32_t>(l.sub_offset) + klab_.stage_idx >= cart_.knob_pool_count) {
        finish_lesson();
        return;
    }

    // Anti-brute-force: Blind Ear NEVER auto-locks on sweep! User MUST press B3: LOCK IN!
    if (klab_.blind_mode) {
        klab_.lock_timer = 0.0f;
        return;
    }

    // Guided mode: still allows B3: LOCK IN! immediately, or steady hold inside target zone
    const KnobTarget& kt = cart_.knob_pool[l.sub_offset + klab_.stage_idx];
    int k1_idx = static_cast<int>(kt.knob) - static_cast<int>(Knob::K1);
    bool k1_hooked = (k1_idx >= 0 && k1_idx < 3) ? klab_.hooked[k1_idx] : false;
    bool ok1 = k1_hooked && (fabsf_mq(get_knob_lab_fx_val(kt.fx) - kt.target) <= kt.tolerance);

    bool ok2 = true;
    if (kt.knob2 != Knob::Count) {
        int k2_idx = static_cast<int>(kt.knob2) - static_cast<int>(Knob::K1);
        bool k2_hooked = (k2_idx >= 0 && k2_idx < 3) ? klab_.hooked[k2_idx] : false;
        ok2 = k2_hooked && (fabsf_mq(get_knob_lab_fx_val(kt.fx2) - kt.target2) <= kt.tolerance);
    }

    if (ok1 && ok2 && !klab_.peeking_target) {
        klab_.lock_timer += dt;
        if (klab_.lock_timer >= kt.hold_s) {
            audio_.trigger_click(true, 0.55f);
            save_.total_hits++;
            stats_.perfect_count++;
            stats_.combo++;
            if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
            stats_.score += static_cast<uint32_t>(250 * combo_multiplier(stats_.combo));
            stats_.last_grade = HitGrade::Perfect;
            stats_.grade_timer = 0.7f;
            str_copy(klab_.feedback_msg, sizeof(klab_.feedback_msg), "LOCKED! NOW TRY BLIND EAR!");
            klab_.feedback_timer = 1.2f;
            klab_.reveal_active = true;
            klab_.reveal_passed = true;
            klab_.reveal_timer = 1.1f;
        }
    } else {
        klab_.lock_timer = 0.0f;
    }
}

void Engine::trigger_chop_slice(int slice_idx, uint8_t velocity, bool sloppy_preview) {
    if (slice_idx < 0 || slice_idx >= clab_.slice_count) return;
    int slot = clab_.source_slot;
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    const SampleSlot& ss = audio_.slot_info(slot);

    float start_ms = clab_.marker_ms[slice_idx];
    float end_ms = clab_.end_ms[slice_idx];
    uint32_t sf = static_cast<uint32_t>(clampf(start_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
    uint32_t ef = static_cast<uint32_t>(clampf(end_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
    if (ss.loaded && ss.length > 0) {
        if (ef == 0 || ef > ss.length) ef = ss.length;
        if (sf >= ef) sf = (ef > 64) ? (ef - 64) : 0;
    }

    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.25f, 1.0f);
    float gain = cart_.pads[slot].gain;
    bool declick = !sloppy_preview;
    audio_.trigger_pad_ex(slot, vel, gain, 0.0f, 4, 1.0f, sf, ef, declick);

    clab_.preview_start_ms = start_ms;
    clab_.preview_len_ms = (end_ms > start_ms) ? (end_ms - start_ms) : 200.0f;
    clab_.preview_timer = clampf(clab_.preview_len_ms * 0.001f, 0.05f, 2.0f);
}

void Engine::handle_pad_hit_chop_lab(int physical_pad, uint8_t velocity) {
    // In Chop Jam, upper pads (slice_count..15) unlock live drums so you can finger-drum WITH your chops!
    if (clab_.phase == ChopPhase::Jam && physical_pad >= clab_.slice_count && physical_pad < kNumPads) {
        int drum_slot = (physical_pad - clab_.slice_count) % 8; // Kick, Snare, Cl Hat, Op Hat, 808, Clap, Alt Hat, Ride
        trigger_kit_slot(drum_slot, velocity, 1.0f);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        save_.total_hits++;
        return;
    }
    if (physical_pad < 0 || physical_pad >= clab_.slice_count) return;
    const LessonDef& l_ro = cart_.lessons[selected_lesson_];

    if (clab_.phase == ChopPhase::Snipe) {
        bool far_from_target = true;
        if (l_ro.sub_offset < cart_.chop_pool_count) {
            const ChopLabMeta& cm = cart_.chop_pool[l_ro.sub_offset];
            uint16_t sidx = static_cast<uint16_t>(cm.slice_offset + physical_pad);
            if (sidx < cart_.chop_slice_count) {
                far_from_target = (fabsf_mq(clab_.marker_ms[physical_pad] - cart_.chop_slices[sidx].target_ms) > 22.0f);
            }
        }
        trigger_chop_slice(physical_pad, velocity, far_from_target);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    trigger_chop_slice(physical_pad, velocity, clab_.slice_grade[physical_pad] == 1);
    int lane = pad_col(physical_pad);
    lane_flash_[lane] = 1.0f;
    lane_flash_color_[lane] = rgb32(kRowColors[pad_row(physical_pad)].r,
                                    kRowColors[pad_row(physical_pad)].g,
                                    kRowColors[pad_row(physical_pad)].b);

    if (clab_.phase == ChopPhase::Jam || clab_.demo_flip) {
        save_.total_hits++;
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    int best_idx = -1;
    float best_abs_ms = 1e9f;
    float best_signed_ms = 0.0f;

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit || n.missed || n.pad != physical_pad) continue;
        float dt_ms = (song_beat_ - n.beat) * ms_per_beat;
        float abs_ms = fabsf_mq(dt_ms);
        if (abs_ms <= 82.0f && abs_ms < best_abs_ms) {
            best_abs_ms = abs_ms;
            best_signed_ms = dt_ms;
            best_idx = static_cast<int>(i);
        }
    }

    if (best_idx >= 0) {
        l.notes[best_idx].hit = true;
        save_.total_hits++;
        stats_.combo++;
        if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
        int mult = combo_multiplier(stats_.combo);

        if (best_abs_ms <= 36.0f) {
            stats_.perfect_count++;
            stats_.score += static_cast<uint32_t>(100 * mult);
            stats_.last_grade = HitGrade::Perfect;
            pad_flash_grade_[physical_pad] = HitGrade::Perfect;
        } else {
            stats_.good_count++;
            stats_.score += static_cast<uint32_t>(60 * mult);
            stats_.last_grade = HitGrade::Good;
            pad_flash_grade_[physical_pad] = HitGrade::Good;
        }
        stats_.last_offset_ms = best_signed_ms;
        stats_.grade_timer = 0.65f;
        pad_flash_[physical_pad] = 1.0f;
    } else {
        // Free chop triggers sound cleanly without breaking combo or farming mash points
        if (song_beat_ >= -0.25f) {
            save_.total_hits++;
        }
        pad_flash_[physical_pad] = 0.85f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
    }
}

void Engine::update_playing_chop_lab(float dt) {
    if (clab_.phase == ChopPhase::Snipe) return;

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 16.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    if ((clab_.phase == ChopPhase::Jam || clab_.demo_flip) && song_beat_ >= loop_beats) {
        trigger_backing_window(prev_beat, loop_beats);
        song_beat_ -= loop_beats;
        prev_beat = -0.001f;
        last_click_beat_ = -1;
        for (uint16_t i = 0; i < l.note_count; ++i) l.notes[i].ghost_played = false;
    }

    trigger_backing_window(prev_beat, song_beat_);

    if (clab_.phase == ChopPhase::Flip) {
        int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
        if (cur_int_beat > last_click_beat_) {
            last_click_beat_ = cur_int_beat;
            bool accent = ((cur_int_beat % 4) == 0);
            audio_.trigger_click(accent, song_beat_ < 0.0f ? (accent ? 0.52f : 0.36f) : (accent ? 0.18f : 0.10f));
        }

        const ChopLabMeta* cm = (l.sub_offset < cart_.chop_pool_count) ? &cart_.chop_pool[l.sub_offset] : nullptr;
        for (uint16_t i = 0; i < l.note_count; ++i) {
            NoteEvent& n = l.notes[i];
            if (!n.ghost_played && song_beat_ >= n.beat) {
                n.ghost_played = true;
                if (clab_.demo_flip && cm && n.pad < clab_.slice_count) {
                    uint16_t sidx = static_cast<uint16_t>(cm->slice_offset + n.pad);
                    if (sidx < cart_.chop_slice_count) {
                        const ChopSliceDef& sdef = cart_.chop_slices[sidx];
                        int slot = clab_.source_slot;
                        const SampleSlot& ss = audio_.slot_info(slot);
                        uint32_t tf = static_cast<uint32_t>(
                            clampf(sdef.target_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                        uint32_t sf = audio_.find_zero_crossing(slot, tf, 66);
                        uint32_t ef = static_cast<uint32_t>(
                            clampf(sdef.end_ms, 0.0f, 60000.0f) * 0.001f * static_cast<float>(kSampleRate));
                        if (ss.loaded && ss.length > 0 && (ef == 0 || ef > ss.length)) ef = ss.length;
                        if (ef > 64 && sf >= ef) sf = ef - 64;
                        float vel = clampf(static_cast<float>(n.velocity) / 127.0f, 0.25f, 1.0f);
                        audio_.trigger_pad_ex(slot, vel, cart_.pads[slot].gain, 0.0f, 4, 1.0f, sf, ef, true);
                        pad_flash_[n.pad] = 0.9f;
                        pad_flash_grade_[n.pad] = HitGrade::None;
                    }
                } else if (!clab_.demo_flip && !n.hit && ghost_mix_ > 0.04f && n.pad < clab_.slice_count) {
                    uint8_t gv = static_cast<uint8_t>(clampf(n.velocity * ghost_mix_ * 0.55f, 20.0f, 127.0f));
                    trigger_chop_slice(n.pad, gv, clab_.slice_grade[n.pad] == 1);
                }
            }
            if (!clab_.demo_flip && !n.hit && !n.missed) {
                float late_ms = (song_beat_ - n.beat) * ms_per_beat;
                if (late_ms > 95.0f) {
                    n.missed = true;
                    stats_.miss_count++;
                    stats_.combo = 0;
                    stats_.last_grade = HitGrade::Miss;
                    stats_.last_offset_ms = late_ms;
                    stats_.grade_timer = 0.65f;
                    if (n.pad < kNumPads) {
                        pad_flash_[n.pad] = 1.0f;
                        pad_flash_grade_[n.pad] = HitGrade::Miss;
                    }
                }
            }
        }

        if (!clab_.demo_flip && song_beat_ >= loop_beats + 0.5f) {
            for (uint16_t i = 0; i < l.note_count; ++i) {
                if (!l.notes[i].hit && !l.notes[i].missed) {
                    l.notes[i].missed = true;
                    stats_.miss_count++;
                }
            }
            clab_.phase = ChopPhase::Jam;
            song_beat_ -= loop_beats;
            last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
            str_copy(clab_.feedback_msg, sizeof(clab_.feedback_msg), "CHOP JAM! B3:FINISH");
            clab_.feedback_timer = 1.6f;
            audio_.trigger_click(true, 0.35f);
        }
    } else if (clab_.demo_flip) {
        const ChopLabMeta* cm = (l.sub_offset < cart_.chop_pool_count) ? &cart_.chop_pool[l.sub_offset] : nullptr;
        for (uint16_t i = 0; i < l.note_count; ++i) {
            NoteEvent& n = l.notes[i];
            if (!n.ghost_played && song_beat_ >= n.beat) {
                n.ghost_played = true;
                if (cm && n.pad < clab_.slice_count) {
                    trigger_chop_slice(n.pad, n.velocity, clab_.slice_grade[n.pad] == 1);
                    pad_flash_[n.pad] = 0.85f;
                    pad_flash_grade_[n.pad] = HitGrade::None;
                }
            }
        }
    }
}

void Engine::trigger_scale_pad(int pad, uint8_t velocity, bool extra_oct) {
    if (pad < 0 || pad >= kNumPads) return;
    const LessonDef& l = cart_.lessons[selected_lesson_];
    if (l.sub_offset >= cart_.scale_pool_count) return;
    const ScaleLabMeta& sm = cart_.scale_pool[l.sub_offset];
    int slot = sm.base_slot;
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    int st = clampi(static_cast<int>(sm.semitones[pad]) + (static_cast<int>(slab_.octave_shift) + (extra_oct ? 1 : 0)) * 12, -36, 36);
    float rate = semitones_to_rate(static_cast<float>(st));
    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.04f, 1.0f);
    float gain = cart_.pads[slot].gain;
    audio_.trigger_pad_ex(slot, vel, gain, 0.0f, sm.monophonic ? 3 : -1, rate, 0, 0, true);
    slab_.last_pressed_pad = pad;
    slab_.last_press_timer = 0.75f;
}

void Engine::handle_pad_hit_scale_lab(int physical_pad, uint8_t velocity) {
    if (physical_pad < 0 || physical_pad >= kNumPads) return;
    LessonDef& l = cart_.lessons[selected_lesson_];
    if (l.sub_offset >= cart_.scale_pool_count) return;
    const ScaleLabMeta& sm = cart_.scale_pool[l.sub_offset];

    trigger_scale_pad(physical_pad, velocity, false);

    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 16.0f;

    float b = (song_beat_ >= 0.0f) ? song_beat_ : 0.0f;
    int total_bars = clampi(static_cast<int>(loop_beats / 4.0f + 0.5f), 1, 32);
    float mod4 = b - 4.0f * floorf_mq(b / 4.0f);
    float dt_beats = (mod4 <= 2.0f) ? mod4 : (mod4 - 4.0f);
    float dt_ms = dt_beats * ms_per_beat;
    float abs_ms = fabsf_mq(dt_ms);
    int bar_idx = static_cast<int>(floorf_mq((b + 2.0f) / 4.0f)) % total_bars;

    if (slab_.stage == ScaleStage::Root) {
        if ((sm.root_mask & (1u << physical_pad)) != 0) {
            if (abs_ms <= 85.0f && slab_.last_grounded_bar != bar_idx) {
                slab_.last_grounded_bar = bar_idx;
                slab_.root_locks++;
                save_.total_hits++;
                stats_.perfect_count++;
                stats_.combo++;
                if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
                stats_.score += static_cast<uint32_t>(120 * combo_multiplier(stats_.combo));
                stats_.last_grade = HitGrade::Perfect;
                stats_.last_offset_ms = dt_ms;
                stats_.grade_timer = 0.7f;
                pad_flash_[physical_pad] = 1.0f;
                pad_flash_grade_[physical_pad] = HitGrade::Perfect;

                if (slab_.root_locks >= 4) {
                    slab_.stage = ScaleStage::Phrase;
                    stage_base_score_ = stats_.score;
                    stage_base_combo_ = stats_.combo;
                    stage_base_max_combo_ = stats_.max_combo;
                    slab_.demo_playing = false;
                    slab_.chord_guide = false;
                    slab_.last_grounded_bar = -1;
                    for (uint16_t i = 0; i < l.note_count; ++i) {
                        l.notes[i].hit = false;
                        l.notes[i].missed = false;
                        l.notes[i].ghost_played = false;
                    }
                    song_beat_ = -4.0f;
                    last_click_beat_ = -5;
                    str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "4 ROOT LOCKS! STAGE 2!");
                    slab_.feedback_timer = 1.4f;
                } else {
                    str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "ROOT LOCKED! ");
                    str_append_int(slab_.feedback_msg, sizeof(slab_.feedback_msg), slab_.root_locks);
                    str_append(slab_.feedback_msg, sizeof(slab_.feedback_msg), "/4");
                    slab_.feedback_timer = 1.0f;
                }
            } else if (slab_.last_grounded_bar == bar_idx) {
                pad_flash_[physical_pad] = 0.7f;
                pad_flash_grade_[physical_pad] = HitGrade::None;
            } else {
                str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "WAIT FOR BEAT 1!");
                slab_.feedback_timer = 0.9f;
                pad_flash_[physical_pad] = 0.7f;
                pad_flash_grade_[physical_pad] = HitGrade::None;
            }
        } else {
            str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "HIT GOLD ROOT ON BEAT 1");
            slab_.feedback_timer = 0.9f;
            pad_flash_[physical_pad] = 0.7f;
            pad_flash_grade_[physical_pad] = HitGrade::None;
        }
        return;
    }

    if (slab_.stage == ScaleStage::Phrase) {
        if (slab_.demo_playing || song_beat_ < -0.25f) {
            pad_flash_[physical_pad] = 0.8f;
            pad_flash_grade_[physical_pad] = HitGrade::None;
            return;
        }

        int best_idx = -1;
        float best_abs_ms = 1e9f;
        float best_signed_ms = 0.0f;
        for (uint16_t i = 0; i < l.note_count; ++i) {
            const NoteEvent& n = l.notes[i];
            if (n.hit || n.missed || n.pad != physical_pad) continue;
            float ndt = (song_beat_ - n.beat) * ms_per_beat;
            float nabs = fabsf_mq(ndt);
            if (nabs <= 85.0f && nabs < best_abs_ms) {
                best_abs_ms = nabs;
                best_signed_ms = ndt;
                best_idx = static_cast<int>(i);
            }
        }

        if (best_idx >= 0) {
            l.notes[best_idx].hit = true;
            save_.total_hits++;
            stats_.combo++;
            if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
            int mult = combo_multiplier(stats_.combo);

            if (best_abs_ms <= 38.0f) {
                stats_.perfect_count++;
                stats_.score += static_cast<uint32_t>(120 * mult);
                stats_.last_grade = HitGrade::Perfect;
                pad_flash_grade_[physical_pad] = HitGrade::Perfect;
            } else {
                stats_.good_count++;
                stats_.score += static_cast<uint32_t>(75 * mult);
                stats_.last_grade = HitGrade::Good;
                pad_flash_grade_[physical_pad] = HitGrade::Good;
            }
            stats_.last_offset_ms = best_signed_ms;
            stats_.grade_timer = 0.65f;
            pad_flash_[physical_pad] = 1.0f;
        } else {
            pad_flash_[physical_pad] = 0.7f;
            pad_flash_grade_[physical_pad] = HitGrade::None;
        }
        return;
    }

    // ScaleStage::Jam: zero wrong notes!
    save_.total_hits++;
    if (((sm.root_mask | sm.fifth_mask) & (1u << physical_pad)) != 0 &&
        abs_ms <= 85.0f && slab_.last_grounded_bar != bar_idx) {
        slab_.last_grounded_bar = bar_idx;
        slab_.jam_bars_grounded++;
        stats_.combo++;
        if (stats_.combo > stats_.max_combo) stats_.max_combo = stats_.combo;
        stats_.score += static_cast<uint32_t>(100 * combo_multiplier(stats_.combo));
        stats_.last_grade = HitGrade::Perfect;
        stats_.last_offset_ms = dt_ms;
        stats_.grade_timer = 0.7f;
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::Perfect;
        str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg),
                 (sm.root_mask & (1u << physical_pad)) ? "BEAT 1 ROOT LOCK!" : "BEAT 1 5TH LOCK!");
        slab_.feedback_timer = 0.9f;
    } else {
        stats_.score += 15;
        pad_flash_[physical_pad] = 0.85f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
    }
}

void Engine::update_playing_scale_lab(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);
    float loop_beats = static_cast<float>(l.bars * 4);
    if (loop_beats < 4.0f) loop_beats = 16.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    if (slab_.stage == ScaleStage::Root || slab_.stage == ScaleStage::Jam || slab_.demo_playing) {
        if (song_beat_ >= loop_beats) {
            trigger_backing_window(prev_beat, loop_beats);
            song_beat_ -= loop_beats;
            prev_beat = -0.001f;
            last_click_beat_ = -1;
            if (slab_.stage == ScaleStage::Phrase) {
                for (uint16_t i = 0; i < l.note_count; ++i) l.notes[i].ghost_played = false;
            }
        }
    }

    trigger_backing_window(prev_beat, song_beat_);

    if (slab_.stage == ScaleStage::Root || slab_.stage == ScaleStage::Jam) {
        float b = (song_beat_ >= 0.0f) ? song_beat_ : 0.0f;
        float mod4 = b - 4.0f * floorf_mq(b / 4.0f);
        if (mod4 > 1.0f && mod4 < 3.0f) {
            slab_.last_grounded_bar = -1;
        }
    }

    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        if (slab_.stage == ScaleStage::Phrase) {
            audio_.trigger_click(accent, song_beat_ < 0.0f ? (accent ? 0.52f : 0.36f) : (accent ? 0.20f : 0.10f));
        } else {
            audio_.trigger_click(accent, accent ? 0.22f : 0.10f);
            if (slab_.stage == ScaleStage::Root && slab_.demo_playing && accent &&
                l.sub_offset < cart_.scale_pool_count) {
                const ScaleLabMeta& sm = cart_.scale_pool[l.sub_offset];
                for (int p = 0; p < kNumPads; ++p) {
                    if (sm.root_mask & (1u << p)) {
                        trigger_scale_pad(p, 110, false);
                        pad_flash_[p] = 0.9f;
                        pad_flash_grade_[p] = HitGrade::None;
                        break;
                    }
                }
            }
        }
    }

    if (slab_.stage == ScaleStage::Phrase) {
        for (uint16_t i = 0; i < l.note_count; ++i) {
            NoteEvent& n = l.notes[i];
            if (!n.ghost_played && song_beat_ >= n.beat) {
                n.ghost_played = true;
                if (slab_.demo_playing) {
                    trigger_scale_pad(n.pad, n.velocity, false);
                    if (n.pad < kNumPads) {
                        pad_flash_[n.pad] = 0.9f;
                        pad_flash_grade_[n.pad] = HitGrade::None;
                    }
                } else if (!n.hit && ghost_mix_ > 0.04f) {
                    uint8_t gv = static_cast<uint8_t>(clampf(n.velocity * ghost_mix_ * 0.55f, 20.0f, 127.0f));
                    trigger_scale_pad(n.pad, gv, false);
                }
            }
            if (!slab_.demo_playing && !n.hit && !n.missed) {
                float late_ms = (song_beat_ - n.beat) * ms_per_beat;
                if (late_ms > 95.0f) {
                    n.missed = true;
                    stats_.miss_count++;
                    stats_.combo = 0;
                    stats_.last_grade = HitGrade::Miss;
                    stats_.last_offset_ms = late_ms;
                    stats_.grade_timer = 0.65f;
                    if (n.pad < kNumPads) {
                        pad_flash_[n.pad] = 1.0f;
                        pad_flash_grade_[n.pad] = HitGrade::Miss;
                    }
                }
            }
        }

        if (!slab_.demo_playing && song_beat_ >= loop_beats + 0.5f) {
            for (uint16_t i = 0; i < l.note_count; ++i) {
                if (!l.notes[i].hit && !l.notes[i].missed) {
                    l.notes[i].missed = true;
                    stats_.miss_count++;
                }
            }
            slab_.stage = ScaleStage::Jam;
            song_beat_ -= loop_beats;
            last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
            slab_.last_grounded_bar = -1;
            str_copy(slab_.feedback_msg, sizeof(slab_.feedback_msg), "STAGE 3: FREE IN-KEY JAM!");
            slab_.feedback_timer = 1.5f;
            audio_.trigger_click(true, 0.35f);
        }
    }
}

void Engine::update_posture_lab(float dt) {
    if (!lab_warmup_active_) return;
    lab_beat_ += dt * (74.0f / 60.0f);
    if (lab_beat_ >= 4.0f) {
        lab_beat_ -= 4.0f;
        lab_last_step_ = -1;
    }
    int step = static_cast<int>(floorf_mq(lab_beat_ * 2.0f)) % 8;
    if (step != lab_last_step_) {
        lab_last_step_ = step;
        static const uint8_t kStdDrill[8] = {0, 2, 1, 2, 0, 2, 1, 3};
        static const uint8_t kMirDrill[8] = {0, 6, 1, 4, 3, 6, 2, 7};
        int p = (layout_ == PadLayout::Mirrored) ? kMirDrill[step] : kStdDrill[step];
        trigger_kit_slot(physical_to_kit_slot(p), 106, 0.9f);
        trigger_finger_anim_for_pad(p);
        pad_flash_[p] = 1.0f;
        pad_flash_grade_[p] = HitGrade::None;
    }
}

void Engine::update_playing(float dt) {
    LessonMode m = cart_.lessons[selected_lesson_].mode;
    if (m == LessonMode::EarEcho) update_playing_ear_detective(dt);
    else if (m == LessonMode::LayerBuilder) update_playing_layer_builder(dt);
    else if (m == LessonMode::ShortcutDojo) update_playing_dojo(dt);
    else if (m == LessonMode::KnobLab) update_playing_knob_lab(dt);
    else if (m == LessonMode::ChopLab) update_playing_chop_lab(dt);
    else if (m == LessonMode::ScaleLab) update_playing_scale_lab(dt);
    else update_playing_highway(dt);
}

void Engine::update_leds() {
    for (int p = 0; p < kNumPads; ++p) {
        pad_leds_255_[p][0] = 0;
        pad_leds_255_[p][1] = 0;
        pad_leds_255_[p][2] = 0;
    }
    mem_zero(btn_leds_, sizeof(btn_leds_));

    if (screen_ == Screen::Boot) {
        int active_row = clampi(static_cast<int>(boot_progress() * 4.5f), 0, 3);
        for (int p = 0; p < kNumPads; ++p) {
            if (pad_row(p) <= active_row) {
                pad_leds_255_[p][0] = 220;
                pad_leds_255_[p][1] = 28;
                pad_leds_255_[p][2] = 44;
            }
        }
        return;
    }

    // Hardware button LEDs (softly light B1-B3 softkeys below LCD for dark-studio visibility)
    btn_leds_[static_cast<int>(Button::B1)] = 110;
    btn_leds_[static_cast<int>(Button::B2)] = 110;
    btn_leds_[static_cast<int>(Button::B3)] = 200;
    if (shift_held_) btn_leds_[static_cast<int>(Button::Shift)] = 255;
    if (layout_ == PadLayout::Mirrored) btn_leds_[static_cast<int>(Button::PadBank)] = 190;
    if (screen_ == Screen::Playing) {
        if (!paused_) {
            btn_leds_[static_cast<int>(Button::Play)] = 255;
        } else {
            btn_leds_[static_cast<int>(Button::Play)] =
                static_cast<uint8_t>(110 + static_cast<int>(90.0f * (0.5f + 0.5f * sinf_mq(time_sec_ * 6.0f))));
        }
    } else if (screen_ == Screen::PostureLab && lab_warmup_active_) {
        btn_leds_[static_cast<int>(Button::Play)] = 255;
    }

    if (screen_ == Screen::ModeSelect) {
        for (int p = 0; p < static_cast<int>(ChallengeHub::Count); ++p) {
            Rgb col = kHubColors[p];
            float sc = (p == static_cast<int>(active_hub_))
                           ? (0.70f + 0.30f * sinf_mq(time_sec_ * 7.0f))
                           : 0.30f;
            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
        }
        return;
    }

    if (screen_ == Screen::PostureLab) {
        for (int p = 0; p < kNumPads; ++p) {
            Rgb col = kRowColors[pad_row(p)];
            float fl = pad_flash_[p];
            float base = (p < 8) ? 0.30f : 0.14f;
            float sc = clampf(base + fl * 0.70f, 0.0f, 1.0f);
            pad_leds_255_[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(col.r * sc + 90 * fl), 0, 255));
            pad_leds_255_[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(col.g * sc + 90 * fl), 0, 255));
            pad_leds_255_[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(col.b * sc + 90 * fl), 0, 255));
        }
        return;
    }

    if (screen_ == Screen::CampaignMap) {
        int cnt = hub_lesson_count();
        for (int pos = 0; pos < cnt && pos < kNumPads; ++pos) {
            int lidx = hub_lesson_at(pos);
            bool unlocked = is_lesson_unlocked(lidx);
            const LessonProgress* lp = progress_for_lesson(lidx);
            Rgb col = kRowColors[pad_row(pos)];
            float scale = !unlocked ? 0.25f : ((lp && lp->best_rank == Rank::S) ? 0.85f : 0.55f);
            if (!unlocked) col = {40, 40, 50};
            else if (lp && lp->best_rank == Rank::S) col = {255, 214, 64};
            if (lidx == selected_lesson_) {
                col = {255, 255, 255};
                scale = 0.65f + 0.35f * sinf_mq(time_sec_ * 8.0f);
            }
            pad_leds_255_[pos][0] = static_cast<uint8_t>(col.r * scale);
            pad_leds_255_[pos][1] = static_cast<uint8_t>(col.g * scale);
            pad_leds_255_[pos][2] = static_cast<uint8_t>(col.b * scale);
        }
    } else if (screen_ == Screen::LessonIntro) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        uint16_t mask = lesson_physical_mask(l);
        if (l.mode == LessonMode::ChopLab && l.sub_offset < cart_.chop_pool_count) {
            int sc = clampi(cart_.chop_pool[l.sub_offset].slice_count, 1, 8);
            mask = static_cast<uint16_t>((1u << sc) - 1u);
        } else if (l.mode == LessonMode::ScaleLab || l.mode == LessonMode::KnobLab) {
            mask = 0xFFFFu;
        }
        float pulse = 0.42f + 0.28f * sinf_mq(time_sec_ * 5.0f);
        for (int p = 0; p < kNumPads; ++p) {
            if (!(mask & (1u << p))) continue;
            Rgb col = kRowColors[pad_row(p)];
            float fl = pad_flash_[p];
            float sc = clampf(pulse + fl * 0.6f, 0.0f, 1.0f);
            pad_leds_255_[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(col.r * sc + 90 * fl), 0, 255));
            pad_leds_255_[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(col.g * sc + 90 * fl), 0, 255));
            pad_leds_255_[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(col.b * sc + 90 * fl), 0, 255));
        }
    } else if (screen_ == Screen::Playing) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        uint16_t mask = lesson_physical_mask(l);

        if (l.mode == LessonMode::EarEcho) {
            if (ear_.hint_level >= 1) {
                for (int p = 0; p < kNumPads; ++p) {
                    if (mask & (1u << p)) {
                        Rgb col = kRowColors[pad_row(p)];
                        pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.25f);
                        pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.25f);
                        pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.25f);
                    }
                }
            }
        } else if (l.mode == LessonMode::LayerBuilder) {
            if (erase_held_) btn_leds_[static_cast<int>(Button::Erase)] = 255;
            if (note_repeat_held_) btn_leds_[static_cast<int>(Button::NoteRepeat)] = 255;
            if (seq_.pad_fx_view) btn_leds_[static_cast<int>(Button::PadFx)] = 255;
            if (seq_.bass_16lvl) btn_leds_[static_cast<int>(Button::SixteenLevels)] = 255;
            if (seq_.lofi_mode) btn_leds_[static_cast<int>(Button::KnobFx)] = 255;

            if (seq_.pad_fx_view) {
                static const Rgb kFxCols[6] = {
                    {0, 224, 255}, {0, 224, 255}, {0, 224, 255},
                    {255, 60, 80}, {48, 232, 124}, {255, 176, 40},
                };
                for (int p = 0; p < 6; ++p) {
                    bool active = (static_cast<int>(active_pad_fx_) == p + 1);
                    float sc = active ? 1.0f : 0.48f;
                    pad_leds_255_[p][0] = static_cast<uint8_t>(kFxCols[p].r * sc);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(kFxCols[p].g * sc);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(kFxCols[p].b * sc);
                }
                for (int ly = 0; ly < 4; ++ly) {
                    int p = 8 + ly;
                    Rgb col = builder_layer_color(l.sample_first, ly);
                    float sc = seq_.layer_muted[ly] ? 0.12f : 0.72f;
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
                }
                for (int p = 12; p < 16; ++p) {
                    pad_leds_255_[p][0] = 35; pad_leds_255_[p][1] = 110; pad_leds_255_[p][2] = 48;
                }
            } else if (seq_.bass_16lvl) {
                for (int p = 0; p < kNumPads; ++p) {
                    bool is_root = (p == 0 || p == 5 || p == 10 || p == 15);
                    bool is_5th = (p == 3 || p == 8 || p == 13);
                    Rgb col = is_root ? Rgb{255, 200, 30} : (is_5th ? Rgb{0, 224, 255} : Rgb{92, 130, 255});
                    float sc = is_root ? 0.85f : (is_5th ? 0.58f : 0.34f);
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
                }
            } else if (seq_.phase == BuilderPhase::MuteJam) {
                btn_leds_[static_cast<int>(Button::Mute)] = 255;
                for (int ly = 0; ly < 4; ++ly) {
                    int p = 8 + ly;
                    Rgb col = builder_layer_color(l.sample_first, ly);
                    float sc = seq_.layer_muted[ly] ? 0.10f : 0.90f;
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
                }
                for (int ly = 0; ly < kSeqLayers; ++ly) {
                    uint16_t lmask = builder_layer_allowed_phys_mask(l.sample_first, ly);
                    Rgb lcol = builder_layer_color(l.sample_first, ly);
                    for (int p = 0; p < kNumPads; ++p) {
                        if (p >= 8 && p <= 11) continue;
                        if (lmask & (1u << p)) {
                            pad_leds_255_[p][0] = static_cast<uint8_t>(lcol.r * 0.18f);
                            pad_leds_255_[p][1] = static_cast<uint8_t>(lcol.g * 0.18f);
                            pad_leds_255_[p][2] = static_cast<uint8_t>(lcol.b * 0.18f);
                        }
                    }
                }
            } else {
                for (int ly = 0; ly < kSeqLayers; ++ly) {
                    if (seq_.layer_muted[ly]) {
                        btn_leds_[static_cast<int>(Button::Mute)] = 160;
                        break;
                    }
                }
                uint8_t ly = seq_.active_layer;
                uint16_t allowed = seq_.strict_mode ? builder_layer_allowed_phys_mask(l.sample_first, ly) : 0xFFFFu;
                Rgb lcol = builder_layer_color(l.sample_first, ly);
                int role = builder_layer_role(l.sample_first, ly);

                uint16_t bar_chord_mask = 0;
                if (role == 3) {
                    int cur_step = (song_beat_ >= 0.0f)
                        ? (static_cast<int>(floorf_mq(song_beat_ * 4.0f)) % kSeqSteps)
                        : -1;
                    int bar = (cur_step >= 0) ? (cur_step / 16) : 0;
                    int bar_start = bar * 16;
                    int bar_end = bar_start + 16;
                    if (cur_step >= 0) {
                        for (int s = bar_start; s < bar_end; ++s) {
                            if (s > cur_step) break;
                            uint16_t tm = seq_.target_mask[ly][s];
                            if (tm & 0xF000u) bar_chord_mask = static_cast<uint16_t>(tm & 0xF000u);
                        }
                    }
                    if (bar_chord_mask == 0) {
                        for (int s = bar_start; s < bar_end; ++s) {
                            uint16_t tm = seq_.target_mask[ly][s];
                            if (tm & 0xF000u) {
                                bar_chord_mask = static_cast<uint16_t>(tm & 0xF000u);
                                break;
                            }
                        }
                    }
                }

                for (int p = 0; p < kNumPads; ++p) {
                    if (!(allowed & (1u << p))) continue; // All disallowed pads stay DARK!
                    if (role == 3 && (bar_chord_mask & (1u << p)) != 0) {
                        float pulse = 0.65f + 0.35f * sinf_mq(time_sec_ * 8.0f);
                        pad_leds_255_[p][0] = static_cast<uint8_t>(clampi(static_cast<int>(lcol.r * pulse + 45.0f * pulse), 0, 255));
                        pad_leds_255_[p][1] = static_cast<uint8_t>(clampi(static_cast<int>(lcol.g * pulse + 45.0f * pulse), 0, 255));
                        pad_leds_255_[p][2] = static_cast<uint8_t>(clampi(static_cast<int>(lcol.b * pulse + 45.0f * pulse), 0, 255));
                    } else {
                        float sc = (role == 3 && bar_chord_mask != 0) ? 0.25f : 0.62f;
                        pad_leds_255_[p][0] = static_cast<uint8_t>(lcol.r * sc);
                        pad_leds_255_[p][1] = static_cast<uint8_t>(lcol.g * sc);
                        pad_leds_255_[p][2] = static_cast<uint8_t>(lcol.b * sc);
                    }
                }
            }
        } else if (l.mode == LessonMode::ShortcutDojo) {
            if (dojo_.step_idx < l.sub_count &&
                static_cast<uint32_t>(l.sub_offset) + dojo_.step_idx < cart_.dojo_pool_count) {
                const ShortcutStep& st = cart_.dojo_pool[l.sub_offset + dojo_.step_idx];
                if (dojo_.effect_live) {
                    // Live interactive RGB pad & button feedback for each MPC feature!
                    if (st.btn < Button::Count) btn_leds_[static_cast<int>(st.btn)] = 255;
                    if (st.payoff_fx == 5) {
                        // 16 Levels: illuminate ALL 16 RGB pads in a rising pitch keyboard gradient!
                        for (int p = 0; p < kNumPads; ++p) {
                            bool is_root = (p == 0 || p == 7 || p == 14);
                            Rgb col = is_root ? Rgb{255, 200, 30}
                                              : Rgb{static_cast<uint8_t>(40 + p * 12),
                                                    static_cast<uint8_t>(220 - p * 8),
                                                    static_cast<uint8_t>(255)};
                            float sc = is_root ? 0.85f : 0.45f;
                            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
                        }
                    } else if (st.payoff_fx == 6) {
                        // Mute: red dim when muted, bright green when active!
                        Rgb col = dojo_.mute_active ? Rgb{255, 50, 60} : Rgb{48, 232, 124};
                        float sc = dojo_.mute_active ? 0.22f : 0.72f;
                        for (int p = 0; p < 4; ++p) {
                            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
                        }
                    } else if (st.payoff_fx == 4) {
                        // Chop: 4 distinct slice pads lit on P1..P4!
                        for (int p = 0; p < 4; ++p) {
                            Rgb col = kRowColors[p];
                            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.72f);
                            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.72f);
                            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.72f);
                        }
                    } else if (st.payoff_fx == 0) {
                        // Full Level: bright white-cyan punch across core pads!
                        for (int p = 0; p < 4; ++p) {
                            pad_leds_255_[p][0] = 170;
                            pad_leds_255_[p][1] = 245;
                            pad_leds_255_[p][2] = 255;
                        }
                    } else if (st.pad >= 0 && st.pad < kNumPads) {
                        pad_leds_255_[st.pad][0] = 56;
                        pad_leds_255_[st.pad][1] = 240;
                        pad_leds_255_[st.pad][2] = 132;
                    }
                } else if (!dojo_.payoff_active || dojo_.study_mode) {
                    bool lifeline = dojo_.study_mode ||
                                    dojo_.peek_card ||
                                    (dojo_.stage == 0) ||
                                    (dojo_.stage == 1 && dojo_.step_timer >= 2.5f);
                    if (lifeline) {
                        bool blink_on = (!dojo_.study_mode && !dojo_.peek_card && dojo_.stage == 1)
                            ? ((static_cast<int>(time_sec_ * 6.0f) & 1) == 0)
                            : true;
                        uint8_t br = blink_on ? 255 : 40;
                        if (st.needs_shift && !shift_held_) {
                            btn_leds_[static_cast<int>(Button::Shift)] = br;
                        }
                        if (st.btn == Button::Count && st.pad >= 0 && st.pad < kNumPads) {
                            Rgb vcol = kHubColors[4];
                            float sc = blink_on ? (0.72f + 0.28f * sinf_mq(time_sec_ * 8.0f)) : 0.16f;
                            pad_leds_255_[st.pad][0] = static_cast<uint8_t>(vcol.r * sc);
                            pad_leds_255_[st.pad][1] = static_cast<uint8_t>(vcol.g * sc);
                            pad_leds_255_[st.pad][2] = static_cast<uint8_t>(vcol.b * sc);
                        } else if (st.btn < Button::Count) {
                            btn_leds_[static_cast<int>(st.btn)] = br;
                        }
                    }
                }
            }
        } else if (l.mode == LessonMode::KnobLab) {
            Rgb tcol = kHubColors[5];
            for (int p = 0; p < 4; ++p) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(tcol.r * 0.20f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(tcol.g * 0.20f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(tcol.b * 0.20f);
            }
        } else if (l.mode == LessonMode::ChopLab) {
            if (clab_.phase == ChopPhase::Snipe) {
                const ChopLabMeta* cm = (l.sub_offset < cart_.chop_pool_count) ? &cart_.chop_pool[l.sub_offset] : nullptr;
                for (int p = 0; p < clab_.slice_count && p < 8; ++p) {
                    if (p < clab_.cur_slice) {
                        Rgb col = kRowColors[pad_row(p)];
                        pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.50f);
                        pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.50f);
                        pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.50f);
                    } else if (p == clab_.cur_slice) {
                        Rgb col = {255, 78, 96};
                        if (cm) {
                            uint16_t sidx = static_cast<uint16_t>(cm->slice_offset + p);
                            if (sidx < cart_.chop_slice_count) {
                                float err = fabsf_mq(clab_.marker_ms[p] - cart_.chop_slices[sidx].target_ms);
                                if (err <= 12.0f) col = {48, 232, 124};
                                else if (err <= 22.0f) col = {255, 186, 42};
                            }
                        }
                        float pulse = 0.55f + 0.45f * (0.5f + 0.5f * sinf_mq(time_sec_ * 8.0f));
                        pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * pulse);
                        pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * pulse);
                        pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * pulse);
                    } else {
                        Rgb col = {120, 130, 150};
                        pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.15f);
                        pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.15f);
                        pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.15f);
                    }
                }
            } else {
                for (int p = 0; p < clab_.slice_count && p < 8; ++p) {
                    Rgb col = kRowColors[pad_row(p)]; // P1..P4 Cyan, P5..P8 Amber
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.28f);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.28f);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.28f);
                }
                if (clab_.phase == ChopPhase::Flip) {
                    for (uint16_t i = 0; i < l.note_count; ++i) {
                        const NoteEvent& n = l.notes[i];
                        if (n.hit || n.missed || n.pad >= clab_.slice_count || n.pad >= 8) continue;
                        float db = n.beat - song_beat_;
                        if (db >= -0.10f && db <= 1.0f) {
                            float intensity = clampf(1.0f - db, 0.30f, 1.0f);
                            Rgb col = kRowColors[pad_row(n.pad)];
                            uint8_t r = static_cast<uint8_t>(col.r * intensity);
                            uint8_t g = static_cast<uint8_t>(col.g * intensity);
                            uint8_t b = static_cast<uint8_t>(col.b * intensity);
                            if (r > pad_leds_255_[n.pad][0]) pad_leds_255_[n.pad][0] = r;
                            if (g > pad_leds_255_[n.pad][1]) pad_leds_255_[n.pad][1] = g;
                            if (b > pad_leds_255_[n.pad][2]) pad_leds_255_[n.pad][2] = b;
                        }
                    }
                }
            }
        } else if (l.mode == LessonMode::ScaleLab && l.sub_offset < cart_.scale_pool_count) {
            const ScaleLabMeta& sm = cart_.scale_pool[l.sub_offset];
            if (slab_.show_degrees) btn_leds_[static_cast<int>(Button::SixteenLevels)] = 255;
            for (int p = 0; p < kNumPads; ++p) {
                Rgb col = {90, 70, 220};
                float sc = 0.28f;
                if (sm.root_mask & (1u << p)) {
                    col = {255, 200, 20};
                    sc = 0.55f;
                } else if (sm.fifth_mask & (1u << p)) {
                    col = {0, 225, 255};
                    sc = 0.48f;
                }
                pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
            }
            if (slab_.stage == ScaleStage::Root || slab_.stage == ScaleStage::Jam) {
                float b = (song_beat_ >= 0.0f) ? song_beat_ : 0.0f;
                float mod4 = b - 4.0f * floorf_mq(b / 4.0f);
                if (mod4 <= 0.35f || mod4 >= 3.35f) {
                    float pulse = 0.72f + 0.28f * sinf_mq(time_sec_ * 14.0f);
                    uint16_t cue_mask = (slab_.stage == ScaleStage::Root)
                                            ? sm.root_mask
                                            : (sm.root_mask | sm.fifth_mask);
                    for (int p = 0; p < kNumPads; ++p) {
                        if (cue_mask & (1u << p)) {
                            pad_leds_255_[p][0] = static_cast<uint8_t>(180 * pulse);
                            pad_leds_255_[p][1] = static_cast<uint8_t>(255 * pulse);
                            pad_leds_255_[p][2] = static_cast<uint8_t>(200 * pulse);
                        }
                    }
                }
            } else if (slab_.stage == ScaleStage::Phrase) {
                for (uint16_t i = 0; i < l.note_count; ++i) {
                    const NoteEvent& n = l.notes[i];
                    if (n.hit || n.missed || n.pad >= kNumPads) continue;
                    float db = n.beat - song_beat_;
                    if (db >= -0.10f && db <= 1.0f) {
                        float intensity = clampf(1.0f - db, 0.35f, 1.0f);
                        uint8_t r = static_cast<uint8_t>(140 * intensity);
                        uint8_t g = static_cast<uint8_t>(255 * intensity);
                        uint8_t b = static_cast<uint8_t>(170 * intensity);
                        if (r > pad_leds_255_[n.pad][0]) pad_leds_255_[n.pad][0] = r;
                        if (g > pad_leds_255_[n.pad][1]) pad_leds_255_[n.pad][1] = g;
                        if (b > pad_leds_255_[n.pad][2]) pad_leds_255_[n.pad][2] = b;
                    }
                }
            }
        } else {
            for (int p = 0; p < kNumPads; ++p) {
                if (mask & (1u << p)) {
                    Rgb col = kRowColors[pad_row(p)];
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.16f);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.16f);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.16f);
                }
            }
        }

        if (l.mode == LessonMode::BeatHighway) {
            if (loop_section_) btn_leds_[static_cast<int>(Button::Loop)] = 255;
            for (uint16_t i = 0; i < l.note_count; ++i) {
                const NoteEvent& n = l.notes[i];
                if (n.hit || n.missed) continue;
                float db = n.beat - song_beat_;
                if (db >= -0.10f && db <= 1.0f) {
                    float intensity = clampf(1.0f - db, 0.22f, 1.0f);
                    uint8_t dp = n.display_pad;
                    Rgb col = kRowColors[pad_row(dp)];
                    uint8_t r = static_cast<uint8_t>(col.r * intensity);
                    uint8_t g = static_cast<uint8_t>(col.g * intensity);
                    uint8_t b = static_cast<uint8_t>(col.b * intensity);
                    if (r > pad_leds_255_[dp][0]) pad_leds_255_[dp][0] = r;
                    if (g > pad_leds_255_[dp][1]) pad_leds_255_[dp][1] = g;
                    if (b > pad_leds_255_[dp][2]) pad_leds_255_[dp][2] = b;
                }
            }
        }

        // Hit flashes: true color white-tinted pulse; Miss flashes Red
        for (int p = 0; p < kNumPads; ++p) {
            if (pad_flash_[p] <= 0.05f) continue;
            float f = pad_flash_[p];
            if (pad_flash_grade_[p] == HitGrade::Miss) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(255 * f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(36 * f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(48 * f);
            } else {
                Rgb col = (l.mode == LessonMode::LayerBuilder && seq_.phase == BuilderPhase::Recording)
                    ? builder_layer_color(l.sample_first, seq_.active_layer)
                    : kRowColors[pad_row(p)];
                uint8_t r = static_cast<uint8_t>(clampi(static_cast<int>((col.r * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                uint8_t g = static_cast<uint8_t>(clampi(static_cast<int>((col.g * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                uint8_t b = static_cast<uint8_t>(clampi(static_cast<int>((col.b * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                if (r > pad_leds_255_[p][0]) pad_leds_255_[p][0] = r;
                if (g > pad_leds_255_[p][1]) pad_leds_255_[p][1] = g;
                if (b > pad_leds_255_[p][2]) pad_leds_255_[p][2] = b;
            }
        }
    } else if (screen_ == Screen::Settings) {
        for (int p = 0; p < 9; ++p) {
            bool active = (p == settings_cursor_);
            Rgb col = (p == 8) ? Rgb{255, 74, 92} : (p == 7 ? Rgb{255, 186, 40} : Rgb{0, 229, 255});
            float sc = active ? 0.95f : 0.20f;
            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
        }
        // Highlight Pad 16 gently as the Settings toggle pad
        pad_leds_255_[15][0] = 200;
        pad_leds_255_[15][1] = 220;
        pad_leds_255_[15][2] = 255;
    } else if (screen_ == Screen::PowerMenu) {
        btn_leds_[static_cast<int>(Button::B1)] = 160;
        btn_leds_[static_cast<int>(Button::B2)] = power_confirm_ ? 40 : 220;
        btn_leds_[static_cast<int>(Button::B3)] = 255;
    } else if (screen_ == Screen::Results) {
        for (int p = 0; p < kNumPads; ++p) {
            Rgb col = kRowColors[pad_row(p)];
            float wave = 0.25f + 0.35f * (0.5f + 0.5f * sinf_mq(time_sec_ * 4.0f + p * 0.45f));
            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * wave);
            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * wave);
            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * wave);
        }
    }
}

void Engine::tick(float dt) {
    dt = clampf(dt, 0.0f, 0.1f);
    time_sec_ += dt;

    if (transition_timer_ > 0.0f) {
        transition_timer_ = clampf(transition_timer_ - dt, 0.0f, kTransitionDuration);
    }
    if (toast_timer_ > 0.0f) {
        toast_timer_ = clampf(toast_timer_ - dt, 0.0f, 10.0f);
    }

    for (int i = 0; i < kNumLanes; ++i) {
        if (lane_flash_[i] > 0.0f) lane_flash_[i] = clampf(lane_flash_[i] - dt * 5.0f, 0.0f, 1.0f);
    }
    for (int i = 0; i < kNumPads; ++i) {
        if (pad_flash_[i] > 0.0f) pad_flash_[i] = clampf(pad_flash_[i] - dt * 5.5f, 0.0f, 1.0f);
    }
    for (int i = 0; i < 10; ++i) {
        if (finger_anim_[i] > 0.0f) finger_anim_[i] = clampf(finger_anim_[i] - dt * 6.5f, 0.0f, 1.0f);
    }
    if (stats_.grade_timer > 0.0f) {
        stats_.grade_timer = clampf(stats_.grade_timer - dt, 0.0f, 1.0f);
    }

    if (screen_ == Screen::Boot) {
        boot_timer_ += dt;
        if (boot_timer_ >= kBootDuration) {
            set_screen(Screen::ModeSelect);
        }
    } else if (screen_ == Screen::Playing) {
        LessonMode m = cart_.lessons[selected_lesson_].mode;
        if (b2_held_ && m == LessonMode::LayerBuilder && seq_.phase == BuilderPhase::Recording) {
            b2_hold_time_ += dt;
            if (b2_hold_time_ >= 0.6f) {
                b2_held_ = false;
                b2_hold_time_ = 0.0f;
                builder_clear_layer(seq_.active_layer);
            }
        }
        if (m == LessonMode::LayerBuilder && seq_.feedback_timer > 0.0f) {
            seq_.feedback_timer = clampf(seq_.feedback_timer - dt, 0.0f, 2.0f);
        } else if (m == LessonMode::ChopLab) {
            if (clab_.feedback_timer > 0.0f) clab_.feedback_timer = clampf(clab_.feedback_timer - dt, 0.0f, 4.0f);
            if (clab_.preview_timer > 0.0f) clab_.preview_timer = clampf(clab_.preview_timer - dt, 0.0f, 4.0f);
        } else if (m == LessonMode::ScaleLab) {
            if (slab_.feedback_timer > 0.0f) slab_.feedback_timer = clampf(slab_.feedback_timer - dt, 0.0f, 4.0f);
            if (slab_.last_press_timer > 0.0f) slab_.last_press_timer = clampf(slab_.last_press_timer - dt, 0.0f, 2.0f);
        }
        if (!paused_) {
            update_playing(dt);
        } else {
            if (m == LessonMode::ShortcutDojo && dojo_.feedback_timer > 0.0f) {
                dojo_.feedback_timer = clampf(dojo_.feedback_timer - dt, 0.0f, 4.0f);
            } else if (m == LessonMode::KnobLab && klab_.feedback_timer > 0.0f) {
                klab_.feedback_timer = clampf(klab_.feedback_timer - dt, 0.0f, 2.0f);
            }
        }
    } else if (screen_ == Screen::PostureLab) {
        update_posture_lab(dt);
    }
    update_leds();
}

void Engine::render_frame(uint32_t* fb_xrgb8888) {
    render_engine_frame(*this, fb_xrgb8888);
}

void Engine::get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const {
    for (int i = 0; i < kNumPads; ++i) {
        out_rgb[i][0] = static_cast<uint8_t>(pad_leds_255_[i][0] >> 1);
        out_rgb[i][1] = static_cast<uint8_t>(pad_leds_255_[i][1] >> 1);
        out_rgb[i][2] = static_cast<uint8_t>(pad_leds_255_[i][2] >> 1);
    }
}

void Engine::get_pad_leds_255(uint8_t out_rgb[kNumPads][3]) const {
    mem_copy(out_rgb, pad_leds_255_, sizeof(pad_leds_255_));
}

void Engine::get_button_leds(uint8_t out_btn[static_cast<int>(Button::Count)]) const {
    if (!out_btn) return;
    mem_copy(out_btn, btn_leds_, sizeof(btn_leds_));
}

} // namespace mq
