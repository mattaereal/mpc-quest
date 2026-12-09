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

// Standard Layout (Akai / Melodics): Left hand Cols 0-1 (thumbs inner!), Right hand Cols 2-3
constexpr uint8_t kStdPadFinger[kNumPads] = {
    3, 4, 5, 6, // Row 0 (P1-P4): L2(Idx) Kick, L1(Thb) Snare, R1(Thb) ClHat, R2(Idx) OpHat
    2, 3, 6, 7, // Row 1 (P5-P8): L3 808, L2 Clap, R2 AltHat, R3 Ride
    2, 3, 6, 7, // Row 2 (P9-P12): L3 LoTom, L2 Rim, R2 HiTom, R3 Perc
    2, 3, 6, 7, // Row 3 (P13-P16): L3 Dm9, L2 G13, R2 Cmaj9, R3 A7
};

// Mirrored Layout (Quest for Groove): Symmetric thumbs inner (P2=L1, P3=R1), index/middle outer/up
constexpr uint8_t kMirPadFinger[kNumPads] = {
    3, 4, 5, 6, // Row 0 (P1-P4): L2 Kick(L), L1 Snare(L), R1 Snare(R), R2 Kick(R)
    2, 3, 6, 7, // Row 1 (P5-P8): L3 Hat(L), L2 Clap, R2 Hat(R), R3 OpHat(R)
    2, 3, 6, 7, // Row 2 (P9-P12)
    2, 3, 6, 7, // Row 3 (P13-P16)
};

} // namespace

void Engine::init() {
    audio_.init();
    mem_zero(&save_, sizeof(save_));
    mem_zero(&stats_, sizeof(stats_));
    mem_zero(&seq_, sizeof(seq_));
    mem_zero(&ear_, sizeof(ear_));
    load_builtin_cartridge(cart_);
    audio_.ensure_synth_fallbacks(cart_.pads);

    screen_ = Screen::Boot;
    prev_screen_ = Screen::ModeSelect;
    active_hub_ = ChallengeHub::BeatHighway;
    layout_ = PadLayout::Standard;
    builder_strict_ = true;
    save_.builder_strict = 1;
    selected_lesson_ = 0;

    watch_mode_ = false;
    speed_idx_ = 2;
    ghost_mix_ = 0.0f;
    backing_vol_ = 0.78f;
    filter_cutoff_ = 1.0f;
    main_vol_ = 0.85f;

    shift_held_ = false;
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

    audio_.set_master_volume(main_vol_);
    audio_.set_filter(filter_cutoff_, 0.16f);
    for (int i = 0; i < cart_.lesson_count; ++i) remap_lesson_pads(cart_.lessons[i]);
    update_pad_leds();
}

void Engine::skip_boot() {
    if (screen_ == Screen::Boot) {
        boot_timer_ = kBootDuration;
        set_screen(Screen::ModeSelect);
    }
}

void Engine::set_screen(Screen next) {
    if (screen_ != next) {
        screen_ = next;
        transition_timer_ = kTransitionDuration;
        update_pad_leds();
    }
}

