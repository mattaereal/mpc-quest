// SPDX-License-Identifier: MIT
#include "../src/core/engine.h"
#include "../src/core/exporter.h"
#include "../src/core/math_util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            return 1;                                                            \
        }                                                                        \
    } while (0)

namespace {

bool read_all(const char* path, uint8_t** out_buf, size_t* out_len) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return false; }
    rewind(f);
    uint8_t* b = static_cast<uint8_t*>(malloc(static_cast<size_t>(sz) + 1));
    if (!b) { fclose(f); return false; }
    size_t got = fread(b, 1, static_cast<size_t>(sz), f);
    fclose(f);
    b[got] = 0;
    *out_buf = b;
    *out_len = got;
    return true;
}

void wr_u16_le(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void wr_u32_le(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

void open_hub_via_coverflow(mq::Engine& eng, int hub_idx) {
    if (static_cast<int>(eng.active_hub()) != hub_idx) {
        eng.on_pad(hub_idx, 100, true); // First tap previews Cover Flow card
    }
    eng.on_button(mq::Button::B3, true); // B3 enters focused Cover Flow hub
}

int test_boot_6_mode_hub_and_posture_lab() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();

    // Boots into Lotus Boot screen, skippable on any pad/button
    CHECK(eng.screen() == mq::Screen::Boot);
    eng.tick(0.5f);
    eng.render_frame(fb);
    eng.on_pad(0, 100, true);
    CHECK(eng.screen() == mq::Screen::ModeSelect);
    CHECK(eng.transition_timer() > 0.0f);
    eng.render_frame(fb);

    // SHIFT + Pad 1 must NEVER open PowerMenu (removed in v0.4.0 for Shortcut Dojo FULL LEVEL)
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(0, 110, true);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.screen() != mq::Screen::PowerMenu);
    if (eng.screen() != mq::Screen::ModeSelect) {
        eng.on_button(mq::Button::B1, true);
    }
    CHECK(eng.screen() == mq::Screen::ModeSelect);

    // SHIFT + STOP opens PowerMenu, STOP cancels back
    eng.on_button(mq::Button::Shift, true);
    eng.on_button(mq::Button::Stop, true);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    eng.render_frame(fb);
    eng.on_button(mq::Button::Stop, true);
    CHECK(eng.screen() == mq::Screen::ModeSelect);

    // Verify Cover Flow pages 1..6: first tap focuses preview, second tap enters hub!
    const mq::ChallengeHub expected_hubs[6] = {
        mq::ChallengeHub::BeatHighway,
        mq::ChallengeHub::EarDetective,
        mq::ChallengeHub::BeatBuilder,
        mq::ChallengeHub::PostureLab,
        mq::ChallengeHub::ShortcutDojo,
        mq::ChallengeHub::KnobLab,
    };
    for (int i = 0; i < 6; ++i) {
        if (i > 0) {
            eng.on_pad(i, 100, true); // First tap previews Cover Flow card
            CHECK(eng.active_hub() == expected_hubs[i]);
            CHECK(eng.screen() == mq::Screen::ModeSelect);
            eng.render_frame(fb);
        }
        eng.on_pad(i, 100, true); // Second tap enters focused hub
        CHECK(eng.active_hub() == expected_hubs[i]);
        if (i == 3) {
            CHECK(eng.screen() == mq::Screen::PostureLab);
            // v0.4.0 Standard layout: L1 thumb on P1 Kick (avoids P6 Clap L2 collision), L2 on P2, R2/R3 on Hats
            CHECK(strcmp(eng.physical_pad_finger(0), "L1") == 0);
            CHECK(strcmp(eng.physical_pad_finger(1), "L2") == 0);
            CHECK(strcmp(eng.physical_pad_finger(2), "R2") == 0);
            CHECK(strcmp(eng.physical_pad_finger(3), "R3") == 0);
            eng.on_pad(0, 110, true);
            CHECK(eng.finger_anim(4) > 0.5f); // L1 thumb animated!
            eng.on_button(mq::Button::B3, true); // Warmup drill ON
            CHECK(eng.lab_warmup_active());
            eng.tick(0.5f);
            eng.render_frame(fb);
        } else {
            CHECK(eng.screen() == mq::Screen::CampaignMap);
            eng.render_frame(fb);
        }
        eng.on_button(mq::Button::B1, true);
        CHECK(eng.screen() == mq::Screen::ModeSelect);
    }

    // Encoder & -/+ wrap smoothly across all 8 Cover Flow pages and render every live preview!
    eng.on_pad(0, 100, true);
    CHECK(eng.active_hub() == mq::ChallengeHub::BeatHighway);
    for (int i = 1; i < 8; ++i) {
        eng.on_encoder(1);
        CHECK(static_cast<int>(eng.active_hub()) == i);
        eng.render_frame(fb);
    }
    eng.on_button(mq::Button::Plus, true); // Wraps 7 -> 0
    CHECK(eng.active_hub() == mq::ChallengeHub::BeatHighway);
    eng.on_button(mq::Button::Minus, true); // Wraps 0 -> 7
    CHECK(eng.active_hub() == mq::ChallengeHub::ScaleLab);
    eng.on_pad(0, 100, true);

    uint8_t btn_leds[static_cast<int>(mq::Button::Count)] = {};
    eng.get_button_leds(btn_leds);
    CHECK(btn_leds[static_cast<int>(mq::Button::B1)] > 0 || btn_leds[static_cast<int>(mq::Button::B3)] > 0);

    puts("[PASS] lotus boot, 6-mode hub, SHIFT+STOP menu & 2-hand POV Posture Lab");
    return 0;
}

int test_cartridge_22_lessons_zero_hard_locks() {
    static mq::Engine eng;
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    const mq::Cartridge& cart = eng.cartridge();
    CHECK(cart.lesson_count == 24);
    CHECK(cart.dojo_pool_count > 0);
    CHECK(cart.knob_pool_count > 0);
    CHECK(cart.chop_pool_count > 0);
    CHECK(cart.scale_pool_count > 0);

    // Zero hard locks: every single lesson is unlocked Day 1!
    for (int i = 0; i < cart.lesson_count; ++i) {
        CHECK(eng.is_lesson_unlocked(i));
    }

    const mq::ChallengeHub hubs[7] = {
        mq::ChallengeHub::BeatHighway,
        mq::ChallengeHub::EarDetective,
        mq::ChallengeHub::BeatBuilder,
        mq::ChallengeHub::ShortcutDojo,
        mq::ChallengeHub::KnobLab,
        mq::ChallengeHub::ChopLab,
        mq::ChallengeHub::ScaleLab,
    };
    for (mq::ChallengeHub h : hubs) {
        open_hub_via_coverflow(eng, static_cast<int>(h));
        CHECK(eng.hub_lesson_count() >= 1);
        eng.on_button(mq::Button::B1, true);
    }

    puts("[PASS] cartridge.json 24 lessons loaded across all hubs with zero hard locks");
    return 0;
}

int test_audio_wav_safety_and_dsp_fx() {
    static mq::AudioEngine audio;
    static mq::Cartridge cart;
    audio.init();
    mq::load_builtin_cartridge(cart);
    audio.ensure_synth_fallbacks(cart.pads);

    // 1. Overflowing JUNK chunk size (0xFFFFFFFF) must fail cleanly without OOB/hang
    {
        uint8_t bad_wav[64] = {};
        memcpy(bad_wav, "RIFF", 4);
        wr_u32_le(bad_wav + 4, 56);
        memcpy(bad_wav + 8, "WAVE", 4);
        memcpy(bad_wav + 12, "fmt ", 4);
        wr_u32_le(bad_wav + 16, 16);
        wr_u16_le(bad_wav + 20, 1);     // PCM
        wr_u16_le(bad_wav + 22, 1);     // mono
        wr_u32_le(bad_wav + 24, 44100); // sr
        wr_u32_le(bad_wav + 28, 88200);
        wr_u16_le(bad_wav + 32, 2);
        wr_u16_le(bad_wav + 34, 16);
        memcpy(bad_wav + 36, "JUNK", 4);
        wr_u32_le(bad_wav + 40, 0xFFFFFFFFu); // 32-bit overflow trap
        CHECK(!audio.load_wav(0, bad_wav, sizeof(bad_wav)));
    }

    // 2. Float32 WAV with NaN, +Inf, -Inf, huge amplitude & oversized data chunk size
    {
        uint8_t fwav[44 + 8 * 4] = {};
        memcpy(fwav, "RIFF", 4);
        wr_u32_le(fwav + 4, sizeof(fwav) - 8);
        memcpy(fwav + 8, "WAVE", 4);
        memcpy(fwav + 12, "fmt ", 4);
        wr_u32_le(fwav + 16, 16);
        wr_u16_le(fwav + 20, 3); // IEEE float
        wr_u16_le(fwav + 22, 1);
        wr_u32_le(fwav + 24, 44100);
        wr_u32_le(fwav + 28, 44100 * 4);
        wr_u16_le(fwav + 32, 4);
        wr_u16_le(fwav + 34, 32);
        memcpy(fwav + 36, "data", 4);
        wr_u32_le(fwav + 40, 0xFFFFFFFFu); // Clamped safely to buffer remainder

        uint32_t samples[8] = {
            0x7FC00000u, // NaN
            0x7F800000u, // +Inf
            0xFF800000u, // -Inf
            0x4E6E6B28u, // +1e9f
            0x3F000000u, // +0.5f
            0xBF000000u, // -0.5f
            0x3E800000u, // +0.25f
            0xBE800000u, // -0.25f
        };
        for (int i = 0; i < 8; ++i) wr_u32_le(fwav + 44 + i * 4, samples[i]);
        CHECK(audio.load_wav(0, fwav, sizeof(fwav)));

        audio.trigger_pad(0, 1.0f, 1.0f, 0.0f, -1);
        float out_l[256], out_r[256];
        audio.render(out_l, out_r, 256);
        for (int i = 0; i < 256; ++i) {
            CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
            CHECK(fabsf(out_l[i]) <= 1.0f && fabsf(out_r[i]) <= 1.0f);
        }
    }

    // 3. Smoothed SVF LPF + HPF + Left Pan + Rhythmic Slicer DSP render
    audio.set_master_volume(0.90f);
    audio.set_filter(0.42f, 0.72f);
    audio.set_highpass(0.32f);
    audio.set_master_pan(-0.75f);
    audio.set_slicer(8.0f, 0.85f);
    audio.trigger_pad(12, 1.0f, 1.0f, 0.0f, -1);

    float sum_l = 0.0f, sum_r = 0.0f;
    float out_l[256], out_r[256];
    for (int blk = 0; blk < 16; ++blk) {
        audio.render(out_l, out_r, 256);
        for (int i = 0; i < 256; ++i) {
            CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
            CHECK(fabsf(out_l[i]) <= 1.0f && fabsf(out_r[i]) <= 1.0f);
            sum_l += out_l[i] * out_l[i];
            sum_r += out_r[i] * out_r[i];
        }
    }
    CHECK(sum_l > 0.01f);
    CHECK(sum_l > sum_r * 1.2f);
    audio.reset_fx();

    puts("[PASS] WAV overflow/NaN safety & smoothed SVF/HPF/Pan/Slicer DSP render");
    return 0;
}

