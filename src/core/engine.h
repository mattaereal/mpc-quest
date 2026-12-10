// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"
#include "audio.h"
#include "cartridge.h"

namespace mq {

class Engine {
public:
    void init();
    void skip_boot();

    bool load_cartridge_json(const char* json, size_t len);
    bool prepare_cartridge_json(const char* json, size_t len);
    void commit_prepared_cartridge();
    bool load_pad_wav(int slot, const uint8_t* data, size_t size);
    void finalize_kit_audio();

    // Multi-cartridge registry & host switch signaling
    void clear_cartridge_registry();
    bool register_cartridge_info(const CartridgeInfo& info);
    void set_active_cartridge_index(int idx);
    int cartridge_count() const { return cart_reg_count_; }
    int active_cartridge_index() const { return active_cart_idx_; }
    const CartridgeInfo* cartridge_info(int idx) const {
        return (idx >= 0 && idx < cart_reg_count_) ? &cart_reg_[idx] : nullptr;
    }
    int requested_cartridge_idx() const { return requested_cart_idx_; }
    void clear_cartridge_request() { requested_cart_idx_ = -1; }
    void request_cartridge_switch(int idx);

    // Phase 5 Sandbox Export signaling & non-blocking toast
    bool export_requested() const { return export_requested_; }
    void clear_export_request() { export_requested_ = false; }
    bool consume_export_request() { bool r = export_requested_; export_requested_ = false; return r; }
    void notify_export_complete(bool ok, const char* path_label);
    bool export_done_for_run() const { return export_done_for_run_; }
    float toast_timer() const { return toast_timer_; }
    bool toast_is_error() const { return toast_is_error_; }
    const char* toast_line1() const { return toast_line1_; }
    const char* toast_line2() const { return toast_line2_; }
    void show_toast(const char* line1, const char* line2, bool is_error = false, float duration = 3.0f);

    bool load_save_json(const char* json, size_t len);
    size_t export_save_json(char* out, size_t cap) const;
    bool consume_save_dirty();

    void on_pad(int pad, uint8_t velocity, bool pressed);
    void on_aftertouch(int pad, uint8_t pressure_0_127);
    void on_button(Button btn, bool pressed);
    void on_knob(Knob knob, uint8_t value_0_127);
    void on_encoder(int delta);
    void toggle_layout();
    void set_layout(PadLayout layout);
    void set_theme(UiTheme theme);
    void set_font(UiFont font);
    void cycle_theme(int delta);
    void cycle_font(int delta);
    void reset_progress();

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
    const DojoState& dojo() const { return dojo_; }
    const KnobLabState& knob_lab() const { return klab_; }
    const ChopLabState& chop_lab() const { return clab_; }
    const ScaleLabState& scale_lab() const { return slab_; }

    void get_pad_leds_127(uint8_t out_rgb[kNumPads][3]) const;
    void get_pad_leds_255(uint8_t out_rgb[kNumPads][3]) const;
    void get_button_leds(uint8_t out_btn[static_cast<int>(Button::Count)]) const;

    Screen screen() const { return screen_; }
    Screen prev_screen() const { return prev_screen_; }
    ChallengeHub active_hub() const { return active_hub_; }
    PadLayout layout() const { return layout_; }
    const char* layout_name() const { return layout_ == PadLayout::Mirrored ? "MIRRORED" : "STANDARD"; }
    UiTheme theme() const { return theme_; }
    UiFont font() const { return font_; }
    static const char* theme_name(UiTheme t);
    static const char* font_name(UiFont f);
    const char* theme_name() const { return theme_name(theme_); }
    const char* font_name() const { return font_name(font_); }
    int settings_cursor() const { return settings_cursor_; }
    bool settings_reset_confirm() const { return settings_reset_confirm_; }
    int power_cursor() const { return power_cursor_; }
    bool power_confirm() const { return power_confirm_; }
    bool builder_strict_default() const { return builder_strict_; }
    bool knob_blind_default() const { return knob_blind_; }
    bool is_paused() const { return paused_; }

    int physical_to_kit_slot(int physical_pad) const;
    int studio_bass_slot() const;
    const char* physical_pad_label(int physical_pad) const;
    const char* physical_pad_finger(int physical_pad) const;
    int physical_pad_finger_idx(int physical_pad) const;
    uint16_t lesson_physical_mask(const LessonDef& l) const;