int Engine::physical_to_kit_slot(int physical_pad) const {
    if (physical_pad < 0 || physical_pad >= kNumPads) return 0;
    return (layout_ == PadLayout::Mirrored) ? kMirroredPhysicalToKit[physical_pad] : physical_pad;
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
        builder_strict_ = (save_.builder_strict != 0);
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

int Engine::hub_lesson_count() const {
    LessonMode want = LessonMode::BeatHighway;
    if (active_hub_ == ChallengeHub::EarDetective) want = LessonMode::EarEcho;
    else if (active_hub_ == ChallengeHub::BeatBuilder) want = LessonMode::LayerBuilder;
    else if (active_hub_ == ChallengeHub::PostureLab) return 0;

    int count = 0;
    for (int i = 0; i < cart_.lesson_count; ++i) {
        if (cart_.lessons[i].mode == want) ++count;
    }
    return count;
}

int Engine::hub_lesson_at(int list_pos) const {
    LessonMode want = LessonMode::BeatHighway;
    if (active_hub_ == ChallengeHub::EarDetective) want = LessonMode::EarEcho;
    else if (active_hub_ == ChallengeHub::BeatBuilder) want = LessonMode::LayerBuilder;
    else return -1;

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
    if (idx < 0 || idx >= cart_.lesson_count) return false;
    // Day-1 frustration-free unlock: first lesson of EVERY mode is unlocked immediately!
    LessonMode m = cart_.lessons[idx].mode;
    int prev_same_mode = -1;
    for (int i = 0; i < idx; ++i) {
        if (cart_.lessons[i].mode == m) prev_same_mode = i;
    }
    if (prev_same_mode < 0) return true;
    // Also unlock Beat Builder & Tier 1 lessons freely so beginners can explore without hitting walls!
    if (m == LessonMode::LayerBuilder || cart_.lessons[idx].tier == 1) return true;
    return save_.lessons[prev_same_mode].clears > 0;
}

void Engine::enter_hub(ChallengeHub hub) {
    active_hub_ = hub;
    if (hub == ChallengeHub::PostureLab) {
        lab_warmup_active_ = false;
        lab_beat_ = 0.0f;
        lab_last_step_ = -1;
        set_screen(Screen::PostureLab);
        return;
    }
    int first = hub_lesson_at(0);
    if (first >= 0) selected_lesson_ = first;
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
    // Ear Detective mash-spam guard: forgive first 2 stray hits, -5% per extra stray hit
    if (cart_.lessons[selected_lesson_].mode == LessonMode::EarEcho && stats_.stray_hits > 2) {
        int pen = static_cast<int>(stats_.stray_hits - 2) * 5;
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

    // Ear Detective progressive hint cap: Hint 0->S, Hint 1->A, Hint 2->B, Hint 3->C
    if (l.mode == LessonMode::EarEcho) {
        Rank cap = (ear_.hint_level == 0) ? Rank::S :
                   (ear_.hint_level == 1) ? Rank::A :
                   (ear_.hint_level == 2) ? Rank::B : Rank::C;
        if (static_cast<int>(r) > static_cast<int>(cap)) r = cap;
    }
    return r;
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
            "LOCK THE BACKBEAT SNARE (P2/P6) ON 2 & 4!",
            "FIT KICKS (P1/P5) UNDER THE CHORDS!",
            "GLUE THE GROOVE WITH HI-HATS (P3/P4)!",
        };
        return kSF[clampi(layer, 0, 3)];
    }
    static const char* kDF[4] = {
        "RECORD KICKS (P1/P5) FOR THE HEARTBEAT!",
        "ADD SNARE/CLAP (P2/P6) ON BEATS 2 & 4!",
        "ADD HI-HATS (P3/P4) FOR STEADY ENERGY!",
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
        seq_.target_mask[ly][step] |= static_cast<uint16_t>(1u << n.pad);
    }
}

bool Engine::builder_layer_recipe_complete(int layer) const {
    if (layer < 0 || layer >= kSeqLayers) return true;
    for (int s = 0; s < kSeqSteps; ++s) {
        if (seq_.target_mask[layer][s] != 0 && seq_.steps[layer][s] == 0) {
            return false;
        }
    }
    return true;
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
    seq_.phase = BuilderPhase::Recording;
    seq_.strict_mode = builder_strict_;
    seq_.last_step = -1;
    if (l.mode == LessonMode::LayerBuilder) {
        build_recipe_targets(l);
    }

    mem_zero(&ear_, sizeof(ear_));
    ear_.phase = EarPhase::Listen;
    ear_.hint_level = 0;

    song_beat_ = (l.mode == LessonMode::EarEcho) ? 0.0f : -static_cast<float>(l.count_in_beats);
    last_click_beat_ = static_cast<int>(floorf_mq(song_beat_)) - 1;
    set_screen(Screen::Playing);
}

void Engine::finish_lesson() {
    if (watch_mode_) {
        watch_mode_ = false;
        set_screen(Screen::LessonIntro);
        return;
    }

    LessonDef& l = cart_.lessons[selected_lesson_];

    if (l.mode == LessonMode::LayerBuilder) {
        uint16_t built = 0, total_rec = 0, extra = 0;
        for (int ly = 0; ly < kSeqLayers; ++ly) {
            if (seq_.layer_hits[ly] > 0) built++;
            total_rec += seq_.layer_hits[ly];
            if (seq_.strict_mode) {
                for (int s = 0; s < kSeqSteps; ++s) {
                    if (seq_.steps[ly][s] != 0 && seq_.target_mask[ly][s] == 0) extra++;
                }
            }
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
    } else {
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!l.notes[i].hit && !l.notes[i].missed) {
                l.notes[i].missed = true;
                stats_.miss_count++;
            }
        }
    }

    Rank r = current_run_rank();
    uint8_t acc = current_run_accuracy();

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
        if (!was_cleared) {
            // Check if next lesson in same mode is now unlocked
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

void Engine::handle_pad_hit_ear_detective(int physical_pad, uint8_t velocity) {
    // 50 ms same-pad bounce debounce
    if (time_sec_ - ear_.last_hit_time[physical_pad] < 0.05f) return;
    ear_.last_hit_time[physical_pad] = time_sec_;

    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    // In Listen phase: zero-pressure exploration right on top of the beat!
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
        // Track stray/wrong hits for mash-spam guard
        stats_.stray_hits++;
    }
}

