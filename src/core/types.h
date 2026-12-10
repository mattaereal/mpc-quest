// SPDX-License-Identifier: MIT
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace mq {

constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kSampleRate = 44100;
constexpr int kNumPads = 16;
constexpr int kNumBackingSlots = 8;
constexpr int kTotalSampleSlots = kNumPads + kNumBackingSlots; // 0..15 pads, 16..23 backing
constexpr int kNumLanes = 4;
constexpr int kNumRows = 4;
constexpr int kMaxLessons = 24;
constexpr int kMaxSaveLessons = 192; // 8 cartridges * 24 lessons
constexpr int kMaxCartridges = 8;
constexpr int kMaxNotes = 512;
constexpr int kMaxBackingNotes = 256;
constexpr int kMaxDojoPool = 128;
constexpr int kMaxKnobPool = 64;
constexpr int kMaxChopLessons = 8;
constexpr int kMaxChopSlices = 64;
constexpr int kMaxScaleLessons = 8;
constexpr int kPeakBins = 256;
constexpr int kMaxVoices = 24;
constexpr int kSeqSteps = 32;     // Default 2 bars of 16th notes
constexpr int kSeqMaxSteps = 64;  // Expandable to 4 bars via SHIFT+P3 DOUBLE SEQ!
constexpr int kSeqLayers = 4;
constexpr int kUndoCap = 64;

// Sample pool: 4,194,304 int16 samples (~8 MB in .bss, ~95s mono at 44.1 kHz)
constexpr uint32_t kSamplePoolCapacity = 4u * 1024u * 1024u;

struct Rgb {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

constexpr uint32_t rgb32(uint8_t r, uint8_t g, uint8_t b) {
    return 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
}

// Physical pad rows (0 = bottom Pads 1-4, 3 = top Pads 13-16)
constexpr Rgb kRowColors[kNumRows] = {
    {0x00, 0xE5, 0xFF}, // Row 0 (Pads 1-4): Cyan
    {0xFF, 0xAA, 0x00}, // Row 1 (Pads 5-8): Amber
    {0xFF, 0x33, 0xCC}, // Row 2 (Pads 9-12): Magenta
    {0x55, 0xFF, 0x44}, // Row 3 (Pads 13-16): Lime
};

// 8 distinct colors for the 8-Mode Challenge Hub (Pads 1-8)
constexpr Rgb kHubColors[8] = {
    {0x00, 0xE5, 0xFF}, // 0 Beat Highway: Cyan
    {0xFF, 0xAA, 0x00}, // 1 Ear Detective: Amber
    {0xFF, 0x33, 0xCC}, // 2 Beat Builder: Magenta
    {0x55, 0xFF, 0x44}, // 3 Posture Lab: Lime
    {0xB0, 0x66, 0xFF}, // 4 Shortcut Dojo: Electric Violet
    {0x00, 0xFF, 0xB8}, // 5 Knob & Filter Lab: Mint Teal
    {0xFF, 0x4E, 0x42}, // 6 Chop Lab: Coral Red
    {0x2E, 0x88, 0xFF}, // 7 16-Levels Scale Lab: Cobalt Blue
};

// Beat Builder locked per-instrument colors (100% identical on screen row & physical pad LED!)
// Role indices: 0 = Kick (Cyan), 1 = Snare (Amber), 2 = Hi-Hat (Magenta), 3 = Chords (Lime)
constexpr Rgb kInstrumentColors[4] = {
    {0x00, 0xE5, 0xFF}, // Kick   -> Cyan
    {0xFF, 0xAA, 0x00}, // Snare  -> Amber
    {0xFF, 0x33, 0xCC}, // Hi-Hat -> Magenta
    {0x55, 0xFF, 0x44}, // Chords -> Lime
};

constexpr const char* kRowRoleNamesStd[kNumRows] = {
    "CORE: KICK/SNAR/HATS",
    "VARS: 808/CLAP/RIDE",
    "PERC: TOMS/RIM/PERC",
    "CHORDS & SAMPLE CHOPS",
};

constexpr const char* kRowRoleNamesMir[kNumRows] = {
    "L+R: KICK/SNAR/SNAR/KICK",
    "L+R: HAT/CLAP/HAT/OHAT",
    "PERC: TOMS/RIM/RIDE",
    "CHORDS & SAMPLE CHOPS",
};

inline int pad_col(int pad) { return pad & 3; }
inline int pad_row(int pad) { return (pad >> 2) & 3; }

enum class PadLayout : uint8_t {
    Standard = 0, // Akai MPC / Melodics
    Mirrored = 1, // Quest for Groove two-hand symmetric
};

// 8-Mode Challenge Hub (all unlocked Day 1)
enum class ChallengeHub : uint8_t {
    BeatHighway = 0,
    EarDetective = 1,
    BeatBuilder = 2,
    PostureLab = 3,
    ShortcutDojo = 4,
    KnobLab = 5,
    ChopLab = 6,
    ScaleLab = 7,
    Count = 8,
};

enum class Button : uint8_t {
    B1 = 0,
    B2,
    B3,
    Play,
    Stop,
    Shift,
    Minus,
    Plus,
    WheelPush,
    PadFx,
    KnobFx,
    Sample,
    Seq,
    Erase,
    NoteRepeat,
    PadBank,
    Chop,
    Mute,
    Loop,
    SixteenLevels,
    SampleSelect,
    TapTempo,
    SampleRecord,
    SeqRecord,
    Power,
    Count
};

enum class Knob : uint8_t {
    MainVolume = 0,
    K1,
    K2,
    K3,
    Fader,
    Count
};

enum class KnobFxParam : uint8_t {
    LowPass = 0,
    Resonance = 1,
    HighPass = 2,
    Pan = 3,
    GateRate = 4,
    GateDepth = 5,
};

enum class SynthVoiceType : uint8_t {
    None = 0,
    Kick,
    Snare,
    ClosedHat,
    OpenHat,
    Clap,
    Rim,
    TomLow,
    TomHigh,
    Chord1,
    Chord2,
    Bass,
    Perc,
    Ride,
};

enum class LessonMode : uint8_t {
    BeatHighway = 0,
    EarEcho,
    LayerBuilder,
    ShortcutDojo,
    KnobLab,
    ChopLab,
    ScaleLab,
};

enum class HitGrade : uint8_t {
    None = 0,
    Perfect,
    Good,
    Miss,
};

enum class Rank : uint8_t {
    None = 0,
    C,
    B,
    A,
    S,
};

enum class Screen : uint8_t {
    Boot = 0,
    ModeSelect,
    CampaignMap,
    LessonIntro,
    Playing,
    Results,
    PostureLab,
    HelpOverlay,
    Settings,
    PowerMenu,
};

enum class ExitAction : uint8_t {
    None = 0,
    ReturnToSelector,
    Reboot,
    PowerOff,
    LaunchMpcApp,
};

enum class UiTheme : uint8_t {
    NightDeck = 0,
    MpcClassic = 1,
    StudioDay = 2,
    VintageLcd = 3,
    Synthwave = 4,
    HighContrast = 5,
    Count = 6,
};

enum class UiFont : uint8_t {
    ModernSans = 0,
    BoldDisplay = 1,
    RetroPixel = 2,
    Count = 3,
};

enum class EarPhase : uint8_t {
    Listen = 0,
    ProveIt = 1,
};

enum class BuilderPhase : uint8_t {
    Recording = 0,
    MuteJam = 1,
};

enum class ChopPhase : uint8_t {
    Snipe = 0, // Part A: Transient Sniper
    Flip = 1,  // Part B: Guided Flip Highway
    Jam = 2,   // Part B+: Free Chop Jam
};

enum class ScaleStage : uint8_t {
    Root = 0,   // Stage 1: Find the Root on Beat 1
    Phrase = 1, // Stage 2: Guided Bass/Melody Phrase
    Jam = 2,    // Stage 3: Free In-Key Jam
};

struct WaveformPeaks {
    int8_t min_val[kPeakBins]; // [-127, 127]
    int8_t max_val[kPeakBins]; // [-127, 127]
    bool valid;
};

struct ChopSliceDef {
    float target_ms;
    float end_ms;
    float init_offset_ms;
    char label[12];
};

struct ChopLabMeta {
    uint8_t source_slot;
    uint8_t slice_count;
    uint16_t slice_offset;
};

struct ScaleLabMeta {
    uint8_t base_slot;
    uint8_t scale_size;
    int8_t semitones[kNumPads];
    uint16_t root_mask;
    uint16_t fifth_mask;
    bool monophonic;
    char scale_name[20];
    char root_name[6];
    char chords[4][10]; // Bar 0..3 chord display labels
};

struct CartridgeInfo {
    char id[48];
    char title[48];
    char author[36];
    char slug[64];
    uint8_t lesson_count;
    bool loaded_ok;
};

struct PadDef {
    char name[24];
    char sample_path[96];
    float gain;
    float pan;
    int8_t choke_group;
    SynthVoiceType synth_fallback;
};

struct NoteEvent {
    float beat;
    uint8_t pad;         // Canonical Standard kit slot 0..15 (or 0..23 for backing)
    uint8_t velocity;
    bool accent;
    uint8_t display_pad; // Mapped physical pad index 0..15
    bool hit;
    bool missed;
    bool ghost_played;
};

struct ShortcutStep {
    char scenario[46];   // Musical context prompt (e.g. "DEAD AIR ON KICK -> TRIM IT!")
    char feature[24];    // Feature name (e.g. "TRIM SAMPLE")
    char hint[18];       // Exact combo text (e.g. "SHIFT + P13")
    char what[92];       // Plain-English explanation of what this MPC feature does
    char when[92];       // Real beatmaking situation when to use it
    Button btn;          // Target Button (or Button::Count if pad combo)
    int8_t pad;          // Physical pad 0..15 if btn == Button::Count, else -1
    bool needs_shift;
    float time_limit_s;  // 0 = Studio Pace (no timer)
    uint8_t payoff_fx;   // 0..12
};

struct KnobTarget {
    char label[28];      // Stage title (e.g. "UNDERWATER INTRO")
    char cue[44];        // Listening cue (e.g. "HIGHS VANISH, KICK STAYS WARM")
    Knob knob;           // Knob::K1..K3
    KnobFxParam fx;      // AudioEngine FX parameter controlled by this knob
    float target;        // 0..1 normalized target
    float tolerance;     // e.g. 0.08f
    float hold_s;        // Lock hold duration (~0.6s)
    // Optional second knob target (if knob2 != Knob::Count)
    Knob knob2;
    KnobFxParam fx2;
    float target2;
    // Context FX presets when stage begins
    float init_lpf;
    float init_reso;
    float init_hpf;
    float init_pan;
    float init_gate_rate;
    float init_gate_depth;
    bool needs_headphones;
};

struct LessonDef {
    char id[32];
    char title[36];
    char subtitle[48];
    char tip[96];
    uint8_t tier;
    LessonMode mode;
    float bpm;
    uint8_t bars;
    uint8_t count_in_beats;
    bool sample_first;
    uint16_t required_pads_mask;
    uint16_t note_count;
    NoteEvent notes[kMaxNotes];
    uint16_t backing_count;
    NoteEvent backing[kMaxBackingNotes];
    // Zero-bloat pool slice for ShortcutDojo (dojo_pool) or KnobLab (knob_pool)
    uint16_t sub_offset;
    uint16_t sub_count;
};

struct Cartridge {
    char id[48];
    char title[48];
    char author[36];
    char license[24];
    char version[16];
    PadDef pads[kTotalSampleSlots];
    uint8_t lesson_count;
    LessonDef lessons[kMaxLessons];
    uint16_t dojo_pool_count;
    ShortcutStep dojo_pool[kMaxDojoPool];
    uint16_t knob_pool_count;
    KnobTarget knob_pool[kMaxKnobPool];
    uint16_t chop_pool_count;
    ChopLabMeta chop_pool[kMaxChopLessons];
    uint16_t chop_slice_count;
    ChopSliceDef chop_slices[kMaxChopSlices];
    uint16_t scale_pool_count;
    ScaleLabMeta scale_pool[kMaxScaleLessons];
};

struct LessonProgress {
    char id[32];
    uint32_t best_score;
    uint8_t best_accuracy;
    Rank best_rank;
    uint16_t clears;
};

struct SaveData {
    uint32_t total_hits;
    uint16_t best_combo;
    uint8_t layout;         // 0 = Standard, 1 = Mirrored
    uint8_t builder_strict; // 1 = Strict recipe, 0 = Free open
    uint8_t knob_blind;     // 0 = Guided (max A), 1 = Blind Ear (max S)
    uint8_t theme;          // 0..5 UiTheme
    uint8_t font;           // 0..2 UiFont
    uint8_t lesson_count;
    LessonProgress lessons[kMaxSaveLessons];
};

struct RunStats {
    uint32_t score;
    uint16_t combo;
    uint16_t max_combo;
    uint16_t perfect_count;
    uint16_t good_count;
    uint16_t miss_count;
    uint16_t stray_hits;
    uint16_t total_notes;
    HitGrade last_grade;
    float last_offset_ms;
    float grade_timer;
    bool new_best;
    bool unlocked_next;
};

struct UndoEntry {
    uint8_t step;
    uint8_t slot;
};

enum class PadFxMode : uint8_t {
    None = 0,
    Repeat8,
    Repeat16,
    Repeat32,
    TapeStop,
    DubThrow,
    Lofi12Bit,
};

enum class NoteRepeatDiv : uint8_t {
    Eighth = 0,
    Sixteenth,
    Triplet16,
    ThirtySecond,
};

struct LayerSeqState {
    BuilderPhase phase;
    bool strict_mode;
    uint8_t active_layer; // 0..3
    uint8_t step_count;   // 32 (2 bars) or 64 (4 bars via DOUBLE SEQ!)
    int last_step;        // 0..step_count-1
    int edit_cursor;      // -1 = off, 0..step_count-1 = Data Wheel selected step
    uint16_t steps[kSeqLayers][kSeqMaxSteps];
    uint8_t step_vel[kSeqLayers][kSeqMaxSteps];
    int8_t bass_semi[kSeqMaxSteps];   // -127 = none, 0..36 = 16-Levels pitched bass note recorded on step!
    uint8_t bass_vel[kSeqMaxSteps];
    uint16_t target_mask[kSeqLayers][kSeqMaxSteps];
    uint16_t layer_hits[kSeqLayers];
    bool layer_muted[kSeqLayers];
    UndoEntry undo[kSeqLayers][kUndoCap];
    uint8_t undo_len[kSeqLayers];
    UndoEntry redo[kSeqLayers][kUndoCap];
    uint8_t redo_len[kSeqLayers];
    // Real MPC Studio Groovebox parameters
    float swing_pct;      // 50.0 (straight) .. 72.0 (J Dilla swing)
    float studio_bpm;     // Live tempo (tappable via TAP TEMPO!)
    float reverb_send;    // 0.0..1.0 Studio Plate Reverb macro
    float delay_send;     // 0.0..1.0 Tempo-Synced Dub Delay macro
    bool pad_fx_view;     // PAD FX button toggles live performance FX deck!
    bool bass_16lvl;      // 16 LEVELS toggles in-key pitched bass keyboard inside Studio!
    bool lofi_mode;       // SP-1200 12-bit vintage crunch!
    uint8_t mentor_mask;  // Producer Mentor live craft goals (bit 0..3)
    float feedback_timer;
    char feedback_msg[36];
};

struct EarState {
    EarPhase phase;
    uint8_t hint_level;
    float last_hit_time[kNumPads];
};

struct DojoState {
    uint16_t step_idx;
    uint8_t stage;       // 0 = Studio Pace (self-paced!), 1 = Guided Reflex (10s), 2 = Blitz (6s)
    uint8_t hearts;      // 3 hearts in Blitz
    bool study_mode;     // true = calm Explanation Cards deck (read + try live, zero timer)
    bool peek_card;      // true = inline Explanation Card open during Drill (pauses timer)
    bool effect_live;    // true after executing shortcut in Study/Studio: effect stays LIVE until B3:NEXT!
    bool mute_active;    // live Mute toggle demo state (payoff_fx == 6)
    uint32_t tried_mask; // bitmask of cards tried hands-on
    float step_timer;    // elapsed time on current prompt
    float payoff_timer;  // celebration pause in Reflex/Blitz
    bool payoff_active;
    float feedback_timer;
    char feedback_msg[42];
};

struct KnobLabState {
    uint16_t stage_idx;
    bool explore_mode;      // true = calm FX Sandbox (learn + hear live, zero target!)
    bool explore_beat;      // false = clean sustained chord, true = full beat loop
    uint8_t explore_fx_idx; // active FX card index in Sandbox (0..2)
    bool explore_swept;     // true once user twisted active knob in Sandbox
    bool peek_info;         // true = inline FX Info Card open during Challenge
    bool blind_mode;        // false = Guided (visual target, max A), true = Blind Ear (max S)
    bool peeking_target;    // true while B2 A/B Target preview is active
    float peek_timer;
    bool reveal_active;     // true briefly after B3 Lock In (shows result before next stage)
    bool reveal_passed;     // true if Lock In matched target
    float reveal_timer;
    uint8_t tries_left;     // 3 attempts per stage (anti-brute-force)
    float lock_timer;       // accumulates in Guided mode only (never auto-locks in Blind!)
    float cur_lpf;
    float cur_reso;
    float cur_hpf;
    float cur_pan;          // 0..1 (0.5 = center)
    float cur_gate_rate;    // 0..1
    float cur_gate_depth;   // 0..1
    // Absolute hardware pot catch-up guard (prevents instant auto-pass)
    uint8_t start_raw[3];
    uint16_t travel_raw[3];
    bool hooked[3];
    float feedback_timer;
    char feedback_msg[42];
};

struct ChopLabState {
    ChopPhase phase;
    uint8_t cur_slice;        // 0..slice_count-1 in Part A
    uint8_t slice_count;
    uint8_t source_slot;
    float marker_ms[8];       // Player's placed/scrubbed start ms per slice
    float end_ms[8];          // Slice end ms
    uint8_t slice_grade[8];   // 0=unplaced, 1=sloppy, 2=good, 3=perfect
    bool ab_sloppy_mode;      // B2 toggles A (Clean/Yours) vs B (Sloppy reference)
    bool demo_flip;           // B2 in Part B toggles Demo Flip playback
    float preview_timer;      // sweeps playhead cursor on zoomed waveform
    float preview_start_ms;
    float preview_len_ms;
    float feedback_timer;
    char feedback_msg[40];
};

struct ScaleLabState {
    ScaleStage stage;
    bool show_degrees;        // 16 LEVELS toggles Scale Degrees vs Note Names
    bool chord_guide;         // B2 toggles Chord Tone / Demo guide
    int8_t octave_shift;      // -1, 0, +1 via Data Wheel in Stage 3 Jam
    uint8_t root_locks;       // Stage 1: count of clean Beat-1 root locks (0..4)
    uint8_t jam_bars_grounded;// Stage 3: bars anchored on Root/5th
    int last_grounded_bar;
    int last_pressed_pad;
    float last_press_timer;
    bool demo_playing;        // B2 Hear Demo in Stage 1/2
    float feedback_timer;
    char feedback_msg[40];
};

} // namespace mq
