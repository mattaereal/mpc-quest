// SPDX-License-Identifier: MIT
#include "../src/core/engine.h"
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

    // Verify all 6 Challenge Hubs reachable via Pads 1..6 and Encoder
    const mq::ChallengeHub expected_hubs[6] = {
        mq::ChallengeHub::BeatHighway,
        mq::ChallengeHub::EarDetective,
        mq::ChallengeHub::BeatBuilder,
        mq::ChallengeHub::PostureLab,
        mq::ChallengeHub::ShortcutDojo,
        mq::ChallengeHub::KnobLab,
    };
    for (int i = 0; i < 6; ++i) {
        eng.on_pad(i, 100, true);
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

    // Encoder scrolls through all 6 hub cards
    eng.on_pad(0, 100, true);
    eng.on_button(mq::Button::B1, true);
    CHECK(eng.active_hub() == mq::ChallengeHub::BeatHighway);
    for (int i = 1; i < 6; ++i) {
        eng.on_encoder(1);
        CHECK(eng.active_hub() == expected_hubs[i]);
    }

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
    CHECK(cart.lesson_count == 22);
    CHECK(cart.dojo_pool_count > 0);
    CHECK(cart.knob_pool_count > 0);

    // Zero hard locks: every single lesson is unlocked Day 1!
    for (int i = 0; i < cart.lesson_count; ++i) {
        CHECK(eng.is_lesson_unlocked(i));
    }

    const mq::ChallengeHub hubs[5] = {
        mq::ChallengeHub::BeatHighway,
        mq::ChallengeHub::EarDetective,
        mq::ChallengeHub::BeatBuilder,
        mq::ChallengeHub::ShortcutDojo,
        mq::ChallengeHub::KnobLab,
    };
    for (mq::ChallengeHub h : hubs) {
        eng.on_pad(static_cast<int>(h), 100, true);
        CHECK(eng.hub_lesson_count() >= 1);
        eng.on_button(mq::Button::B1, true);
    }

    puts("[PASS] cartridge.json 22 lessons loaded with zero hard locks");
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
    eng.on_pad(1, 100, true);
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
    eng.on_pad(2, 100, true);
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
    eng.on_pad(4, 100, true);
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
        eng.on_button(mq::Button::B3, true); // LessonIntro
        CHECK(eng.screen() == mq::Screen::LessonIntro);
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Playing
        CHECK(eng.screen() == mq::Screen::Playing);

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

            for (int t = 0; t < 200 && eng.dojo().payoff_active && eng.screen() == mq::Screen::Playing; ++t) {
                eng.tick(0.02f);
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
    eng.on_pad(5, 100, true);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() >= 1);

    eng.on_button(mq::Button::B3, true); // LessonIntro
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    eng.render_frame(fb);
    eng.on_button(mq::Button::B3, true); // Playing
    CHECK(eng.screen() == mq::Screen::Playing);

    const mq::LessonDef& l = eng.cartridge().lessons[eng.selected_lesson()];
    CHECK(l.mode == mq::LessonMode::KnobLab);
    CHECK(l.sub_count >= 1);
    const mq::KnobTarget& kt = eng.cartridge().knob_pool[l.sub_offset];

    int k_idx = static_cast<int>(kt.knob) - static_cast<int>(mq::Knob::K1);
    CHECK(k_idx >= 0 && k_idx <= 2);
    CHECK(!eng.knob_lab().hooked[k_idx]);

    // Travel < 4 ticks must NOT hook or accumulate lock_timer
    uint8_t sraw = eng.knob_lab().start_raw[k_idx];
    uint8_t tiny = (sraw < 125) ? static_cast<uint8_t>(sraw + 2) : static_cast<uint8_t>(sraw - 2);
    eng.on_knob(kt.knob, tiny);
    CHECK(!eng.knob_lab().hooked[k_idx]);
    for (int i = 0; i < 40; ++i) eng.tick(0.02f);
    CHECK(eng.knob_lab().lock_timer == 0.0f);
    CHECK(eng.knob_lab().stage_idx == 0);

    // B2 Peek Target activates audio target preview banner
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.knob_lab().peeking_target);
    eng.render_frame(fb);
    for (int i = 0; i < 160 && eng.knob_lab().peeking_target; ++i) eng.tick(0.02f);
    CHECK(!eng.knob_lab().peeking_target);

    // Move knob >= 4 ticks to hook pot, then dial to target
    uint8_t tgt_raw = static_cast<uint8_t>(mq::clampf(kt.target, 0.0f, 1.0f) * 127.0f + 0.5f);
    uint8_t away = (sraw < 110) ? static_cast<uint8_t>(sraw + 14) : static_cast<uint8_t>(sraw - 14);
    eng.on_knob(kt.knob, away);
    CHECK(eng.knob_lab().hooked[k_idx]);
    eng.on_knob(kt.knob, tgt_raw);

    if (kt.knob2 != mq::Knob::Count) {
        int k2_idx = static_cast<int>(kt.knob2) - static_cast<int>(mq::Knob::K1);
        uint8_t s2 = eng.knob_lab().start_raw[k2_idx];
        uint8_t away2 = (s2 < 110) ? static_cast<uint8_t>(s2 + 14) : static_cast<uint8_t>(s2 - 14);
        uint8_t tgt2_raw = static_cast<uint8_t>(mq::clampf(kt.target2, 0.0f, 1.0f) * 127.0f + 0.5f);
        eng.on_knob(kt.knob2, away2);
        CHECK(eng.knob_lab().hooked[k2_idx]);
        eng.on_knob(kt.knob2, tgt2_raw);
    }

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
    eng.on_pad(2, 100, true);
    eng.on_button(mq::Button::B3, true);
    eng.on_button(mq::Button::B2, true);
    CHECK(!eng.builder_strict_default());
    CHECK(eng.load_save_json("{}", 2));
    CHECK(eng.builder_strict_default() == true);
    CHECK(eng.save().builder_strict == 1);
    eng.on_button(mq::Button::B1, true);
    eng.on_button(mq::Button::B1, true);

    // Complete an Ear Detective lesson and verify save JSON is keyed by lesson.id
    eng.on_pad(1, 100, true);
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

    // Cycle all 6 themes and 3 fonts live & render each cleanly
    for (int t = 0; t < static_cast<int>(mq::UiTheme::Count); ++t) {
        eng.render_frame(fb);
        eng.on_button(mq::Button::B3, true); // Row 0 = Theme
    }
    eng.set_theme(mq::UiTheme::VintageLcd);
    eng.on_encoder(1); // Row 1 = Font
    CHECK(eng.settings_cursor() == 1);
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
    puts("ALL MPC QUEST V0.4 CORE TESTS PASSED!");
    return 0;
}
