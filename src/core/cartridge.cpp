// SPDX-License-Identifier: MIT
#include "cartridge.h"
#include "math_util.h"

namespace mq {

namespace {

class JsonReader {
public:
    JsonReader(const char* src, size_t len) : s_(src), len_(len), pos_(0) {}

    void skip_ws() {
        while (pos_ < len_) {
            char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') ++pos_;
            else break;
        }
    }

    char peek() {
        skip_ws();
        return (pos_ < len_) ? s_[pos_] : '\0';
    }

    bool consume(char expected) {
        skip_ws();
        if (pos_ < len_ && s_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parse_string(char* out, size_t cap) {
        skip_ws();
        if (pos_ >= len_ || s_[pos_] != '"') return false;
        ++pos_;
        size_t w = 0;
        while (pos_ < len_) {
            char c = s_[pos_++];
            if (c == '"') {
                if (out && cap > 0) out[w < cap ? w : cap - 1] = '\0';
                return true;
            }
            if (c == '\\' && pos_ < len_) {
                char e = s_[pos_++];
                switch (e) {
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case '"': c = '"'; break;
                    case '\\': c = '\\'; break;
                    case '/': c = '/'; break;
                    default: c = e; break;
                }
            }
            if (out && w + 1 < cap) out[w++] = c;
        }
        return false;
    }

    bool parse_number(double& out) {
        skip_ws();
        if (pos_ >= len_) return false;
        size_t start = pos_;
        bool neg = false;
        if (s_[pos_] == '-') { neg = true; ++pos_; }
        if (pos_ >= len_ || s_[pos_] < '0' || s_[pos_] > '9') {
            pos_ = start;
            return false;
        }
        double val = 0.0;
        while (pos_ < len_ && s_[pos_] >= '0' && s_[pos_] <= '9') {
            val = val * 10.0 + static_cast<double>(s_[pos_] - '0');
            ++pos_;
        }
        if (pos_ < len_ && s_[pos_] == '.') {
            ++pos_;
            double frac = 0.1;
            while (pos_ < len_ && s_[pos_] >= '0' && s_[pos_] <= '9') {
                val += static_cast<double>(s_[pos_] - '0') * frac;
                frac *= 0.1;
                ++pos_;
            }
        }
        if (pos_ < len_ && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            bool eneg = false;
            if (pos_ < len_ && (s_[pos_] == '+' || s_[pos_] == '-')) {
                eneg = (s_[pos_] == '-');
                ++pos_;
            }
            int exp = 0;
            while (pos_ < len_ && s_[pos_] >= '0' && s_[pos_] <= '9') {
                exp = exp * 10 + (s_[pos_] - '0');
                ++pos_;
            }
            double mult = 1.0;
            for (int i = 0; i < exp && i < 30; ++i) mult *= 10.0;
            val = eneg ? (val / mult) : (val * mult);
        }
        out = neg ? -val : val;
        return true;
    }

    bool parse_bool(bool& out) {
        skip_ws();
        if (pos_ + 4 <= len_ && s_[pos_] == 't' && s_[pos_+1] == 'r' && s_[pos_+2] == 'u' && s_[pos_+3] == 'e') {
            pos_ += 4; out = true; return true;
        }
        if (pos_ + 5 <= len_ && s_[pos_] == 'f' && s_[pos_+1] == 'a' && s_[pos_+2] == 'l' && s_[pos_+3] == 's' && s_[pos_+4] == 'e') {
            pos_ += 5; out = false; return true;
        }
        return false;
    }

    bool skip_value(int depth = 0) {
        if (depth > 24) return false;
        char c = peek();
        if (c == '"') return parse_string(nullptr, 0);
        if (c == '{') {
            ++pos_;
            if (consume('}')) return true;
            while (pos_ < len_) {
                if (!parse_string(nullptr, 0) || !consume(':') || !skip_value(depth + 1)) return false;
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
            return false;
        }
        if (c == '[') {
            ++pos_;
            if (consume(']')) return true;
            while (pos_ < len_) {
                if (!skip_value(depth + 1)) return false;
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
            return false;
        }
        if (c == 't' || c == 'f') { bool b = false; return parse_bool(b); }
        if (c == 'n') {
            if (pos_ + 4 <= len_ && s_[pos_+1] == 'u' && s_[pos_+2] == 'l' && s_[pos_+3] == 'l') {
                pos_ += 4; return true;
            }
            return false;
        }
        double num = 0.0;
        return parse_number(num);
    }

private:
    const char* s_;
    size_t len_;
    size_t pos_;
};

SynthVoiceType parse_synth_type(const char* s) {
    if (str_ieq(s, "kick")) return SynthVoiceType::Kick;
    if (str_ieq(s, "snare")) return SynthVoiceType::Snare;
    if (str_ieq(s, "closed_hat") || str_ieq(s, "hat")) return SynthVoiceType::ClosedHat;
    if (str_ieq(s, "open_hat") || str_ieq(s, "ohat")) return SynthVoiceType::OpenHat;
    if (str_ieq(s, "clap")) return SynthVoiceType::Clap;
    if (str_ieq(s, "rim")) return SynthVoiceType::Rim;
    if (str_ieq(s, "tom_low")) return SynthVoiceType::TomLow;
    if (str_ieq(s, "tom_high")) return SynthVoiceType::TomHigh;
    if (str_ieq(s, "chord1") || str_ieq(s, "chord")) return SynthVoiceType::Chord1;
    if (str_ieq(s, "chord2")) return SynthVoiceType::Chord2;
    if (str_ieq(s, "bass")) return SynthVoiceType::Bass;
    if (str_ieq(s, "perc")) return SynthVoiceType::Perc;
    if (str_ieq(s, "ride")) return SynthVoiceType::Ride;
    return SynthVoiceType::None;
}

LessonMode parse_lesson_mode(const char* s) {
    if (str_ieq(s, "ear_echo")) return LessonMode::EarEcho;
    if (str_ieq(s, "layer_builder")) return LessonMode::LayerBuilder;
    if (str_ieq(s, "shortcut_dojo")) return LessonMode::ShortcutDojo;
    if (str_ieq(s, "knob_lab")) return LessonMode::KnobLab;
    if (str_ieq(s, "chop_lab")) return LessonMode::ChopLab;
    return LessonMode::BeatHighway;
}

void init_default_pads(PadDef pads[kTotalSampleSlots]) {
    // Standard Akai MPC / Melodics factory kit order:
    // Row 1 (0-3): Kick, Snare, Cl Hat, Op Hat
    // Row 2 (4-7): 808 Kick, Clap, Alt Hat, Ride
    // Row 3 (8-11): Lo Tom, Rim, Hi Tom, Perc
    // Row 4 (12-15): Rhodes Chords Dm9, G13, Cmaj9, A7
    // Backing slots (16-23): Warm Bass D, G, C, A + extras
    static const char* kNames[kTotalSampleSlots] = {
        "KICK", "SNARE", "CL HAT", "OP HAT",
        "808 KICK", "CLAP", "ALT HAT", "RIDE",
        "LO TOM", "RIMSHOT", "HI TOM", "PERC",
        "Dm9", "G13", "Cmaj9", "A7",
        "BASS D", "BASS G", "BASS C", "BASS A",
        "BG 1", "BG 2", "BG 3", "BG 4",
    };
    static const SynthVoiceType kSynths[kTotalSampleSlots] = {
        SynthVoiceType::Kick, SynthVoiceType::Snare, SynthVoiceType::ClosedHat, SynthVoiceType::OpenHat,
        SynthVoiceType::Kick, SynthVoiceType::Clap, SynthVoiceType::ClosedHat, SynthVoiceType::Ride,
        SynthVoiceType::TomLow, SynthVoiceType::Rim, SynthVoiceType::TomHigh, SynthVoiceType::Perc,
        SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::Chord1, SynthVoiceType::Chord2,
        SynthVoiceType::Bass, SynthVoiceType::Bass, SynthVoiceType::Bass, SynthVoiceType::Bass,
        SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::Perc, SynthVoiceType::Ride,
    };
    for (int i = 0; i < kTotalSampleSlots; ++i) {
        str_copy(pads[i].name, sizeof(pads[i].name), kNames[i]);
        pads[i].sample_path[0] = '\0';
        pads[i].gain = 1.0f;
        pads[i].pan = 0.0f;
        if (i == 2 || i == 3 || i == 6) pads[i].choke_group = 1;       // Hi-hat choke group
        else if (i >= 12 && i <= 15) pads[i].choke_group = 2;          // Chords choke group
        else if (i >= 16 && i <= 19) pads[i].choke_group = 3;          // Bass mono group
        else pads[i].choke_group = -1;
        pads[i].synth_fallback = kSynths[i];
    }
}

void sort_notes(NoteEvent* arr, uint16_t count) {
    for (uint16_t i = 1; i < count; ++i) {
        NoteEvent key = arr[i];
        int j = static_cast<int>(i) - 1;
        while (j >= 0 && arr[j].beat > key.beat) {
            arr[j + 1] = arr[j];
            --j;
        }
        arr[j + 1] = key;
    }
}

void finalize_lesson(LessonDef& lesson) {
    sort_notes(lesson.notes, lesson.note_count);
    sort_notes(lesson.backing, lesson.backing_count);

    uint16_t mask = 0;
    for (uint16_t i = 0; i < lesson.note_count; ++i) {
        lesson.notes[i].display_pad = lesson.notes[i].pad;
        if (lesson.notes[i].pad < kNumPads) {
            mask |= static_cast<uint16_t>(1u << lesson.notes[i].pad);
        }
    }
    if (lesson.mode == LessonMode::LayerBuilder && mask == 0) {
        mask = 0xF06Fu; // Core drums + clap + chords
    }
    lesson.required_pads_mask = mask;
    if (lesson.bpm < 40.0f) lesson.bpm = 90.0f;
    if (lesson.bpm > 220.0f) lesson.bpm = 220.0f;
    if (lesson.bars == 0) lesson.bars = 4;
    if (lesson.count_in_beats == 0) lesson.count_in_beats = 4;
    if (lesson.tier == 0 || lesson.tier > 4) lesson.tier = 1;
}

bool parse_pad_entry(JsonReader& r, Cartridge& out, int slot_offset) {
    if (!r.consume('{')) return false;
    int pad_idx = -1;
    PadDef tmp;
    mem_zero(&tmp, sizeof(tmp));
    tmp.gain = 1.0f;
    tmp.pan = 0.0f;
    tmp.choke_group = -1;
    bool has_name = false, has_sample = false, has_gain = false, has_pan = false, has_choke = false, has_synth = false;

    if (!r.consume('}')) {
        while (true) {
            char key[32];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "pad") || str_eq(key, "slot")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                pad_idx = static_cast<int>(n);
            } else if (str_eq(key, "name")) {
                if (!r.parse_string(tmp.name, sizeof(tmp.name))) return false;
                has_name = true;
            } else if (str_eq(key, "sample")) {
                if (!r.parse_string(tmp.sample_path, sizeof(tmp.sample_path))) return false;
                has_sample = true;
            } else if (str_eq(key, "gain")) {
                double n = 1.0;
                if (!r.parse_number(n)) return false;
                tmp.gain = clampf(static_cast<float>(n), 0.05f, 2.0f);
                has_gain = true;
            } else if (str_eq(key, "pan")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                tmp.pan = clampf(static_cast<float>(n), -1.0f, 1.0f);
                has_pan = true;
            } else if (str_eq(key, "choke_group")) {
                double n = -1.0;
                if (!r.parse_number(n)) return false;
                tmp.choke_group = static_cast<int8_t>(n);
                has_choke = true;
            } else if (str_eq(key, "synth_fallback")) {
                char sb[24];
                if (!r.parse_string(sb, sizeof(sb))) return false;
                tmp.synth_fallback = parse_synth_type(sb);
                has_synth = true;
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    int target = pad_idx + slot_offset;
    if (pad_idx >= 0 && target >= 0 && target < kTotalSampleSlots) {
        if (has_name) str_copy(out.pads[target].name, sizeof(out.pads[target].name), tmp.name);
        if (has_sample) str_copy(out.pads[target].sample_path, sizeof(out.pads[target].sample_path), tmp.sample_path);
        if (has_gain) out.pads[target].gain = tmp.gain;
        if (has_pan) out.pads[target].pan = tmp.pan;
        if (has_choke) out.pads[target].choke_group = tmp.choke_group;
        if (has_synth) out.pads[target].synth_fallback = tmp.synth_fallback;
    }
    return true;
}

bool parse_note_entry(JsonReader& r, NoteEvent* arr, uint16_t& count, uint16_t max_count, int max_slot) {
    if (!r.consume('{')) return false;
    NoteEvent ev;
    mem_zero(&ev, sizeof(ev));
    ev.velocity = 105;
    bool has_beat = false, has_pad = false;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "beat")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                ev.beat = static_cast<float>(n);
                has_beat = true;
            } else if (str_eq(key, "pad") || str_eq(key, "slot")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                int p = static_cast<int>(n);
                if (p >= 0 && p < max_slot) {
                    ev.pad = static_cast<uint8_t>(p);
                    has_pad = true;
                }
            } else if (str_eq(key, "vel") || str_eq(key, "velocity")) {
                double n = 105;
                if (!r.parse_number(n)) return false;
                ev.velocity = static_cast<uint8_t>(clampi(static_cast<int>(n), 1, 127));
            } else if (str_eq(key, "accent")) {
                bool b = false;
                if (!r.parse_bool(b)) return false;
                ev.accent = b;
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (has_beat && has_pad && count < max_count) {
        arr[count++] = ev;
    }
    return true;
}

bool parse_lesson_entry(JsonReader& r, Cartridge& out) {
    if (!r.consume('{')) return false;
    if (out.lesson_count >= kMaxLessons) {
        return r.skip_value();
    }

    LessonDef& lesson = out.lessons[out.lesson_count];
    mem_zero(&lesson, sizeof(lesson));
    lesson.tier = 1;
    lesson.bpm = 90.0f;
    lesson.bars = 4;
    lesson.count_in_beats = 4;
    lesson.mode = LessonMode::BeatHighway;

    if (!r.consume('}')) {
        while (true) {
            char key[32];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "id")) {
                if (!r.parse_string(lesson.id, sizeof(lesson.id))) return false;
            } else if (str_eq(key, "title")) {
                if (!r.parse_string(lesson.title, sizeof(lesson.title))) return false;
            } else if (str_eq(key, "subtitle")) {
                if (!r.parse_string(lesson.subtitle, sizeof(lesson.subtitle))) return false;
            } else if (str_eq(key, "tip")) {
                if (!r.parse_string(lesson.tip, sizeof(lesson.tip))) return false;
            } else if (str_eq(key, "tier")) {
                double n = 1;
                if (!r.parse_number(n)) return false;
                lesson.tier = static_cast<uint8_t>(clampi(static_cast<int>(n), 1, 4));
            } else if (str_eq(key, "mode")) {
                char m[24];
                if (!r.parse_string(m, sizeof(m))) return false;
                lesson.mode = parse_lesson_mode(m);
            } else if (str_eq(key, "bpm")) {
                double n = 90;
                if (!r.parse_number(n)) return false;
                lesson.bpm = static_cast<float>(n);
            } else if (str_eq(key, "bars")) {
                double n = 4;
                if (!r.parse_number(n)) return false;
                lesson.bars = static_cast<uint8_t>(clampi(static_cast<int>(n), 1, 32));
            } else if (str_eq(key, "count_in_beats")) {
                double n = 4;
                if (!r.parse_number(n)) return false;
                lesson.count_in_beats = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, 8));
            } else if (str_eq(key, "sample_first")) {
                bool b = false;
                if (!r.parse_bool(b)) return false;
                lesson.sample_first = b;
            } else if (str_eq(key, "notes")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_note_entry(r, lesson.notes, lesson.note_count, kMaxNotes, kNumPads)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "backing")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_note_entry(r, lesson.backing, lesson.backing_count, kMaxBackingNotes, kTotalSampleSlots)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (lesson.title[0] == '\0') str_copy(lesson.title, sizeof(lesson.title), "UNTITLED LESSON");
    finalize_lesson(lesson);
    out.lesson_count++;
    return true;
}

void add_ev(NoteEvent* arr, uint16_t& cnt, uint16_t cap, float beat, uint8_t pad, uint8_t vel = 108, bool accent = false) {
    if (cnt >= cap) return;
    NoteEvent& ev = arr[cnt++];
    mem_zero(&ev, sizeof(ev));
    ev.beat = beat;
    ev.pad = pad;
    ev.display_pad = pad;
    ev.velocity = vel;
    ev.accent = accent;
}

void add_lofi_backing(LessonDef& l, int bars) {
    // Warm Dm9 -> G13 -> Cmaj9 -> A7 Rhodes + Bass progression
    const uint8_t chords[4] = {12, 13, 14, 15};
    const uint8_t bass[4] = {16, 17, 18, 19};
    for (int bar = 0; bar < bars; ++bar) {
        float b = static_cast<float>(bar * 4);
        int ci = bar & 3;
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 0.0f, chords[ci], 84, true);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 0.0f, bass[ci], 96, true);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 2.5f, chords[ci], 68, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 2.5f, bass[ci], 80, false);
    }
}

} // namespace

