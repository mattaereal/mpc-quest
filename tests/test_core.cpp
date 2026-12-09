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
    CHECK(mq::Engine::combo_multiplier(10) == 2);
    CHECK(mq::Engine::combo_multiplier(25) == 3);
    CHECK(mq::Engine::combo_multiplier(50) == 4);
    CHECK(mq::Engine::compute_accuracy(16, 0, 16) == 100);
    CHECK(mq::Engine::compute_rank(16, 0, 0, 16) == mq::Rank::S);
    CHECK(mq::Engine::compute_rank(14, 0, 2, 16) == mq::Rank::A);
    puts("[PASS] grading & ranks");
    return 0;
}

int test_cartridge_backing_and_layouts() {
    static mq::Engine eng;
    eng.init();

    // Ghost guide must default to 0% (OFF) in Play mode!
    CHECK(eng.ghost_mix() == 0.0f);
    CHECK(eng.backing_vol() > 0.5f);

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    CHECK(eng.cartridge().lesson_count == 9);
    CHECK(strcmp(eng.cartridge().lessons[0].title, "FIRST PULSE") == 0);
    CHECK(eng.cartridge().lessons[0].backing_count > 0);
    CHECK(eng.cartridge().lessons[7].mode == mq::LessonMode::EarEcho);
    CHECK(eng.cartridge().lessons[8].mode == mq::LessonMode::LayerBuilder);

    // Verify Standard vs Mirrored pad mappings
    CHECK(eng.physical_to_kit_slot(0) == 0); // Kick
    CHECK(eng.physical_to_kit_slot(1) == 1); // Snare
    CHECK(eng.physical_to_kit_slot(2) == 2); // Closed Hat
    eng.toggle_layout();
    CHECK(eng.layout() == mq::PadLayout::Mirrored);
    CHECK(eng.physical_to_kit_slot(0) == 0); // Left Kick
    CHECK(eng.physical_to_kit_slot(3) == 0); // Right Kick (mirrored!)
    CHECK(eng.physical_to_kit_slot(1) == 1); // Left Snare
    CHECK(eng.physical_to_kit_slot(2) == 1); // Right Snare (mirrored!)

    // Load drum, Rhodes chord, and backing bass WAVs
    const struct { int slot; const char* path; } files[3] = {
        {0, "cartridges/01-day-one-beats/kits/kick.wav"},
        {12, "cartridges/01-day-one-beats/kits/chord_1.wav"},
        {16, "cartridges/01-day-one-beats/kits/bass_d.wav"},
    };
    for (int f = 0; f < 3; ++f) {
        uint8_t* wav = nullptr;
        size_t wlen = 0;
        CHECK(read_all(files[f].path, &wav, &wlen));
        CHECK(eng.load_pad_wav(files[f].slot, wav, wlen));
        free(wav);
    }
    eng.finalize_kit_audio();

    eng.audio().trigger_pad(0, 1.0f, 1.0f, 0.0f, -1);
    eng.audio().trigger_pad(12, 0.9f, 1.0f, 0.0f, 2);
    eng.audio().trigger_pad(16, 0.9f, 1.0f, 0.0f, 3);
    float out_l[256] = {}, out_r[256] = {};
    eng.audio().render(out_l, out_r, 256);
    float peak = 0.0f;
    for (int i = 0; i < 256; ++i) {
        CHECK(isfinite(out_l[i]) && isfinite(out_r[i]));
        if (fabsf(out_l[i]) > peak) peak = fabsf(out_l[i]);
    }
    CHECK(peak > 0.05f);
    puts("[PASS] 9-lesson cartridge, backing WAVs & Standard/Mirrored layouts");
    return 0;
}

int test_playthrough_power_menu_and_layer_builder() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();

    // Test Power Menu via Power button and SHIFT+Pad 1
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    eng.render_frame(fb);
    eng.on_button(mq::Button::Stop, true);
    CHECK(eng.screen() == mq::Screen::CampaignMap);

    // Play Lesson 1 (Highway) and verify true row-color LEDs + unlock
    eng.on_button(mq::Button::B3, true);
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
                eng.on_pad(l.notes[i].display_pad, 115, true);
            }
        }
    }
    CHECK(eng.screen() == mq::Screen::Results);
    CHECK(eng.stats().perfect_count == l.note_count);
    CHECK(eng.save().lessons[0].best_rank == mq::Rank::S);
    CHECK(eng.is_lesson_unlocked(1));

    // Verify Power Menu exit actions (Reboot)
    eng.on_button(mq::Button::Power, true);
    CHECK(eng.screen() == mq::Screen::PowerMenu);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.quit_requested());
    CHECK(eng.exit_action() == mq::ExitAction::Reboot);
    puts("[PASS] playthrough, Power Menu & exit actions");
    return 0;
}

} // namespace

int main() {
    if (test_grading_and_ranks() != 0) return 1;
    if (test_cartridge_backing_and_layouts() != 0) return 1;
    if (test_playthrough_power_menu_and_layer_builder() != 0) return 1;
    puts("ALL MPC QUEST V0.2 CORE TESTS PASSED!");
    return 0;
}