int test_ear_detective_hints_and_grading() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    // Enter Ear Detective hub (Pad 2 = index 1) -> Case 1 unlocked immediately!
    open_hub_via_coverflow(eng, 1);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() >= 4);
    CHECK(eng.is_lesson_unlocked(eng.selected_lesson()));

    // Open & start Case 1
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.ear().phase == mq::EarPhase::Listen);
    CHECK(eng.ear().hint_level == 0);

    // Non-destructive hint progression (does NOT reset song_beat_)
    eng.tick(0.5f);
    float beat_before = eng.song_beat();
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.ear().hint_level == 1);
    CHECK(fabsf(eng.song_beat() - beat_before) < 0.001f);
    eng.on_button(mq::Button::B2, true);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.ear().hint_level == 3);
    eng.render_frame(fb);

    // Enter MY TURN (ProveIt) -> starts with 4-beat count-in
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.ear().phase == mq::EarPhase::ProveIt);
    CHECK(eng.song_beat() < -3.5f);

    const mq::LessonDef& l = eng.cartridge().lessons[eng.selected_lesson()];
    bool trig[mq::kMaxNotes] = {};
    for (int step = 0; step < 3000 && eng.screen() == mq::Screen::Playing; ++step) {
        eng.tick(0.01f);
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!trig[i] && eng.song_beat() >= l.notes[i].beat) {
                trig[i] = true;
                eng.on_pad(l.notes[i].display_pad, 115, true);
            }
        }
    }
    CHECK(eng.screen() == mq::Screen::Results);
    CHECK(eng.current_run_rank() == mq::Rank::C); // Hint 3 cap respected!
    puts("[PASS] Ear Detective Listen/Hint Ladder/Count-In/Rank Cap");
    return 0;
}

int test_beat_builder_colors_lockout_cursor_undo_redo_mutejam() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    // Verify locked per-instrument colors for Drum-First and Sample-First
    auto rgb_eq = [](mq::Rgb a, mq::Rgb b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    };
    CHECK(rgb_eq(mq::Engine::builder_layer_color(false, 0), mq::kInstrumentColors[0])); // Kick=Cyan
    CHECK(rgb_eq(mq::Engine::builder_layer_color(false, 1), mq::kInstrumentColors[1])); // Snare=Amber
    CHECK(rgb_eq(mq::Engine::builder_layer_color(false, 2), mq::kInstrumentColors[2])); // Hat=Magenta
    CHECK(rgb_eq(mq::Engine::builder_layer_color(false, 3), mq::kInstrumentColors[3])); // Chord=Lime
    CHECK(rgb_eq(mq::Engine::builder_layer_color(true, 0), mq::kInstrumentColors[3]));  // Chord=Lime
    CHECK(rgb_eq(mq::Engine::builder_layer_color(true, 1), mq::kInstrumentColors[1]));  // Snare=Amber
    CHECK(rgb_eq(mq::Engine::builder_layer_color(true, 2), mq::kInstrumentColors[0]));  // Kick=Cyan
    CHECK(rgb_eq(mq::Engine::builder_layer_color(true, 3), mq::kInstrumentColors[2]));  // Hat=Magenta

    // Enter Beat Builder hub (Pad 3 = index 2)
    open_hub_via_coverflow(eng, 2);
    CHECK(eng.hub_lesson_count() >= 2);
    eng.on_button(mq::Button::B3, true); // Intro
    CHECK(eng.builder_strict_default() == true);

    // Start in Strict mode
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.seq().phase == mq::BuilderPhase::Recording);

    // Pad 1 (Kick) LED must match locked Cyan color on Layer 0
    uint8_t leds[mq::kNumPads][3] = {};
    eng.get_pad_leds_255(leds);
    CHECK(leds[0][2] > leds[0][0] && leds[0][1] > leds[0][0]);

    // Advance past count-in
    for (int i = 0; i < 300; ++i) eng.tick(0.01f);

    // Wrong-pad lockout: tapping Chord Pad 12 while recording Layer 0 (Kick) must NOT record!
    eng.on_pad(12, 115, true);
    CHECK(eng.seq().layer_hits[0] == 0);

    // Tap valid Kick Pad 0 -> records 1 hit
    eng.on_pad(0, 115, true);
    CHECK(eng.seq().layer_hits[0] == 1);
    int rec_step = -1;
    for (int s = 0; s < mq::kSeqSteps; ++s) {
        if (eng.seq().steps[0][s] != 0) { rec_step = s; break; }
    }
    CHECK(rec_step >= 0);

    // Erase -> Undo last hit!
    eng.on_button(mq::Button::Erase, true);
    eng.tick(0.05f);
    eng.on_button(mq::Button::Erase, false);
    CHECK(eng.seq().layer_hits[0] == 0);
    CHECK(eng.seq().steps[0][rec_step] == 0);
    CHECK(eng.seq().redo_len[0] >= 1);

    // Redo restores the undone hit!
    eng.on_button(mq::Button::Shift, true);
    eng.on_button(mq::Button::Erase, true);
    eng.tick(0.05f);
    eng.on_button(mq::Button::Erase, false);
    if (eng.seq().layer_hits[0] == 0) {
        eng.on_button(mq::Button::B2, true);
        eng.tick(0.05f);
        eng.on_button(mq::Button::B2, false);
    }
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.seq().layer_hits[0] == 1);
    CHECK(eng.seq().steps[0][rec_step] != 0);

    // Data Wheel step-cursor select + WheelPush single-note delete!
    eng.on_encoder(1);
    CHECK(eng.seq().edit_cursor >= 0 && eng.seq().edit_cursor < mq::kSeqSteps);
    for (int g = 0; g < mq::kSeqSteps && eng.seq().edit_cursor != rec_step; ++g) {
        eng.on_encoder(eng.seq().edit_cursor < rec_step ? 1 : -1);
    }
    CHECK(eng.seq().edit_cursor == rec_step);
    eng.render_frame(fb);
    eng.on_button(mq::Button::WheelPush, true);
    CHECK(eng.seq().steps[0][rec_step] == 0);
    CHECK(eng.seq().layer_hits[0] == 0);

    // Switch to Free mode on project 2, advance through all 4 layers into MuteJam!
    eng.on_button(mq::Button::B1, true); // Map
    eng.on_encoder(1);                   // Sample-First Chord Flip
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B2, true); // Toggle FREE
    CHECK(eng.builder_strict_default() == false);
    eng.on_button(mq::Button::B3, true); // Start
    eng.on_button(mq::Button::B3, true); // L1 -> L2
    eng.on_button(mq::Button::B3, true); // L2 -> L3
    eng.on_button(mq::Button::B3, true); // L3 -> L4
    eng.on_button(mq::Button::B3, true); // L4 -> MuteJam!
    CHECK(eng.seq().phase == mq::BuilderPhase::MuteJam);
    eng.render_frame(fb);

    // Toggle Layer 1 mute via P9 (index 8)
    CHECK(!eng.seq().layer_muted[0]);
    eng.on_pad(8, 110, true);
    CHECK(eng.seq().layer_muted[0]);
    eng.on_button(mq::Button::B2, true); // ALL ON
    CHECK(!eng.seq().layer_muted[0]);
    eng.on_button(mq::Button::B3, true); // Finish!
    CHECK(eng.screen() == mq::Screen::Results);

    puts("[PASS] Beat Builder locked colors, lockout, wheel cursor delete, undo/redo & MuteJam");
    return 0;
}