bool parse_cartridge_json(const char* json, size_t len, Cartridge& out) {
    if (!json || len == 0) return false;
    mem_zero(&out, sizeof(out));
    str_copy(out.id, sizeof(out.id), "custom-cartridge");
    str_copy(out.title, sizeof(out.title), "MPC QUEST PACK");
    str_copy(out.author, sizeof(out.author), "Community");
    str_copy(out.license, sizeof(out.license), "CC-BY-4.0");
    str_copy(out.version, sizeof(out.version), "0.2.0");
    init_default_pads(out.pads);

    JsonReader r(json, len);
    if (!r.consume('{')) return false;
    if (!r.consume('}')) {
        while (true) {
            char key[32];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "id")) {
                if (!r.parse_string(out.id, sizeof(out.id))) return false;
            } else if (str_eq(key, "title")) {
                if (!r.parse_string(out.title, sizeof(out.title))) return false;
            } else if (str_eq(key, "author")) {
                if (!r.parse_string(out.author, sizeof(out.author))) return false;
            } else if (str_eq(key, "license")) {
                if (!r.parse_string(out.license, sizeof(out.license))) return false;
            } else if (str_eq(key, "version")) {
                if (!r.parse_string(out.version, sizeof(out.version))) return false;
            } else if (str_eq(key, "kit")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_pad_entry(r, out, 0)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "backing_kit")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_pad_entry(r, out, 0)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "lessons")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_lesson_entry(r, out)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    return out.lesson_count > 0;
}

