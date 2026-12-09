// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "audio.h"
#include "cartridge.h"

namespace mq {

class Engine {
public:
    void init();

    // Load cartridge from JSON buffer (returns true on success)
    bool load_cartridge_json(const char* json, size_t len);

    // Load WAV bytes for a pad slot (0..15)
    bool load_pad_wav(int pad, const uint8_t* data, size_t size);

    // Call after attempting to load WAVs so missing pads get synthesized drums
    void finalize_kit_audio();

    // Load / export save data JSON
    bool load_save_json(const char* json, size_t len);
    size_t export_save_json(char* out, size_t cap) const;
    bool consume_save_dirty();

    // Input events (from hardware MIDI or Web UI)
    void on_pad(int pad, uint8_t velocity, bool pressed);
    void on_button(Button btn, bool pressed);
    void on_knob(Knob knob, uint8_t value_0_127);
    void on_encoder(int delta);

    // Advance simulation by dt seconds (e.g. 1/60s)
    void tick(float dt);

    // Render 320x240 XRGB8888 (0xFFRRGGBB) framebuffer
    void render_frame(uint32_t* fb_xrgb8888);

    // Accessors
    AudioEngine& audio() { return audio_; }
    const AudioEngine& audio() const { return audio_; }
    const Cartridge& cartridge() const { return cart_; }
    const SaveData& save() const { return save_; }
    const RunStats& stats() const { return stats_; }

    // 16 RGB pad LEDs in 0..127 Akai SysEx range
    void get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const;

    // 16 RGB pad LEDs in 0..255 display/web range
    void get_pad_leds_255(uint8_t out_rgb[kNumPads][3]) const;

    Screen screen() const { return screen_; }
    int selected_lesson() const { return selected_lesson_; }
    bool is_lesson_unlocked(int idx) const;
    bool is_watch_mode() const { return watch_mode_; }
    float song_beat() const { return song_beat_; }
    float speed_scale() const { return kSpeedPresets[speed_idx_]; }
    int speed_percent() const { return kSpeedPercents[speed_idx_]; }
    float ghost_mix() const { return ghost_mix_; }
    float filter_cutoff() const { return filter_cutoff_; }
    float filter_reso() const { return filter_reso_; }
    bool quit_requested() const { return quit_requested_; }
    float time_sec() const { return time_sec_; }

    // Visual feedback state for renderer
    float lane_flash(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_[lane] : 0.0f; }
    uint32_t lane_flash_color(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_color_[lane] : 0xFFFFFFFFu; }
    float pad_flash(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_[pad] : 0.0f; }
    HitGrade pad_flash_grade(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_grade_[pad] : HitGrade::None; }

    // Timing grader helpers (exposed for unit tests)
    static constexpr float kPerfectWindowMs = 28.0f;
    static constexpr float kGoodWindowMs = 62.0f;
    static constexpr float kMissWindowMs = 70.0f;
    static int combo_multiplier(uint16_t combo);
    static Rank compute_rank(uint16_t perfect, uint16_t good, uint16_t miss, uint16_t total);
    static uint8_t compute_accuracy(uint16_t perfect, uint16_t good, uint16_t total);

private:
    void start_lesson(int idx, bool watch_only);
    void finish_lesson();
    void update_playing(float dt);
    void update_pad_leds();
    void handle_pad_hit_playing(int pad, uint8_t velocity);
    void trigger_pad_sound(int pad, uint8_t velocity, float extra_gain = 1.0f);

    static constexpr float kSpeedPresets[3] = {0.60f, 0.80f, 1.00f};
    static constexpr int kSpeedPercents[3] = {60, 80, 100};

    AudioEngine audio_;
    Cartridge cart_;
    SaveData save_;
    RunStats stats_;

    Screen screen_ = Screen::CampaignMap;
    Screen prev_screen_ = Screen::CampaignMap;
    int selected_lesson_ = 0;

    bool watch_mode_ = false;
    int speed_idx_ = 0;
    float ghost_mix_ = 0.0f;
    float filter_cutoff_ = 0.0f;
    float filter_reso_ = 0.0f;
    float main_vol_ = 0.0f;

    bool shift_held_ = false;
    bool quit_requested_ = false;
    bool save_dirty_ = false;

    float time_sec_ = 0.0f;
    float song_beat_ = 0.0f;
    int last_click_beat_ = 0;

    float lane_flash_[kNumLanes] = {};
    uint32_t lane_flash_color_[kNumLanes] = {};
    float pad_flash_[kNumPads] = {};
    HitGrade pad_flash_grade_[kNumPads] = {};
    uint8_t pad_leds_255_[kNumPads][3] = {};
};

} // namespace mq
