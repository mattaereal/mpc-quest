// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "audio.h"
#include "cartridge.h"

namespace mq {

class Engine {
public:
    void init();

    bool load_cartridge_json(const char* json, size_t len);
    bool load_pad_wav(int slot, const uint8_t* data, size_t size);
    void finalize_kit_audio();

    bool load_save_json(const char* json, size_t len);
    size_t export_save_json(char* out, size_t cap) const;
    bool consume_save_dirty();

    void on_pad(int pad, uint8_t velocity, bool pressed);
    void on_button(Button btn, bool pressed);
    void on_knob(Knob knob, uint8_t value_0_127);
    void on_encoder(int delta);
    void toggle_layout();
    void set_layout(PadLayout layout);

    void tick(float dt);
    void render_frame(uint32_t* fb_xrgb8888);

    // Accessors
    AudioEngine& audio() { return audio_; }
    const AudioEngine& audio() const { return audio_; }
    const Cartridge& cartridge() const { return cart_; }
    const SaveData& save() const { return save_; }
    const RunStats& stats() const { return stats_; }
    const LayerSeqState& seq() const { return seq_; }

    void get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const;
    void get_pad_leds_255(uint8_t out_rgb[kNumPads][3]) const;

    Screen screen() const { return screen_; }
    PadLayout layout() const { return layout_; }
    const char* layout_name() const { return layout_ == PadLayout::Mirrored ? "MIRRORED" : "STANDARD"; }
    int physical_to_kit_slot(int physical_pad) const;
    const char* physical_pad_label(int physical_pad) const;
    uint16_t lesson_physical_mask(const LessonDef& l) const;

    int selected_lesson() const { return selected_lesson_; }
    bool is_lesson_unlocked(int idx) const;
    bool is_watch_mode() const { return watch_mode_; }
    float song_beat() const { return song_beat_; }
    float speed_scale() const { return kSpeedPresets[speed_idx_]; }
    int speed_percent() const { return kSpeedPercents[speed_idx_]; }
    float ghost_mix() const { return ghost_mix_; }
    float backing_vol() const { return backing_vol_; }
    float filter_cutoff() const { return filter_cutoff_; }
    bool quit_requested() const { return exit_action_ != ExitAction::None; }
    ExitAction exit_action() const { return exit_action_; }
    float time_sec() const { return time_sec_; }

    // Ear Echo phase info for renderer
    bool ear_is_call_phase() const;
    int ear_round() const;

    // Visual feedback state for renderer
    float lane_flash(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_[lane] : 0.0f; }
    uint32_t lane_flash_color(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_color_[lane] : 0xFFFFFFFFu; }
    float pad_flash(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_[pad] : 0.0f; }
    HitGrade pad_flash_grade(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_grade_[pad] : HitGrade::None; }

    static constexpr float kPerfectWindowMs = 28.0f;
    static constexpr float kGoodWindowMs = 64.0f;
    static constexpr float kMissWindowMs = 74.0f;
    static int combo_multiplier(uint16_t combo);
    static Rank compute_rank(uint16_t perfect, uint16_t good, uint16_t miss, uint16_t total);
    static uint8_t compute_accuracy(uint16_t perfect, uint16_t good, uint16_t total);

private:
    void remap_lesson_pads(LessonDef& l);
    void start_lesson(int idx, bool watch_only);
    void finish_lesson();
    void update_playing(float dt);
    void update_playing_highway(float dt);
    void update_playing_ear_echo(float dt);
    void update_playing_layer_builder(float dt);
    void update_pad_leds();
    void handle_pad_hit_highway(int physical_pad, uint8_t velocity);
    void handle_pad_hit_ear_echo(int physical_pad, uint8_t velocity);
    void handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity);
    void trigger_kit_slot(int slot, uint8_t velocity, float extra_gain = 1.0f);
    void trigger_backing_window(float prev_beat, float cur_beat);

    static constexpr float kSpeedPresets[3] = {0.60f, 0.80f, 1.00f};
    static constexpr int kSpeedPercents[3] = {60, 80, 100};

    AudioEngine audio_;
    Cartridge cart_;
    SaveData save_;
    RunStats stats_;
    LayerSeqState seq_;

    Screen screen_;
    Screen prev_screen_;
    PadLayout layout_;
    int selected_lesson_;

    bool watch_mode_;
    int speed_idx_;
    float ghost_mix_;     // K1: 0.0 default (OFF in Play mode)
    float backing_vol_;   // K2: 0.78 default (Rhodes & Bass backing)
    float filter_cutoff_; // K3: 1.0 default (open)
    float main_vol_;

    bool shift_held_;
    ExitAction exit_action_;
    bool save_dirty_;

    float time_sec_;
    float song_beat_;
    int last_click_beat_;

    float lane_flash_[kNumLanes];
    uint32_t lane_flash_color_[kNumLanes];
    float pad_flash_[kNumPads];
    HitGrade pad_flash_grade_[kNumPads];
    uint8_t pad_leds_255_[kNumPads][3];
};

} // namespace mq
