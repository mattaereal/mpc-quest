// SPDX-License-Identifier: MIT
#include "../src/core/engine.h"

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
    rewind(f);
    uint8_t* b = static_cast<uint8_t*>(malloc(static_cast<size_t>(sz) + 1));
    size_t got = fread(b, 1, static_cast<size_t>(sz), f);
    fclose(f);
    b[got] = 0;
    *out_buf = b;
    *out_len = got;
    return true;
}

int test_grading_and_ranks() {
    CHECK(mq::Engine::combo_multiplier(0) == 1);
    CHECK(mq::Engine::combo_multiplier(9) == 1);
    CHECK(mq::Engine::combo_multiplier(10) == 2);
    CHECK(mq::Engine::combo_multiplier(25) == 3);
    CHECK(mq::Engine::combo_multiplier(50) == 4);

    CHECK(mq::Engine::compute_accuracy(16, 0, 16) == 100);
    CHECK(mq::Engine::compute_accuracy(0, 16, 16) == 70);
    CHECK(mq::Engine::compute_rank(16, 0, 0, 16) == mq::Rank::S);
    CHECK(mq::Engine::compute_rank(14, 2, 0, 16) == mq::Rank::S);
    CHECK(mq::Engine::compute_rank(14, 0, 2, 16) == mq::Rank::A);
    CHECK(mq::Engine::compute_rank(11, 2, 3, 16) == mq::Rank::B);
    CHECK(mq::Engine::compute_rank(5, 2, 9, 16) == mq::Rank::C);
    puts("[PASS] grading & ranks");
    return 0;
}

int test_cartridge_and_wav_loader() {
    static mq::Engine eng;
    eng.init();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    CHECK(eng.cartridge().lesson_count == 5);
    CHECK(strcmp(eng.cartridge().lessons[0].title, "FIRST PULSE") == 0);
    CHECK(eng.cartridge().lessons[0].note_count == 16);
    CHECK((eng.cartridge().lessons[0].required_pads_mask & (1u << 0)) != 0);
    CHECK((eng.cartridge().lessons[0].required_pads_mask & (1u << 4)) != 0);

    // Load both PCM 16-bit (kick.wav) and IEEE float 32-bit (snare.wav)
    const struct { int pad; const char* path; } files[2] = {
        {0, "cartridges/01-day-one-beats/kits/kick.wav"},
        {4, "cartridges/01-day-one-beats/kits/snare.wav"},
    };
    for (int f = 0; f < 2; ++f) {
        uint8_t* wav = nullptr;
        size_t wlen = 0;
        CHECK(read_all(files[f].path, &wav, &wlen));
        CHECK(eng.load_pad_wav(files[f].pad, wav, wlen));
        free(wav);
        CHECK(eng.audio().is_pad_loaded(files[f].pad));
    }
    eng.finalize_kit_audio();

    eng.audio().trigger_pad(0, 1.0f, 1.0f, 0.0f, -1);
    eng.audio().trigger_pad(4, 1.0f, 1.0f, 0.0f, -1);
    float out_l[256] = {}, out_r[256] = {};
    eng.audio().render(out_l, out_r, 256);
    float peak = 0.0f;
    for (int i = 0; i < 256; ++i) {
        CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
        float a = fabsf(out_l[i]);
        if (a > peak) peak = a;
    }
    CHECK(peak > 0.05f);
    puts("[PASS] cartridge JSON & WAV (PCM + float) audio engine");
    return 0;
}

int test_save_roundtrip() {
    mq::SaveData s = {};
    s.total_hits = 123;
    s.best_combo = 32;
    s.lessons[0].best_score = 4200;
    s.lessons[0].best_accuracy = 98;
    s.lessons[0].best_rank = mq::Rank::S;
    s.lessons[0].clears = 3;

    char buf[4096];
    size_t n = mq::serialize_save_json(s, buf, sizeof(buf));
    CHECK(n > 20);

    mq::SaveData parsed = {};
    CHECK(mq::parse_save_json(buf, n, parsed));
    CHECK(parsed.total_hits == 123);
    CHECK(parsed.best_combo == 32);
    CHECK(parsed.lessons[0].best_score == 4200);
    CHECK(parsed.lessons[0].best_accuracy == 98);
    CHECK(parsed.lessons[0].best_rank == mq::Rank::S);
    CHECK(parsed.lessons[0].clears == 3);
    puts("[PASS] save.json roundtrip");
    return 0;
}

int test_full_lesson_playthrough_and_render() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();

    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.is_lesson_unlocked(0));
    CHECK(!eng.is_lesson_unlocked(1));

    // Open Lesson 1 via B3, then start via B3
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::LessonIntro);
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Playing);

    const mq::LessonDef& l = eng.cartridge().lessons[0];
    bool triggered[mq::kMaxNotes] = {};
    for (int step = 0; step < 3000 && eng.screen() == mq::Screen::Playing; ++step) {
        eng.tick(0.01f);
        float b = eng.song_beat();
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!triggered[i] && b >= l.notes[i].beat) {
                triggered[i] = true;
                eng.on_pad(l.notes[i].pad, 115, true);
            }
        }
        if (step == 350) {
            eng.render_frame(fb);
        }
    }

    CHECK(eng.screen() == mq::Screen::Results);
    CHECK(eng.stats().perfect_count == l.note_count);
    CHECK(eng.stats().miss_count == 0);
    CHECK(eng.save().lessons[0].best_rank == mq::Rank::S);
    CHECK(eng.is_lesson_unlocked(1));
    CHECK(eng.consume_save_dirty());

    uint32_t non_bg = 0;
    for (int i = 0; i < mq::kScreenW * mq::kScreenH; ++i) {
        if (fb[i] != fb[0]) ++non_bg;
    }
    CHECK(non_bg > 5000);
    puts("[PASS] full lesson playthrough, unlock & 320x240 render");
    return 0;
}

} // namespace

int main() {
    if (test_grading_and_ranks() != 0) return 1;
    if (test_cartridge_and_wav_loader() != 0) return 1;
    if (test_save_roundtrip() != 0) return 1;
    if (test_full_lesson_playthrough_and_render() != 0) return 1;
    puts("ALL MPC QUEST CORE TESTS PASSED!");
    return 0;
}
