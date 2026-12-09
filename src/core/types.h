// SPDX-License-Identifier: MIT
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace mq {

constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kSampleRate = 44100;
constexpr int kNumPads = 16;
constexpr int kNumLanes = 4;
constexpr int kNumRows = 4;
constexpr int kMaxLessons = 16;
constexpr int kMaxNotes = 512;
constexpr int kMaxVoices = 16;

// Sample pool: 3,145,728 int16 samples (~6 MB, ~71s mono at 44.1 kHz)
constexpr uint32_t kSamplePoolCapacity = 3u * 1024u * 1024u;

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
    {0x00, 0xE5, 0xFF}, // Row 0 (Pads 1-4): Cyan   (Kick / Sub / Bass)
    {0xFF, 0xAA, 0x00}, // Row 1 (Pads 5-8): Amber  (Snare / Clap / Rim)
    {0xFF, 0x33, 0xCC}, // Row 2 (Pads 9-12): Magenta (Hats / Perc / Chops)
    {0x55, 0xFF, 0x44}, // Row 3 (Pads 13-16): Lime  (Chords / FX / Melodic)
};

constexpr const char* kRowRoleNames[kNumRows] = {
    "KICK/BASS",
    "SNARE/CLAP",
    "HATS/PERC",
    "CHORDS/FX",
};

inline int pad_col(int pad) { return pad & 3; }
inline int pad_row(int pad) { return (pad >> 2) & 3; }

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
};

enum class LessonMode : uint8_t {
    BeatHighway = 0,
    ShortcutDojo,
    KnobLab,
    ChopLab,
    EarEcho,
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
    CampaignMap = 0,
    LessonIntro,
    Playing,
    Results,
    HelpOverlay,
};

struct PadDef {
    char name[24];
    char sample_path[96];
    float gain;
    float pan;           // -1.0 .. +1.0
    int8_t choke_group;  // -1 = none, 0..3 = group
    SynthVoiceType synth_fallback;
};

struct NoteEvent {
    float beat;          // Beat offset from bar 0, beat 0 (0.0, 0.5, 1.0, ...)
    uint8_t pad;         // 0..15
    uint8_t velocity;    // 1..127
    bool accent;
    // Runtime state during play (reset per run)
    bool hit;
    bool missed;
    bool ghost_played;
};

struct LessonDef {
    char id[32];
    char title[36];
    char subtitle[48];
    char tip[96];
    uint8_t tier;            // 1..4
    LessonMode mode;
    float bpm;
    uint8_t bars;
    uint8_t count_in_beats;  // typically 4
    uint16_t required_pads_mask;
    uint16_t note_count;
    NoteEvent notes[kMaxNotes];
};

struct Cartridge {
    char id[48];
    char title[48];
    char author[36];
    char license[24];
    char version[16];
    PadDef pads[kNumPads];
    uint8_t lesson_count;
    LessonDef lessons[kMaxLessons];
};

struct LessonProgress {
    uint32_t best_score;
    uint8_t best_accuracy; // 0..100
    Rank best_rank;
    uint16_t clears;
};

struct SaveData {
    uint32_t total_hits;
    uint16_t best_combo;
    LessonProgress lessons[kMaxLessons];
};

struct RunStats {
    uint32_t score;
    uint16_t combo;
    uint16_t max_combo;
    uint16_t perfect_count;
    uint16_t good_count;
    uint16_t miss_count;
    uint16_t total_notes;
    HitGrade last_grade;
    float last_offset_ms; // negative = early, positive = late
    float grade_timer;
    bool new_best;
    bool unlocked_next;
};

} // namespace mq
