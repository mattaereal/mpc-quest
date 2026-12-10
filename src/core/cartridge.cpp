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
    if (str_ieq(s, "scale_lab")) return LessonMode::ScaleLab;
    return LessonMode::BeatHighway;
}

Button parse_button_name(const char* s) {
    if (str_ieq(s, "sample_select")) return Button::SampleSelect;
    if (str_ieq(s, "erase")) return Button::Erase;
    if (str_ieq(s, "note_repeat")) return Button::NoteRepeat;
    if (str_ieq(s, "chop")) return Button::Chop;
    if (str_ieq(s, "sixteen_levels")) return Button::SixteenLevels;
    if (str_ieq(s, "mute")) return Button::Mute;
    if (str_ieq(s, "loop")) return Button::Loop;
    if (str_ieq(s, "pad_bank")) return Button::PadBank;
    if (str_ieq(s, "pad_fx")) return Button::PadFx;
    if (str_ieq(s, "knob_fx")) return Button::KnobFx;
    if (str_ieq(s, "sample")) return Button::Sample;
    if (str_ieq(s, "seq")) return Button::Seq;
    if (str_ieq(s, "tap_tempo")) return Button::TapTempo;
    if (str_ieq(s, "pad")) return Button::Count;
    if (str_ieq(s, "b1")) return Button::B1;
    if (str_ieq(s, "b2")) return Button::B2;
    if (str_ieq(s, "b3")) return Button::B3;
    if (str_ieq(s, "play")) return Button::Play;
    if (str_ieq(s, "stop")) return Button::Stop;
    if (str_ieq(s, "shift")) return Button::Shift;
    if (str_ieq(s, "minus")) return Button::Minus;
    if (str_ieq(s, "plus")) return Button::Plus;
    if (str_ieq(s, "wheel_push")) return Button::WheelPush;
    if (str_ieq(s, "sample_record")) return Button::SampleRecord;
    if (str_ieq(s, "seq_record")) return Button::SeqRecord;
    if (str_ieq(s, "power")) return Button::Power;
    return Button::Count;
}

Knob parse_knob_name(const char* s) {
    if (str_ieq(s, "k1")) return Knob::K1;
    if (str_ieq(s, "k2")) return Knob::K2;
    if (str_ieq(s, "k3")) return Knob::K3;
    if (str_ieq(s, "main_volume")) return Knob::MainVolume;
    if (str_ieq(s, "fader")) return Knob::Fader;
    return Knob::Count;
}

KnobFxParam parse_fx_param(const char* s) {
    if (str_ieq(s, "lpf")) return KnobFxParam::LowPass;
    if (str_ieq(s, "reso")) return KnobFxParam::Resonance;
    if (str_ieq(s, "hpf")) return KnobFxParam::HighPass;
    if (str_ieq(s, "pan")) return KnobFxParam::Pan;
    if (str_ieq(s, "gate_rate")) return KnobFxParam::GateRate;
    if (str_ieq(s, "gate_depth")) return KnobFxParam::GateDepth;
    return KnobFxParam::LowPass;
}

