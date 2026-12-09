// SPDX-License-Identifier: MIT
#include "engine.h"
#include "renderer.h"
#include "math_util.h"

namespace mq {

namespace {

// Physical pad (0..15) -> canonical Standard kit slot (0..15) in Mirrored (Quest for Groove) layout
constexpr uint8_t kMirroredPhysicalToKit[kNumPads] = {
    0,  1,  1,  0,  // Row 1 (Cyan):  P1 Kick(L), P2 Snare(L), P3 Snare(R), P4 Kick(R)
    2,  5,  2,  3,  // Row 2 (Amber): P5 ClHat(L), P6 Clap(L), P7 ClHat(R), P8 OpHat(R)
    8,  9, 10,  7,  // Row 3 (Mag):   P9 LoTom, P10 Rim, P11 HiTom, P12 Ride
    12, 13, 14, 15, // Row 4 (Lime):  P13-16 Chords 1-4
};

// Primary & optional mirrored alternate physical pad for each canonical Standard kit slot (0..15)
constexpr uint8_t kKitToMirPrimary[kNumPads] = {
    0,  1,  6,  7,  // Kick->P1, Snare->P2, ClHat->P7(R), OpHat->P8(R)
    0,  5,  4, 11,  // 808->P1, Clap->P6, AltHat->P5(L), Ride->P12
    8,  9, 10, 11,  // LoTom->P9, Rim->P10, HiTom->P11, Perc->P12
    12, 13, 14, 15, // Chords 1-4 -> P13-16
};

constexpr int8_t kKitToMirAlt[kNumPads] = {
    3,  2,  4, -1,  // Kick alt->P4(R), Snare alt->P3(R), ClHat alt->P5(L)
    3, -1,  6, -1,  // 808 alt->P4, AltHat alt->P7
    -1, -1, -1, -1,
    -1, -1, -1, -1,
};

} // namespace

void Engine::init() {
    audio_.init();
    mem_zero(&save_, sizeof(save_));
    mem_zero(&stats_, sizeof(stats_));
    mem_zero(&seq_, sizeof(seq_));
    load_builtin_cartridge(cart_);
    audio_.ensure_synth_fallbacks(cart_.pads);

    screen_ = Screen::CampaignMap;
    prev_screen_ = Screen::CampaignMap;
    layout_ = PadLayout::Standard;
    selected_lesson_ = 0;

    watch_mode_ = false;
    speed_idx_ = 2;      // 100%
    ghost_mix_ = 0.0f;   // OFF by default in Play mode!
    backing_vol_ = 0.78f; // Musical backing chords & bass ON by default!
    filter_cutoff_ = 1.0f;
    main_vol_ = 0.85f;

    shift_held_ = false;
    exit_action_ = ExitAction::None;
    save_dirty_ = false;
    time_sec_ = 0.0f;
    song_beat_ = 0.0f;
    last_click_beat_ = -999;

    mem_zero(lane_flash_, sizeof(lane_flash_));
    mem_zero(lane_flash_color_, sizeof(lane_flash_color_));
    mem_zero(pad_flash_, sizeof(pad_flash_));
    mem_zero(pad_flash_grade_, sizeof(pad_flash_grade_));

    audio_.set_master_volume(main_vol_);
    audio_.set_filter(filter_cutoff_, 0.16f);
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    update_pad_leds();
}

int Engine::physical_to_kit_slot(int physical_pad) const {
    if (physical_pad < 0 || physical_pad >= kNumPads) return 0;
    if (layout_ == PadLayout::Mirrored) {
        return kMirroredPhysicalToKit[physical_pad];
    }
    return physical_pad;
}

const char* Engine::physical_pad_label(int physical_pad) const {
    int slot = physical_to_kit_slot(physical_pad);
    return cart_.pads[slot].name;
}

uint16_t Engine::lesson_physical_mask(const LessonDef& l) const {
    if (l.mode == LessonMode::LayerBuilder) {
        if (layout_ == PadLayout::Mirrored) {
            return (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) |
                   (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) |
                   (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15);
        }
        return (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 5) |
               (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15);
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
        if (layout_ == PadLayout::Standard) {
            l.notes[i].display_pad = kit;
        } else {
            uint8_t prim = kKitToMirPrimary[kit];
            int8_t alt = kKitToMirAlt[kit];
            // On fast consecutive hits (<= 0.5 beat apart), alternate hands naturally!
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
    for (int i = 0; i < cart_.lesson_count; ++i) {
        remap_lesson_pads(cart_.lessons[i]);
    }
    update_pad_leds();
}

void Engine::toggle_layout() {
    set_layout(layout_ == PadLayout::Standard ? PadLayout::Mirrored : PadLayout::Standard);
    audio_.trigger_click(true, 0.3f);
}

bool Engine::load_cartridge_json(const char* json, size_t len) {
    Cartridge parsed;
    if (!parse_cartridge_json(json, len, parsed)) return false;
    cart_ = parsed;
    audio_.reset_samples();
    selected_lesson_ = 0;
    screen_ = Screen::CampaignMap;
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    update_pad_leds();
    return true;
}

bool Engine::load_pad_wav(int slot, const uint8_t* data, size_t size) {
    return audio_.load_wav(slot, data, size);
}

void Engine::finalize_kit_audio() {
    audio_.ensure_synth_fallbacks(cart_.pads);
}

bool Engine::load_save_json(const char* json, size_t len) {
    bool ok = parse_save_json(json, len, save_);
    if (ok) {
        layout_ = (save_.layout == 1) ? PadLayout::Mirrored : PadLayout::Standard;
        for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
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

bool Engine::is_lesson_unlocked(int idx) const {
    if (idx < 0 || idx >= cart_.lesson_count) return false;
    // Allow instant access to Lesson 1 + any lesson whose predecessor is cleared.
    // Also unlock Ear Echo & Layer Builder once user has cleared at least 2 lessons, or let users explore freely?
    // Keep sequential unlock on Tier 1..4, AND always unlock Lesson 1 (0) so day-1 starts clean.
    if (idx == 0) return true;
    return save_.lessons[idx - 1].clears > 0;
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

bool Engine::ear_is_call_phase() const {
    if (song_beat_ < 0.0f) return true;
    int bar = static_cast<int>(floorf_mq(song_beat_ / 4.0f));
    return ((bar / 2) % 2) == 0; // Bars 0-1 Call, Bars 2-3 Response, Bars 4-5 Call, Bars 6-7 Response
}

int Engine::ear_round() const {
    if (song_beat_ < 0.0f) return 0;
    int bar = static_cast<int>(floorf_mq(song_beat_ / 4.0f));
    return bar / 4; // 0 = Round 1 (with subtle pad cues), 1+ = Pure Ear!
}

void Engine::trigger_kit_slot(int slot, uint8_t velocity, float extra_gain) {
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    const PadDef& p = cart_.pads[slot];
    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.25f, 1.0f);
    audio_.trigger_pad(slot, vel, p.gain * extra_gain, p.pan, p.choke_group);
}

void Engine::trigger_backing_window(float prev_beat, float cur_beat) {
    if (backing_vol_ <= 0.02f || cur_beat < 0.0f) return;
    const LessonDef& l = cart_.lessons[selected_lesson_];
    for (uint16_t i = 0; i < l.backing_count; ++i) {
        const NoteEvent& b = l.backing[i];
        if (b.beat > prev_beat && b.beat <= cur_beat) {
            trigger_kit_slot(b.pad, b.velocity, backing_vol_ * 0.72f);
        } else if (prev_beat < 0.0f && b.beat == 0.0f && cur_beat >= 0.0f) {
            trigger_kit_slot(b.pad, b.velocity, backing_vol_ * 0.72f);
        }
    }
}

void Engine::start_lesson(int idx, bool watch_only) {
    if (idx < 0 || idx >= cart_.lesson_count) return;
    selected_lesson_ = idx;
    LessonDef& l = cart_.lessons[idx];
    watch_mode_ = (l.mode == LessonMode::BeatHighway) ? watch_only : false;
    remap_lesson_pads(l);

    for (uint16_t i = 0; i < l.note_count; ++i) {
        l.notes[i].hit = false;
        l.notes[i].missed = false;
        l.notes[i].ghost_played = false;
    }

    mem_zero(&stats_, sizeof(stats_));
    stats_.total_notes = l.note_count;
    mem_zero(&seq_, sizeof(seq_));
    seq_.last_step = -1;

    song_beat_ = -static_cast<float>(l.count_in_beats);
    last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
    screen_ = Screen::Playing;
    update_pad_leds();
}

void Engine::finish_lesson() {
    if (watch_mode_) {
        watch_mode_ = false;
        screen_ = Screen::LessonIntro;
        update_pad_leds();
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];

    if (l.mode == LessonMode::LayerBuilder) {
        // Grade based on how many of the 4 layers have recorded hits
        uint16_t built = 0;
        uint16_t total_rec = 0;
        for (int ly = 0; ly < kSeqLayers; ++ly) {
            if (seq_.layer_hits[ly] > 0) built++;
            total_rec += seq_.layer_hits[ly];
        }
        stats_.total_notes = 4;
        stats_.perfect_count = built;
        stats_.good_count = 0;
        stats_.miss_count = static_cast<uint16_t>(4 - built);
        stats_.score = static_cast<uint32_t>(built * 1000 + total_rec * 50);
        stats_.max_combo = total_rec;
    } else {
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!l.notes[i].hit && !l.notes[i].missed) {
                l.notes[i].missed = true;
                stats_.miss_count++;
            }
        }
    }

    Rank r = compute_rank(stats_.perfect_count, stats_.good_count, stats_.miss_count, stats_.total_notes);
    uint8_t acc = compute_accuracy(stats_.perfect_count, stats_.good_count, stats_.total_notes);

    LessonProgress& lp = save_.lessons[selected_lesson_];
    bool was_cleared = lp.clears > 0;
    stats_.new_best = (stats_.score > lp.best_score) || (static_cast<int>(r) > static_cast<int>(lp.best_rank));
    if (stats_.score > lp.best_score) lp.best_score = stats_.score;
    if (acc > lp.best_accuracy) lp.best_accuracy = acc;
    if (static_cast<int>(r) > static_cast<int>(lp.best_rank)) lp.best_rank = r;
    if (stats_.max_combo > save_.best_combo) save_.best_combo = stats_.max_combo;

    bool passed = (acc >= 50) || (stats_.perfect_count + stats_.good_count >= stats_.total_notes / 2);
    if (passed) {
        lp.clears++;
        if (!was_cleared && selected_lesson_ + 1 < cart_.lesson_count) {
            stats_.unlocked_next = true;
        }
    }
    save_dirty_ = true;
    screen_ = Screen::Results;
    update_pad_leds();
}

void Engine::handle_pad_hit_highway(int physical_pad, uint8_t velocity) {
    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);

    int lane = pad_col(physical_pad);
    uint32_t rcol = rgb32(kRowColors[pad_row(physical_pad)].r,
                          kRowColors[pad_row(physical_pad)].g,
                          kRowColors[pad_row(physical_pad)].b);
    lane_flash_[lane] = 1.0f;
    lane_flash_color_[lane] = rcol;

    if (watch_mode_) {
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None; // Keep true row color!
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
        if (n.hit || n.missed) continue;
        // Match exact kit slot (so in Mirrored layout either L or R Kick/Snare/Hat scores cleanly!)
        if (n.pad != kit_slot) continue;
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
        stats_.last_offset_ms = best_signed_ms;
        stats_.grade_timer = 0.65f;
        pad_flash_[physical_pad] = 1.0f;
    } else if (song_beat_ >= -0.25f) {
        pad_flash_[physical_pad] = 0.7f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
    }
}

void Engine::handle_pad_hit_ear_echo(int physical_pad, uint8_t velocity) {
    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    if (ear_is_call_phase()) return; // Listen during call bars!

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    // Response bar targets are the call notes shifted by +8.0 beats!
    int best_idx = -1;
    float best_abs_ms = 1e9f;
    float best_signed_ms = 0.0f;

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit || n.missed || n.pad != kit_slot) continue;
        float target_beat = n.beat + 8.0f;
        float dt_ms = (song_beat_ - target_beat) * ms_per_beat;
        float abs_ms = fabsf_mq(dt_ms);
        if (abs_ms <= kGoodWindowMs * 1.25f && abs_ms < best_abs_ms) {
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

        if (best_abs_ms <= kPerfectWindowMs * 1.25f) {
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
    }
}

void Engine::handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity) {
    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    if (song_beat_ < -0.25f) return;

    // Quantize to nearest 16th-note step in the 2-bar (8-beat = 32-step) loop
    float loop_beat = song_beat_;
    while (loop_beat < 0.0f) loop_beat += 8.0f;
    while (loop_beat >= 8.0f) loop_beat -= 8.0f;
    int step = static_cast<int>(floorf_mq(loop_beat * 4.0f + 0.5f)) % kSeqSteps;

    uint8_t ly = seq_.active_layer;
    uint16_t bit = static_cast<uint16_t>(1u << kit_slot);
    if ((seq_.steps[ly][step] & bit) == 0) {
        seq_.steps[ly][step] |= bit;
        seq_.layer_hits[ly]++;
        save_.total_hits++;
        stats_.score += 50;
    }
}

void Engine::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads || !pressed) return;
    if (velocity == 0) velocity = 100;

    // SHIFT + Pad 1 (Project shortcut on MPC Sample) opens Power/System menu!
    if (shift_held_ && pad == 0) {
        if (screen_ != Screen::PowerMenu) {
            prev_screen_ = screen_;
            screen_ = Screen::PowerMenu;
            audio_.trigger_click(true, 0.3f);
            update_pad_leds();
        }
        return;
    }

    switch (screen_) {
        case Screen::CampaignMap:
            if (pad < cart_.lesson_count) {
                if (pad == selected_lesson_ && is_lesson_unlocked(pad)) {
                    screen_ = Screen::LessonIntro;
                    audio_.trigger_click(true, 0.35f);
                } else {
                    selected_lesson_ = pad;
                    audio_.trigger_click(false, 0.28f);
                }
            }
            break;

        case Screen::LessonIntro:
            trigger_kit_slot(physical_to_kit_slot(pad), velocity, 1.0f);
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;

        case Screen::Playing: {
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (m == LessonMode::EarEcho) handle_pad_hit_ear_echo(pad, velocity);
            else if (m == LessonMode::LayerBuilder) handle_pad_hit_layer_builder(pad, velocity);
            else handle_pad_hit_highway(pad, velocity);
            break;
        }

        case Screen::Results:
            trigger_kit_slot(physical_to_kit_slot(pad), velocity, 0.9f);
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;

        case Screen::HelpOverlay:
            screen_ = prev_screen_;
            break;

        case Screen::PowerMenu:
            screen_ = prev_screen_;
            break;
    }
    update_pad_leds();
}