void Engine::handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity) {
    // In MuteJam finale, Row 3 (Pads P9-P12 = indices 8..11) toggle Layers 1-4 Mute ON/OFF!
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
        // All other pads stay 100% live for jamming fills & chords!
        trigger_kit_slot(physical_to_kit_slot(physical_pad), velocity, 1.0f);
        pad_flash_[physical_pad] = 1.0f;
        pad_flash_grade_[physical_pad] = HitGrade::None;
        return;
    }

    int kit_slot = physical_to_kit_slot(physical_pad);
    trigger_kit_slot(kit_slot, velocity, 1.0f);
    pad_flash_[physical_pad] = 1.0f;
    pad_flash_grade_[physical_pad] = HitGrade::None;

    if (song_beat_ < -0.25f) return;

    float loop_beat = song_beat_;
    while (loop_beat < 0.0f) loop_beat += 8.0f;
    while (loop_beat >= 8.0f) loop_beat -= 8.0f;
    int step = static_cast<int>(floorf_mq(loop_beat * 4.0f + 0.5f)) % kSeqSteps;

    uint8_t ly = seq_.active_layer;

    // Strict mode 1-step magnetic snap onto adjacent unfilled recipe target!
    if (seq_.strict_mode && seq_.target_mask[ly][step] == 0) {
        int prev_s = (step + kSeqSteps - 1) % kSeqSteps;
        int next_s = (step + 1) % kSeqSteps;
        if (seq_.target_mask[ly][prev_s] != 0 && seq_.steps[ly][prev_s] == 0) {
            step = prev_s;
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "SNAP!");
            seq_.feedback_timer = 0.65f;
        } else if (seq_.target_mask[ly][next_s] != 0 && seq_.steps[ly][next_s] == 0) {
            step = next_s;
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "SNAP!");
            seq_.feedback_timer = 0.65f;
        }
    }

    uint16_t bit = static_cast<uint16_t>(1u << kit_slot);
    if ((seq_.steps[ly][step] & bit) == 0) {
        seq_.steps[ly][step] |= bit;
        seq_.layer_hits[ly]++;
        save_.total_hits++;
        stats_.score += 50;
        if (seq_.undo_len[ly] < kUndoCap) {
            seq_.undo[ly][seq_.undo_len[ly]++] = {static_cast<uint8_t>(step), static_cast<uint8_t>(kit_slot)};
        }
    }
}