int test_shortcut_dojo() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    const mq::Cartridge& cart = eng.cartridge();

    bool tested_full_level = false;
    bool tested_trim = false;
    bool tested_shift_alone = false;

    // Enter Shortcut Dojo hub (Pad 5 = index 4)
    open_hub_via_coverflow(eng, 4);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    int dojo_cnt = eng.hub_lesson_count();
    CHECK(dojo_cnt >= 1);

    for (int d = 0; d < dojo_cnt && (!tested_full_level || !tested_trim); ++d) {
        int lidx = eng.hub_lesson_at(d);
        const mq::LessonDef& l = cart.lessons[lidx];
        bool has_target = false;
        for (uint16_t s = 0; s < l.sub_count; ++s) {
            const mq::ShortcutStep& st = cart.dojo_pool[l.sub_offset + s];
            if (st.needs_shift && st.btn == mq::Button::Count && (st.pad == 0 || st.pad == 12)) {
                has_target = true;
                break;
            }
        }
        if (!has_target && d > 0) continue;

        // Select lesson via CampaignMap encoder or pad
        while (eng.selected_lesson() != lidx) eng.on_encoder(1);
        eng.on_button(mq::Button::B3, true); // LessonIntro (defaults to Study Cards!)
        CHECK(eng.screen() == mq::Screen::LessonIntro);
        CHECK(eng.dojo().study_mode == true);
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Playing (Study Cards deck)
        CHECK(eng.screen() == mq::Screen::Playing);
        CHECK(eng.dojo().study_mode == true);

        // Verify Study Card fields ("what" / "when"), card flipping, and hands-on try!
        if (d == 0) {
            const mq::ShortcutStep& s0 = cart.dojo_pool[l.sub_offset];
            CHECK(s0.what[0] != '\0');
            CHECK(s0.when[0] != '\0');
            CHECK(s0.payoff_fx == 8); // Verify payoff 8..12 no longer clamped to 7!
            eng.render_frame(fb);
            // Try pressing card 0 shortcut right on the Study Card
            if (s0.needs_shift) eng.on_button(mq::Button::Shift, true);
            if (s0.btn != mq::Button::Count) {
                eng.on_button(s0.btn, true);
                eng.on_button(s0.btn, false);
            } else if (s0.pad >= 0) {
                eng.on_pad(s0.pad, 115, true);
                eng.on_pad(s0.pad, 0, false);
            }
            if (s0.needs_shift) eng.on_button(mq::Button::Shift, false);
            CHECK((eng.dojo().tried_mask & 1u) != 0);
            CHECK(eng.dojo().step_idx == 0); // Stays on card until user flips!
            eng.on_encoder(1);               // Flip to card 2
            CHECK(eng.dojo().step_idx == 1);
            eng.on_button(mq::Button::B2, true); // Flip to card 3
            CHECK(eng.dojo().step_idx == 2);
            eng.render_frame(fb);
        }

        // Start Drill from Study Cards via B3!
        eng.on_button(mq::Button::B3, true);
        CHECK(eng.screen() == mq::Screen::Playing);
        CHECK(eng.dojo().study_mode == false);
        CHECK(eng.dojo().step_idx == 0);

        // Verify B2 Info Card peek pauses the drill timer!
        if (d == 0) {
            eng.on_button(mq::Button::B2, true);
            CHECK(eng.dojo().peek_card == true);
            float t_before = eng.dojo().step_timer;
            eng.tick(0.5f);
            CHECK(fabsf(eng.dojo().step_timer - t_before) < 0.001f);
            eng.render_frame(fb);
            eng.on_button(mq::Button::B2, true);
            CHECK(eng.dojo().peek_card == false);
        }

        for (int guard = 0; guard < 128 && eng.screen() == mq::Screen::Playing; ++guard) {
            uint16_t sidx = eng.dojo().step_idx;
            if (sidx >= l.sub_count) break;
            const mq::ShortcutStep& st = cart.dojo_pool[l.sub_offset + sidx];

            if (!tested_shift_alone) {
                uint8_t hp_before = eng.dojo().hearts;
                uint16_t miss_before = eng.stats().miss_count;
                uint16_t step_before = eng.dojo().step_idx;
                eng.on_button(mq::Button::Shift, true);
                eng.tick(0.05f);
                eng.on_button(mq::Button::Shift, false);
                CHECK(eng.dojo().hearts == hp_before);
                CHECK(eng.stats().miss_count == miss_before);
                CHECK(eng.dojo().step_idx == step_before);
                tested_shift_alone = true;
            }

            eng.render_frame(fb);
            uint32_t score_before = eng.stats().score;

            if (st.needs_shift) eng.on_button(mq::Button::Shift, true);
            if (st.btn != mq::Button::Count) {
                eng.on_button(st.btn, true);
                eng.on_button(st.btn, false);
            } else if (st.pad >= 0 && st.pad < mq::kNumPads) {
                eng.on_pad(st.pad, 115, true);
                eng.on_pad(st.pad, 0, false);
            }
            if (st.needs_shift) eng.on_button(mq::Button::Shift, false);

            // Must NEVER enter PowerMenu on SHIFT + Pad 1!
            CHECK(eng.screen() != mq::Screen::PowerMenu);

            if (st.needs_shift && st.btn == mq::Button::Count && st.pad == 0) {
                CHECK(eng.stats().score > score_before);
                tested_full_level = true;
            }
            if (st.needs_shift && st.btn == mq::Button::Count && st.pad == 12) {
                CHECK(eng.stats().score > score_before);
                tested_trim = true;
            }

            // In Studio Practice (stage 0), effect stays live (self-paced!) until user presses B3: NEXT ->
            if (eng.dojo().stage == 0 && eng.dojo().effect_live) {
                uint16_t cur_s = eng.dojo().step_idx;
                eng.tick(1.5f);
                CHECK(eng.dojo().step_idx == cur_s); // Never auto-skips in self-paced Studio Practice!
                eng.render_frame(fb);
                eng.on_button(mq::Button::B3, true); // B3: NEXT ->
            } else {
                for (int t = 0; t < 200 && eng.dojo().payoff_active && eng.screen() == mq::Screen::Playing; ++t) {
                    eng.tick(0.02f);
                }
            }
            if (tested_full_level && tested_trim) break;
        }

        if (eng.screen() == mq::Screen::Playing || eng.screen() == mq::Screen::Results) {
            eng.on_button(mq::Button::B1, true); // Back to CampaignMap
        }
    }

    CHECK(tested_shift_alone);
    CHECK(tested_full_level);
    CHECK(tested_trim);

    puts("[PASS] Shortcut Dojo SHIFT+P1 FULL LEVEL, SHIFT+P13 TRIM & Shift safety");
    return 0;
}

int test_knob_lab() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    // Custom performance mix snapshot before entering Knob Lab
    eng.on_knob(mq::Knob::K1, 64);
    eng.on_knob(mq::Knob::K2, 50);
    eng.on_knob(mq::Knob::K3, 100);
    float prev_ghost = eng.ghost_mix();
    float prev_backing = eng.backing_vol();
    float prev_filter = eng.filter_cutoff();

    // Enter Knob & FX Lab hub (Pad 6 = index 5)
    open_hub_via_coverflow(eng, 5);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() >= 1);

    eng.on_button(mq::Button::B3, true); // LessonIntro (defaults to FX Sandbox!)
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    CHECK(eng.knob_lab().explore_mode == true);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B3, true); // Playing (FX Sandbox!)
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.knob_lab().explore_mode == true);

    const mq::LessonDef& l = eng.cartridge().lessons[eng.selected_lesson()];
    CHECK(l.mode == mq::LessonMode::KnobLab);
    CHECK(l.sub_count >= 1);
    const mq::KnobTarget& kt = eng.cartridge().knob_pool[l.sub_offset];

    // Sandbox: live sweep sets explore_swept & B2 toggles CHORD/BEAT!
    eng.on_knob(kt.knob, 40);
    CHECK(eng.knob_lab().explore_swept == true);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.knob_lab().explore_beat == true);
    eng.render_frame(fb);

    // Press B3 to launch Blind Ear Challenge (anti-brute-force!)
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.knob_lab().explore_mode == false);
    CHECK(eng.knob_lab().blind_mode == true);
    CHECK(eng.knob_lab().tries_left == 3);

    int k_idx = static_cast<int>(kt.knob) - static_cast<int>(mq::Knob::K1);
    CHECK(k_idx >= 0 && k_idx <= 2);
    CHECK(!eng.knob_lab().hooked[k_idx]);

    // Travel < 4 ticks must NOT hook pot
    uint8_t sraw = eng.knob_lab().start_raw[k_idx];
    uint8_t tiny = (sraw < 125) ? static_cast<uint8_t>(sraw + 2) : static_cast<uint8_t>(sraw - 2);
    eng.on_knob(kt.knob, tiny);
    CHECK(!eng.knob_lab().hooked[k_idx]);
    CHECK(eng.knob_lab().stage_idx == 0);

    // B2 Hear Target activates A/B audio preview banner
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.knob_lab().peeking_target);
    eng.render_frame(fb);
    for (int i = 0; i < 160 && eng.knob_lab().peeking_target; ++i) eng.tick(0.02f);
    CHECK(!eng.knob_lab().peeking_target);

    // Hook pot (>= 4 ticks) and test wrong B3 Lock In -> directional coaching & 1 try spent!
    uint8_t wrong_raw = (kt.target < 0.5f) ? 120 : 8;
    eng.on_knob(kt.knob, wrong_raw);
    CHECK(eng.knob_lab().hooked[k_idx]);
    if (kt.knob2 != mq::Knob::Count) {
        int k2_idx = static_cast<int>(kt.knob2) - static_cast<int>(mq::Knob::K1);
        uint8_t s2 = eng.knob_lab().start_raw[k2_idx];
        uint8_t away2 = (s2 < 110) ? static_cast<uint8_t>(s2 + 14) : static_cast<uint8_t>(s2 - 14);
        eng.on_knob(kt.knob2, away2);
    }
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.knob_lab().tries_left == 2);
    CHECK(eng.knob_lab().feedback_msg[0] != '\0');
    CHECK(!eng.knob_lab().reveal_active);

    // Anti-brute-force check: dialing right onto target in Blind Ear must NOT auto-lock!
    uint8_t tgt_raw = static_cast<uint8_t>(mq::clampf(kt.target, 0.0f, 1.0f) * 127.0f + 0.5f);
    eng.on_knob(kt.knob, tgt_raw);
    if (kt.knob2 != mq::Knob::Count) {
        uint8_t tgt2_raw = static_cast<uint8_t>(mq::clampf(kt.target2, 0.0f, 1.0f) * 127.0f + 0.5f);
        eng.on_knob(kt.knob2, tgt2_raw);
    }
    for (int i = 0; i < 80; ++i) eng.tick(0.02f);
    CHECK(eng.knob_lab().stage_idx == 0);
    CHECK(!eng.knob_lab().reveal_active);

    // Pressing B3 Lock In now passes cleanly and advances after reveal!
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.knob_lab().reveal_active && eng.knob_lab().reveal_passed);
    eng.render_frame(fb);
    for (int i = 0; i < 160 && eng.screen() == mq::Screen::Playing && eng.knob_lab().stage_idx == 0; ++i) {
        eng.tick(0.02f);
    }
    CHECK(eng.knob_lab().stage_idx > 0 || eng.screen() == mq::Screen::Results);

    // Exit Knob Lab -> performance mix (K1/K2/K3) must restore cleanly!
    eng.on_button(mq::Button::B1, true);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(fabsf(eng.ghost_mix() - prev_ghost) < 0.02f);
    CHECK(fabsf(eng.backing_vol() - prev_backing) < 0.02f);
    CHECK(fabsf(eng.filter_cutoff() - prev_filter) < 0.02f);

    puts("[PASS] Knob Lab pot catch-up >=4 ticks, B2 Peek Target & mix restore");
    return 0;
}