    int hub_lesson_count() const;
    int hub_lesson_count_for(ChallengeHub hub) const;
    int hub_cleared_count_for(ChallengeHub hub) const;
    int hub_lesson_at(int list_pos) const;
    int selected_lesson() const { return selected_lesson_; }
    bool is_lesson_unlocked(int idx) const;
    const LessonProgress* progress_for_lesson(int idx) const;
    bool is_watch_mode() const { return watch_mode_; }
    bool is_loop_section() const { return loop_section_; }
    float loop_start_beat() const { return loop_start_beat_; }
    bool is_note_repeat_held() const { return note_repeat_held_; }
    NoteRepeatDiv note_repeat_div() const { return nr_div_; }
    PadFxMode active_pad_fx() const { return active_pad_fx_; }
    static const char* pad_fx_name(PadFxMode m);
    static const char* note_repeat_name(NoteRepeatDiv d);
    float song_beat() const { return song_beat_; }
    float speed_scale() const { return kSpeedPresets[speed_idx_]; }
    int speed_percent() const { return kSpeedPercents[speed_idx_]; }
    float ghost_mix() const { return ghost_mix_; }
    float backing_vol() const { return backing_vol_; }
    float filter_cutoff() const { return filter_cutoff_; }
    bool quit_requested() const { return exit_action_ != ExitAction::None; }
    ExitAction exit_action() const { return exit_action_; }
    void clear_exit_action() { exit_action_ = ExitAction::None; }
    float time_sec() const { return time_sec_; }
    float boot_progress() const { return clampf_inline(boot_timer_ / kBootDuration, 0.0f, 1.0f); }
    float transition_timer() const { return transition_timer_; }
    bool lab_warmup_active() const { return lab_warmup_active_; }
    float finger_anim(int finger_0_9) const {
        return (finger_0_9 >= 0 && finger_0_9 < 10) ? finger_anim_[finger_0_9] : 0.0f;
    }

    // Dynamic knob labels for Browser Simulator HUD
    const char* knob_hud_label(int k_idx_0_2) const;

    float lane_flash(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_[lane] : 0.0f; }
    uint32_t lane_flash_color(int lane) const { return (lane >= 0 && lane < 4) ? lane_flash_color_[lane] : 0xFFFFFFFFu; }
    float pad_flash(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_[pad] : 0.0f; }
    HitGrade pad_flash_grade(int pad) const { return (pad >= 0 && pad < 16) ? pad_flash_grade_[pad] : HitGrade::None; }

