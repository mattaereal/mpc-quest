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
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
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
            if (out && w + 1 < cap) {
                out[w++] = c;
            }
        }
        return false;
    }

    bool parse_number(double& out) {
        skip_ws();
        if (pos_ >= len_) return false;
        size_t start = pos_;
        bool neg = false;
        if (s_[pos_] == '-') {
            neg = true;
            ++pos_;
        }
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
            pos_ += 4;
            out = true;
            return true;
        }
        if (pos_ + 5 <= len_ && s_[pos_] == 'f' && s_[pos_+1] == 'a' && s_[pos_+2] == 'l' && s_[pos_+3] == 's' && s_[pos_+4] == 'e') {
            pos_ += 5;
            out = false;
            return true;
        }
        return false;
    }

    bool skip_value(int depth = 0) {
        if (depth > 24) return false;
        char c = peek();
        if (c == '"') {
            return parse_string(nullptr, 0);
        } else if (c == '{') {
            ++pos_;
            if (consume('}')) return true;
            while (pos_ < len_) {
                if (!parse_string(nullptr, 0)) return false;
                if (!consume(':')) return false;
                if (!skip_value(depth + 1)) return false;
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
            return false;
        } else if (c == '[') {
            ++pos_;
            if (consume(']')) return true;
            while (pos_ < len_) {
                if (!skip_value(depth + 1)) return false;
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
            return false;
        } else if (c == 't' || c == 'f') {
            bool b = false;
            return parse_bool(b);
        } else if (c == 'n') {
            if (pos_ + 4 <= len_ && s_[pos_+1] == 'u' && s_[pos_+2] == 'l' && s_[pos_+3] == 'l') {
                pos_ += 4;
                return true;
            }
            return false;
        } else {
            double num = 0.0;
            return parse_number(num);
        }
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
    return SynthVoiceType::None;
}

LessonMode parse_lesson_mode(const char* s) {
    if (str_ieq(s, "shortcut_dojo")) return LessonMode::ShortcutDojo;
    if (str_ieq(s, "knob_lab")) return LessonMode::KnobLab;
    if (str_ieq(s, "chop_lab")) return LessonMode::ChopLab;
    if (str_ieq(s, "ear_echo")) return LessonMode::EarEcho;
    return LessonMode::BeatHighway;
}

void init_default_pads(PadDef pads[kNumPads]) {
    static const char* kNames[16] = {
        "KICK", "KICK 2", "SUB 1", "SUB 2",
        "SNARE", "CLAP", "RIM", "SNARE 2",
        "CL HAT", "OP HAT", "PERC", "HI TOM",
        "CHORD 1", "CHORD 2", "LO TOM", "ACCENT",
    };
    static const SynthVoiceType kSynths[16] = {
        SynthVoiceType::Kick, SynthVoiceType::Kick, SynthVoiceType::Bass, SynthVoiceType::Bass,
        SynthVoiceType::Snare, SynthVoiceType::Clap, SynthVoiceType::Rim, SynthVoiceType::Snare,
        SynthVoiceType::ClosedHat, SynthVoiceType::OpenHat, SynthVoiceType::Perc, SynthVoiceType::TomHigh,
        SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::TomLow, SynthVoiceType::Perc,
    };
    for (int i = 0; i < kNumPads; ++i) {
        str_copy(pads[i].name, sizeof(pads[i].name), kNames[i]);
        pads[i].sample_path[0] = '\0';
        pads[i].gain = 1.0f;
        pads[i].pan = 0.0f;
        pads[i].choke_group = (i == 8 || i == 9) ? 1 : -1;
        pads[i].synth_fallback = kSynths[i];
    }
}

void finalize_lesson(LessonDef& lesson) {
    // Sort notes by beat ascending (stable insertion sort)
    for (uint16_t i = 1; i < lesson.note_count; ++i) {
        NoteEvent key = lesson.notes[i];
        int j = static_cast<int>(i) - 1;
        while (j >= 0 && lesson.notes[j].beat > key.beat) {
            lesson.notes[j + 1] = lesson.notes[j];
            --j;
        }
        lesson.notes[j + 1] = key;
    }
    uint16_t mask = 0;
    for (uint16_t i = 0; i < lesson.note_count; ++i) {
        if (lesson.notes[i].pad < kNumPads) {
            mask |= static_cast<uint16_t>(1u << lesson.notes[i].pad);
        }
    }
    lesson.required_pads_mask = mask;
    if (lesson.bpm < 40.0f) lesson.bpm = 90.0f;
    if (lesson.bpm > 220.0f) lesson.bpm = 220.0f;
    if (lesson.bars == 0) lesson.bars = 4;
    if (lesson.count_in_beats == 0) lesson.count_in_beats = 4;
    if (lesson.tier == 0 || lesson.tier > 4) lesson.tier = 1;
}

bool parse_pad_entry(JsonReader& r, Cartridge& out) {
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

            if (str_eq(key, "pad")) {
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

    if (pad_idx >= 0 && pad_idx < kNumPads) {
        if (has_name) str_copy(out.pads[pad_idx].name, sizeof(out.pads[pad_idx].name), tmp.name);
        if (has_sample) str_copy(out.pads[pad_idx].sample_path, sizeof(out.pads[pad_idx].sample_path), tmp.sample_path);
        if (has_gain) out.pads[pad_idx].gain = tmp.gain;
        if (has_pan) out.pads[pad_idx].pan = tmp.pan;
        if (has_choke) out.pads[pad_idx].choke_group = tmp.choke_group;
        if (has_synth) out.pads[pad_idx].synth_fallback = tmp.synth_fallback;
    }
    return true;
}

bool parse_note_entry(JsonReader& r, LessonDef& lesson) {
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
            } else if (str_eq(key, "pad")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                int p = static_cast<int>(n);
                if (p >= 0 && p < kNumPads) {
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

    if (has_beat && has_pad && lesson.note_count < kMaxNotes) {
        lesson.notes[lesson.note_count++] = ev;
    }
    return true;
}

bool parse_lesson_entry(JsonReader& r, Cartridge& out) {
    if (!r.consume('{')) return false;
    if (out.lesson_count >= kMaxLessons) {
        // Skip remaining object contents
        int depth = 1;
        while (depth > 0) {
            if (!r.skip_value()) return false;
            if (r.consume('}')) break;
        }
        return true;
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
            } else if (str_eq(key, "notes")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_note_entry(r, lesson)) return false;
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

    if (lesson.title[0] == '\0') {
        str_copy(lesson.title, sizeof(lesson.title), "UNTITLED LESSON");
    }
    finalize_lesson(lesson);
    out.lesson_count++;
    return true;
}

void add_note(LessonDef& l, float beat, uint8_t pad, uint8_t vel = 108, bool accent = false) {
    if (l.note_count >= kMaxNotes) return;
    NoteEvent& ev = l.notes[l.note_count++];
    mem_zero(&ev, sizeof(ev));
    ev.beat = beat;
    ev.pad = pad;
    ev.velocity = vel;
    ev.accent = accent;
}

} // namespace

bool parse_cartridge_json(const char* json, size_t len, Cartridge& out) {
    if (!json || len == 0) return false;
    mem_zero(&out, sizeof(out));
    str_copy(out.id, sizeof(out.id), "custom-cartridge");
    str_copy(out.title, sizeof(out.title), "MPC QUEST PACK");
    str_copy(out.author, sizeof(out.author), "Community");
    str_copy(out.license, sizeof(out.license), "CC0-1.0");
    str_copy(out.version, sizeof(out.version), "1.0.0");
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
                        if (!parse_pad_entry(r, out)) return false;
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
    str_copy(out.title, sizeof(out.title), "DAY ONE BEATS");
    str_copy(out.author, sizeof(out.author), "MPC Quest");
    str_copy(out.license, sizeof(out.license), "CC0-1.0");
    str_copy(out.version, sizeof(out.version), "0.1.0");
    init_default_pads(out.pads);

    // Lesson 1: First Pulse (2 pads: Pad 1 Cyan Kick, Pad 5 Amber Snare)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "01-first-pulse");
        str_copy(l.title, sizeof(l.title), "FIRST PULSE");
        str_copy(l.subtitle, sizeof(l.subtitle), "Kick on 1 & 3, Snare on 2 & 4");
        str_copy(l.tip, sizeof(l.tip), "Cyan=Row1 Kick (Pad1), Amber=Row2 Snare (Pad5)");
        l.tier = 1;
        l.bpm = 85.0f;
        l.bars = 4;
        l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            add_note(l, b + 0.0f, 0, 118, true);  // Pad 1 Kick
            add_note(l, b + 1.0f, 4, 110, false); // Pad 5 Snare
            add_note(l, b + 2.0f, 0, 112, false); // Pad 1 Kick
            add_note(l, b + 3.0f, 4, 110, false); // Pad 5 Snare
        }
        finalize_lesson(l);
    }

    // Lesson 2: Four on the Floor (House groove: Pad 1 Kick, Pad 6 Clap, Pad 9 Closed Hat)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "02-four-on-floor");
        str_copy(l.title, sizeof(l.title), "FOUR ON THE FLOOR");
        str_copy(l.subtitle, sizeof(l.subtitle), "Classic House kick, clap & offbeat hat");
        str_copy(l.tip, sizeof(l.tip), "Steady Pad1 kicks; catch offbeats on Pad9!");
        l.tier = 1;
        l.bpm = 116.0f;
        l.bars = 4;
        l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            add_note(l, b + 0.0f, 0, 120, true);
            add_note(l, b + 0.5f, 8, 92, false);
            add_note(l, b + 1.0f, 0, 112, false);
            add_note(l, b + 1.0f, 5, 112, false);
            add_note(l, b + 1.5f, 8, 92, false);
            add_note(l, b + 2.0f, 0, 116, false);
            add_note(l, b + 2.5f, 8, 92, false);
            add_note(l, b + 3.0f, 0, 112, false);
            add_note(l, b + 3.0f, 5, 112, false);
            add_note(l, b + 3.5f, 9, 98, false);
        }
        finalize_lesson(l);
    }

    // Lesson 3: 90s Boom Bap Pocket (Pads 1, 5, 9, 10)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "03-boom-bap");
        str_copy(l.title, sizeof(l.title), "90S BOOM BAP");
        str_copy(l.subtitle, sizeof(l.subtitle), "Golden-era hip-hop drum pocket");
        str_copy(l.tip, sizeof(l.tip), "Watch the double kick on beat 2.5 & 3!");
        l.tier = 2;
        l.bpm = 90.0f;
        l.bars = 4;
        l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            add_note(l, b + 0.0f, 0, 120, true);
            add_note(l, b + 0.0f, 8, 95, false);
            add_note(l, b + 0.5f, 8, 84, false);
            add_note(l, b + 1.0f, 4, 118, false);
            add_note(l, b + 1.5f, 8, 86, false);
            add_note(l, b + 2.0f, 8, 92, false);
            add_note(l, b + 2.5f, 0, 114, false);
            add_note(l, b + 3.0f, 4, 118, false);
            add_note(l, b + 3.5f, (bar % 2 == 1) ? 9 : 8, 96, false);
        }
        finalize_lesson(l);
    }

    // Lesson 4: Syncopated Funk (Ghost snare + rim + open hat)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "04-syncopated-funk");
        str_copy(l.title, sizeof(l.title), "SYNCOPATED FUNK");
        str_copy(l.subtitle, sizeof(l.subtitle), "Offbeat kicks & crisp rim accents");
        str_copy(l.tip, sizeof(l.tip), "Lock your right hand on Row3 hats!");
        l.tier = 3;
        l.bpm = 100.0f;
        l.bars = 4;
        l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            add_note(l, b + 0.0f, 0, 120, true);
            add_note(l, b + 0.5f, 8, 90, false);
            add_note(l, b + 0.75f, 0, 102, false);
            add_note(l, b + 1.0f, 4, 118, false);
            add_note(l, b + 1.5f, 6, 88, false);
            add_note(l, b + 2.0f, 8, 94, false);
            add_note(l, b + 2.25f, 0, 110, false);
            add_note(l, b + 2.5f, 9, 98, false);
            add_note(l, b + 3.0f, 4, 118, false);
            add_note(l, b + 3.5f, 8, 90, false);
        }
        finalize_lesson(l);
    }

    // Lesson 5: 4-Row Color Jam (Boss: all 4 rows Cyan/Amber/Magenta/Lime!)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "05-color-boss-jam");
        str_copy(l.title, sizeof(l.title), "4-ROW BOSS JAM");
        str_copy(l.subtitle, sizeof(l.subtitle), "All 4 colors: drums + Rhodes chords");
        str_copy(l.tip, sizeof(l.tip), "Lime=Row4 Chords (Pads 13 & 14) on the 1!");
        l.tier = 4;
        l.bpm = 104.0f;
        l.bars = 4;
        l.count_in_beats = 4;
        for (int bar = 0; bar < 4; ++bar) {
            float b = static_cast<float>(bar * 4);
            uint8_t chord_pad = (bar % 2 == 0) ? 12 : 13; // Pad 13 or Pad 14 (Lime Row 4)
            add_note(l, b + 0.0f, 0, 120, true);
            add_note(l, b + 0.0f, chord_pad, 108, true);
            add_note(l, b + 0.5f, 8, 90, false);
            add_note(l, b + 1.0f, 4, 116, false);
            add_note(l, b + 1.5f, 0, 108, false);
            add_note(l, b + 2.0f, 8, 92, false);
            add_note(l, b + 2.5f, chord_pad, 102, false);
            add_note(l, b + 3.0f, 5, 114, false);
            add_note(l, b + 3.5f, 9, 96, false);
        }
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
                                    double n = 0;
                                    if (!r.parse_number(n)) return false;
                                    lp.best_score = static_cast<uint32_t>(n);
                                } else if (str_eq(lk, "acc")) {
                                    double n = 0;
                                    if (!r.parse_number(n)) return false;
                                    lp.best_accuracy = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, 100));
                                } else if (str_eq(lk, "rank")) {
                                    char rb[8];
                                    if (!r.parse_string(rb, sizeof(rb))) return false;
                                    lp.best_rank = str_to_rank(rb);
                                } else if (str_eq(lk, "clears")) {
                                    double n = 0;
                                    if (!r.parse_number(n)) return false;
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
