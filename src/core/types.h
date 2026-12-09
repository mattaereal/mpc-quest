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
constexpr int kMaxLessons = 16;
constexpr int kMaxNotes = 512;
constexpr int kMaxBackingNotes = 256;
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
    {0x00, 0xE5, 0xFF}, // Row 0 (Pads 1-4): Cyan    (Core Kit / L+R Core)
    {0xFF, 0xAA, 0x00}, // Row 1 (Pads 5-8): Amber   (Variations / Hats)
    {0xFF, 0x33, 0xCC}, // Row 2 (Pads 9-12): Magenta (Toms / Rim / MuteJam)
    {0x55, 0xFF, 0x44}, // Row 3 (Pads 13-16): Lime   (Chords / Chops)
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
    Standard = 0, // Akai MPC / Melodics (Row 1 = Kick, Snare, Cl Hat, Op Hat)
    Mirrored = 1, // Quest for Groove two-hand symmetric layout
};

// Top-level Challenge Hub categories (all unlocked Day 1)
enum class ChallengeHub : uint8_t {
    BeatHighway = 0,
    EarDetective = 1,
    BeatBuilder = 2,
    PostureLab = 3,
    Count = 4,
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
    K1, // Ghost Drum Guide (0% default in Play mode)
    K2, // Backing Track Volume (78% default)
    K3, // Live Master Low-Pass Filter Cutoff (100% open default)
    Fader,
    Count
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
    PowerMenu,
};

enum class ExitAction : uint8_t {
    None = 0,
    ReturnToSelector,
    Reboot,
    PowerOff,
};

enum class EarPhase : uint8_t {
    Listen = 0,  // Looping mystery beat; free exploration on top + progressive B2 hints
    ProveIt = 1, // 4-beat count-in then 2-bar solo graded reproduction
};

enum class BuilderPhase : uint8_t {
    Recording = 0, // Recording layers 0..3
    MuteJam = 1,   // Live Track Mute performance on P9-P12!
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
    // Runtime state (reset per run)
    uint8_t display_pad; // Physical pad index 0..15 for current PadLayout
    bool hit;
    bool missed;
    bool ghost_played;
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
    bool sample_first;       // For LayerBuilder: true = Chords->Snare->Kick->Hats, false = Kick->Snare->Hats->Chords
    uint16_t required_pads_mask;
    uint16_t note_count;
    NoteEvent notes[kMaxNotes];
    uint16_t backing_count;
    NoteEvent backing[kMaxBackingNotes];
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
};

struct LessonProgress {
    uint32_t best_score;
    uint8_t best_accuracy;
    Rank best_rank;
    uint16_t clears;
};

struct SaveData {
    uint32_t total_hits;
    uint16_t best_combo;
    uint8_t layout;        // 0 = Standard, 1 = Mirrored
    uint8_t builder_strict; // 1 = Strict recipe, 0 = Free open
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
    uint16_t steps[kSeqLayers][kSeqSteps];        // recorded bitmask per step
    uint16_t target_mask[kSeqLayers][kSeqSteps];  // recipe dotted targets per step
    uint16_t layer_hits[kSeqLayers];
    bool layer_muted[kSeqLayers];
    UndoEntry undo[kSeqLayers][kUndoCap];
    uint8_t undo_len[kSeqLayers];
    float feedback_timer;
    char feedback_msg[32];
};

struct EarState {
    EarPhase phase;
    uint8_t hint_level; // 0=Blind(max S), 1=ActivePads(max A), 2=PadPulse(max B), 3=AnswerGrid(max C)
    float last_hit_time[kNumPads]; // 50ms bounce debounce
};

} // namespace mq