void load_builtin_cartridge(Cartridge& out) {
    mem_zero(&out, sizeof(out));
    str_copy(out.id, sizeof(out.id), "01-day-one-beats");
    str_copy(out.title, sizeof(out.title), "DAY ONE TO PRO");
    str_copy(out.author, sizeof(out.author), "MPC Quest");
    str_copy(out.license, sizeof(out.license), "CC-BY-4.0");
    str_copy(out.version, sizeof(out.version), "0.2.0");
    init_default_pads(out.pads);

    // Built-in minimal fallback (3 lessons: Highway, Ear Echo, Layer Builder)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "01-first-pulse");
        str_copy(l.title, sizeof(l.title), "FIRST PULSE");
        str_copy(l.subtitle, sizeof(l.subtitle), "Kick (P1) on 1 & 3, Snare (P2) on 2 & 4");
        str_copy(l.tip, sizeof(l.tip), "Bottom row: P1 Kick (left), P2 Snare (right). Feel the Rhodes!");
        l.tier = 1; l.bpm = 80.0f; l.bars = 4; l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            add_ev(l.notes, l.note_count, kMaxNotes, b + 0.0f, 0, 118, true);
            add_ev(l.notes, l.note_count, kMaxNotes, b + 1.0f, 1, 112, false);
            add_ev(l.notes, l.note_count, kMaxNotes, b + 2.0f, 0, 114, false);
            add_ev(l.notes, l.note_count, kMaxNotes, b + 3.0f, 1, 112, false);
        }
        add_lofi_backing(l, 4);
        finalize_lesson(l);
    }
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "02-ear-echo");
        str_copy(l.title, sizeof(l.title), "EAR ECHO MEMORY");
        str_copy(l.subtitle, sizeof(l.subtitle), "Listen for 2 bars, reproduce from ear!");
        str_copy(l.tip, sizeof(l.tip), "No scrolling lanes: listen to the call and play it back!");
        l.tier = 2; l.mode = LessonMode::EarEcho; l.bpm = 86.0f; l.bars = 8; l.count_in_beats = 4;
        for (int round = 0; round < 2; ++round) {
            float base = static_cast<float>(round * 16);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 0.0f, 0, 118, true);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 1.0f, 1, 114, false);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 2.5f, 0, 112, false);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 3.0f, 1, 114, false);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 4.0f, 0, 118, true);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 5.0f, 1, 114, false);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 6.0f, 0, 110, false);
            add_ev(l.notes, l.note_count, kMaxNotes, base + 7.0f, 1, 116, false);
        }
        add_lofi_backing(l, 8);
        finalize_lesson(l);
    }
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "03-final-builder");
        str_copy(l.title, sizeof(l.title), "BUILD YOUR BEAT");
        str_copy(l.subtitle, sizeof(l.subtitle), "Record Kick -> Snare -> Hats -> Chords");
        str_copy(l.tip, sizeof(l.tip), "Tap pads to record into the 2-bar loop. B2=Erase, B3=Next Layer!");
        l.tier = 4; l.mode = LessonMode::LayerBuilder; l.bpm = 92.0f; l.bars = 2; l.count_in_beats = 4;
        add_lofi_backing(l, 2);
        finalize_lesson(l);
    }
}