void Engine::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) {
        shift_held_ = pressed;
        return;
    }
    if (!pressed) return;

    // Physical Power button or SHIFT+STOP opens the Power/System Menu (Exit / Reboot / Power Off)
    if (btn == Button::Power || (shift_held_ && (btn == Button::Stop || btn == Button::WheelPush))) {
        if (screen_ == Screen::PowerMenu) {
            exit_action_ = ExitAction::ReturnToSelector;
        } else {
            prev_screen_ = screen_;
            screen_ = Screen::PowerMenu;
            audio_.trigger_click(true, 0.35f);
            update_pad_leds();
        }
        return;
    }

    if (btn == Button::PadBank) {
        toggle_layout();
        return;
    }

    if (btn == Button::Minus) {
        if (speed_idx_ > 0) speed_idx_--;
        audio_.trigger_click(false, 0.25f);
        return;
    }
    if (btn == Button::Plus) {
        if (speed_idx_ < 2) speed_idx_++;
        audio_.trigger_click(true, 0.25f);
        return;
    }

    switch (screen_) {
        case Screen::CampaignMap:
            if (btn == Button::B1) {
                prev_screen_ = Screen::CampaignMap;
                screen_ = Screen::HelpOverlay;
            } else if (btn == Button::B2) {
                toggle_layout();
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                if (is_lesson_unlocked(selected_lesson_)) {
                    screen_ = Screen::LessonIntro;
                    audio_.trigger_click(true, 0.35f);
                }
            }
            break;

        case Screen::LessonIntro:
            if (btn == Button::B1 || btn == Button::Stop) {
                screen_ = Screen::CampaignMap;
            } else if (btn == Button::B2) {
                LessonMode m = cart_.lessons[selected_lesson_].mode;
                if (m == LessonMode::BeatHighway) {
                    watch_mode_ = !watch_mode_;
                    audio_.trigger_click(false, 0.3f);
                } else {
                    toggle_layout();
                }
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                start_lesson(selected_lesson_, watch_mode_);
            }
            break;

        case Screen::Playing: {
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (btn == Button::B1 || btn == Button::Stop) {
                screen_ = Screen::CampaignMap;
            } else if (m == LessonMode::LayerBuilder) {
                if (btn == Button::B2 || btn == Button::Erase) {
                    // Clear active layer
                    for (int s = 0; s < kSeqSteps; ++s) seq_.steps[seq_.active_layer][s] = 0;
                    seq_.layer_hits[seq_.active_layer] = 0;
                    audio_.trigger_click(false, 0.35f);
                } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                    if (seq_.active_layer + 1 < kSeqLayers) {
                        seq_.active_layer++;
                        audio_.trigger_click(true, 0.4f);
                    } else {
                        finish_lesson();
                    }
                }
            } else if (m == LessonMode::EarEcho) {
                if (btn == Button::B3 || btn == Button::Play) {
                    start_lesson(selected_lesson_, false);
                }
            } else {
                if (btn == Button::B2) {
                    start_lesson(selected_lesson_, !watch_mode_);
                } else if (btn == Button::B3 || btn == Button::Play) {
                    start_lesson(selected_lesson_, watch_mode_);
                }
            }
            break;
        }

        case Screen::Results:
            if (btn == Button::B1 || btn == Button::Stop) {
                screen_ = Screen::CampaignMap;
            } else if (btn == Button::B2) {
                start_lesson(selected_lesson_, false);
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                if (selected_lesson_ + 1 < cart_.lesson_count && is_lesson_unlocked(selected_lesson_ + 1)) {
                    selected_lesson_++;
                    screen_ = Screen::LessonIntro;
                } else {
                    screen_ = Screen::CampaignMap;
                }
            }
            break;

        case Screen::HelpOverlay:
            if (btn == Button::B1 || btn == Button::B3 || btn == Button::Stop || btn == Button::WheelPush) {
                screen_ = prev_screen_;
            } else if (btn == Button::B2) {
                toggle_layout();
            }
            break;

        case Screen::PowerMenu:
            if (btn == Button::B1) {
                exit_action_ = ExitAction::ReturnToSelector;
            } else if (btn == Button::B2) {
                exit_action_ = ExitAction::Reboot;
            } else if (btn == Button::B3) {
                exit_action_ = ExitAction::PowerOff;
            } else if (btn == Button::Stop) {
                screen_ = prev_screen_;
            }
            break;
    }
    update_pad_leds();
}

