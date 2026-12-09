// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "audio.h"
#include "cartridge.h"

namespace mq {

class Engine {
public:
    void init();
    void skip_boot(); // Helper for unit tests or instant skip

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
    const EarState& ear() const { return ear_; }

    void get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const;
    void get_pad_leds_255(uint8_t out_rgb[kNumPads][3]) const;

    Screen screen() const { return screen_; }
    ChallengeHub active_hub() const { return active_hub_; }
    PadLayout layout() const { return layout_; }
    const char* layout_name() const { return layout_ == PadLayout::Mirrored ? "MIRRORED" : "STANDARD"; }
    bool builder_strict_default() const { return builder_strict_; }

    int physical_to_kit_slot(int physical_pad) const;
    const char* physical_pad_label(int physical_pad) const;
    // Piano finger code for a physical pad in current layout ("L2", "L1", "R1", "R2", etc.)
    const char* physical_pad_finger(int physical_pad) const;
    // Finger index 0..9 (0=L5 pinky .. 4=L1 thumb, 5=R1 thumb .. 9=R5 pinky)
    int physical_pad_finger_idx(int physical_pad) const;
    uint16_t lesson_physical_mask(const LessonDef& l) const;

    // Mode-filtered lesson list for current ChallengeHub
    int hub_lesson_count() const;
    int hub_lesson_at(int list_pos) const;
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
    float boot_progress() const { return clampf_inline(boot_timer_ / kBootDuration, 0.0f, 1.0f); }
    float transition_timer() const { return transition_timer_; }
    bool lab_warmup_active() const { return lab_warmup_active_; }
    float finger_anim(int finger_0_9) const {
        return (finger_0_9 >= 0 && finger_0_9 < 10) ? finger_anim_[finger_0_9] : 0.0f;
    }

    // Visual feedback state for renderer
    float lane_flash(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_[lane] : 0.0f; }
    uint32_t lane_flash_color(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_color_[lane] : 0xFFFFFFFFu; }
    float pad_flash(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_[pad] : 0.0f; }
    HitGrade pad_flash_grade(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_grade_[pad] : HitGrade::None; }

    // Layer Builder helper: returns layer title & recipe prompt for layer 0..3
    static const char* builder_layer_name(bool sample_first, int layer);
    static const char* builder_layer_prompt(bool sample_first, int layer);
    bool builder_layer_recipe_complete(int layer) const;
    Rank current_run_rank() const;
    uint8_t current_run_accuracy() const;

    static constexpr float kBootDuration = 1.25f;
    static constexpr float kTransitionDuration = 0.14f;
    static constexpr float kPerfectWindowMs = 28.0f;
    static constexpr float kGoodWindowMs = 64.0f;
    static constexpr float kMissWindowMs = 74.0f;
    static constexpr float kEarPerfectWindowMs = 38.0f;
    static constexpr float kEarGoodWindowMs = 85.0f;
    static constexpr float kEarMissWindowMs = 95.0f;

    static int combo_multiplier(uint16_t combo);
    static Rank compute_rank(uint16_t perfect, uint16_t good, uint16_t miss, uint16_t total);
    static uint8_t compute_accuracy(uint16_t perfect, uint16_t good, uint16_t total);

private:
    static float clampf_inline(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
    void set_screen(Screen next);
    void enter_hub(ChallengeHub hub);
    void remap_lesson_pads(LessonDef& l);
    void build_recipe_targets(const LessonDef& l);
    void start_lesson(int idx, bool watch_only);
    void finish_lesson();
    void update_playing(float dt);
    void update_playing_highway(float dt);
    void update_playing_ear_detective(float dt);
    void update_playing_layer_builder(float dt);
    void update_posture_lab(float dt);
    void update_pad_leds();
    void handle_pad_hit_highway(int physical_pad, uint8_t velocity);
    void handle_pad_hit_ear_detective(int physical_pad, uint8_t velocity);
    void handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity);
    void trigger_kit_slot(int slot, uint8_t velocity, float extra_gain = 1.0f);
    void trigger_backing_window(float prev_beat, float cur_beat);
    void trigger_finger_anim_for_pad(int physical_pad);
    int kit_slot_to_builder_layer(bool sample_first, int kit_slot) const;

    static constexpr float kSpeedPresets[3] = {0.60f, 0.80f, 1.00f};
    static constexpr int kSpeedPercents[3] = {60, 80, 100};

    AudioEngine audio_;
    Cartridge cart_;
    SaveData save_;
    RunStats stats_;
    LayerSeqState seq_;
    EarState ear_;

    Screen screen_;
    Screen prev_screen_;
    ChallengeHub active_hub_;
    PadLayout layout_;
    bool builder_strict_;
    int selected_lesson_;

    bool watch_mode_;
    int speed_idx_;
    float ghost_mix_;
    float backing_vol_;
    float filter_cutoff_;
    float main_vol_;

    bool shift_held_;
    bool b2_held_;
    float b2_hold_time_;
    ExitAction exit_action_;
    bool save_dirty_;

    float time_sec_;
    float boot_timer_;
    float transition_timer_;
    float song_beat_;
    int last_click_beat_;

    // Posture Lab warmup groove state
    bool lab_warmup_active_;
    float lab_beat_;
    int lab_last_step_;

    float lane_flash_[kNumLanes];
    uint32_t lane_flash_color_[kNumLanes];
    float pad_flash_[kNumPads];
    HitGrade pad_flash_grade_[kNumPads];
    float finger_anim_[10]; // 0=L5 .. 4=L1, 5=R1 .. 9=R5
    uint8_t pad_leds_255_[kNumPads][3];
};

} // namespace mq
