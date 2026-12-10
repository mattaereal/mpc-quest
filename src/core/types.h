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
constexpr int kMaxNotes = 512;
constexpr int kMaxBackingNotes = 256;
constexpr int kMaxDojoPool = 128;
constexpr int kMaxKnobPool = 64;
constexpr int kMaxVoices = 24;
constexpr int kSeqSteps = 32; // 2 bars of 16th notes
constexpr int kSeqLayers = 4;
constexpr int kUndoCap = 32;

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

// 6 distinct colors for the 6-Mode Challenge Hub (Pads 1-6)
constexpr Rgb kHubColors[6] = {
    {0x00, 0xE5, 0xFF}, // 0 Beat Highway: Cyan
    {0xFF, 0xAA, 0x00}, // 1 Ear Detective: Amber
    {0xFF, 0x33, 0xCC}, // 2 Beat Builder: Magenta
    {0x55, 0xFF, 0x44}, // 3 Posture Lab: Lime
    {0xB0, 0x66, 0xFF}, // 4 Shortcut Dojo: Electric Violet
    {0x00, 0xFF, 0xB8}, // 5 Knob & Filter Lab: Mint Teal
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

// 6-Mode Challenge Hub (all unlocked Day 1)
enum class ChallengeHub : uint8_t {
    BeatHighway = 0,
    EarDetective = 1,
    BeatBuilder = 2,
    PostureLab = 3,
    ShortcutDojo = 4,
    KnobLab = 5,
    Count = 6,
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
    Button btn;          // Target Button (or Button::Count if pad combo)
    int8_t pad;          // Physical pad 0..15 if btn == Button::Count, else -1
    bool needs_shift;
    float time_limit_s;  // 0 = Studio Pace (no timer)
    uint8_t payoff_fx;   // 0=punch, 1=trim, 2=erase, 3=roll, 4=chop, 5=bass, 6=mute, 7=filter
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
    LessonProgress lessons[kMaxLessons];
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

struct LayerSeqState {
    BuilderPhase phase;
    bool strict_mode;
    uint8_t active_layer; // 0..3
    int last_step;        // 0..31
    int edit_cursor;      // -1 = off, 0..31 = Data Wheel selected step for single-note delete!
    uint16_t steps[kSeqLayers][kSeqSteps];
    uint16_t target_mask[kSeqLayers][kSeqSteps];
    uint16_t layer_hits[kSeqLayers];
    bool layer_muted[kSeqLayers];
    UndoEntry undo[kSeqLayers][kUndoCap];
    uint8_t undo_len[kSeqLayers];
    UndoEntry redo[kSeqLayers][kUndoCap];
    uint8_t redo_len[kSeqLayers];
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
    uint8_t stage;       // 0 = Studio Pace (no timer), 1 = Guided Reflex, 2 = Blitz
    uint8_t hearts;      // 3 hearts in Blitz
    float step_timer;    // elapsed time on current prompt
    float payoff_timer;  // brief Before->After celebration pause
    bool payoff_active;
    float feedback_timer;
    char feedback_msg[42];
};

struct KnobLabState {
    uint16_t stage_idx;
    bool blind_mode;      // false = Guided (visual target arc, max A), true = Blind Ear (max S)
    bool peeking_target;  // true while B2 A/B Target preview is active
    float peek_timer;
    float lock_timer;     // accumulates while knobs stay inside target tolerance
    float cur_lpf;
    float cur_reso;
    float cur_hpf;
    float cur_pan;        // 0..1 (0.5 = center)
    float cur_gate_rate;  // 0..1
    float cur_gate_depth; // 0..1
    // Absolute hardware pot catch-up guard (prevents instant auto-pass)
    uint8_t start_raw[3];
    uint16_t travel_raw[3];
    bool hooked[3];
    float feedback_timer;
    char feedback_msg[36];
};

} // namespace mq