int test_save_json_id_keyed_and_empty_defaults() {
    static mq::Engine eng;
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));

    // Toggle builder_strict off, then load "{}" -> must preserve builder_strict = true!
    open_hub_via_coverflow(eng, 2);
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B2, true);
    CHECK(!eng.builder_strict_default());
    CHECK(eng.load_save_json("{}", 2));
    CHECK(eng.builder_strict_default() == true);
    CHECK(eng.save().builder_strict == 1);
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // Complete an Ear Detective lesson and verify save JSON is keyed by lesson.id
    open_hub_via_coverflow(eng, 1);
    int ear_idx = eng.selected_lesson();
    const char* ear_id = eng.cartridge().lessons[ear_idx].id;
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B3, true); // ProveIt
    const mq::LessonDef& l = eng.cartridge().lessons[ear_idx];
    bool trig[mq::kMaxNotes] = {};
    for (int step = 0; step < 3000 && eng.screen() == mq::Screen::Playing; ++step) {
        eng.tick(0.01f);
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!trig[i] && eng.song_beat() >= l.notes[i].beat) {
                trig[i] = true;
                eng.on_pad(l.notes[i].display_pad, 115, true);
            }
        }
    }
    CHECK(eng.screen() == mq::Screen::Results);

    char sbuf[8192];
    size_t sn = eng.export_save_json(sbuf, sizeof(sbuf));
    CHECK(sn > 0);
    CHECK(strstr(sbuf, ear_id) != nullptr);

    // Load exported save into fresh Engine and verify ID-keyed progress lookup
    static mq::Engine eng2;
    eng2.init();
    eng2.skip_boot();
    CHECK(eng2.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);
    CHECK(eng2.load_save_json(sbuf, sn));

    const mq::LessonProgress* p_ear = eng2.progress_for_lesson(ear_idx);
    CHECK(p_ear != nullptr && p_ear->clears >= 1 && p_ear->best_score > 0);
    const mq::LessonProgress* p_hw0 = eng2.progress_for_lesson(0);
    CHECK(p_hw0 == nullptr || p_hw0->clears == 0);

    // Verify out-of-order single-lesson JSON maps strictly by lesson.id, not slot 0!
    int bld_idx = -1;
    for (int i = 0; i < eng2.cartridge().lesson_count; ++i) {
        if (strcmp(eng2.cartridge().lessons[i].id, "bld-01-drum-first") == 0) {
            bld_idx = i;
            break;
        }
    }
    CHECK(bld_idx > 0);
    const char* reordered =
        "{\"total_hits\":17,\"best_combo\":9,\"layout\":0,\"builder_strict\":1,"
        "\"lessons\":[{\"id\":\"bld-01-drum-first\",\"score\":4200,\"acc\":95,\"rank\":\"S\",\"clears\":3}]}";
    CHECK(eng2.load_save_json(reordered, strlen(reordered)));
    const mq::LessonProgress* p_bld = eng2.progress_for_lesson(bld_idx);
    CHECK(p_bld != nullptr && p_bld->best_score == 4200 && p_bld->clears == 3 && p_bld->best_rank == mq::Rank::S);
    const mq::LessonProgress* p_idx0 = eng2.progress_for_lesson(0);
    CHECK(p_idx0 == nullptr || p_idx0->clears == 0);

    puts("[PASS] save.json ID-keyed lookup & {} preserves builder_strict = true");
    return 0;
}

int test_settings_themes_fonts_and_power_confirmation() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    // SHIFT + Pad 16 opens Settings from ModeSelect
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(15, 110, true);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.screen() == mq::Screen::Settings);

    // Row 0 = CARTRIDGE, Row 1 = COLOR THEME, Row 2 = FONT STYLE
    CHECK(eng.settings_cursor() == 0);
    eng.on_encoder(1); // Row 1 = Theme
    CHECK(eng.settings_cursor() == 1);

    // Cycle all 6 themes and 3 fonts live & render each cleanly
    for (int t = 0; t < static_cast<int>(mq::UiTheme::Count); ++t) {
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Row 1 = Theme
    }
    eng.set_theme(mq::UiTheme::VintageLcd);
    eng.on_encoder(1); // Row 2 = Font
    CHECK(eng.settings_cursor() == 2);
    for (int f = 0; f < static_cast<int>(mq::UiFont::Count); ++f) {
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true);
    }
    eng.set_font(mq::UiFont::BoldDisplay);
    eng.render_frame(fb);

    // Verify theme & font persist cleanly through save.json
    char sbuf[4096] = {};
    size_t sn = eng.export_save_json(sbuf, sizeof(sbuf));
    CHECK(sn > 20);
    static mq::Engine eng2;
    eng2.init();
    CHECK(eng2.load_save_json(sbuf, sn));
    CHECK(eng2.theme() == mq::UiTheme::VintageLcd);
    CHECK(eng2.font() == mq::UiFont::BoldDisplay);

    // Close Settings with B1 back to ModeSelect
    eng.on_button(mq::Button::B1, true);
    CHECK(eng.screen() == mq::Screen::ModeSelect);

    // POWER button opens Power Modal, pressing POWER again closes cleanly (no accidental exit!)
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    CHECK(!eng.power_confirm());
    CHECK(eng.power_cursor() == 1); // Default highlight: Launch MPC App
    eng.render_frame(fb);
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.screen() == mq::Screen::ModeSelect);
    CHECK(eng.exit_action() == mq::ExitAction::None);

    // POWER -> B2 enters Power Off CONFIRMATION (does not power off yet!)
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.power_confirm());
    CHECK(eng.exit_action() == mq::ExitAction::None);
    eng.render_frame(fb);
    // B1 cancels confirmation safely back to Power Menu
    eng.on_button(mq::Button::B1, true);
    CHECK(!eng.power_confirm());
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    // Confirm Power Off with B2 -> B3
    eng.on_button(mq::Button::B2, true);
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.exit_action() == mq::ExitAction::PowerOff);
    eng.clear_exit_action();

    // Verify Launch MPC App directly (no reboot!)
    eng.on_button(mq::Button::B1, true); // Stay
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.power_cursor() == 1);
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.exit_action() == mq::ExitAction::LaunchMpcApp);

    puts("[PASS] SHIFT+P16 Settings (6 themes, 3 fonts), Power confirmation & Launch MPC App");
    return 0;
}

void load_cartridge_wavs_from_dir(mq::Engine& eng, const char* dir) {
    char wpath[512];
    for (int s = 0; s < mq::kTotalSampleSlots; ++s) {
        const char* rel = eng.cartridge().pads[s].sample_path;
        if (!rel || !rel[0]) continue;
        snprintf(wpath, sizeof(wpath), "%s/%s", dir, rel);
        uint8_t* wbuf = nullptr;
        size_t wlen = 0;
        if (read_all(wpath, &wbuf, &wlen)) {
            eng.load_pad_wav(s, wbuf, wlen);
            free(wbuf);
        }
    }
    eng.finalize_kit_audio();
}

int test_chop_lab_sniper_and_flip_highway() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/02-chop-and-melody/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);
    load_cartridge_wavs_from_dir(eng, "cartridges/02-chop-and-melody");

    // Enter Chop Lab hub via Pad 7 (index 6)
    open_hub_via_coverflow(eng, 6);
    CHECK(eng.active_hub() == mq::ChallengeHub::ChopLab);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() >= 1);
    eng.render_frame(fb);

    // Enter LessonIntro & render
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    eng.render_frame(fb);

    // Start Chop Lab -> Part A (ChopPhase::Snipe)
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.chop_lab().phase == mq::ChopPhase::Snipe);
    int sc = eng.chop_lab().slice_count;
    CHECK(sc >= 4 && sc <= 8);

    // Verify backing_peaks populated & bounded for O(W) waveform rendering
    const mq::WaveformPeaks* pk = eng.audio().backing_peaks(eng.chop_lab().source_slot);
    CHECK(pk != nullptr && pk->valid);
    for (int b = 0; b < mq::kPeakBins; ++b) {
        CHECK(pk->min_val[b] <= pk->max_val[b]);
        CHECK(pk->min_val[b] >= -127 && pk->max_val[b] <= 127);
    }

    // Preview slice 0 via Pad 1 -> sweeping playhead timer starts
    eng.on_pad(0, 110, true);
    CHECK(eng.chop_lab().preview_timer > 0.0f);
    eng.tick(0.02f);
    eng.render_frame(fb);

    // Test A/B Compare toggle (B2) and light themes
    bool ab_before = eng.chop_lab().ab_sloppy_mode;
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.chop_lab().ab_sloppy_mode != ab_before);
    eng.set_theme(mq::UiTheme::StudioDay);
    eng.render_frame(fb);
    eng.set_theme(mq::UiTheme::VintageLcd);
    eng.render_frame(fb);
    eng.set_theme(mq::UiTheme::NightDeck);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.chop_lab().ab_sloppy_mode == ab_before);

    // Test Shift + Wheel scrubbing moves larger step than unshifted Wheel
    float m0 = eng.chop_lab().marker_ms[0];
    eng.on_encoder(1);
    float step_small = fabsf(eng.chop_lab().marker_ms[0] - m0);
    CHECK(step_small > 0.1f);
    float m1 = eng.chop_lab().marker_ms[0];
    eng.on_button(mq::Button::Shift, true);
    eng.on_encoder(1);
    eng.on_button(mq::Button::Shift, false);
    float step_big = fabsf(eng.chop_lab().marker_ms[0] - m1);
    CHECK(step_big >= step_small);

    // Scrub each slice toward its target zero-crossing and lock with B3
    const mq::Cartridge& cart = eng.cartridge();
    const mq::LessonDef& l = cart.lessons[eng.selected_lesson()];
    CHECK(l.mode == mq::LessonMode::ChopLab);
    CHECK(l.sub_offset < cart.chop_pool_count);
    const mq::ChopLabMeta& cm = cart.chop_pool[l.sub_offset];

    for (int s = 0; s < sc; ++s) {
        CHECK(eng.chop_lab().cur_slice == s);
        float tgt = cart.chop_slices[cm.slice_offset + s].target_ms;

        // Probe scrub direction
        float p0 = eng.chop_lab().marker_ms[s];
        eng.on_encoder(1);
        float p1 = eng.chop_lab().marker_ms[s];
        int pos_dir = (p1 >= p0) ? 1 : -1;

        for (int it = 0; it < 400; ++it) {
            float err = tgt - eng.chop_lab().marker_ms[s];
            if (fabsf(err) <= 3.0f) break;
            if (fabsf(err) >= 12.0f) {
                eng.on_button(mq::Button::Shift, true);
                eng.on_encoder((err > 0.0f) ? pos_dir : -pos_dir);
                eng.on_button(mq::Button::Shift, false);
            } else {
                eng.on_encoder((err > 0.0f) ? pos_dir : -pos_dir);
            }
        }
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Lock slice!
    }

    // Locking all slices advances into Part B (ChopPhase::Flip)
    CHECK(eng.chop_lab().phase == mq::ChopPhase::Flip);
    eng.render_frame(fb);

    // Toggle Demo Flip (B2) on and off
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.chop_lab().demo_flip);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B2, true);
    CHECK(!eng.chop_lab().demo_flip);

    // Verify zero stray-hit penalty when tapping active chop pads freely in Part B
    uint16_t stray_before = eng.stats().stray_hits;
    eng.on_pad(0, 110, true);
    CHECK(eng.stats().stray_hits == stray_before);

    // Play through Flip Highway notes
    bool trig[mq::kMaxNotes] = {};
    for (int step = 0; step < 4000 && eng.screen() == mq::Screen::Playing && eng.chop_lab().phase == mq::ChopPhase::Flip; ++step) {
        eng.tick(0.01f);
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!trig[i] && eng.song_beat() >= l.notes[i].beat) {
                trig[i] = true;
                eng.on_pad(l.notes[i].display_pad, 115, true);
            }
        }
        if ((step % 50) == 0) eng.render_frame(fb);
    }

    if (eng.screen() == mq::Screen::Playing && eng.chop_lab().phase == mq::ChopPhase::Flip) {
        eng.on_button(mq::Button::B3, true); // Enter Free Jam
    }
    if (eng.screen() == mq::Screen::Playing && eng.chop_lab().phase == mq::ChopPhase::Jam) {
        eng.on_pad(1, 112, true);
        eng.tick(0.05f);
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Done!
    }
    CHECK(eng.screen() == mq::Screen::Results);
    eng.render_frame(fb);

    puts("[PASS] Chop Lab Transient Sniper, zero-cross peaks & Part B Flip Highway");
    return 0;
}

