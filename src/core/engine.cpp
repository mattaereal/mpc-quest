// SPDX-License-Identifier: MIT
#include "engine.h"
#include "renderer.h"
#include "math_util.h"

namespace mq {

void Engine::init() {
    audio_.init();
    mem_zero(&save_, sizeof(save_));
    mem_zero(&stats_, sizeof(stats_));
    load_builtin_cartridge(cart_);
    audio_.ensure_synth_fallbacks(cart_.pads);
    screen_ = Screen::CampaignMap;
    prev_screen_ = Screen::CampaignMap;
    selected_lesson_ = 0;
    watch_mode_ = false;
    speed_idx_ = 2;
    ghost_mix_ = 0.55f;
    filter_cutoff_ = 1.0f;
    filter_reso_ = 0.12f;
    main_vol_ = 0.85f;
    shift_held_ = false;
    quit_requested_ = false;
    save_dirty_ = false;
    time_sec_ = 0.0f;
    song_beat_ = 0.0f;
    last_click_beat_ = -999;
    audio_.set_master_volume(main_vol_);
    audio_.set_filter(filter_cutoff_, filter_reso_);
    update_pad_leds();
}

bool Engine::load_cartridge_json(const char* json, size_t len) {
    Cartridge parsed;
    if (!parse_cartridge_json(json, len, parsed)) {
        return false;
    }
    cart_ = parsed;
    audio_.reset_samples();
    selected_lesson_ = 0;
    screen_ = Screen::CampaignMap;
    update_pad_leds();
    return true;
}

bool Engine::load_pad_wav(int pad, const uint8_t* data, size_t size) {
    return audio_.load_wav(pad, data, size);
}

void Engine::finalize_kit_audio() {
    audio_.ensure_synth_fallbacks(cart_.pads);
}

bool Engine::load_save_json(const char* json, size_t len) {
    return parse_save_json(json, len, save_);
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
    if (idx == 0) return true;
    // Unlock next lesson once the previous lesson has been cleared at least once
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
    // Perfect = 100%, Good = 70%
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

void Engine::trigger_pad_sound(int pad, uint8_t velocity, float extra_gain) {
    if (pad < 0 || pad >= kNumPads) return;
    const PadDef& p = cart_.pads[pad];
    float vel = clampf(static_cast<float>(velocity) / 127.0f, 0.25f, 1.0f);
    audio_.trigger_pad(pad, vel, p.gain * extra_gain, p.pan, p.choke_group);
}

void Engine::start_lesson(int idx, bool watch_only) {
    if (idx < 0 || idx >= cart_.lesson_count) return;
    selected_lesson_ = idx;
    watch_mode_ = watch_only;
    LessonDef& l = cart_.lessons[idx];

    for (uint16_t i = 0; i < l.note_count; ++i) {
        l.notes[i].hit = false;
        l.notes[i].missed = false;
        l.notes[i].ghost_played = false;
    }

    mem_zero(&stats_, sizeof(stats_));
    stats_.total_notes = l.note_count;
    song_beat_ = -static_cast<float>(l.count_in_beats);
    last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
    screen_ = Screen::Playing;
    update_pad_leds();
}

void Engine::finish_lesson() {
    if (watch_mode_) {
        // After watching demo, drop smoothly back to Lesson Intro ready to play!
        watch_mode_ = false;
        screen_ = Screen::LessonIntro;
        update_pad_leds();
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];
    // Mark any unhit remaining notes as missed
    for (uint16_t i = 0; i < l.note_count; ++i) {
        if (!l.notes[i].hit && !l.notes[i].missed) {
            l.notes[i].missed = true;
            stats_.miss_count++;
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

    // Require at least 50% accuracy (or rank C with >= half notes hit) to count as a clear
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

void Engine::handle_pad_hit_playing(int pad, uint8_t velocity) {
    // Immediate audio feedback first!
    trigger_pad_sound(pad, velocity, 1.0f);

    int lane = pad_col(pad);
    lane_flash_[lane] = 1.0f;
    lane_flash_color_[lane] = rgb32(kRowColors[pad_row(pad)].r, kRowColors[pad_row(pad)].g, kRowColors[pad_row(pad)].b);

    if (watch_mode_) {
        pad_flash_[pad] = 1.0f;
        pad_flash_grade_[pad] = HitGrade::Perfect;
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    // Find closest unhit, unmissed note on this pad within Good window
    int best_idx = -1;
    float best_abs_ms = 1e9f;
    float best_signed_ms = 0.0f;

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit || n.missed || n.pad != pad) continue;
        float dt_ms = (song_beat_ - n.beat) * ms_per_beat; // negative = early, positive = late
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
            pad_flash_grade_[pad] = HitGrade::Perfect;
            lane_flash_color_[lane] = rgb32(48, 232, 118);
        } else {
            stats_.good_count++;
            stats_.score += static_cast<uint32_t>(60 * mult);
            stats_.last_grade = HitGrade::Good;
            pad_flash_grade_[pad] = HitGrade::Good;
            lane_flash_color_[lane] = rgb32(255, 186, 40);
        }
        stats_.last_offset_ms = best_signed_ms;
        stats_.grade_timer = 0.65f;
        pad_flash_[pad] = 1.0f;
    } else if (song_beat_ >= -0.25f) {
        // Extra off-beat hit while playing: gentle visual cue, don't punish harshly during count-in
        pad_flash_[pad] = 0.7f;
        pad_flash_grade_[pad] = HitGrade::None;
    }
}

void Engine::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads || !pressed) return;
    if (velocity == 0) velocity = 100;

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
            // Let user audition any pad live before starting!
            trigger_pad_sound(pad, velocity, 1.0f);
            pad_flash_[pad] = 1.0f;
            pad_flash_grade_[pad] = HitGrade::None;
            break;

        case Screen::Playing:
            handle_pad_hit_playing(pad, velocity);
            break;

        case Screen::Results:
            // Audition drums freely on results screen
            trigger_pad_sound(pad, velocity, 0.9f);
            break;

        case Screen::HelpOverlay:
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

    // Global quit combo: SHIFT + STOP (or WheelPush while SHIFT held)
    if (shift_held_ && (btn == Button::Stop || btn == Button::WheelPush)) {
        quit_requested_ = true;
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
                speed_idx_ = (speed_idx_ + 1) % 3;
                audio_.trigger_click(true, 0.25f);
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
                watch_mode_ = !watch_mode_;
                audio_.trigger_click(false, 0.3f);
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                start_lesson(selected_lesson_, watch_mode_);
            }
            break;

        case Screen::Playing:
            if (btn == Button::B1 || btn == Button::Stop) {
                screen_ = Screen::CampaignMap;
            } else if (btn == Button::B2) {
                start_lesson(selected_lesson_, !watch_mode_);
            } else if (btn == Button::B3 || btn == Button::Play) {
                start_lesson(selected_lesson_, watch_mode_);
            }
            break;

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
            }
            break;
    }
    update_pad_leds();
}