uint8_t parse_payoff_fx(const char* s) {
    if (str_ieq(s, "punch")) return 0;
    if (str_ieq(s, "trim")) return 1;
    if (str_ieq(s, "erase")) return 2;
    if (str_ieq(s, "roll")) return 3;
    if (str_ieq(s, "chop")) return 4;
    if (str_ieq(s, "bass")) return 5;
    if (str_ieq(s, "mute")) return 6;
    if (str_ieq(s, "filter")) return 7;
    if (str_ieq(s, "sample")) return 8;
    if (str_ieq(s, "project")) return 9;
    if (str_ieq(s, "quantize")) return 10;
    if (str_ieq(s, "double")) return 11;
    if (str_ieq(s, "resample")) return 12;
    return 0;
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

bool parse_shortcut_entry(JsonReader& r, Cartridge& out, LessonDef& lesson) {
    if (!r.consume('{')) return false;
    ShortcutStep st;
    mem_zero(&st, sizeof(st));
    st.btn = Button::Count;
    st.pad = -1;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "scenario")) {
                if (!r.parse_string(st.scenario, sizeof(st.scenario))) return false;
            } else if (str_eq(key, "feature")) {
                if (!r.parse_string(st.feature, sizeof(st.feature))) return false;
            } else if (str_eq(key, "hint")) {
                if (!r.parse_string(st.hint, sizeof(st.hint))) return false;
            } else if (str_eq(key, "what") || str_eq(key, "desc")) {
                if (!r.parse_string(st.what, sizeof(st.what))) return false;
            } else if (str_eq(key, "when") || str_eq(key, "why")) {
                if (!r.parse_string(st.when, sizeof(st.when))) return false;
            } else if (str_eq(key, "btn") || str_eq(key, "button")) {
                char bname[24];
                if (!r.parse_string(bname, sizeof(bname))) return false;
                st.btn = parse_button_name(bname);
            } else if (str_eq(key, "pad")) {
                double n = -1;
                if (!r.parse_number(n)) return false;
                int p = static_cast<int>(n);
                st.pad = (p >= 0 && p < kNumPads) ? static_cast<int8_t>(p) : -1;
            } else if (str_eq(key, "needs_shift") || str_eq(key, "shift")) {
                bool b = false;
                if (!r.parse_bool(b)) return false;
                st.needs_shift = b;
            } else if (str_eq(key, "time_limit_s") || str_eq(key, "time_limit") || str_eq(key, "time")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                st.time_limit_s = clampf(static_cast<float>(n), 0.0f, 60.0f);
            } else if (str_eq(key, "payoff_fx") || str_eq(key, "payoff")) {
                if (r.peek() == '"') {
                    char pfx[24];
                    if (!r.parse_string(pfx, sizeof(pfx))) return false;
                    st.payoff_fx = parse_payoff_fx(pfx);
                } else {
                    double n = 0;
                    if (!r.parse_number(n)) return false;
                    st.payoff_fx = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, 12));
                }
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (out.dojo_pool_count < kMaxDojoPool &&
        (st.btn != Button::Count || (st.pad >= 0 && st.pad < kNumPads))) {
        out.dojo_pool[out.dojo_pool_count++] = st;
        lesson.sub_count++;
    }
    return true;
}

bool parse_knob_target_entry(JsonReader& r, Cartridge& out, LessonDef& lesson) {
    if (!r.consume('{')) return false;
    KnobTarget kt;
    mem_zero(&kt, sizeof(kt));
    kt.knob = Knob::K3;
    kt.fx = KnobFxParam::LowPass;
    kt.target = 0.5f;
    kt.tolerance = 0.09f;
    kt.hold_s = 0.55f;
    kt.knob2 = Knob::Count;
    kt.fx2 = KnobFxParam::Resonance;
    kt.target2 = 0.5f;
    kt.init_lpf = 1.0f;
    kt.init_reso = 0.14f;
    kt.init_hpf = 0.0f;
    kt.init_pan = 0.5f;
    kt.init_gate_rate = 0.5f;
    kt.init_gate_depth = 0.0f;
    kt.needs_headphones = false;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "label")) {
                if (!r.parse_string(kt.label, sizeof(kt.label))) return false;
            } else if (str_eq(key, "cue")) {
                if (!r.parse_string(kt.cue, sizeof(kt.cue))) return false;
            } else if (str_eq(key, "knob")) {
                char kname[24];
                if (!r.parse_string(kname, sizeof(kname))) return false;
                Knob parsed_k = parse_knob_name(kname);
                if (parsed_k != Knob::Count) kt.knob = parsed_k;
            } else if (str_eq(key, "fx")) {
                char fname[24];
                if (!r.parse_string(fname, sizeof(fname))) return false;
                kt.fx = parse_fx_param(fname);
            } else if (str_eq(key, "target")) {
                double n = 0.5;
                if (!r.parse_number(n)) return false;
                kt.target = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "tol") || str_eq(key, "tolerance")) {
                double n = 0.09;
                if (!r.parse_number(n)) return false;
                kt.tolerance = clampf(static_cast<float>(n), 0.01f, 0.5f);
            } else if (str_eq(key, "hold") || str_eq(key, "hold_s")) {
                double n = 0.55;
                if (!r.parse_number(n)) return false;
                kt.hold_s = clampf(static_cast<float>(n), 0.05f, 5.0f);
            } else if (str_eq(key, "knob2")) {
                char kname[24];
                if (!r.parse_string(kname, sizeof(kname))) return false;
                kt.knob2 = parse_knob_name(kname);
            } else if (str_eq(key, "fx2")) {
                char fname[24];
                if (!r.parse_string(fname, sizeof(fname))) return false;
                kt.fx2 = parse_fx_param(fname);
            } else if (str_eq(key, "target2")) {
                double n = 0.5;
                if (!r.parse_number(n)) return false;
                kt.target2 = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_lpf")) {
                double n = 1.0;
                if (!r.parse_number(n)) return false;
                kt.init_lpf = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_reso")) {
                double n = 0.14;
                if (!r.parse_number(n)) return false;
                kt.init_reso = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_hpf")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                kt.init_hpf = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_pan")) {
                double n = 0.5;
                if (!r.parse_number(n)) return false;
                kt.init_pan = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_gate_rate")) {
                double n = 0.5;
                if (!r.parse_number(n)) return false;
                kt.init_gate_rate = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "init_gate_depth")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                kt.init_gate_depth = clampf(static_cast<float>(n), 0.0f, 1.0f);
            } else if (str_eq(key, "needs_headphones") || str_eq(key, "headphones")) {
                bool b = false;
                if (!r.parse_bool(b)) return false;
                kt.needs_headphones = b;
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (out.knob_pool_count < kMaxKnobPool) {
        out.knob_pool[out.knob_pool_count++] = kt;
        lesson.sub_count++;
    }
    return true;
}