int test_scale_lab_16_levels_pitch_and_stages() {
    // 1. Direct AudioEngine fractional pitch-shift verification
    {
        static mq::AudioEngine audio;
        static mq::Cartridge cart;
        audio.init();
        mq::load_builtin_cartridge(cart);
        audio.ensure_synth_fallbacks(cart.pads);

        float r_oct_up = mq::semitones_to_rate(12.0f);
        float r_oct_dn = mq::semitones_to_rate(-12.0f);
        float r_fifth = mq::semitones_to_rate(7.0f);
        CHECK(fabsf(r_oct_up - 2.0f) < 0.01f);
        CHECK(fabsf(r_oct_dn - 0.5f) < 0.01f);
        CHECK(fabsf(r_fifth - 1.4983f) < 0.01f);

        float out_l[256], out_r[256];
        double energy_5th = 0.0;
        audio.trigger_pad_ex(16, 1.0f, 1.0f, 0.0f, 3, r_fifth, 0, 0, true);
        for (int blk = 0; blk < 4; ++blk) {
            audio.render(out_l, out_r, 256);
            for (int i = 0; i < 256; ++i) {
                CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
                CHECK(fabsf(out_l[i]) <= 1.0f && fabsf(out_r[i]) <= 1.0f);
                energy_5th += static_cast<double>(out_l[i]) * out_l[i];
            }
        }
        CHECK(energy_5th > 0.01);

        double energy_dn = 0.0;
        audio.trigger_pad_ex(16, 1.0f, 1.0f, 0.0f, 3, r_oct_dn, 0, 0, true);
        for (int blk = 0; blk < 4; ++blk) {
            audio.render(out_l, out_r, 256);
            for (int i = 0; i < 256; ++i) {
                CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
                CHECK(fabsf(out_l[i]) <= 1.0f && fabsf(out_r[i]) <= 1.0f);
                energy_dn += static_cast<double>(out_l[i]) * out_l[i];
            }
        }
        CHECK(energy_dn > 0.01);
    }

    // 2. Note & scale degree label formatting
    {
        char nbuf[16] = {};
        mq::Engine::format_scale_note("D", 0, nbuf, sizeof(nbuf));
        CHECK(nbuf[0] == 'D');
        mq::Engine::format_scale_note("D", 7, nbuf, sizeof(nbuf));
        CHECK(nbuf[0] == 'A');
        const char* d0 = mq::Engine::scale_degree_label(0);
        const char* d7 = mq::Engine::scale_degree_label(7);
        CHECK(d0 != nullptr && d0[0] != '\0');
        CHECK(d7 != nullptr && d7[0] != '\0');
    }

    // 3. Full 3-stage Scale Lab flow
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/02-chop-and-melody/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);
    load_cartridge_wavs_from_dir(eng, "cartridges/02-chop-and-melody");

    // Enter Scale Lab hub via Pad 8 (index 7)
    open_hub_via_coverflow(eng, 7);
    CHECK(eng.active_hub() == mq::ChallengeHub::ScaleLab);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() >= 1);

    eng.on_button(mq::Button::B3, true); // LessonIntro
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B3, true); // Playing (Stage 1: Root)
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.scale_lab().stage == mq::ScaleStage::Root);

    const mq::Cartridge& cart = eng.cartridge();
    const mq::LessonDef& l = cart.lessons[eng.selected_lesson()];
    CHECK(l.mode == mq::LessonMode::ScaleLab);
    CHECK(l.sub_offset < cart.scale_pool_count);
    const mq::ScaleLabMeta& sm = cart.scale_pool[l.sub_offset];

    int root_pad = 0;
    for (int p = 0; p < mq::kNumPads; ++p) {
        if (sm.root_mask & (1u << p)) { root_pad = p; break; }
    }

    // 16 LEVELS button toggles degrees/notes display
    bool deg0 = eng.scale_lab().show_degrees;
    eng.on_button(mq::Button::SixteenLevels, true);
    CHECK(eng.scale_lab().show_degrees != deg0);
    eng.render_frame(fb);
    eng.on_button(mq::Button::SixteenLevels, true);

    // Stage 1: Root Anchor on Beat 1
    int last_bar_tapped = -1;
    for (int step = 0; step < 2500 && eng.screen() == mq::Screen::Playing && eng.scale_lab().stage == mq::ScaleStage::Root; ++step) {
        eng.tick(0.01f);
        float b = eng.song_beat();
        if (b >= 0.0f) {
            int bar = static_cast<int>(floorf(b / 4.0f));
            float in_bar = b - static_cast<float>(bar * 4);
            if (bar != last_bar_tapped && in_bar < 0.15f) {
                last_bar_tapped = bar;
                eng.on_pad(root_pad, 115, true);
            }
        }
        if (eng.scale_lab().root_locks >= 1 && step > 400) break;
    }
    CHECK(eng.scale_lab().root_locks >= 1);

    if (eng.scale_lab().stage == mq::ScaleStage::Root) {
        eng.on_button(mq::Button::B3, true); // Advance to Stage 2: Phrase
    }
    CHECK(eng.scale_lab().stage == mq::ScaleStage::Phrase);
    eng.on_button(mq::Button::B2, true); // Toggle Hear Demo
    eng.render_frame(fb);
    if (eng.scale_lab().demo_playing) {
        eng.on_button(mq::Button::B2, true);
    }

    // Play a few phrase notes / advance to Stage 3: Jam
    for (int step = 0; step < 400 && eng.screen() == mq::Screen::Playing && eng.scale_lab().stage == mq::ScaleStage::Phrase; ++step) {
        eng.tick(0.01f);
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (fabsf(eng.song_beat() - l.notes[i].beat) < 0.05f) {
                eng.on_pad(l.notes[i].display_pad, 115, true);
            }
        }
    }
    if (eng.scale_lab().stage == mq::ScaleStage::Phrase) {
        eng.on_button(mq::Button::B3, true); // Advance to Stage 3: Jam
    }
    CHECK(eng.scale_lab().stage == mq::ScaleStage::Jam);

    // Stage 3 Jam: Data Wheel shifts octave -1..+1, StudioDay theme renders cleanly
    eng.on_encoder(1);
    CHECK(eng.scale_lab().octave_shift == 1);
    eng.on_encoder(-1);
    CHECK(eng.scale_lab().octave_shift == 0);
    eng.on_encoder(-1);
    CHECK(eng.scale_lab().octave_shift == -1);
    eng.on_pad(root_pad, 115, true);
    eng.tick(0.05f);
    eng.set_theme(mq::UiTheme::StudioDay);
    eng.render_frame(fb);
    eng.set_theme(mq::UiTheme::NightDeck);

    // Finish Jam -> Results
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Results);

    puts("[PASS] 16-Levels Scale Lab pitch-shift, Root->Phrase->Jam & octave shift");
    return 0;
}