void Engine::on_pad(int pad, uint8_t velocity, bool pressed) {
    if (pad < 0 || pad >= kNumPads || !pressed) return;
    if (velocity == 0) velocity = 100;

    // Instant boot skip on any pad hit!
    if (screen_ == Screen::Boot) {
        skip_boot();
        return;
    }

    // SHIFT + Pad 1 opens Power/System menu
    if (shift_held_ && pad == 0) {
        if (screen_ != Screen::PowerMenu) {
            prev_screen_ = screen_;
            set_screen(Screen::PowerMenu);
            audio_.trigger_click(true, 0.3f);
        }
        return;
    }

    switch (screen_) {
        case Screen::ModeSelect:
            if (pad < 4) {
                enter_hub(static_cast<ChallengeHub>(pad));
                audio_.trigger_click(true, 0.35f);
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
            trigger_kit_slot(physical_to_kit_slot(pad), velocity, 1.0f);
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
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (m == LessonMode::EarEcho) handle_pad_hit_ear_detective(pad, velocity);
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
        case Screen::PowerMenu:
            set_screen(prev_screen_);
            break;

        case Screen::Boot:
            break;
    }
    update_pad_leds();
}

void Engine::on_button(Button btn, bool pressed) {
    if (btn == Button::Shift) {
        shift_held_ = pressed;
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
                // Short B2 release -> UNDO LAST hit!
                uint8_t ly = seq_.active_layer;
                if (seq_.undo_len[ly] > 0) {
                    UndoEntry u = seq_.undo[ly][--seq_.undo_len[ly]];
                    seq_.steps[ly][u.step] &= static_cast<uint16_t>(~(1u << u.slot));
                    if (seq_.layer_hits[ly] > 0) seq_.layer_hits[ly]--;
                    str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "UNDO LAST");
                    seq_.feedback_timer = 0.6f;
                    audio_.trigger_click(false, 0.3f);
                }
            }
            return;
        }
        b2_held_ = true;
        b2_hold_time_ = 0.0f;
    }

    if (!pressed) return;

    if (screen_ == Screen::Boot) {
        skip_boot();
        return;
    }

    // Physical Power button or SHIFT+STOP opens the Power/System Menu
    if (btn == Button::Power || (shift_held_ && (btn == Button::Stop || btn == Button::WheelPush))) {
        if (screen_ == Screen::PowerMenu) {
            exit_action_ = ExitAction::ReturnToSelector;
        } else {
            prev_screen_ = screen_;
            set_screen(Screen::PowerMenu);
            audio_.trigger_click(true, 0.35f);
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
        case Screen::ModeSelect:
            if (btn == Button::B1) {
                prev_screen_ = Screen::ModeSelect;
                set_screen(Screen::HelpOverlay);
            } else if (btn == Button::B2) {
                toggle_layout();
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                enter_hub(active_hub_);
                audio_.trigger_click(true, 0.35f);
            }
            break;

        case Screen::CampaignMap:
            if (btn == Button::B1 || btn == Button::Stop) {
                set_screen(Screen::ModeSelect);
            } else if (btn == Button::B2) {
                toggle_layout();
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                if (is_lesson_unlocked(selected_lesson_)) {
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
            LessonMode m = cart_.lessons[selected_lesson_].mode;
            if (btn == Button::B1 || btn == Button::Stop) {
                if (m == LessonMode::LayerBuilder && seq_.phase == BuilderPhase::MuteJam && btn == Button::B1) {
                    seq_.phase = BuilderPhase::Recording;
                    audio_.trigger_click(false, 0.3f);
                } else {
                    set_screen(Screen::CampaignMap);
                }
            } else if (m == LessonMode::LayerBuilder) {
                if (seq_.phase == BuilderPhase::MuteJam) {
                    if (btn == Button::B2) {
                        for (int ly = 0; ly < kSeqLayers; ++ly) seq_.layer_muted[ly] = false;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "ALL LAYERS ON");
                        seq_.feedback_timer = 0.7f;
                        audio_.trigger_click(true, 0.35f);
                    } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                        finish_lesson();
                    }
                } else {
                    if (btn == Button::Erase) {
                        uint8_t ly = seq_.active_layer;
                        for (int s = 0; s < kSeqSteps; ++s) seq_.steps[ly][s] = 0;
                        seq_.layer_hits[ly] = 0;
                        seq_.undo_len[ly] = 0;
                        str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "LAYER CLEARED");
                        seq_.feedback_timer = 0.7f;
                        audio_.trigger_click(false, 0.35f);
                    } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                        if (seq_.strict_mode && !builder_layer_recipe_complete(seq_.active_layer)) {
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "FILL DOTTED STEPS!");
                            seq_.feedback_timer = 1.0f;
                            audio_.trigger_click(false, 0.4f);
                        } else if (seq_.active_layer + 1 < kSeqLayers) {
                            seq_.active_layer++;
                            audio_.trigger_click(true, 0.4f);
                        } else {
                            seq_.phase = BuilderPhase::MuteJam;
                            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "P9-P12 MUTE LAYERS!");
                            seq_.feedback_timer = 1.4f;
                            audio_.trigger_click(true, 0.45f);
                        }
                    }
                }
            } else if (m == LessonMode::EarEcho) {
                if (ear_.phase == EarPhase::Listen) {
                    if (btn == Button::B2) {
                        // Non-destructive progressive Hint Ladder (does NOT reset song_beat_!)
                        if (ear_.hint_level < 3) ear_.hint_level++;
                        audio_.trigger_click(true, 0.3f);
                    } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                        // Start ProveIt with fresh 4-beat count-in!
                        LessonDef& l = cart_.lessons[selected_lesson_];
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
                        // Lifeline: return cleanly to Listen while preserving hint level!
                        ear_.phase = EarPhase::Listen;
                        song_beat_ = 0.0f;
                        last_click_beat_ = -1;
                        LessonDef& l = cart_.lessons[selected_lesson_];
                        for (uint16_t i = 0; i < l.note_count; ++i) l.notes[i].ghost_played = false;
                    } else if (btn == Button::B3 || btn == Button::Play) {
                        // Restart ProveIt attempt cleanly
                        LessonDef& l = cart_.lessons[selected_lesson_];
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
            } else {
                if (btn == Button::B2) start_lesson(selected_lesson_, !watch_mode_);
                else if (btn == Button::B3 || btn == Button::Play) start_lesson(selected_lesson_, watch_mode_);
            }
            break;
        }

        case Screen::Results:
            if (btn == Button::B1 || btn == Button::Stop) {
                set_screen(Screen::CampaignMap);
            } else if (btn == Button::B2) {
                start_lesson(selected_lesson_, false);
            } else if (btn == Button::B3 || btn == Button::Play || btn == Button::WheelPush) {
                // Advance to next lesson in current hub if available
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

        case Screen::HelpOverlay:
            if (btn == Button::B1 || btn == Button::B3 || btn == Button::Stop || btn == Button::WheelPush) {
                set_screen(prev_screen_);
            } else if (btn == Button::B2) {
                toggle_layout();
            }
            break;

        case Screen::PowerMenu:
            if (btn == Button::B1) exit_action_ = ExitAction::ReturnToSelector;
            else if (btn == Button::B2) exit_action_ = ExitAction::Reboot;
            else if (btn == Button::B3) exit_action_ = ExitAction::PowerOff;
            else if (btn == Button::Stop) set_screen(prev_screen_);
            break;

        case Screen::Boot:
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
    if (screen_ == Screen::ModeSelect) {
        int cur = static_cast<int>(active_hub_);
        int next = clampi(cur + (delta > 0 ? 1 : -1), 0, static_cast<int>(ChallengeHub::Count) - 1);
        if (next != cur) {
            active_hub_ = static_cast<ChallengeHub>(next);
            audio_.trigger_click(false, 0.22f);
            update_pad_leds();
        }
    } else if (screen_ == Screen::CampaignMap) {
        int cnt = hub_lesson_count();
        int pos = 0;
        for (int i = 0; i < cnt; ++i) {
            if (hub_lesson_at(i) == selected_lesson_) { pos = i; break; }
        }
        int next_pos = clampi(pos + (delta > 0 ? 1 : -1), 0, cnt - 1);
        int next_idx = hub_lesson_at(next_pos);
        if (next_idx >= 0 && next_idx != selected_lesson_) {
            selected_lesson_ = next_idx;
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
        // Seamless continuous 2-bar loop!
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
        // ProveIt phase: 4-beat count-in, then 2-bar solo graded run!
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
    float eff_bpm = l.bpm * speed_scale();
    float beats_per_sec = eff_bpm / 60.0f;

    // Hold B2 > 0.6s clears active layer
    if (b2_held_ && seq_.phase == BuilderPhase::Recording) {
        b2_hold_time_ += dt;
        if (b2_hold_time_ >= 0.6f) {
            b2_held_ = false;
            b2_hold_time_ = 0.0f;
            uint8_t ly = seq_.active_layer;
            for (int s = 0; s < kSeqSteps; ++s) seq_.steps[ly][s] = 0;
            seq_.layer_hits[ly] = 0;
            seq_.undo_len[ly] = 0;
            str_copy(seq_.feedback_msg, sizeof(seq_.feedback_msg), "LAYER CLEARED");
            seq_.feedback_timer = 0.8f;
            audio_.trigger_click(false, 0.38f);
        }
    }
    if (seq_.feedback_timer > 0.0f) {
        seq_.feedback_timer = clampf(seq_.feedback_timer - dt, 0.0f, 2.0f);
    }

    float prev_beat = song_beat_;
    song_beat_ += dt * beats_per_sec;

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
        audio_.trigger_click(accent, song_beat_ < 0.0f ? 0.48f : (accent ? 0.20f : 0.10f));
    }

    if (song_beat_ >= 0.0f) {
        int cur_step = static_cast<int>(floorf_mq(song_beat_ * 4.0f)) % kSeqSteps;
        if (cur_step != seq_.last_step) {
            seq_.last_step = cur_step;
            for (int ly = 0; ly < kSeqLayers; ++ly) {
                if (seq_.layer_muted[ly]) continue;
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

void Engine::update_posture_lab(float dt) {
    if (!lab_warmup_active_) return;
    // Gentle 74 BPM alternating warmup drill demonstrating exact piano finger stance!
    lab_beat_ += dt * (74.0f / 60.0f);
    if (lab_beat_ >= 4.0f) {
        lab_beat_ -= 4.0f;
        lab_last_step_ = -1;
    }
    int step = static_cast<int>(floorf_mq(lab_beat_ * 2.0f)) % 8; // 8th notes
    if (step != lab_last_step_) {
        lab_last_step_ = step;
        // Standard: P1(L2) Kick -> P3(R1) Hat -> P2(L1) Snare -> P3(R1) Hat -> P1 -> P3 -> P2 -> P4(R2) OpHat
        // Mirrored: P1(L2) Kick -> P7(R2) Hat -> P2(L1) Snare -> P5(L3) Hat -> P4(R2) Kick -> P7 -> P3(R1) Snare -> P8(R3) OpHat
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
    else update_playing_highway(dt);
}

void Engine::update_pad_leds() {
    for (int p = 0; p < kNumPads; ++p) {
        pad_leds_255_[p][0] = 0;
        pad_leds_255_[p][1] = 0;
        pad_leds_255_[p][2] = 0;
    }

    if (screen_ == Screen::Boot) {
        // Sparse 4-row crimson/cyan sweep (4 discrete steps, friendly to UART MIDI)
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

    if (screen_ == Screen::ModeSelect) {
        // Pads 1-4 light up for the 4 Challenge Hub cards
        for (int p = 0; p < 4; ++p) {
            Rgb col = kRowColors[p];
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
            Rgb col = kRowColors[pad_row(pos)];
            float scale = !unlocked ? 0.25f : (save_.lessons[lidx].best_rank == Rank::S ? 0.85f : 0.55f);
            if (!unlocked) col = {40, 40, 50};
            else if (save_.lessons[lidx].best_rank == Rank::S) col = {255, 214, 64};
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
        uint16_t mask = (l.mode == LessonMode::EarEcho) ? 0x000Fu : lesson_physical_mask(l);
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
            // Hint 0 = completely blind (pads dark until tapped); Hint >= 1 reveals active pads!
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
        } else if (l.mode == LessonMode::LayerBuilder && seq_.phase == BuilderPhase::MuteJam) {
            // Row 3 (P9-P12 = 8..11) are live Layer Mute toggles!
            for (int ly = 0; ly < 4; ++ly) {
                int p = 8 + ly;
                Rgb col = kRowColors[ly];
                float sc = seq_.layer_muted[ly] ? 0.10f : 0.90f;
                pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * sc);
                pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * sc);
                pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * sc);
            }
            for (int p = 0; p < kNumPads; ++p) {
                if (p >= 8 && p <= 11) continue;
                if (mask & (1u << p)) {
                    Rgb col = kRowColors[pad_row(p)];
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * 0.18f);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * 0.18f);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * 0.18f);
                }
            }
        } else {
            for (int p = 0; p < kNumPads; ++p) {
                if (mask & (1u << p)) {
                    Rgb col = kRowColors[pad_row(p)];
                    float base = 0.16f;
                    if (l.mode == LessonMode::LayerBuilder) {
                        int ks = physical_to_kit_slot(p);
                        bool in_ly = (kit_slot_to_builder_layer(l.sample_first, ks) == seq_.active_layer);
                        base = in_ly ? 0.55f : 0.10f;
                    }
                    pad_leds_255_[p][0] = static_cast<uint8_t>(col.r * base);
                    pad_leds_255_[p][1] = static_cast<uint8_t>(col.g * base);
                    pad_leds_255_[p][2] = static_cast<uint8_t>(col.b * base);
                }
            }
        }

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

        // Hit flashes: true row color bright white-tinted pulse; ONLY Miss flashes Red!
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

    if (transition_timer_ > 0.0f) {
        transition_timer_ = clampf(transition_timer_ - dt, 0.0f, kTransitionDuration);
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
        update_playing(dt);
    } else if (screen_ == Screen::PostureLab) {
        update_posture_lab(dt);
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