bool parse_chop_slice_entry(JsonReader& r, Cartridge& out, ChopLabMeta& meta) {
    if (!r.consume('{')) return false;
    ChopSliceDef sl;
    mem_zero(&sl, sizeof(sl));
    bool has_end = false;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "label") || str_eq(key, "name")) {
                if (!r.parse_string(sl.label, sizeof(sl.label))) return false;
            } else if (str_eq(key, "target_ms") || str_eq(key, "start_ms")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                sl.target_ms = clampf(static_cast<float>(n), 0.0f, 60000.0f);
            } else if (str_eq(key, "end_ms")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                sl.end_ms = clampf(static_cast<float>(n), 0.0f, 60000.0f);
                has_end = true;
            } else if (str_eq(key, "init_offset_ms") || str_eq(key, "offset_ms")) {
                double n = 0.0;
                if (!r.parse_number(n)) return false;
                sl.init_offset_ms = clampf(static_cast<float>(n), -5000.0f, 5000.0f);
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (!has_end || sl.end_ms <= sl.target_ms + 20.0f) {
        sl.end_ms = sl.target_ms + 500.0f;
    }
    if (sl.label[0] == '\0') {
        str_copy(sl.label, sizeof(sl.label), "CHOP ");
        str_append_int(sl.label, sizeof(sl.label), meta.slice_count + 1);
    }

    if (meta.slice_count < 8 && out.chop_slice_count < kMaxChopSlices) {
        out.chop_slices[out.chop_slice_count++] = sl;
        meta.slice_count++;
    }
    return true;
}

bool parse_chop_object(JsonReader& r, Cartridge& out, LessonDef& lesson) {
    if (out.chop_pool_count >= kMaxChopLessons) {
        return r.skip_value();
    }
    if (!r.consume('{')) return false;

    uint16_t chop_idx = out.chop_pool_count;
    ChopLabMeta meta;
    mem_zero(&meta, sizeof(meta));
    meta.source_slot = 16;
    meta.slice_offset = out.chop_slice_count;
    meta.slice_count = 0;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "source_slot") || str_eq(key, "slot")) {
                double n = 16.0;
                if (!r.parse_number(n)) return false;
                meta.source_slot = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, kTotalSampleSlots - 1));
            } else if (str_eq(key, "slices")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_chop_slice_entry(r, out, meta)) return false;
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

    out.chop_pool[chop_idx] = meta;
    out.chop_pool_count++;
    lesson.sub_offset = chop_idx;
    lesson.sub_count = meta.slice_count;
    return true;
}