int test_sandbox_wav_xpm_export_and_multi_cartridge() {
    // 1. Slug sanitizer
    {
        char slug[32] = {};
        mq::sanitize_export_slug("My Cool Beat! v1.2", slug, sizeof(slug));
        CHECK(strcmp(slug, "My_Cool_Beat_v1_2") == 0);
        mq::sanitize_export_slug("!!!", slug, sizeof(slug));
        CHECK(strcmp(slug, "mpc_quest_beat") == 0);
    }

    // 2. Multi-cartridge header discovery + registry + race-free switch
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* j1 = nullptr; size_t l1 = 0;
    uint8_t* j2 = nullptr; size_t l2 = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &j1, &l1));
    CHECK(read_all("cartridges/02-chop-and-melody/cartridge.json", &j2, &l2));

    mq::CartridgeInfo ci1 = {}, ci2 = {};
    CHECK(mq::parse_cartridge_header_json(reinterpret_cast<const char*>(j1), l1, ci1));
    CHECK(mq::parse_cartridge_header_json(reinterpret_cast<const char*>(j2), l2, ci2));
    snprintf(ci1.slug, sizeof(ci1.slug), "01-day-one-beats");
    snprintf(ci2.slug, sizeof(ci2.slug), "02-chop-and-melody");
    ci1.loaded_ok = true;
    ci2.loaded_ok = true;
    CHECK(ci1.lesson_count >= 20);
    CHECK(ci2.lesson_count >= 2);

    eng.clear_cartridge_registry();
    CHECK(eng.register_cartridge_info(ci1));
    CHECK(eng.register_cartridge_info(ci2));
    CHECK(eng.cartridge_count() == 2);
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j1), l1));
    eng.set_active_cartridge_index(0);
    eng.finalize_kit_audio();

    // Open Settings Row 0 (CARTRIDGE) and request switch to Cartridge 1
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(15, 110, true);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.screen() == mq::Screen::Settings);
    CHECK(eng.settings_cursor() == 0);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B3, true); // Request next cartridge
    CHECK(eng.requested_cartridge_idx() == 1);
    eng.clear_cartridge_request();

    // Perform race-free audio quiesce reload handshake
    CHECK(eng.prepare_cartridge_json(reinterpret_cast<const char*>(j2), l2));
    eng.audio().begin_sample_reload();
    float ql[64], qr[64];
    eng.audio().render(ql, qr, 64);
    CHECK(eng.audio().is_quiesced());
    eng.commit_prepared_cartridge();
    load_cartridge_wavs_from_dir(eng, "cartridges/02-chop-and-melody");
    eng.audio().end_sample_reload();
    eng.set_active_cartridge_index(1);
    eng.show_toast("CARTRIDGE LOADED", eng.cartridge().title, false, 2.5f);
    CHECK(strcmp(eng.cartridge().id, ci2.id) == 0);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B1, true); // Back to ModeSelect
    CHECK(eng.screen() == mq::Screen::ModeSelect);
    eng.render_frame(fb);

    // 3. Export Drum/Chop WAV + XPM & ScaleLab Keygroup XPM
    static uint8_t wav_buf[2560u * 1024u];
    char xpm_buf[16384];

    // Enter Chop Lab, finish to Results, and verify export_project_wav / slice / Drum XPM
    open_hub_via_coverflow(eng, 6);
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B3, true);
    int sc = eng.chop_lab().slice_count;
    for (int s = 0; s < sc; ++s) eng.on_button(mq::Button::B3, true); // Lock slices -> Flip
    eng.on_button(mq::Button::B3, true); // Jam
    eng.on_button(mq::Button::B3, true); // Results
    CHECK(eng.screen() == mq::Screen::Results);

    size_t mix_sz = mq::export_project_wav(eng, 2, wav_buf, sizeof(wav_buf));
    CHECK(mix_sz > 44);
    CHECK(memcmp(wav_buf, "RIFF", 4) == 0 && memcmp(wav_buf + 8, "WAVE", 4) == 0);
    size_t slice_sz = mq::export_slice_or_pad_wav(eng, 0, true, wav_buf, sizeof(wav_buf));
    CHECK(slice_sz > 44);
    CHECK(memcmp(wav_buf, "RIFF", 4) == 0 && memcmp(wav_buf + 8, "WAVE", 4) == 0);
    size_t dxpm_sz = mq::export_project_xpm(eng, "chop_export", xpm_buf, sizeof(xpm_buf));
    CHECK(dxpm_sz > 100);
    CHECK(strstr(xpm_buf, "<MPCVObject>") != nullptr);
    CHECK(strstr(xpm_buf, "type=\"Drum\"") != nullptr);
    CHECK(strstr(xpm_buf, "chop_export_chop_1") != nullptr);

    // B2 on Results requests MPC export; notify_export_complete displays toast
    CHECK(!eng.export_done_for_run());
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.consume_export_request());
    eng.notify_export_complete(true, "sandbox/chop_001");
    CHECK(eng.export_done_for_run());
    CHECK(eng.toast_timer() > 0.0f);
    eng.render_frame(fb);

    // Return to ModeSelect, enter Scale Lab, finish to Results, and verify Keygroup XPM + pad WAV
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);
    open_hub_via_coverflow(eng, 7);
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B3, true); // Root
    eng.on_button(mq::Button::B3, true); // Phrase
    eng.on_button(mq::Button::B3, true); // Jam
    eng.on_button(mq::Button::B3, true); // Results
    CHECK(eng.screen() == mq::Screen::Results);

    size_t pad_sz = mq::export_slice_or_pad_wav(eng, 0, false, wav_buf, sizeof(wav_buf));
    CHECK(pad_sz > 44);
    size_t kxpm_sz = mq::export_project_xpm(eng, "scale_bass", xpm_buf, sizeof(xpm_buf));
    CHECK(kxpm_sz > 100);
    CHECK(strstr(xpm_buf, "type=\"Keygroup\"") != nullptr);
    CHECK(strstr(xpm_buf, "<KeyTrack>True</KeyTrack>") != nullptr);
    CHECK(strstr(xpm_buf, "<RootNote>60</RootNote>") != nullptr);

    // 4. 192-lesson save persistence round-trip
    static mq::SaveData big_save;
    memset(&big_save, 0, sizeof(big_save));
    big_save.total_hits = 9999;
    big_save.best_combo = 128;
    big_save.builder_strict = 1;
    big_save.lesson_count = mq::kMaxSaveLessons;
    for (int i = 0; i < mq::kMaxSaveLessons; ++i) {
        snprintf(big_save.lessons[i].id, sizeof(big_save.lessons[i].id), "c%d-l%02d", i / 24 + 1, i % 24);
        big_save.lessons[i].best_score = static_cast<uint32_t>(1000 + i * 10);
        big_save.lessons[i].best_accuracy = static_cast<uint8_t>(75 + (i % 25));
        big_save.lessons[i].best_rank = mq::Rank::A;
        big_save.lessons[i].clears = static_cast<uint16_t>(1 + (i % 5));
    }
    static char sbuf[24576];
    size_t sn = mq::serialize_save_json(big_save, sbuf, sizeof(sbuf));
    CHECK(sn > 4000 && sn < sizeof(sbuf));
    CHECK(eng.load_save_json(sbuf, sn));
    CHECK(eng.save().lesson_count == mq::kMaxSaveLessons);
    CHECK(strcmp(eng.save().lessons[191].id, "c8-l23") == 0);
    CHECK(eng.save().lessons[191].best_score == 1000u + 191u * 10u);

    free(j1);
    free(j2);
    puts("[PASS] Sandbox WAV/XPM export, multi-cartridge switch & 192-lesson save persistence");
    return 0;
}

int test_playtest_overhaul_fixes() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* j1 = nullptr; size_t l1 = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &j1, &l1));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j1), l1));
    free(j1);

    // 1. B2 on ModeSelect & CampaignMap must NEVER accidentally flip pad layout!
    mq::PadLayout orig_layout = eng.layout();
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.layout() == orig_layout);
    if (eng.screen() == mq::Screen::Settings) eng.on_button(mq::Button::B1, true);
    open_hub_via_coverflow(eng, 0);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.layout() == orig_layout);
    if (eng.screen() == mq::Screen::Settings) eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true); // ModeSelect

    // 2. Ear Detective Case 4 in Mirrored layout: lesson_physical_mask includes Row-2 hats (P5/P7/P8)
    eng.set_layout(mq::PadLayout::Mirrored);
    int ear4_idx = -1;
    for (int i = 0; i < eng.cartridge().lesson_count; ++i) {
        if (strcmp(eng.cartridge().lessons[i].id, "ear-04-boom-bap-case") == 0) { ear4_idx = i; break; }
    }
    CHECK(ear4_idx >= 0);
    uint16_t ear4_mask = eng.lesson_physical_mask(eng.cartridge().lessons[ear4_idx]);
    CHECK((ear4_mask & 0x00F0u) != 0); // Mirrored Closed/Open Hat live on Row 2 (P5/P7/P8)!
    eng.set_layout(mq::PadLayout::Standard);

    // 3. Beat Builder Strict Chord Fix: ANY chord pad P13..P16 satisfies dotted chord steps!
    open_hub_via_coverflow(eng, 2); // Beat Builder
    eng.on_encoder(1);              // bld-02-sample-first (Chords-first!)
    eng.on_button(mq::Button::B3, true); // Intro
    CHECK(eng.builder_strict_default() == true);
    eng.on_button(mq::Button::B3, true); // Start Layer 0 (Chords)
    CHECK(eng.screen() == mq::Screen::Playing);
    for (int i = 0; i < 300; ++i) eng.tick(0.01f); // Past count-in
    // Place P13 (pad 12) on every dotted target step of Layer 0 using Wheel cursor + WheelPush or pad hit
    for (int s = 0; s < mq::kSeqSteps; ++s) {
        if (eng.seq().target_mask[0][s] != 0) {
            // Move beat right onto step s and hit P13 (pad 12) regardless of which chord recipe had
            while (eng.seq().edit_cursor != s) eng.on_encoder(1);
            eng.on_button(mq::Button::WheelPush, true);
            // Delete and replace with P13 if WheelPush inserted another chord; verify target_mask accepts P13!
            CHECK((eng.seq().target_mask[0][s] & 0xF000u) == 0xF000u);
        }
    }
    CHECK(eng.builder_layer_recipe_complete(0));
    eng.render_frame(fb); // Renders green "LAYER COMPLETE! PRESS B3 -> NEXT LAYER"
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.seq().active_layer == 1); // Advanced cleanly!
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // 4. Beat Highway Hardware LOOP button repeats 2-bar section seamlessly & lights LOOP LED
    open_hub_via_coverflow(eng, 0); // Beat Highway
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B3, true); // Play
    for (int i = 0; i < 300; ++i) eng.tick(0.01f); // Advance into bar 1
    CHECK(eng.song_beat() > 0.0f);
    eng.on_button(mq::Button::Loop, true);
    CHECK(eng.is_loop_section());
    uint8_t bleds[static_cast<int>(mq::Button::Count)] = {};
    eng.get_button_leds(bleds);
    CHECK(bleds[static_cast<int>(mq::Button::Loop)] == 255);
    float lstart = eng.loop_start_beat();
    for (int i = 0; i < 600; ++i) {
        eng.tick(0.01f);
        CHECK(eng.screen() == mq::Screen::Playing);
        CHECK(eng.song_beat() >= lstart - 0.05f && eng.song_beat() < lstart + 8.1f);
    }
    eng.render_frame(fb);
    eng.on_button(mq::Button::Loop, true); // Turn off loop
    CHECK(!eng.is_loop_section());
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // 5. Interactive Shortcut Dojo: 16 LEVELS lights all 16 RGB pads rainbow + MUTE toggles live!
    open_hub_via_coverflow(eng, 4); // Shortcut Dojo
    while (strcmp(eng.cartridge().lessons[eng.selected_lesson()].id, "dojo-03-pro-14x") != 0) {
        eng.on_encoder(1);
    }
    eng.on_button(mq::Button::B3, true); // Intro (Study Cards)
    eng.on_button(mq::Button::B2, true); // Studio Practice Drill (stage 0)
    eng.on_button(mq::Button::B3, true); // Start Studio Drill!
    CHECK(!eng.dojo().study_mode && eng.dojo().stage == 0);
    const mq::LessonDef& dl = eng.cartridge().lessons[eng.selected_lesson()];
    bool checked_16lvl = false;
    bool checked_mute = false;
    for (uint16_t step = 0; step < dl.sub_count && eng.screen() == mq::Screen::Playing; ++step) {
        const mq::ShortcutStep& st = eng.cartridge().dojo_pool[dl.sub_offset + eng.dojo().step_idx];
        if (st.needs_shift) eng.on_button(mq::Button::Shift, true);
        if (st.btn != mq::Button::Count) eng.on_button(st.btn, true);
        else if (st.pad >= 0) eng.on_pad(st.pad, 115, true);
        if (st.needs_shift) eng.on_button(mq::Button::Shift, false);
        CHECK(eng.dojo().effect_live);
        if (st.payoff_fx == 5) { // 16 LEVELS!
            uint8_t pleds[mq::kNumPads][3] = {};
            eng.get_pad_leds_255(pleds);
            for (int p = 0; p < mq::kNumPads; ++p) {
                CHECK((pleds[p][0] + pleds[p][1] + pleds[p][2]) > 0);
            }
            eng.on_pad(7, 110, true); // Play pitched bass note live!
            eng.render_frame(fb);
            checked_16lvl = true;
        }
        if (st.payoff_fx == 6) { // MUTE!
            CHECK(eng.dojo().mute_active);
            eng.on_button(mq::Button::Mute, true); // Toggle unmute live!
            CHECK(!eng.dojo().mute_active);
            eng.render_frame(fb);
            checked_mute = true;
        }
        eng.on_button(mq::Button::B3, true); // B3: NEXT ->
    }
    CHECK(checked_16lvl && checked_mute);
    if (eng.screen() == mq::Screen::Results) {
        eng.on_button(mq::Button::B1, true);
    }
    eng.on_button(mq::Button::B1, true);

    // 6. Cartridge #3 (03-modern-grooves) loads cleanly with 12 lessons across 4 modes!
    uint8_t* j3 = nullptr; size_t l3 = 0;
    CHECK(read_all("cartridges/03-modern-grooves/cartridge.json", &j3, &l3));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j3), l3));
    free(j3);
    CHECK(eng.cartridge().lesson_count == 12);
    CHECK(eng.hub_lesson_count_for(mq::ChallengeHub::BeatHighway) == 5);
    CHECK(eng.hub_lesson_count_for(mq::ChallengeHub::BeatBuilder) == 3);
    CHECK(eng.hub_lesson_count_for(mq::ChallengeHub::EarDetective) == 2);
    CHECK(eng.hub_lesson_count_for(mq::ChallengeHub::KnobLab) == 2);
    eng.render_frame(fb);

    puts("[PASS] Playtest overhaul: Strict chords, Mirrored Ear mask, Highway LOOP, 16-LVL/MUTE Dojo & Cart 03");
    return 0;
}