void Engine::on_knob(Knob knob, uint8_t value_0_127) {
    float norm = clampf(static_cast<float>(value_0_127) / 127.0f, 0.0f, 1.0f);
    switch (knob) {
        case Knob::MainVolume:
            main_vol_ = norm * norm;
            audio_.set_master_volume(main_vol_);
            break;
        case Knob::K1:
            ghost_mix_ = norm;
            break;
        case Knob::K2:
            backing_vol_ = norm;
            break;
        case Knob::K3:
            filter_cutoff_ = norm;
            audio_.set_filter(filter_cutoff_, 0.18f);
            break;
        default:
            break;
    }
}

void Engine::on_encoder(int delta) {
    if (delta == 0) return;
    if (screen_ == Screen::CampaignMap) {
        int next = clampi(selected_lesson_ + (delta > 0 ? 1 : -1), 0, static_cast<int>(cart_.lesson_count) - 1);
        if (next != selected_lesson_) {
            selected_lesson_ = next;
            audio_.trigger_click(false, 0.22f);
            update_pad_leds();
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

    trigger_backing_window(prev_beat, song_beat_);

    // Metronome click (clear during count-in, gentle during play)
    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        if (song_beat_ < 0.0f) {
            audio_.trigger_click(accent, accent ? 0.52f : 0.36f);
        } else {
            audio_.trigger_click(accent, accent ? 0.20f : 0.12f);
        }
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
                lane_flash_color_[lane] = rgb32(kRowColors[pad_row(dp)].r,
                                                kRowColors[pad_row(dp)].g,
                                                kRowColors[pad_row(dp)].b);
                pad_flash_[dp] = 1.0f;
                pad_flash_grade_[dp] = HitGrade::None; // Flash in TRUE row color!
                n.hit = true;
            } else if (!n.hit && ghost_mix_ > 0.04f) {
                // Only plays when player explicitly turns K1 Ghost Guide up!
                trigger_kit_slot(n.pad, n.velocity, ghost_mix_ * 0.55f);
            }
        }

        if (!watch_mode_ && !n.hit && !n.missed) {
            float late_ms = (song_beat_ - n.beat) * ms_per_beat;
            if (late_ms > kMissWindowMs) {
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

    float end_beat = static_cast<float>(l.bars * 4) + 1.0f;
    if (song_beat_ >= end_beat) {
        finish_lesson();
    }
}

void Engine::update_playing_ear_echo(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;
    trigger_backing_window(prev_beat, song_beat_);

    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        audio_.trigger_click(accent, song_beat_ < 0.0f ? 0.48f : (accent ? 0.24f : 0.14f));
    }

    // Call notes play at n.beat; player reproduces them at n.beat + 8.0f!
    for (uint16_t i = 0; i < l.note_count; ++i) {
        NoteEvent& n = l.notes[i];
        if (!n.ghost_played && song_beat_ >= n.beat) {
            n.ghost_played = true;
            trigger_kit_slot(n.pad, n.velocity, 1.0f);
            // Round 0 gives subtle pad flash during Call; Round 1+ is pure ear!
            if (ear_round() == 0) {
                pad_flash_[n.display_pad] = 0.9f;
                pad_flash_grade_[n.display_pad] = HitGrade::None;
            }
        }
        if (!n.hit && !n.missed) {
            float target_beat = n.beat + 8.0f;
            float late_ms = (song_beat_ - target_beat) * ms_per_beat;
            if (late_ms > kMissWindowMs * 1.25f) {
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

    float end_beat = static_cast<float>(l.bars * 4) + 1.0f;
    if (song_beat_ >= end_beat) {
        finish_lesson();
    }
}

void Engine::update_playing_layer_builder(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

    // Wrap smoothly around 2-bar (8.0 beat) loop once past count-in
    if (song_beat_ >= 8.0f) {
        trigger_backing_window(prev_beat, 8.0f);
        song_beat_ -= 8.0f;
        prev_beat = -0.001f;
        last_click_beat_ = -1;
        seq_.last_step = -1;
    }

    trigger_backing_window(prev_beat, song_beat_);

    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        audio_.trigger_click(accent, song_beat_ < 0.0f ? 0.48f : (accent ? 0.22f : 0.12f));
    }

    if (song_beat_ >= 0.0f) {
        int cur_step = static_cast<int>(floorf_mq(song_beat_ * 4.0f)) % kSeqSteps;
        if (cur_step != seq_.last_step) {
            seq_.last_step = cur_step;
            // Play back all recorded steps across all 4 layers!
            for (int ly = 0; ly < kSeqLayers; ++ly) {
                uint16_t mask = seq_.steps[ly][cur_step];
                if (!mask) continue;
                for (int slot = 0; slot < kNumPads; ++slot) {
                    if (mask & (1u << slot)) {
                        trigger_kit_slot(slot, 110, 0.95f);
                    }
                }
            }
        }
    }
}

void Engine::update_playing(float dt) {
    LessonMode m = cart_.lessons[selected_lesson_].mode;
    if (m == LessonMode::EarEcho) update_playing_ear_echo(dt);
    else if (m == LessonMode::LayerBuilder) update_playing_layer_builder(dt);
    else update_playing_highway(dt);
}

void Engine::update_pad_leds() {
    for (int p = 0; p < kNumPads; ++p) {
        pad_leds_255_[p][0] = 0;
        pad_leds_255_[p][1] = 0;
        pad_leds_255_[p][2] = 0;
    }

    if (screen_ == Screen::CampaignMap) {
        for (int p = 0; p < cart_.lesson_count && p < kNumPads; ++p) {
            bool unlocked = is_lesson_unlocked(p);
            Rgb col = kRowColors[pad_row(p)];
            float scale = 0.0f;
            if (!unlocked) {
                col = {40, 40, 50};
                scale = 0.30f;
            } else if (save_.lessons[p].best_rank == Rank::S) {
                col = {255, 214, 64};
                scale = 0.85f;
            } else if (save_.lessons[p].best_rank != Rank::None) {
                scale = 0.65f;
            } else {
                scale = 0.40f + 0.35f * (0.5f + 0.5f * sinf_mq(time_sec_ * 4.5f));
            }
            if (p == selected_lesson_) {
                float pulse = 0.65f + 0.35f * sinf_mq(time_sec_ * 8.0f);
                col = {255, 255, 255};
                scale = pulse;
            }
            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * scale);
            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * scale);
            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * scale);
        }
    } else if (screen_ == Screen::LessonIntro) {
        const LessonDef& l = cart_.lessons[selected_lesson_];
        uint16_t mask = lesson_physical_mask(l);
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

        // Dim baseline in TRUE row color for active pads
        for (int p = 0; p < kNumPads; ++p) {
            if (mask & (1u << p)) {
                Rgb col = kRowColors[pad_row(p)];
                float base = (l.mode == LessonMode::LayerBuilder) ? 0.22f : 0.16f;
                // In Layer Builder, highlight the recommended pads for the active layer brighter!
                if (l.mode == LessonMode::LayerBuilder) {
                    int ks = physical_to_kit_slot(p);
                    bool in_layer =
                        (seq_.active_layer == 0 && (ks == 0 || ks == 4)) ||
                        (seq_.active_layer == 1 && (ks == 1 || ks == 5 || ks == 9)) ||
                        (seq_.active_layer == 2 && (ks == 2 || ks == 3 || ks == 6 || ks == 7)) ||
                        (seq_.active_layer == 3 && (ks >= 12 && ks <= 15));
                    base = in_layer ? 0.55f : 0.10f;
                }
                pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * base);
                pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * base);
                pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * base);
            }
        }

        // Pre-glow upcoming pads in Highway mode in their TRUE row color!
        if (l.mode == LessonMode::BeatHighway) {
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

        // Hit flashes: preserve TRUE row color (bright white-tinted pulse); ONLY Miss flashes Red!
        for (int p = 0; p < kNumPads; ++p) {
            if (pad_flash_[p] <= 0.05f) continue;
            float f = pad_flash_[p];
            if (pad_flash_grade_[p] == HitGrade::Miss) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(255 * f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(36 * f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(48 * f);
            } else {
                Rgb col = kRowColors[pad_row(p)];
                uint8_t r = static_cast<uint8_t>(clampi(static_cast<int>((col.r * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                uint8_t g = static_cast<uint8_t>(clampi(static_cast<int>((col.g * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                uint8_t b = static_cast<uint8_t>(clampi(static_cast<int>((col.b * 0.72f + 255.0f * 0.28f) * f), 0, 255));
                if (r > pad_leds_255_[p][0]) pad_leds_255_[p][0] = r;
                if (g > pad_leds_255_[p][1]) pad_leds_255_[p][1] = g;
                if (b > pad_leds_255_[p][2]) pad_leds_255_[p][2] = b;
            }
        }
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

    for (int i = 0; i < kNumLanes; ++i) {
        if (lane_flash_[i] > 0.0f) lane_flash_[i] = clampf(lane_flash_[i] - dt * 5.0f, 0.0f, 1.0f);
    }
    for (int i = 0; i < kNumPads; ++i) {
        if (pad_flash_[i] > 0.0f) pad_flash_[i] = clampf(pad_flash_[i] - dt * 5.5f, 0.0f, 1.0f);
    }
    if (stats_.grade_timer > 0.0f) {
        stats_.grade_timer = clampf(stats_.grade_timer - dt, 0.0f, 1.0f);
    }

    if (screen_ == Screen::Playing) {
        update_playing(dt);
    }
    update_pad_leds();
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

} // namespace mq