    // Beat Builder instrument role & color helpers (100% locked across screen & physical pads!)
    static int builder_layer_role(bool sample_first, int layer); // returns 0=Kick, 1=Snare, 2=Hat, 3=Chord
    static Rgb builder_layer_color(bool sample_first, int layer);
    static const char* builder_layer_name(bool sample_first, int layer);
    static const char* builder_layer_prompt(bool sample_first, int layer);
    uint16_t builder_layer_allowed_phys_mask(bool sample_first, int layer) const;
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
    static const char* button_short_name(Button btn);
    static const char* fx_param_name(KnobFxParam fx);
    static const char* fx_full_name(KnobFxParam fx);
    static const char* fx_what_desc(KnobFxParam fx);
    static const char* fx_sound_desc(KnobFxParam fx);
    int knob_lab_unique_fx(const LessonDef& l, Knob out_knob[3], KnobFxParam out_fx[3]) const;
    static void format_scale_note(const char* root_name, int semitones, char* out, size_t cap);
    static const char* scale_degree_label(int semitones);

private:
    static float clampf_inline(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
    void set_screen(Screen next);
    void enter_hub(ChallengeHub hub);
    void remap_lesson_pads(LessonDef& l);
    void build_recipe_targets(const LessonDef& l);
    void start_lesson(int idx, bool watch_only);
    void finish_lesson();
    void leave_playing_to_map();
    void update_playing(float dt);
    void update_playing_highway(float dt);
    void update_playing_ear_detective(float dt);
    void update_playing_layer_builder(float dt);
    void update_playing_dojo(float dt);
    void update_playing_knob_lab(float dt);
    void update_playing_chop_lab(float dt);
    void update_playing_scale_lab(float dt);
    void update_posture_lab(float dt);
    void update_leds();
    void handle_pad_hit_highway(int physical_pad, uint8_t velocity);
    void handle_pad_hit_ear_detective(int physical_pad, uint8_t velocity);
    void handle_pad_hit_layer_builder(int physical_pad, uint8_t velocity);
    void handle_pad_hit_chop_lab(int physical_pad, uint8_t velocity);
    void handle_pad_hit_scale_lab(int physical_pad, uint8_t velocity);
    void handle_dojo_input(Button btn, int physical_pad);
    void trigger_chop_slice(int slice_idx, uint8_t velocity, bool sloppy_preview);
    void trigger_scale_pad(int pad, uint8_t velocity, bool extra_oct);
    void trigger_dojo_payoff(uint8_t payoff_fx);
    void start_dojo_drill(bool reset_stage_auto);
    void init_knob_stage(uint16_t stage_idx);
    void init_knob_explore(uint8_t fx_idx);
    void start_knob_challenge();
    void submit_knob_lock_in();
    void apply_knob_lab_fx(bool use_target_preview);
    float get_knob_lab_fx_val(KnobFxParam fx) const;
    void set_knob_lab_fx_val(KnobFxParam fx, float norm);
    void trigger_kit_slot(int slot, uint8_t velocity, float extra_gain = 1.0f);
    void trigger_backing_window(float prev_beat, float cur_beat, float gain_override = -1.0f);
    void trigger_finger_anim_for_pad(int physical_pad);
    int kit_slot_to_builder_layer(bool sample_first, int kit_slot) const;
    LessonProgress& get_or_create_progress(const char* lesson_id, int fallback_idx);
    void builder_undo();
    void builder_redo();
    void builder_clear_layer(uint8_t ly);
    void double_studio_sequence();
    void update_studio_mentor();
    void handle_tap_tempo();
    void restore_mix_for_exit();
    void execute_power_selection();
    void activate_settings_row(int dir);

    static constexpr float kSpeedPresets[3] = {0.60f, 0.80f, 1.00f};
    static constexpr int kSpeedPercents[3] = {60, 80, 100};

    AudioEngine audio_;
    Cartridge cart_;
    Cartridge staging_cart_; // Off-stack staging buffer for safe JSON parsing!
    SaveData save_;
    RunStats stats_;
    LayerSeqState seq_;
    EarState ear_;
    DojoState dojo_;
    KnobLabState klab_;
    ChopLabState clab_;
    ScaleLabState slab_;

    CartridgeInfo cart_reg_[kMaxCartridges];
    int cart_reg_count_;
    int active_cart_idx_;
    int requested_cart_idx_;

    bool export_requested_;
    bool export_done_for_run_;
    float toast_timer_;
    bool toast_is_error_;
    char toast_line1_[52];
    char toast_line2_[52];

    uint32_t stage_base_score_;
    uint16_t stage_base_combo_;
    uint16_t stage_base_max_combo_;

    Screen screen_;
    Screen prev_screen_;
    ChallengeHub active_hub_;
    PadLayout layout_;
    UiTheme theme_;
    UiFont font_;
    int settings_cursor_;
    bool settings_reset_confirm_;
    int power_cursor_;
    bool power_confirm_;
    bool builder_strict_;
    bool knob_blind_;
    bool paused_;
    int selected_lesson_;

    bool watch_mode_;
    bool loop_section_;
    float loop_start_beat_;
    int speed_idx_;
    float ghost_mix_;
    float backing_vol_;
    float filter_cutoff_;
    float main_vol_;

    // Snapshot of performance mix before entering Knob Lab
    bool mix_saved_;
    float saved_ghost_mix_;
    float saved_backing_vol_;
    float saved_filter_cutoff_;
    uint8_t raw_knobs_[5];

    bool shift_held_;
    bool erase_held_;
    bool erase_used_;
    bool note_repeat_held_;
    NoteRepeatDiv nr_div_;
    uint16_t held_pad_mask_;
    uint8_t pad_pressure_[kNumPads];
    float nr_accum_beats_;
    PadFxMode active_pad_fx_;
    float tap_times_[4];
    int tap_count_;
    float last_tap_time_;
    bool loop_score_frozen_;
    bool dojo_stage_manual_;
    bool b2_held_;
    float b2_hold_time_;
    ExitAction exit_action_;
    bool save_dirty_;

    float time_sec_;
    float boot_timer_;
    float transition_timer_;
    float song_beat_;
    int last_click_beat_;

    bool lab_warmup_active_;
    float lab_beat_;
    int lab_last_step_;

    float lane_flash_[kNumLanes];
    uint32_t lane_flash_color_[kNumLanes];
    float pad_flash_[kNumPads];
    HitGrade pad_flash_grade_[kNumPads];
    float finger_anim_[10];
    uint8_t pad_leds_255_[kNumPads][3];
    uint8_t btn_leds_[static_cast<int>(Button::Count)];
};

} // namespace mq