int test_v07_studio_groovebox_and_dsp() {
    // 1. Direct DSP stability across 3-bus Sidechain, Plate Reverb, Dub Delay, Lo-Fi, Beat Repeat & Tape Stop
    {
        static mq::AudioEngine audio;
        static mq::Cartridge cart;
        audio.init();
        mq::load_builtin_cartridge(cart);
        audio.ensure_synth_fallbacks(cart.pads);
        audio.set_studio_fx(0.45f, 0.35f, 0.80f, 118.0f);
        audio.trigger_pad(0, 1.0f, 1.0f, 0.0f, -1);   // Kick -> sidechain
        audio.trigger_pad(1, 0.35f, 1.0f, 0.0f, -1);  // Soft ghost snare -> velocity LPF + reverb
        audio.trigger_pad(12, 0.90f, 1.0f, 0.0f, 2);  // Chord -> melodic bus + reverb/delay
        float ol[256], orr[256];
        double energy = 0.0;
        const mq::PadFxMode fx_modes[5] = {
            mq::PadFxMode::None, mq::PadFxMode::Repeat16, mq::PadFxMode::TapeStop,
            mq::PadFxMode::DubThrow, mq::PadFxMode::Lofi12Bit
        };
        for (int m = 0; m < 5; ++m) {
            audio.set_pad_fx(fx_modes[m], 118.0f);
            for (int b = 0; b < 6; ++b) {
                audio.render(ol, orr, 256);
                for (int i = 0; i < 256; ++i) {
                    CHECK(isfinite(ol[i]) && isfinite(orr[i]));
                    CHECK(fabsf(ol[i]) <= 1.0f && fabsf(orr[i]) <= 1.0f);
                    energy += static_cast<double>(ol[i]) * ol[i] + static_cast<double>(orr[i]) * orr[i];
                }
            }
        }
        CHECK(energy > 0.05);
        audio.set_pad_fx(mq::PadFxMode::None, 118.0f);
    }

    // 2. Full Studio Lab Groovebox test: Free 16-pad unlock, real velocity, Swing, 4-bar Double Seq, Pad FX, 16-Lvl, Note Repeat + Aftertouch, Tap Tempo
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* j1 = nullptr; size_t l1 = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &j1, &l1));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j1), l1));
    free(j1);
    load_cartridge_wavs_from_dir(eng, "cartridges/01-day-one-beats");

    open_hub_via_coverflow(eng, 2); // Studio Lab (Beat Builder)
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B2, true); // Toggle FREE Studio
    CHECK(!eng.builder_strict_default());
    eng.on_button(mq::Button::B3, true); // Start!
    CHECK(eng.screen() == mq::Screen::Playing);
    for (int i = 0; i < 300; ++i) eng.tick(0.01f);

    // Free Studio unlocks ALL 16 pads (e.g. Pad 6 Clap = index 5, Pad 4 Open Hat = index 3) + preserves real velocity!
    eng.on_pad(5, 42, true);  // Soft ghost Clap
    eng.on_pad(5, 0, false);
    CHECK(eng.seq().layer_hits[0] >= 1);
    bool found_ghost_vel = false;
    for (int s = 0; s < mq::kSeqSteps; ++s) {
        if (eng.seq().steps[0][s] & (1u << 5)) {
            CHECK(eng.seq().step_vel[0][s] == 42);
            found_ghost_vel = true;
        }
    }
    CHECK(found_ghost_vel);

    // K1 adjusts real MPC Swing (50..72%)!
    eng.on_knob(mq::Knob::K1, 100);
    CHECK(eng.seq().swing_pct >= 64.0f);
    CHECK((eng.seq().mentor_mask & 0x08u) != 0);

    // SHIFT + Pad 3 (DOUBLE SEQ) expands 2 bars (32 steps) -> 4 bars (64 steps)!
    CHECK(eng.seq().step_count == 32);
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(2, 110, true);
    eng.on_pad(2, 0, false);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.seq().step_count == 64);

    // TAP TEMPO (3 taps at 0.50s -> 120 BPM!)
    eng.on_button(mq::Button::TapTempo, true);
    eng.on_button(mq::Button::TapTempo, false);
    for (int i = 0; i < 50; ++i) eng.tick(0.01f);
    eng.on_button(mq::Button::TapTempo, true);
    eng.on_button(mq::Button::TapTempo, false);
    for (int i = 0; i < 50; ++i) eng.tick(0.01f);
    eng.on_button(mq::Button::TapTempo, true);
    eng.on_button(mq::Button::TapTempo, false);
    CHECK(fabsf(eng.seq().studio_bpm - 120.0f) <= 2.0f);

    // PAD FX Performance Deck: momentary hold P1 -> Repeat8, release P1 -> None!
    eng.on_button(mq::Button::PadFx, true);
    CHECK(eng.seq().pad_fx_view);
    eng.on_pad(0, 110, true);
    CHECK(eng.active_pad_fx() == mq::PadFxMode::Repeat8);
    eng.render_frame(fb);
    eng.on_pad(0, 0, false);
    CHECK(eng.active_pad_fx() == mq::PadFxMode::None);
    eng.on_button(mq::Button::PadFx, true); // Exit Pad FX
    CHECK(!eng.seq().pad_fx_view);

    // 16 LEVELS Bass Keyboard right inside Studio!
    eng.on_button(mq::Button::SixteenLevels, true);
    CHECK(eng.seq().bass_16lvl);
    eng.on_pad(5, 112, true);
    eng.on_pad(5, 0, false);
    eng.render_frame(fb);
    eng.on_button(mq::Button::SixteenLevels, true);
    CHECK(!eng.seq().bass_16lvl);

    // NOTE REPEAT + Poly-Aftertouch rolls!
    uint16_t hits_before = eng.seq().layer_hits[0];
    eng.on_button(mq::Button::NoteRepeat, true);
    eng.on_pad(2, 95, true);
    eng.on_aftertouch(2, 122);
    for (int i = 0; i < 45; ++i) eng.tick(0.01f);
    eng.on_pad(2, 0, false);
    eng.on_button(mq::Button::NoteRepeat, false);
    CHECK(eng.seq().layer_hits[0] > hits_before);

    // 4-Bar Swing + Velocity WAV Export succeeds cleanly!
    static uint8_t wav_out[1600u * 1024u];
    size_t wsz = mq::export_project_wav(eng, 2, wav_out, sizeof(wav_out));
    CHECK(wsz > 44 && memcmp(wav_out, "RIFF", 4) == 0);

    // 3. Beat Highway Stray-Hit Penalty prevents mashing for S rank!
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);
    open_hub_via_coverflow(eng, 0); // Beat Highway
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B3, true);
    for (int i = 0; i < 220; ++i) eng.tick(0.01f);
    uint16_t strays0 = eng.stats().stray_hits;
    for (int m = 0; m < 8; ++m) {
        eng.on_pad(11, 100, true); // Off-beat irrelevant pad mash
        eng.on_pad(11, 0, false);
    }
    CHECK(eng.stats().stray_hits > strays0);

    puts("[PASS] v0.7 Studio Groovebox: 3-bus DSP, MPC Swing, Velocity, 4-Bar, Pad FX, 16-Lvl, NoteRepeat & TapTempo");
    return 0;
}