bool parse_pad_mask_array(JsonReader& r, uint16_t& mask_out) {
    if (!r.consume('[')) return false;
    mask_out = 0;
    if (!r.consume(']')) {
        while (true) {
            double n = -1.0;
            if (!r.parse_number(n)) return false;
            int p = static_cast<int>(n);
            if (p >= 0 && p < kNumPads) {
                mask_out |= static_cast<uint16_t>(1u << p);
            }
            if (r.consume(']')) break;
            if (!r.consume(',')) return false;
        }
    }
    return true;
}

bool parse_scale_object(JsonReader& r, Cartridge& out, LessonDef& lesson) {
    if (out.scale_pool_count >= kMaxScaleLessons) {
        return r.skip_value();
    }
    if (!r.consume('{')) return false;

    uint16_t scale_idx = out.scale_pool_count;
    ScaleLabMeta sm;
    mem_zero(&sm, sizeof(sm));
    sm.base_slot = 16;
    sm.scale_size = 7;
    str_copy(sm.root_name, sizeof(sm.root_name), "C3");
    str_copy(sm.scale_name, sizeof(sm.scale_name), "MINOR");

    int semi_count = 0;
    bool has_root_pads = false;
    bool has_fifth_pads = false;

    if (!r.consume('}')) {
        while (true) {
            char key[24];
            if (!r.parse_string(key, sizeof(key))) return false;
            if (!r.consume(':')) return false;

            if (str_eq(key, "base_slot") || str_eq(key, "slot")) {
                double n = 16.0;
                if (!r.parse_number(n)) return false;
                sm.base_slot = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, kTotalSampleSlots - 1));
            } else if (str_eq(key, "scale_name") || str_eq(key, "name")) {
                if (!r.parse_string(sm.scale_name, sizeof(sm.scale_name))) return false;
            } else if (str_eq(key, "root_name") || str_eq(key, "root")) {
                if (!r.parse_string(sm.root_name, sizeof(sm.root_name))) return false;
            } else if (str_eq(key, "scale_size") || str_eq(key, "size")) {
                double n = 7.0;
                if (!r.parse_number(n)) return false;
                sm.scale_size = static_cast<uint8_t>(clampi(static_cast<int>(n), 1, kNumPads));
            } else if (str_eq(key, "monophonic") || str_eq(key, "mono")) {
                bool b = false;
                if (!r.parse_bool(b)) return false;
                sm.monophonic = b;
            } else if (str_eq(key, "semitones")) {
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        double n = 0.0;
                        if (!r.parse_number(n)) return false;
                        if (semi_count < kNumPads) {
                            sm.semitones[semi_count++] = static_cast<int8_t>(clampi(static_cast<int>(n), -36, 36));
                        }
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "root_pads")) {
                if (!parse_pad_mask_array(r, sm.root_mask)) return false;
                has_root_pads = true;
            } else if (str_eq(key, "fifth_pads")) {
                if (!parse_pad_mask_array(r, sm.fifth_mask)) return false;
                has_fifth_pads = true;
            } else if (str_eq(key, "chords")) {
                if (!r.consume('[')) return false;
                int cidx = 0;
                if (!r.consume(']')) {
                    while (true) {
                        if (cidx < 4) {
                            if (!r.parse_string(sm.chords[cidx], sizeof(sm.chords[cidx]))) return false;
                            ++cidx;
                        } else {
                            if (!r.parse_string(nullptr, 0)) return false;
                        }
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

    if (!has_root_pads && semi_count > 0) {
        for (int i = 0; i < semi_count; ++i) {
            int pc = ((static_cast<int>(sm.semitones[i]) % 12) + 12) % 12;
            if (pc == 0) sm.root_mask |= static_cast<uint16_t>(1u << i);
        }
    }
    if (!has_fifth_pads && semi_count > 0) {
        for (int i = 0; i < semi_count; ++i) {
            int pc = ((static_cast<int>(sm.semitones[i]) % 12) + 12) % 12;
            if (pc == 7) sm.fifth_mask |= static_cast<uint16_t>(1u << i);
        }
    }

    out.scale_pool[scale_idx] = sm;
    out.scale_pool_count++;
    lesson.sub_offset = scale_idx;
    lesson.sub_count = 3;
    return true;
}

bool parse_lesson_entry(JsonReader& r, Cartridge& out) {
    if (out.lesson_count >= kMaxLessons) {
        return r.skip_value();
    }
    if (!r.consume('{')) return false;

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
            } else if (str_eq(key, "shortcuts")) {
                lesson.sub_offset = out.dojo_pool_count;
                lesson.sub_count = 0;
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_shortcut_entry(r, out, lesson)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "targets")) {
                lesson.sub_offset = out.knob_pool_count;
                lesson.sub_count = 0;
                if (!r.consume('[')) return false;
                if (!r.consume(']')) {
                    while (true) {
                        if (!parse_knob_target_entry(r, out, lesson)) return false;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
            } else if (str_eq(key, "chop")) {
                if (!parse_chop_object(r, out, lesson)) return false;
            } else if (str_eq(key, "scale")) {
                if (!parse_scale_object(r, out, lesson)) return false;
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

void add_bass_backing(LessonDef& l, int bars) {
    const uint8_t bass[4] = {16, 17, 18, 19};
    for (int bar = 0; bar < bars; ++bar) {
        float b = static_cast<float>(bar * 4);
        int ci = bar & 3;
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 0.0f, bass[ci], 98, true);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 2.5f, bass[ci], 84, false);
    }
}

void add_groove_backing(LessonDef& l, int bars) {
    add_lofi_backing(l, bars);
    for (int bar = 0; bar < bars; ++bar) {
        float b = static_cast<float>(bar * 4);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 0.0f, 0, 114, true);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 0.5f, 2, 82, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 1.0f, 1, 108, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 1.5f, 2, 82, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 2.0f, 0, 110, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 2.5f, 2, 82, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 3.0f, 1, 108, false);
        add_ev(l.backing, l.backing_count, kMaxBackingNotes, b + 3.5f, 2, 86, false);
    }
}

