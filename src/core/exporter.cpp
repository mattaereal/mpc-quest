// SPDX-License-Identifier: MIT
#include "exporter.h"
#include "engine.h"
#include "math_util.h"

namespace mq {

namespace {

inline void wr_u16_le(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

inline void wr_u32_le(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline void write_wav_hdr(uint8_t* out, uint32_t frames, uint16_t channels) {
    uint32_t data_bytes = frames * channels * 2u;
    uint32_t riff_size = 36u + data_bytes;
    uint32_t byte_rate = static_cast<uint32_t>(kSampleRate) * channels * 2u;
    uint16_t block_align = static_cast<uint16_t>(channels * 2u);

    out[0] = 'R'; out[1] = 'I'; out[2] = 'F'; out[3] = 'F';
    wr_u32_le(out + 4, riff_size);
    out[8] = 'W'; out[9] = 'A'; out[10] = 'V'; out[11] = 'E';
    out[12] = 'f'; out[13] = 'm'; out[14] = 't'; out[15] = ' ';
    wr_u32_le(out + 16, 16u);
    wr_u16_le(out + 20, 1u); // PCM
    wr_u16_le(out + 22, channels);
    wr_u32_le(out + 24, static_cast<uint32_t>(kSampleRate));
    wr_u32_le(out + 28, byte_rate);
    wr_u16_le(out + 32, block_align);
    wr_u16_le(out + 34, 16u);
    out[36] = 'd'; out[37] = 'a'; out[38] = 't'; out[39] = 'a';
    wr_u32_le(out + 40, data_bytes);
}

struct OfflineVoice {
    bool active;
    int8_t choke_group;
    uint32_t offset;
    uint32_t start_frame;
    uint32_t end_frame;
    uint32_t pos_int;
    uint32_t frames_played;
    float pos_frac;
    float playback_rate;
    float gain_l;
    float gain_r;
    uint16_t atk_frames;
    float inv_atk_frames;
    float rel_src_frames;
    float inv_rel_src_frames;
    uint16_t choke_rem;
};

inline float offline_soft_limit(float x) {
    float ax = x < 0.0f ? -x : x;
    if (ax <= 0.85f) return x;
    float over = ax - 0.85f;
    float shaped = 0.85f + 0.14f * (over / (over + 0.14f));
    return x < 0.0f ? -shaped : shaped;
}

struct OfflineMixer {
    OfflineVoice voices[kMaxVoices];

    void init() { mem_zero(voices, sizeof(voices)); }

    void trigger(const AudioEngine& audio, int slot, float gain, float pan, int8_t choke_group,
                 float rate, uint32_t sf, uint32_t ef, bool declick) {
        if (slot < 0 || slot >= kTotalSampleSlots) return;
        const SampleSlot& ss = audio.slot_info(slot);
        if (!ss.loaded || ss.length == 0) return;
        if (ef == 0 || ef > ss.length) ef = ss.length;
        if (sf >= ef) return;
        uint32_t reg_len = ef - sf;
        rate = clampf(rate, 0.125f, 8.0f);

        if (choke_group >= 0) {
            for (int i = 0; i < kMaxVoices; ++i) {
                if (voices[i].active && voices[i].choke_group == choke_group) {
                    if (voices[i].choke_rem == 0) voices[i].choke_rem = 132; // 3ms zero-click choke fade
                    voices[i].choke_group = -1;
                }
            }
        }

        int chosen = 0;
        uint32_t oldest = 0;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (!voices[i].active) { chosen = i; break; }
            if (voices[i].frames_played >= oldest) { oldest = voices[i].frames_played; chosen = i; }
        }

        float angle = (clampf(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * kPi;
        OfflineVoice& vc = voices[chosen];
        vc.active = true;
        vc.choke_group = choke_group;
        vc.offset = ss.offset;
        vc.start_frame = sf;
        vc.end_frame = ef;
        vc.pos_int = sf;
        vc.frames_played = 0;
        vc.pos_frac = 0.0f;
        vc.playback_rate = rate;
        vc.gain_l = gain * cosf_mq(angle) * 0.90f;
        vc.gain_r = gain * sinf_mq(angle) * 0.90f;
        vc.choke_rem = 0;
        if (declick) {
            constexpr uint16_t kDec = 132;
            uint32_t max_half = static_cast<uint32_t>(static_cast<float>(reg_len) / (2.0f * rate));
            vc.atk_frames = (kDec <= max_half) ? kDec : static_cast<uint16_t>(max_half);
            vc.inv_atk_frames = (vc.atk_frames > 0) ? (1.0f / static_cast<float>(vc.atk_frames)) : 0.0f;
            vc.rel_src_frames = clampf(static_cast<float>(kDec) * rate, 0.0f, static_cast<float>(reg_len) * 0.5f);
            vc.inv_rel_src_frames = (vc.rel_src_frames > 1.0f) ? (1.0f / vc.rel_src_frames) : 0.0f;
        } else {
            vc.atk_frames = 0;
            vc.inv_atk_frames = 0.0f;
            vc.rel_src_frames = 0.0f;
            vc.inv_rel_src_frames = 0.0f;
        }
    }

    void render_sample(const int16_t* pool, float& out_l, float& out_r) {
        float ml = 0.0f, mr = 0.0f;
        for (int v = 0; v < kMaxVoices; ++v) {
            OfflineVoice& vc = voices[v];
            if (!vc.active) continue;
            uint32_t i1 = vc.pos_int;
            float s;
            if (vc.playback_rate == 1.0f && vc.pos_frac == 0.0f) {
                s = static_cast<float>(pool[vc.offset + i1]) * (1.0f / 32768.0f);
            } else {
                uint32_t i0 = (i1 > vc.start_frame) ? (i1 - 1u) : i1;
                uint32_t i2 = (i1 + 1u < vc.end_frame) ? (i1 + 1u) : i1;
                uint32_t i3 = (i2 + 1u < vc.end_frame) ? (i2 + 1u) : i2;
                float y0 = static_cast<float>(pool[vc.offset + i0]);
                float y1 = static_cast<float>(pool[vc.offset + i1]);
                float y2 = static_cast<float>(pool[vc.offset + i2]);
                float y3 = static_cast<float>(pool[vc.offset + i3]);
                float t = vc.pos_frac;
                float c0 = y1;
                float c1 = 0.5f * (y2 - y0);
                float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                s = (((c3 * t + c2) * t + c1) * t + c0) * (1.0f / 32768.0f);
            }
            if (vc.atk_frames > 0 && vc.frames_played < vc.atk_frames) {
                s *= static_cast<float>(vc.frames_played) * vc.inv_atk_frames;
            }
            if (vc.rel_src_frames > 0.0f) {
                float rem = static_cast<float>(vc.end_frame - i1) - vc.pos_frac;
                if (rem < vc.rel_src_frames) {
                    s *= clampf(rem * vc.inv_rel_src_frames, 0.0f, 1.0f);
                }
            }
            if (vc.choke_rem > 0) {
                s *= static_cast<float>(vc.choke_rem) * (1.0f / 132.0f);
                if (--vc.choke_rem == 0) {
                    vc.active = false;
                }
            }
            ml += s * vc.gain_l;
            mr += s * vc.gain_r;
            if (!vc.active) continue;
            vc.frames_played++;
            float nf = vc.pos_frac + vc.playback_rate;
            uint32_t adv = static_cast<uint32_t>(nf);
            vc.pos_int += adv;
            vc.pos_frac = nf - static_cast<float>(adv);
            if (vc.pos_int >= vc.end_frame) vc.active = false;
        }
        out_l = offline_soft_limit(ml);
        out_r = offline_soft_limit(mr);
    }
};

void append_xml_escaped(char* out, size_t cap, const char* s) {
    if (!s) return;
    for (size_t i = 0; s[i]; ++i) {
        if (s[i] == '&') str_append(out, cap, "&amp;");
        else if (s[i] == '<') str_append(out, cap, "&lt;");
        else if (s[i] == '>') str_append(out, cap, "&gt;");
        else if (s[i] == '"') str_append(out, cap, "&quot;");
        else if (s[i] == '\'') str_append(out, cap, "&apos;");
        else {
            char b[2] = {s[i], '\0'};
            str_append(out, cap, b);
        }
    }
}

} // namespace

void sanitize_export_slug(const char* src, char* out, size_t cap) {
    if (!out || cap == 0) return;
    size_t w = 0;
    if (src) {
        for (size_t i = 0; src[i] && w + 1 < cap && w < 24; ++i) {
            char c = src[i];
            bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      (c >= '0' && c <= '9') || c == '_' || c == '-';
            if (ok) {
                out[w++] = c;
            } else if (c == ' ' || c == '.') {
                if (w > 0 && out[w - 1] != '_') out[w++] = '_';
            }
        }
    }
    while (w > 0 && out[w - 1] == '_') --w;
    if (w == 0) {
        str_copy(out, cap, "mpc_quest_beat");
    } else {
        out[w] = '\0';
    }
}

size_t write_wav_16bit_mono(const int16_t* pcm, uint32_t frames, uint8_t* out, size_t cap) {
    if (!pcm || !out || frames == 0) return 0;
    size_t total = 44u + static_cast<size_t>(frames) * 2u;
    if (total > cap) return 0;
    write_wav_hdr(out, frames, 1);
    uint8_t* dst = out + 44;
    for (uint32_t i = 0; i < frames; ++i) {
        wr_u16_le(dst + i * 2u, static_cast<uint16_t>(pcm[i]));
    }
    return total;
}

size_t write_wav_16bit_stereo_f32(const float* l, const float* r, uint32_t frames, uint8_t* out, size_t cap) {
    if (!l || !r || !out || frames == 0) return 0;
    size_t total = 44u + static_cast<size_t>(frames) * 4u;
    if (total > cap) return 0;
    write_wav_hdr(out, frames, 2);
    uint8_t* dst = out + 44;
    for (uint32_t i = 0; i < frames; ++i) {
        int16_t il = static_cast<int16_t>(clampf(l[i], -1.0f, 1.0f) * 32767.0f);
        int16_t ir = static_cast<int16_t>(clampf(r[i], -1.0f, 1.0f) * 32767.0f);
        wr_u16_le(dst + i * 4u + 0u, static_cast<uint16_t>(il));
        wr_u16_le(dst + i * 4u + 2u, static_cast<uint16_t>(ir));
    }
    return total;
}

size_t export_slice_or_pad_wav(const Engine& engine, int idx, bool is_chop_slice, uint8_t* out, size_t cap) {
    if (!out || cap < 46) return 0;
    const AudioEngine& audio = engine.audio();

    if (is_chop_slice) {
        const ChopLabState& cl = engine.chop_lab();
        if (idx < 0 || idx >= cl.slice_count) return 0;
        const SampleSlot& ss = audio.slot_info(cl.source_slot);
        if (!ss.loaded || ss.length == 0) return 0;
        uint32_t sf = static_cast<uint32_t>(clampf(cl.marker_ms[idx], 0.0f, 60000.0f) * 0.001f * kSampleRate);
        uint32_t ef = static_cast<uint32_t>(clampf(cl.end_ms[idx], 0.0f, 60000.0f) * 0.001f * kSampleRate);
        sf = audio.find_zero_crossing(cl.source_slot, sf, 66);
        if (ef == 0 || ef > ss.length) ef = ss.length;
        if (sf >= ef) return 0;
        uint32_t len = ef - sf;
        return write_wav_16bit_mono(audio.sample_pool() + ss.offset + sf, len, out, cap);
    }

    if (idx < 0 || idx >= kTotalSampleSlots) return 0;
    const SampleSlot& ss = audio.slot_info(idx);
    if (!ss.loaded || ss.length == 0) return 0;
    return write_wav_16bit_mono(audio.sample_pool() + ss.offset, ss.length, out, cap);
}

size_t export_project_wav(const Engine& engine, int channels, uint8_t* out, size_t cap) {
    if (!out || cap < 46) return 0;
    if (channels != 1 && channels != 2) channels = 2;

    const Cartridge& cart = engine.cartridge();
    int lidx = engine.selected_lesson();
    if (lidx < 0 || lidx >= cart.lesson_count) return 0;
    const LessonDef& l = cart.lessons[lidx];
    const AudioEngine& audio = engine.audio();
    const int16_t* pool = audio.sample_pool();

    float bpm = (l.bpm > 30.0f && l.bpm < 240.0f) ? l.bpm : 90.0f;
    float total_beats = static_cast<float>((l.bars > 0 ? l.bars : 2) * 4);
    if (l.mode == LessonMode::LayerBuilder) {
        const LayerSeqState& seq = engine.seq();
        if (seq.studio_bpm >= 40.0f && seq.studio_bpm <= 220.0f) bpm = seq.studio_bpm;
        int sc = (seq.step_count >= kSeqSteps && seq.step_count <= kSeqMaxSteps) ? seq.step_count : kSeqSteps;
        total_beats = static_cast<float>(sc) * 0.25f;
    }
    float dur_sec = (total_beats / bpm) * 60.0f + 0.55f; // +tail
    uint32_t total_frames = static_cast<uint32_t>(dur_sec * static_cast<float>(kSampleRate));
    size_t max_frames = (cap - 44u) / static_cast<size_t>(channels * 2);
    if (max_frames == 0) return 0;
    if (total_frames > max_frames) total_frames = static_cast<uint32_t>(max_frames);

    write_wav_hdr(out, total_frames, static_cast<uint16_t>(channels));
    uint8_t* pcm_out = out + 44;

    OfflineMixer mixer;
    mixer.init();

    const double beats_per_frame = static_cast<double>(bpm) / (60.0 * static_cast<double>(kSampleRate));
    int last_seq_step = -1;
    uint16_t next_note = 0;
    uint16_t next_bg = 0;
    int last_bg_cycle = 0;
    int studio_bass = engine.studio_bass_slot();

    for (uint32_t f = 0; f < total_frames; ++f) {
        double cur_beat = static_cast<double>(f) * beats_per_frame;

        if (cur_beat < static_cast<double>(total_beats)) {
            if (l.mode == LessonMode::LayerBuilder) {
                const LayerSeqState& seq = engine.seq();
                int sc = (seq.step_count >= kSeqSteps && seq.step_count <= kSeqMaxSteps) ? seq.step_count : kSeqSteps;
                // Honor authentic MPC Swing + real recorded per-step velocity + 16-LVL bass in WAV export!
                double swing_frac = static_cast<double>(clampf(seq.swing_pct, 50.0f, 72.0f)) * 0.01;
                double eighth_pos = cur_beat * 2.0;
                int eighth_idx = static_cast<int>(eighth_pos);
                double in_eighth = eighth_pos - static_cast<double>(eighth_idx);
                int step = eighth_idx * 2 + ((in_eighth >= swing_frac) ? 1 : 0);
                if (step >= 0 && step < sc && step != last_seq_step) {
                    last_seq_step = step;
                    for (int ly = 0; ly < kSeqLayers; ++ly) {
                        if (seq.layer_muted[ly]) continue;
                        uint16_t mask = seq.steps[ly][step];
                        if (!mask) continue;
                        uint8_t rv = (seq.step_vel[ly][step] >= 12) ? seq.step_vel[ly][step] : 108;
                        float vn = clampf(static_cast<float>(rv) / 127.0f, 0.04f, 1.0f);
                        float vcurve = 0.05f + 0.95f * vn * (0.35f + 0.65f * vn);
                        for (int slot = 0; slot < kNumPads; ++slot) {
                            if (mask & (1u << slot)) {
                                const PadDef& pd = cart.pads[slot];
                                mixer.trigger(audio, slot, pd.gain * vcurve * 0.96f, pd.pan, pd.choke_group, 1.0f, 0, 0, false);
                            }
                        }
                    }
                    if (!seq.layer_muted[3] && seq.bass_semi[step] >= 0) {
                        uint8_t bv = (seq.bass_vel[step] >= 12) ? seq.bass_vel[step] : 104;
                        float vn = clampf(static_cast<float>(bv) / 127.0f, 0.04f, 1.0f);
                        float vcurve = 0.05f + 0.95f * vn * (0.35f + 0.65f * vn);
                        float rate = semitones_to_rate(static_cast<float>(seq.bass_semi[step]));
                        mixer.trigger(audio, studio_bass, cart.pads[studio_bass].gain * vcurve * 0.94f,
                                      0.0f, 3, rate, 0, 0, true);
                    }
                }
            } else if (l.mode == LessonMode::ChopLab) {
                const ChopLabState& cl = engine.chop_lab();
                while (next_note < l.note_count && static_cast<double>(l.notes[next_note].beat) <= cur_beat) {
                    const NoteEvent& ne = l.notes[next_note++];
                    int si = ne.pad;
                    if (si >= 0 && si < cl.slice_count) {
                        uint32_t sf = static_cast<uint32_t>(clampf(cl.marker_ms[si], 0.0f, 60000.0f) * 0.001f * kSampleRate);
                        uint32_t ef = static_cast<uint32_t>(clampf(cl.end_ms[si], 0.0f, 60000.0f) * 0.001f * kSampleRate);
                        sf = audio.find_zero_crossing(cl.source_slot, sf, 66);
                        float g = (static_cast<float>(ne.velocity) / 127.0f) * 0.95f;
                        mixer.trigger(audio, cl.source_slot, g, 0.0f, 4, 1.0f, sf, ef, true);
                    }
                }
            } else if (l.mode == LessonMode::ScaleLab && l.sub_offset < cart.scale_pool_count) {
                const ScaleLabMeta& sm = cart.scale_pool[l.sub_offset];
                while (next_note < l.note_count && static_cast<double>(l.notes[next_note].beat) <= cur_beat) {
                    const NoteEvent& ne = l.notes[next_note++];
                    int pad = clampi(ne.pad, 0, kNumPads - 1);
                    float rate = semitones_to_rate(static_cast<float>(sm.semitones[pad]));
                    float g = (static_cast<float>(ne.velocity) / 127.0f) * 0.95f;
                    mixer.trigger(audio, sm.base_slot, g, 0.0f, sm.monophonic ? 3 : -1, rate, 0, 0, true);
                }
            } else {
                while (next_note < l.note_count && static_cast<double>(l.notes[next_note].beat) <= cur_beat) {
                    const NoteEvent& ne = l.notes[next_note++];
                    int slot = clampi(ne.pad, 0, kNumPads - 1);
                    const PadDef& pd = cart.pads[slot];
                    float g = (static_cast<float>(ne.velocity) / 127.0f) * pd.gain * 0.90f;
                    mixer.trigger(audio, slot, g, pd.pan, pd.choke_group, 1.0f, 0, 0, false);
                }
            }

            // Trigger backing track (wraps every 8 beats for 4-bar expanded Studio Lab exports!)
            double bg_beat = cur_beat;
            if (l.mode == LessonMode::LayerBuilder) {
                int bg_cycle = static_cast<int>(cur_beat / 8.0);
                if (bg_cycle != last_bg_cycle) {
                    last_bg_cycle = bg_cycle;
                    next_bg = 0;
                }
                bg_beat = cur_beat - static_cast<double>(bg_cycle) * 8.0;
            }
            while (next_bg < l.backing_count && static_cast<double>(l.backing[next_bg].beat) <= bg_beat) {
                const NoteEvent& bg = l.backing[next_bg++];
                int slot = clampi(bg.pad, 0, kTotalSampleSlots - 1);
                const PadDef& pd = cart.pads[slot];
                float g = (static_cast<float>(bg.velocity) / 127.0f) * pd.gain * 0.72f;
                mixer.trigger(audio, slot, g, pd.pan, pd.choke_group, 1.0f, 0, 0, false);
            }
        }

        float sl = 0.0f, sr = 0.0f;
        mixer.render_sample(pool, sl, sr);
        if (channels == 1) {
            int16_t im = static_cast<int16_t>(clampf((sl + sr) * 0.5f, -1.0f, 1.0f) * 32767.0f);
            wr_u16_le(pcm_out + f * 2u, static_cast<uint16_t>(im));
        } else {
            int16_t il = static_cast<int16_t>(clampf(sl, -1.0f, 1.0f) * 32767.0f);
            int16_t ir = static_cast<int16_t>(clampf(sr, -1.0f, 1.0f) * 32767.0f);
            wr_u16_le(pcm_out + f * 4u + 0u, static_cast<uint16_t>(il));
            wr_u16_le(pcm_out + f * 4u + 2u, static_cast<uint16_t>(ir));
        }
    }

    return 44u + static_cast<size_t>(total_frames) * static_cast<size_t>(channels * 2);
}

size_t export_project_xpm(const Engine& engine, const char* program_name, char* out, size_t cap) {
    if (!out || cap < 256) return 0;
    out[0] = '\0';

    const Cartridge& cart = engine.cartridge();
    int lidx = engine.selected_lesson();
    if (lidx < 0 || lidx >= cart.lesson_count) return 0;
    const LessonDef& l = cart.lessons[lidx];

    char slug[32];
    sanitize_export_slug(program_name && program_name[0] ? program_name : l.id, slug, sizeof(slug));

    static const int kMpcPadNotes[16] = {
        37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53
    };

    str_append(out, cap, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<MPCVObject>\n");
    str_append(out, cap, "  <Version>\n    <File_Version>2.1</File_Version>\n    <Application>MPC-V</Application>\n  </Version>\n");

    if (l.mode == LessonMode::ScaleLab && l.sub_offset < cart.scale_pool_count) {
        const ScaleLabMeta& sm = cart.scale_pool[l.sub_offset];
        str_append(out, cap, "  <Program type=\"Keygroup\">\n    <ProgramName>");
        append_xml_escaped(out, cap, slug);
        str_append(out, cap, "</ProgramName>\n    <KeygroupNumKeygroups>1</KeygroupNumKeygroups>\n");
        str_append(out, cap, "    <Instruments>\n      <Instrument number=\"1\">\n");
        str_append(out, cap, "        <LowNote>0</LowNote><HighNote>127</HighNote>\n");
        str_append(out, cap, "        <Layers>\n          <Layer number=\"1\">\n");
        str_append(out, cap, "            <Active>True</Active><SampleName>");
        append_xml_escaped(out, cap, slug);
        str_append(out, cap, "_base</SampleName>\n");
        str_append(out, cap, "            <RootNote>60</RootNote><KeyTrack>True</KeyTrack>\n");
        str_append(out, cap, "          </Layer>\n        </Layers>\n      </Instrument>\n    </Instruments>\n");
        str_append(out, cap, "    <!-- MPC Quest Scale: ");
        append_xml_escaped(out, cap, sm.scale_name);
        str_append(out, cap, " -->\n  </Program>\n</MPCVObject>\n");
        return str_len(out);
    }

    // Drum Program for Chop Lab (chops 1..N) or Beat Builder (kit pads)
    str_append(out, cap, "  <Program type=\"Drum\">\n    <ProgramName>");
    append_xml_escaped(out, cap, slug);
    str_append(out, cap, "</ProgramName>\n    <PadNoteMap>\n");
    for (int p = 0; p < 16; ++p) {
        str_append(out, cap, "      <Pad number=\"");
        str_append_int(out, cap, p + 1);
        str_append(out, cap, "\" note=\"");
        str_append_int(out, cap, kMpcPadNotes[p]);
        str_append(out, cap, "\"/>\n");
    }
    str_append(out, cap, "    </PadNoteMap>\n    <Instruments>\n");

    if (l.mode == LessonMode::ChopLab) {
        const ChopLabState& cl = engine.chop_lab();
        for (int i = 0; i < cl.slice_count && i < 8; ++i) {
            str_append(out, cap, "      <Instrument number=\"");
            str_append_int(out, cap, kMpcPadNotes[i] + 1);
            str_append(out, cap, "\">\n        <MuteGroup>4</MuteGroup><TriggerMode>0</TriggerMode>\n");
            str_append(out, cap, "        <Layers><Layer number=\"1\"><Active>True</Active><SampleName>");
            append_xml_escaped(out, cap, slug);
            str_append(out, cap, "_chop_");
            str_append_int(out, cap, i + 1);
            str_append(out, cap, "</SampleName></Layer></Layers>\n      </Instrument>\n");
        }
    } else {
        for (int p = 0; p < 16; ++p) {
            str_append(out, cap, "      <Instrument number=\"");
            str_append_int(out, cap, kMpcPadNotes[p] + 1);
            str_append(out, cap, "\">\n        <MuteGroup>");
            str_append_int(out, cap, cart.pads[p].choke_group > 0 ? cart.pads[p].choke_group : 0);
            str_append(out, cap, "</MuteGroup><TriggerMode>0</TriggerMode>\n");
            str_append(out, cap, "        <Layers><Layer number=\"1\"><Active>True</Active><SampleName>");
            append_xml_escaped(out, cap, slug);
            str_append(out, cap, "_pad_");
            str_append_int(out, cap, p + 1);
            str_append(out, cap, "</SampleName></Layer></Layers>\n      </Instrument>\n");
        }
    }

    str_append(out, cap, "    </Instruments>\n  </Program>\n</MPCVObject>\n");
    return str_len(out);
}

} // namespace mq