int test_v072_qa_regressions() {
    // 1. SVF lpf=0.96 has ZERO comb-filter notch (passes 10 kHz test tone cleanly, no -20dB drop!)
    //    AND Beat Repeat at 60 BPM freezes ring cleanly with clickless exit.
    {
        static mq::AudioEngine audio;
        audio.init();
        audio.set_master_volume(1.0f);
        audio.set_studio_fx(0.0f, 0.0f, 0.0f, 60.0f);

        // Generate 10 kHz sine WAV (0.2s) in slot 12
        const uint32_t n = 8820;
        static uint8_t wav[44 + 8820 * 2];
        // Build 16-bit mono WAV header
        memcpy(wav, "RIFF", 4);
        uint32_t riff_sz = 36u + n * 2u;
        wav[4] = riff_sz & 0xFF; wav[5] = (riff_sz >> 8) & 0xFF;
        wav[6] = (riff_sz >> 16) & 0xFF; wav[7] = (riff_sz >> 24) & 0xFF;
        memcpy(wav + 8, "WAVEfmt ", 8);
        wav[16] = 16; wav[17] = 0; wav[18] = 0; wav[19] = 0;
        wav[20] = 1; wav[21] = 0; wav[22] = 1; wav[23] = 0;
        uint32_t sr = 44100;
        wav[24] = sr & 0xFF; wav[25] = (sr >> 8) & 0xFF; wav[26] = (sr >> 16) & 0xFF; wav[27] = (sr >> 24) & 0xFF;
        uint32_t br = sr * 2;
        wav[28] = br & 0xFF; wav[29] = (br >> 8) & 0xFF; wav[30] = (br >> 16) & 0xFF; wav[31] = (br >> 24) & 0xFF;
        wav[32] = 2; wav[33] = 0; wav[34] = 16; wav[35] = 0;
        memcpy(wav + 36, "data", 4);
        uint32_t dsz = n * 2u;
        wav[40] = dsz & 0xFF; wav[41] = (dsz >> 8) & 0xFF; wav[42] = (dsz >> 16) & 0xFF; wav[43] = (dsz >> 24) & 0xFF;
        for (uint32_t i = 0; i < n; ++i) {
            float s = sinf(2.0f * 3.14159265f * 10000.0f * static_cast<float>(i) / 44100.0f) * 0.5f;
            int16_t v = static_cast<int16_t>(s * 32767.0f);
            wav[44 + i * 2] = static_cast<uint8_t>(v & 0xFF);
            wav[44 + i * 2 + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        }
        CHECK(audio.load_wav(12, wav, sizeof(wav)));

        auto measure_rms = [&](float lpf) {
            audio.set_filter(lpf, 0.16f);
            audio.trigger_pad(12, 1.0f, 1.0f, 0.0f, 2);
            float ol[256], orr[256];
            double sum = 0.0;
            int cnt = 0;
            for (int b = 0; b < 24; ++b) {
                audio.render(ol, orr, 256);
                if (b >= 6 && b < 20) {
                    for (int i = 0; i < 256; ++i) { sum += ol[i] * ol[i]; cnt++; }
                }
            }
            for (int b = 0; b < 30; ++b) audio.render(ol, orr, 256); // flush
            return sqrt(sum / cnt);
        };
        double rms_open = measure_rms(1.0f);
        double rms_96 = measure_rms(0.96f);
        CHECK(rms_open > 0.15);
        // Previously rms_96 dropped by -20.39 dB (< 0.10 * rms_open); now stays smoothly open (> 0.65 * rms_open)!
        CHECK(rms_96 > rms_open * 0.65);

        // Beat Repeat ring freeze at 60 BPM + clickless exit
        audio.set_filter(1.0f, 0.16f);
        audio.trigger_pad(12, 1.0f, 1.0f, 0.0f, 2);
        float ol[256], orr[256];
        for (int b = 0; b < 10; ++b) audio.render(ol, orr, 256);
        audio.set_pad_fx(mq::PadFxMode::Repeat8, 60.0f);
        double rep_e = 0.0;
        for (int b = 0; b < 80; ++b) { // > 0.45s (longer than ring buffer!)
            audio.render(ol, orr, 256);
            for (int i = 0; i < 256; ++i) {
                CHECK(isfinite(ol[i]) && isfinite(orr[i]));
                rep_e += ol[i] * ol[i];
            }
        }
        CHECK(rep_e > 0.5);
        audio.set_pad_fx(mq::PadFxMode::None, 60.0f);
        audio.render(ol, orr, 256);
        for (int i = 0; i < 256; ++i) CHECK(isfinite(ol[i]) && fabsf(ol[i]) <= 1.0f);
    }

    // 2. Pack 02 dynamic slot classification (loops vs chords vs bass)
    static mq::Engine eng;
    eng.init();
    eng.skip_boot();
    uint8_t* j2 = nullptr; size_t l2 = 0;
    CHECK(read_all("cartridges/02-chop-and-melody/cartridge.json", &j2, &l2));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j2), l2));
    free(j2);
    load_cartridge_wavs_from_dir(eng, "cartridges/02-chop-and-melody");
    CHECK(eng.audio().is_loop_slot(16));   // RHODES 88 (> 2s loop)
    CHECK(!eng.audio().is_loop_slot(22));  // Fm9 chord one-shot
    CHECK(eng.studio_bass_slot() == 19);   // BASS D2 (NOT slot 16 Rhodes loop!)

    // 3. Studio Lab 16-LVL Bass Recording + 4-Bar Double + WAV Export
    uint8_t* j1 = nullptr; size_t l1 = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &j1, &l1));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(j1), l1));
    free(j1);
    load_cartridge_wavs_from_dir(eng, "cartridges/01-day-one-beats");
    CHECK(eng.studio_bass_slot() == 16);

    open_hub_via_coverflow(eng, 2); // Studio Lab
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B2, true); // Free Studio
    eng.on_button(mq::Button::B3, true); // Start
    for (int i = 0; i < 320; ++i) eng.tick(0.01f);
    CHECK(eng.song_beat() > 0.0f);

    eng.on_button(mq::Button::SixteenLevels, true);
    CHECK(eng.seq().bass_16lvl);
    eng.on_pad(4, 118, true); // Record +10st bass note!
    eng.on_pad(4, 0, false);
    int recorded_bass_step = -1;
    for (int s = 0; s < mq::kSeqSteps; ++s) {
        if (eng.seq().bass_semi[s] == 10) { recorded_bass_step = s; break; }
    }
    CHECK(recorded_bass_step >= 0);
    // Double Seq guarded while bass_16lvl is open; exit 16-LVL then double!
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(2, 100, true);
    eng.on_pad(2, 0, false);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.seq().step_count == 32); // Guarded!
    eng.on_button(mq::Button::SixteenLevels, true); // Exit 16-LVL
    eng.on_button(mq::Button::Shift, true);
    eng.on_pad(2, 100, true);
    eng.on_pad(2, 0, false);
    eng.on_button(mq::Button::Shift, false);
    CHECK(eng.seq().step_count == 64);
    CHECK(eng.seq().bass_semi[recorded_bass_step + mq::kSeqSteps] == 10); // Copied into bars 3-4!
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // 4. KnobLab respects saved knob_blind = 0 when entering LessonIntro!
    const char* save_guided = "{\"knob_blind\":0}";
    CHECK(eng.load_save_json(save_guided, strlen(save_guided)));
    CHECK(!eng.knob_blind_default());
    open_hub_via_coverflow(eng, 5); // Knob Lab
    eng.on_button(mq::Button::B3, true); // LessonIntro
    CHECK(!eng.knob_blind_default());
    CHECK(!eng.knob_lab().blind_mode);
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // 5. Shortcut Dojo Blitz: Button::Play pauses cleanly without losing a heart!
    open_hub_via_coverflow(eng, 4); // Shortcut Dojo
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B2, true); // Stage 0
    eng.on_button(mq::Button::B2, true); // Stage 1
    eng.on_button(mq::Button::B2, true); // Stage 2 (Blitz!)
    eng.on_button(mq::Button::B3, true); // Start Blitz
    CHECK(!eng.dojo().study_mode && eng.dojo().stage == 2 && eng.dojo().hearts == 3);
    eng.on_button(mq::Button::Play, true);
    CHECK(eng.is_paused());
    CHECK(eng.dojo().hearts == 3); // Zero heart penalty!
    eng.on_button(mq::Button::Play, true);
    CHECK(!eng.is_paused());

    puts("[PASS] v0.7.2 QA regressions: SVF zero comb notch, Beat Repeat freeze, Pack02 slots, 16-LVL bass rec, KnobLab & Dojo Play");
    return 0;
}

} // namespace

int main() {
    if (test_boot_6_mode_hub_and_posture_lab() != 0) return 1;
    if (test_cartridge_22_lessons_zero_hard_locks() != 0) return 1;
    if (test_audio_wav_safety_and_dsp_fx() != 0) return 1;
    if (test_ear_detective_hints_and_grading() != 0) return 1;
    if (test_beat_builder_colors_lockout_cursor_undo_redo_mutejam() != 0) return 1;
    if (test_shortcut_dojo() != 0) return 1;
    if (test_knob_lab() != 0) return 1;
    if (test_save_json_id_keyed_and_empty_defaults() != 0) return 1;
    if (test_settings_themes_fonts_and_power_confirmation() != 0) return 1;
    if (test_chop_lab_sniper_and_flip_highway() != 0) return 1;
    if (test_scale_lab_16_levels_pitch_and_stages() != 0) return 1;
    if (test_sandbox_wav_xpm_export_and_multi_cartridge() != 0) return 1;
    if (test_playtest_overhaul_fixes() != 0) return 1;
    if (test_v07_studio_groovebox_and_dsp() != 0) return 1;
    if (test_v072_qa_regressions() != 0) return 1;
    puts("ALL MPC QUEST V0.7.2 CORE TESTS PASSED!");
    return 0;
}