void append_json_escaped(char* out, size_t cap, const char* s) {
    if (!out || !s || cap == 0) return;
    size_t len = str_len(out);
    for (size_t i = 0; s[i] && len + 1 < cap; ++i) {
        char c = s[i];
        if ((c == '"' || c == '\\') && len + 2 < cap) {
            out[len++] = '\\';
        }
        out[len++] = c;
    }
    out[len] = '\0';
}

} // namespace

bool parse_cartridge_json(const char* json, size_t len, Cartridge& out) {
    if (!json || len == 0) return false;
    mem_zero(&out, sizeof(out));
    str_copy(out.id, sizeof(out.id), "custom-cartridge");
    str_copy(out.title, sizeof(out.title), "MPC QUEST PACK");
    str_copy(out.author, sizeof(out.author), "Community");
    str_copy(out.license, sizeof(out.license), "CC-BY-4.0");
    str_copy(out.version, sizeof(out.version), "0.4.0");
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

bool parse_cartridge_header_json(const char* json, size_t len, CartridgeInfo& out) {
    mem_zero(&out, sizeof(out));
    if (!json || len == 0) return false;
    str_copy(out.id, sizeof(out.id), "custom-cartridge");
    str_copy(out.title, sizeof(out.title), "MPC QUEST PACK");
    str_copy(out.author, sizeof(out.author), "Community");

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
            } else if (str_eq(key, "lessons")) {
                if (!r.consume('[')) return false;
                int cnt = 0;
                if (!r.consume(']')) {
                    while (true) {
                        if (!r.skip_value()) return false;
                        if (cnt < kMaxLessons) ++cnt;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
                out.lesson_count = static_cast<uint8_t>(cnt);
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    out.loaded_ok = (out.lesson_count > 0);
    return out.loaded_ok;
}

void load_builtin_cartridge(Cartridge& out) {
    mem_zero(&out, sizeof(out));
    str_copy(out.id, sizeof(out.id), "01-day-one-beats");
    str_copy(out.title, sizeof(out.title), "DAY ONE TO PRO");
    str_copy(out.author, sizeof(out.author), "MPC Quest");
    str_copy(out.license, sizeof(out.license), "CC-BY-4.0");
    str_copy(out.version, sizeof(out.version), "0.4.0");
    init_default_pads(out.pads);

    // Built-in minimal fallback (5 lessons: Highway, EarEcho, LayerBuilder, ShortcutDojo, KnobLab)
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "01-first-pulse");
        str_copy(l.title, sizeof(l.title), "FIRST PULSE");
        str_copy(l.subtitle, sizeof(l.subtitle), "Kick (P1) on 1 & 3, Snare (P2) on 2 & 4");
        str_copy(l.tip, sizeof(l.tip), "Bottom row: P1 Kick, P2 Snare. Feel the Rhodes!");
        l.tier = 1; l.mode = LessonMode::BeatHighway; l.bpm = 80.0f; l.bars = 4; l.count_in_beats = 4;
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
        l.tier = 1; l.mode = LessonMode::EarEcho; l.bpm = 84.0f; l.bars = 2; l.count_in_beats = 4;
        add_ev(l.notes, l.note_count, kMaxNotes, 0.0f, 0, 118, true);
        add_ev(l.notes, l.note_count, kMaxNotes, 1.0f, 1, 114, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 2.5f, 0, 112, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 3.0f, 1, 114, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 4.0f, 0, 118, true);
        add_ev(l.notes, l.note_count, kMaxNotes, 5.0f, 1, 114, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 6.0f, 0, 110, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 7.0f, 1, 116, false);
        add_lofi_backing(l, 2);
        finalize_lesson(l);
    }
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "03-final-builder");
        str_copy(l.title, sizeof(l.title), "BUILD YOUR BEAT");
        str_copy(l.subtitle, sizeof(l.subtitle), "Record Kick -> Snare -> Hats -> Chords");
        str_copy(l.tip, sizeof(l.tip), "Tap lit pads to build each layer! ERASE/B2=Undo, B3=Next!");
        l.tier = 2; l.mode = LessonMode::LayerBuilder; l.bpm = 90.0f; l.bars = 2; l.count_in_beats = 4;
        add_ev(l.notes, l.note_count, kMaxNotes, 0.0f, 0, 118, true);
        add_ev(l.notes, l.note_count, kMaxNotes, 2.5f, 0, 114, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 4.0f, 0, 118, true);
        add_ev(l.notes, l.note_count, kMaxNotes, 6.5f, 0, 114, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 1.0f, 1, 116, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 3.0f, 1, 116, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 5.0f, 1, 116, false);
        add_ev(l.notes, l.note_count, kMaxNotes, 7.0f, 1, 116, false);
        for (int b = 0; b < 8; ++b) {
            add_ev(l.notes, l.note_count, kMaxNotes, static_cast<float>(b) + 0.5f, 2, 90, false);
        }
        add_ev(l.notes, l.note_count, kMaxNotes, 0.0f, 12, 100, true);
        add_ev(l.notes, l.note_count, kMaxNotes, 4.0f, 13, 100, true);
        add_bass_backing(l, 2);
        finalize_lesson(l);
    }
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "04-shortcut-dojo");
        str_copy(l.title, sizeof(l.title), "MPC SHORTCUT DOJO");
        str_copy(l.subtitle, sizeof(l.subtitle), "Master hardware muscle memory in 3 stages");
        str_copy(l.tip, sizeof(l.tip), "Read the musical cue, hit the exact MPC combo! B2=Hint/Skip");
        l.tier = 1; l.mode = LessonMode::ShortcutDojo; l.bpm = 90.0f; l.bars = 4; l.count_in_beats = 0;
        l.sub_offset = out.dojo_pool_count;
        l.sub_count = 0;

        auto push_dojo = [&](const char* scen, const char* feat, const char* hint,
                             const char* what, const char* when,
                             Button btn, int8_t pad, bool shift, float tl, uint8_t pfx) {
            if (out.dojo_pool_count >= kMaxDojoPool) return;
            ShortcutStep& st = out.dojo_pool[out.dojo_pool_count++];
            mem_zero(&st, sizeof(st));
            str_copy(st.scenario, sizeof(st.scenario), scen);
            str_copy(st.feature, sizeof(st.feature), feat);
            str_copy(st.hint, sizeof(st.hint), hint);
            str_copy(st.what, sizeof(st.what), what);
            str_copy(st.when, sizeof(st.when), when);
            st.btn = btn;
            st.pad = pad;
            st.needs_shift = shift;
            st.time_limit_s = tl;
            st.payoff_fx = pfx;
            l.sub_count++;
        };

        push_dojo("SOFT HITS NEED MAX PUNCH -> LOCK IT!", "FULL LEVEL", "SHIFT + P1",
                  "Plays every pad hit at max volume, no matter how softly you tap.",
                  "Use on kicks and snares when you want steady, punchy hits.",
                  Button::Count, 0, true, 0.0f, 0);
        push_dojo("FAST HI-HAT ROLL -> HOLD REPEAT!", "NOTE REPEAT", "NOTE REPEAT",
                  "Hold with a pad to trigger tight 1/8 or 1/16 rhythmic rolls.",
                  "Use for trap hi-hat rolls or snare fills without fast fingers.",
                  Button::NoteRepeat, -1, false, 0.0f, 3);
        push_dojo("SWITCH STANDARD / MIRRORED KIT!", "PAD BANK", "PAD BANK",
                  "Switches pad banks (A-D) to access more sounds in your kit.",
                  "Use when 16 pads are full and you want extra layers or chops.",
                  Button::PadBank, -1, false, 7.0f, 4);
        push_dojo("REMOVE LAST STRAY STEP!", "ERASE HIT", "ERASE",
                  "Hold while the beat loops and hold a pad to wipe bad hits.",
                  "Use right after a mistake instead of clearing the whole track.",
                  Button::Erase, -1, false, 4.5f, 2);

        add_groove_backing(l, 4);
        finalize_lesson(l);
    }
    {
        LessonDef& l = out.lessons[out.lesson_count++];
        str_copy(l.id, sizeof(l.id), "05-knob-lab");
        str_copy(l.title, sizeof(l.title), "KNOB & FILTER LAB");
        str_copy(l.subtitle, sizeof(l.subtitle), "Dial LPF, HPF & Resonance by ear");
        str_copy(l.tip, sizeof(l.tip), "Twist the active Q-Link knob until it locks! B2=Peek Target");
        l.tier = 1; l.mode = LessonMode::KnobLab; l.bpm = 92.0f; l.bars = 2; l.count_in_beats = 0;
        l.sub_offset = out.knob_pool_count;
        l.sub_count = 0;

        auto push_knob = [&](const char* lbl, const char* cue, Knob k, KnobFxParam fx, float tgt,
                             Knob k2, KnobFxParam fx2, float tgt2) {
            if (out.knob_pool_count >= kMaxKnobPool) return;
            KnobTarget& kt = out.knob_pool[out.knob_pool_count++];
            mem_zero(&kt, sizeof(kt));
            str_copy(kt.label, sizeof(kt.label), lbl);
            str_copy(kt.cue, sizeof(kt.cue), cue);
            kt.knob = k;
            kt.fx = fx;
            kt.target = tgt;
            kt.tolerance = 0.09f;
            kt.hold_s = 0.55f;
            kt.knob2 = k2;
            kt.fx2 = fx2;
            kt.target2 = tgt2;
            kt.init_lpf = 1.0f;
            kt.init_reso = 0.14f;
            kt.init_hpf = 0.0f;
            kt.init_pan = 0.5f;
            kt.init_gate_rate = 0.5f;
            kt.init_gate_depth = 0.0f;
            kt.needs_headphones = false;
            l.sub_count++;
        };

        push_knob("UNDERWATER INTRO", "HIGHS VANISH, KICK STAYS WARM", Knob::K3, KnobFxParam::LowPass, 0.28f,
                  Knob::Count, KnobFxParam::Resonance, 0.14f);
        push_knob("HIGH-PASS BUILD", "THIN OUT BASS BEFORE THE DROP", Knob::K1, KnobFxParam::HighPass, 0.65f,
                  Knob::Count, KnobFxParam::Resonance, 0.14f);
        push_knob("ACID FILTER SWEEP", "LOW CUT + RESONANT BITE!", Knob::K3, KnobFxParam::LowPass, 0.36f,
                  Knob::K2, KnobFxParam::Resonance, 0.72f);

        add_groove_backing(l, 2);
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
    out.builder_strict = 1; // Keep Strict ON by default for {} or legacy saves
    out.knob_blind = 1;     // Keep Blind Ear ON by default for {} or legacy saves
    if (!json || len == 0) return false;
    JsonReader r(json, len);
    if (!r.consume('{')) return false;

    bool has_arr = false;
    int parsed_arr_count = 0;
    bool has_lesson_count = false;
    int json_lesson_count = 0;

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
            } else if (str_eq(key, "knob_blind")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.knob_blind = (static_cast<int>(n) != 0) ? 1 : 0;
            } else if (str_eq(key, "theme")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.theme = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, static_cast<int>(UiTheme::Count) - 1));
            } else if (str_eq(key, "font")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                out.font = static_cast<uint8_t>(clampi(static_cast<int>(n), 0, static_cast<int>(UiFont::Count) - 1));
            } else if (str_eq(key, "lesson_count")) {
                double n = 0;
                if (!r.parse_number(n)) return false;
                json_lesson_count = static_cast<int>(n);
                has_lesson_count = true;
            } else if (str_eq(key, "lessons")) {
                has_arr = true;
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
                                if (str_eq(lk, "id")) {
                                    if (!r.parse_string(lp.id, sizeof(lp.id))) return false;
                                } else if (str_eq(lk, "score")) {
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
                        if (idx < kMaxSaveLessons) out.lessons[idx] = lp;
                        ++idx;
                        if (r.consume(']')) break;
                        if (!r.consume(',')) return false;
                    }
                }
                parsed_arr_count = clampi(idx, 0, kMaxSaveLessons);
            } else {
                if (!r.skip_value()) return false;
            }

            if (r.consume('}')) break;
            if (!r.consume(',')) return false;
        }
    }

    if (has_arr) {
        int cnt = parsed_arr_count;
        if (has_lesson_count && json_lesson_count >= 0 && json_lesson_count < cnt) {
            cnt = json_lesson_count;
        }
        out.lesson_count = static_cast<uint8_t>(cnt);
    } else if (has_lesson_count) {
        out.lesson_count = static_cast<uint8_t>(clampi(json_lesson_count, 0, kMaxSaveLessons));
    }
    return true;
}