void Engine::on_knob(Knob knob, uint8_t value_0_127) {
    float norm = clampf(static_cast<float>(value_0_127) / 127.0f, 0.0f, 1.0f);
    switch (knob) {
        case Knob::MainVolume:
            main_vol_ = norm * norm; // squared taper for fine low-volume control
            audio_.set_master_volume(main_vol_);
            break;
        case Knob::K1:
            ghost_mix_ = norm;
            break;
        case Knob::K2:
            filter_cutoff_ = norm;
            audio_.set_filter(filter_cutoff_, filter_reso_);
            break;
        case Knob::K3:
            filter_reso_ = norm * 0.85f;
            audio_.set_filter(filter_cutoff_, filter_reso_);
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

void Engine::update_playing(float dt) {
    LessonDef& l = cart_.lessons[selected_lesson_];
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;
    float ms_per_beat = 60000.0f / (eff_bpm > 1.0f ? eff_bpm : 90.0f);

    song_beat_ += dt * beats_per_sec;

    // Metronome click on every quarter beat (stronger during count-in, subtle during play)
    int cur_int_beat = static_cast<int>(floorf_mq(song_beat_));
    if (cur_int_beat > last_click_beat_) {
        last_click_beat_ = cur_int_beat;
        bool accent = ((cur_int_beat % 4) == 0);
        if (song_beat_ < 0.0f) {
            audio_.trigger_click(accent, accent ? 0.55f : 0.40f);
        } else {
            audio_.trigger_click(accent, accent ? 0.26f : 0.16f);
        }
    }

    // Trigger ghost guide notes (full in Watch mode, K1-scaled in Play mode) & check misses
    for (uint16_t i = 0; i < l.note_count; ++i) {
        NoteEvent& n = l.notes[i];

        if (!n.ghost_played && song_beat_ >= n.beat) {
            n.ghost_played = true;
            if (watch_mode_) {
                trigger_pad_sound(n.pad, n.velocity, 1.0f);
                int lane = pad_col(n.pad);
                lane_flash_[lane] = 0.85f;
                lane_flash_color_[lane] = rgb32(kRowColors[pad_row(n.pad)].r,
                                                kRowColors[pad_row(n.pad)].g,
                                                kRowColors[pad_row(n.pad)].b);
                pad_flash_[n.pad] = 1.0f;
                pad_flash_grade_[n.pad] = HitGrade::Perfect;
                n.hit = true;
            } else if (!n.hit && ghost_mix_ > 0.04f) {
                trigger_pad_sound(n.pad, n.velocity, ghost_mix_ * 0.55f);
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
                pad_flash_[n.pad] = 1.0f;
                pad_flash_grade_[n.pad] = HitGrade::Miss;
            }
        }
    }

    float end_beat = static_cast<float>(l.bars * 4) + 1.0f;
    if (song_beat_ >= end_beat) {
        finish_lesson();
    }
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
                scale = 0.35f;
            } else if (save_.lessons[p].best_rank == Rank::S) {
                col = {255, 214, 64};
                scale = 0.85f;
            } else if (save_.lessons[p].best_rank != Rank::None) {
                scale = 0.65f;
            } else {
                scale = 0.45f + 0.35f * (0.5f + 0.5f * sinf_mq(time_sec_ * 4.5f));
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
        float pulse = 0.45f + 0.30f * sinf_mq(time_sec_ * 5.0f);
        for (int p = 0; p < kNumPads; ++p) {
            if (!(l.required_pads_mask & (1u << p))) continue;
            Rgb col = kRowColors[pad_row(p)];
            float sc = clampf(pulse + pad_flash_[p] * 0.6f, 0.0f, 1.0f);
            pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
            pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
            pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
        }
    } else if (screen_ == Screen::Playing) {
        const LessonDef& l = cart_.lessons[selected_lesson_];

        // Dim baseline for pads used in this lesson
        for (int p = 0; p < kNumPads; ++p) {
            if (l.required_pads_mask & (1u << p)) {
                Rgb col = kRowColors[pad_row(p)];
                pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.14f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.14f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.14f);
            }
        }

        // Pre-glow upcoming pads 1.0 beat before hit -> bright white/color at hit time!
        for (uint16_t i = 0; i < l.note_count; ++i) {
            const NoteEvent& n = l.notes[i];
            if (n.hit || n.missed) continue;
            float db = n.beat - song_beat_;
            if (db >= -0.10f && db <= 1.0f) {
                float intensity = clampf(1.0f - db, 0.18f, 1.0f);
                Rgb col = kRowColors[pad_row(n.pad)];
                uint8_t r = static_cast<uint8_t>(col.r * intensity);
                uint8_t g = static_cast<uint8_t>(col.g * intensity);
                uint8_t b = static_cast<uint8_t>(col.b * intensity);
                if (r > pad_leds_255_[n.pad][0]) pad_leds_255_[n.pad][0] = r;
                if (g > pad_leds_255_[n.pad][1]) pad_leds_255_[n.pad][1] = g;
                if (b > pad_leds_255_[n.pad][2]) pad_leds_255_[n.pad][2] = b;
            }
        }

        // Hit grade flash overrides (Green Perfect / Amber Good / Red Miss)
        for (int p = 0; p < kNumPads; ++p) {
            if (pad_flash_[p] <= 0.05f) continue;
            float f = pad_flash_[p];
            if (pad_flash_grade_[p] == HitGrade::Perfect) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(48 * f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(255 * f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(118 * f);
            } else if (pad_flash_grade_[p] == HitGrade::Good) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(255 * f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(180 * f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(30 * f);
            } else if (pad_flash_grade_[p] == HitGrade::Miss) {
                pad_leds_255_[p][0] = static_cast<uint8_t>(255 * f);
                pad_leds_255_[p][1] = static_cast<uint8_t>(40 * f);
                pad_leds_255_[p][2] = static_cast<uint8_t>(60 * f);
            }
        }
    } else if (screen_ == Screen::Results) {
        // Gentle celebratory rainbow wave across rows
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
        if (lane_flash_[i] > 0.0f) {
            lane_flash_[i] = clampf(lane_flash_[i] - dt * 5.0f, 0.0f, 1.0f);
        }
    }
    for (int i = 0; i < kNumPads; ++i) {
        if (pad_flash_[i] > 0.0f) {
            pad_flash_[i] = clampf(pad_flash_[i] - dt * 5.5f, 0.0f, 1.0f);
        }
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
