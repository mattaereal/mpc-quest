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

int test_boot_hub_and_posture_lab() {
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
    eng.render_frame(fb); // Glitch overlay renders cleanly

    // Enter Posture Lab (Pad 4 = index 3)
    eng.on_pad(3, 100, true);
    CHECK(eng.screen() == mq::Screen::PostureLab);
    CHECK(strcmp(eng.physical_pad_finger(0), "L2") == 0);
    CHECK(strcmp(eng.physical_pad_finger(1), "L1") == 0); // Thumbs inner!
    CHECK(strcmp(eng.physical_pad_finger(2), "R1") == 0);
    CHECK(strcmp(eng.physical_pad_finger(3), "R2") == 0);
    eng.on_pad(1, 110, true);
    CHECK(eng.finger_anim(4) > 0.5f); // L1 thumb animated!
    eng.on_button(mq::Button::B3, true); // Warmup drill ON
    CHECK(eng.lab_warmup_active());
    eng.tick(0.5f);
    eng.render_frame(fb);
    puts("[PASS] lotus boot, hacker glitch, 4-mode hub & 2-hand POV Posture Lab");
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
    CHECK(eng.cartridge().lesson_count == 13);

    // Enter Ear Detective hub (Pad 2 = index 1) -> Case 1 unlocked immediately!
    eng.on_pad(1, 100, true);
    CHECK(eng.screen() == mq::Screen::CampaignMap);
    CHECK(eng.hub_lesson_count() == 4);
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
    eng.render_frame(fb); // Renders answer grid cleanly

    // Enter MY TURN (ProveIt) -> starts with 4-beat count-in
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.ear().phase == mq::EarPhase::ProveIt);
    CHECK(eng.song_beat() < -3.5f);

    // Hit all notes cleanly; rank must be capped at C because Hint 3 was used!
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

int test_beat_builder_strict_free_undo_and_mute_jam() {
    static mq::Engine eng;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    eng.init();
    eng.skip_boot();

    uint8_t* json = nullptr;
    size_t jlen = 0;
    CHECK(read_all("cartridges/01-day-one-beats/cartridge.json", &json, &jlen));
    CHECK(eng.load_cartridge_json(reinterpret_cast<const char*>(json), jlen));
    free(json);

    // Enter Beat Builder hub (Pad 3 = index 2)
    eng.on_pad(2, 100, true);
    CHECK(eng.hub_lesson_count() == 2);
    eng.on_button(mq::Button::B3, true); // Intro (Strict/Free config)
    CHECK(eng.builder_strict_default() == true);

    // Toggle to FREE then back to STRICT
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.builder_strict_default() == false);
    eng.on_button(mq::Button::B2, true);
    CHECK(eng.builder_strict_default() == true);

    // Start in Strict mode
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.screen() == mq::Screen::Playing);
    CHECK(eng.seq().phase == mq::BuilderPhase::Recording);

    // Try advancing with empty recipe -> soft gate blocks with message!
    eng.on_button(mq::Button::B3, true);
    CHECK(eng.seq().active_layer == 0);

    // Advance past count-in and record one hit + test short-tap B2 Undo!
    for (int i = 0; i < 300; ++i) eng.tick(0.01f);
    eng.on_pad(0, 115, true);
    CHECK(eng.seq().layer_hits[0] == 1);
    eng.on_button(mq::Button::B2, true);
    eng.tick(0.05f);
    eng.on_button(mq::Button::B2, false); // Short tap = Undo!
    CHECK(eng.seq().layer_hits[0] == 0);

    // Switch to Free mode on project 2, advance through all 4 layers into MuteJam!
    eng.on_button(mq::Button::B1, true); // Map
    eng.on_encoder(1);                   // Sample-First Chord Flip
    eng.on_button(mq::Button::B3, true); // Intro
    eng.on_button(mq::Button::B2, true); // Switch to FREE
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
    puts("[PASS] Beat Builder Strict/Free, Undo & P9-P12 Mute Jam");
    return 0;
}

} // namespace

int main() {
    if (test_boot_hub_and_posture_lab() != 0) return 1;
    if (test_ear_detective_hints_and_grading() != 0) return 1;
    if (test_beat_builder_strict_free_undo_and_mute_jam() != 0) return 1;
    puts("ALL MPC QUEST V0.3 CORE TESTS PASSED!");
    return 0;
}