size_t serialize_save_json(const SaveData& save, char* out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';

    int cnt = clampi(static_cast<int>(save.lesson_count), 0, kMaxSaveLessons);
    if (cnt == 0) {
        for (int i = kMaxSaveLessons - 1; i >= 0; --i) {
            if (save.lessons[i].id[0] != '\0' || save.lessons[i].best_score > 0 ||
                save.lessons[i].best_accuracy > 0 || save.lessons[i].best_rank != Rank::None ||
                save.lessons[i].clears > 0) {
                cnt = i + 1;
                break;
            }
        }
    }

    str_append(out, cap, "{\"total_hits\":");
    str_append_uint(out, cap, save.total_hits);
    str_append(out, cap, ",\"best_combo\":");
    str_append_uint(out, cap, save.best_combo);
    str_append(out, cap, ",\"layout\":");
    str_append_uint(out, cap, save.layout);
    str_append(out, cap, ",\"builder_strict\":");
    str_append_uint(out, cap, save.builder_strict);
    str_append(out, cap, ",\"knob_blind\":");
    str_append_uint(out, cap, save.knob_blind);
    str_append(out, cap, ",\"theme\":");
    str_append_uint(out, cap, save.theme);
    str_append(out, cap, ",\"font\":");
    str_append_uint(out, cap, save.font);
    str_append(out, cap, ",\"lesson_count\":");
    str_append_uint(out, cap, static_cast<uint32_t>(cnt));
    str_append(out, cap, ",\"lessons\":[");
    for (int i = 0; i < cnt; ++i) {
        if (i > 0) str_append(out, cap, ",");
        str_append(out, cap, "{\"id\":\"");
        append_json_escaped(out, cap, save.lessons[i].id);
        str_append(out, cap, "\",\"score\":");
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