const char* rank_to_str(Rank r) {
    switch (r) {
        case Rank::S: return "S";
        case Rank::A: return "A";
        case Rank::B: return "B";
        case Rank::C: return "C";
        default: return "-";
    }
}

Rank str_to_rank(const char* s) {
    if (!s) return Rank::None;
    if (s[0] == 'S' || s[0] == 's') return Rank::S;
    if (s[0] == 'A' || s[0] == 'a') return Rank::A;
    if (s[0] == 'B' || s[0] == 'b') return Rank::B;
    if (s[0] == 'C' || s[0] == 'c') return Rank::C;
    return Rank::None;
}

bool parse_save_json(const char* json, size_t len, SaveData& out) {
    mem_zero(&out, sizeof(out));
    if (!json || len == 0) return false;
    JsonReader r(json, len);
    if (!r.consume('{')) return false;
    if (!r.consume('}')) {
        while (true) {
            char key[32];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "total_hits")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.total_hits = static_cast<uint32_t>(n);
            } else if (str_eq(key, "best_combo")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.best_combo = static_cast<uint16_t>(n);
            } else if (str_eq(key, "layout")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.layout = (static_cast<int>(n) == 1) ? 1 : 0;
            } else if (str_eq(key, "builder_strict")) {
                double n = 1;
                if (!r.parse_number(n)) return false;
                out.builder_strict = (static_cast<int>(n) != 0) ? 1 : 0;
            } else if (str_eq(key, "lessons")) {
                if (!r.consume('[')) return false;
                int idx = 0;
                if (!r.consume(']')) {
                    while (true) {
                        if (!r.consume('{')) return false;
                        LessonProgress lp;
                        mem_zero(&lp, sizeof(lp));
                        if (!r.consume('}')) {
                            while (true) {
                                char lk[24];
                                if (!r.parse_string(lk, sizeof(lk))) return false;
                                if (!r.consume(':')) return false;
                                if (str_eq(lk, "score")) {
                                    double n = 0; if (!r.parse_number(n)) return false;
                                    lp.best_score = static_cast<uint32_t>(n);
                                } else if (str_eq(lk, "acc")) {
                                    double n = 0; if (!r.parse_number(n)) return false;
                                    lp.best_accuracy = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, 100));
                                } else if (str_eq(lk, "rank")) {
                                    char rb[8]; if (!r.parse_string(rb, sizeof(rb))) return false;
                                    lp.best_rank = str_to_rank(rb);
                                } else if (str_eq(lk, "clears")) {
                                    double n = 0; if (!r.parse_number(n)) return false;
                                    lp.clears = static_cast<uint16_t>(n);
                                } else {
                                    if (!r.skip_value()) return false;
                                }
                                if (r.consume('}')) break;
                                if (!r.consume(',')) return false;
                            }
                        }
                        if (idx < kMaxLessons) out.lessons[idx] = lp;
                        ++idx;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }
    return true;
}

size_t serialize_save_json(const SaveData& save, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    str_append(out, cap, "{\"total_hits\":");
    str_append_uint(out, cap, save.total_hits);
    str_append(out, cap, ",\"best_combo\":");
    str_append_uint(out, cap, save.best_combo);
    str_append(out, cap, ",\"layout\":");
    str_append_uint(out, cap, save.layout);
    str_append(out, cap, ",\"builder_strict\":");
    str_append_uint(out, cap, save.builder_strict);
    str_append(out, cap, ",\"lessons\":[");
    for (int i = 0; i < kMaxLessons; ++i) {
        if (i > 0) str_append(out, cap, ",");
        str_append(out, cap, "{\"score\":");
        str_append_uint(out, cap, save.lessons[i].best_score);
        str_append(out, cap, ",\"acc\":");
        str_append_uint(out, cap, save.lessons[i].best_accuracy);
        str_append(out, cap, ",\"rank\":\"");
        str_append(out, cap, rank_to_str(save.lessons[i].best_rank));
        str_append(out, cap, "\",\"clears\":");
        str_append_uint(out, cap, save.lessons[i].clears);
        str_append(out, cap, "}");
    }
    str_append(out, cap, "]}\n");
    return str_len(out);
}

} // namespace mq
