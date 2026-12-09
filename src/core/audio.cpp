// SPDX-License-Identifier: MIT
#include "audio.h"
#include "math_util.h"

namespace mq {

namespace {

inline uint16_t rd_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t rd_u32_le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline int16_t float_to_s16(float x) {
    x = clampf(x, -1.0f, 1.0f);
    return static_cast<int16_t>(x * 32767.0f);
}

inline float xorshift_noise(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (static_cast<float>(state & 0xFFFFu) / 32767.5f) - 1.0f;
}

} // namespace

void AudioEngine::init() {
    mem_zero(slots_, sizeof(slots_));
    mem_zero(voices_, sizeof(voices_));
    pool_used_ = 0;
    q_head_.store_relaxed(0);
    q_tail_.store_relaxed(0);
    master_vol_.store(0.85f);
    filter_cutoff_.store(1.0f);
    filter_reso_.store(0.12f);
    svf_ic1_l_ = svf_ic2_l_ = 0.0f;
    svf_ic1_r_ = svf_ic2_r_ = 0.0f;
    generate_click_samples();
}

void AudioEngine::reset_samples() {
    for (int i = 0; i < kMaxVoices; ++i) {
        voices_[i].active = false;
    }
    mem_zero(slots_, sizeof(slots_));
    pool_used_ = 0;
    generate_click_samples();
}

void AudioEngine::generate_click_samples() {
    // High accent click (1500 Hz crisp woodblock pop, 28 ms)
    const uint32_t len = 1235;
    if (pool_used_ + len * 2 > kSamplePoolCapacity) return;

    click_hi_.offset = pool_used_;
    click_hi_.length = len;
    click_hi_.loaded = true;
    for (uint32_t i = 0; i < len; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float env = expf_mq(-t * 140.0f);
        float s = (sinf_mq(kTwoPi * 1550.0f * t) * 0.7f + sinf_mq(kTwoPi * 3100.0f * t) * 0.3f) * env;
        sample_pool_[pool_used_++] = float_to_s16(s * 0.9f);
    }

    click_lo_.offset = pool_used_;
    click_lo_.length = len;
    click_lo_.loaded = true;
    for (uint32_t i = 0; i < len; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float env = expf_mq(-t * 155.0f);
        float s = (sinf_mq(kTwoPi * 1000.0f * t) * 0.75f + sinf_mq(kTwoPi * 2000.0f * t) * 0.25f) * env;
        sample_pool_[pool_used_++] = float_to_s16(s * 0.75f);
    }
}

bool AudioEngine::load_wav(int pad, const uint8_t* data, size_t size) {
    if (pad < 0 || pad >= kNumPads || !data || size < 44) return false;
    if (data[0] != 'R' || data[1] != 'I' || data[2] != 'F' || data[3] != 'F') return false;
    if (data[8] != 'W' || data[9] != 'A' || data[10] != 'V' || data[11] != 'E') return false;

    uint16_t audio_fmt = 0;
    uint16_t channels = 0;
    uint32_t sr = 0;
    uint16_t bits = 0;
    const uint8_t* pcm_data = nullptr;
    uint32_t pcm_bytes = 0;

    size_t pos = 12;
    while (pos + 8 <= size) {
        const uint8_t* cid = data + pos;
        uint32_t csize = rd_u32_le(data + pos + 4);
        pos += 8;
        if (pos + csize > size) {
            csize = static_cast<uint32_t>(size - pos);
        }

        if (cid[0] == 'f' && cid[1] == 'm' && cid[2] == 't' && cid[3] == ' ' && csize >= 16) {
            audio_fmt = rd_u16_le(data + pos);
            channels = rd_u16_le(data + pos + 2);
            sr = rd_u32_le(data + pos + 4);
            bits = rd_u16_le(data + pos + 14);
        } else if (cid[0] == 'd' && cid[1] == 'a' && cid[2] == 't' && cid[3] == 'a') {
            pcm_data = data + pos;
            pcm_bytes = csize;
            break;
        }
        pos += csize + (csize & 1u);
    }

    // Support PCM (1) and IEEE float (3)
    if (!pcm_data || pcm_bytes == 0 || channels == 0 || channels > 2 || sr < 8000 || sr > 192000) {
        return false;
    }
    if (!((audio_fmt == 1 && (bits == 8 || bits == 16 || bits == 24)) ||
          (audio_fmt == 3 && bits == 32))) {
        return false;
    }

    uint32_t bytes_per_sample = bits / 8;
    uint32_t frame_bytes = bytes_per_sample * channels;
    if (frame_bytes == 0) return false;
    uint32_t src_frames = pcm_bytes / frame_bytes;
    if (src_frames == 0) return false;

    // Limit single one-shot to 6 seconds so one giant file cannot starve other pads
    uint32_t max_dst_frames = static_cast<uint32_t>(kSampleRate * 6);
    double ratio = static_cast<double>(sr) / static_cast<double>(kSampleRate);
    uint32_t dst_frames = static_cast<uint32_t>(static_cast<double>(src_frames) / ratio);
    if (dst_frames == 0) dst_frames = 1;
    if (dst_frames > max_dst_frames) dst_frames = max_dst_frames;
    if (pool_used_ + dst_frames > kSamplePoolCapacity) {
        if (pool_used_ >= kSamplePoolCapacity) return false;
        dst_frames = kSamplePoolCapacity - pool_used_;
    }

    auto read_frame_mono = [&](uint32_t frame_idx) -> float {
        if (frame_idx >= src_frames) frame_idx = src_frames - 1;
        const uint8_t* f = pcm_data + frame_idx * frame_bytes;
        float sum = 0.0f;
        for (uint16_t ch = 0; ch < channels; ++ch) {
            const uint8_t* s = f + ch * bytes_per_sample;
            float v = 0.0f;
            if (audio_fmt == 1 && bits == 16) {
                int16_t iv = static_cast<int16_t>(rd_u16_le(s));
                v = static_cast<float>(iv) / 32768.0f;
            } else if (audio_fmt == 1 && bits == 8) {
                v = (static_cast<float>(s[0]) - 128.0f) / 128.0f;
            } else if (audio_fmt == 1 && bits == 24) {
                int32_t iv = static_cast<int32_t>(s[0]) |
                             (static_cast<int32_t>(s[1]) << 8) |
                             (static_cast<int32_t>(s[2]) << 16);
                if (iv & 0x800000) iv |= ~0xFFFFFF;
                v = static_cast<float>(iv) / 8388608.0f;
            } else if (audio_fmt == 3 && bits == 32) {
                uint32_t bits32 = rd_u32_le(s);
                float fv = 0.0f;
                mem_copy(&fv, &bits32, 4);
                v = clampf(fv, -1.0f, 1.0f);
            }
            sum += v;
        }
        return sum / static_cast<float>(channels);
    };

    uint32_t start = pool_used_;
    for (uint32_t i = 0; i < dst_frames; ++i) {
        double src_pos = static_cast<double>(i) * ratio;
        uint32_t idx = static_cast<uint32_t>(src_pos);
        float frac = static_cast<float>(src_pos - static_cast<double>(idx));
        float s0 = read_frame_mono(idx);
        float s1 = read_frame_mono(idx + 1);
        float out = s0 + (s1 - s0) * frac;
        sample_pool_[pool_used_++] = float_to_s16(out);
    }

    slots_[pad].offset = start;
    slots_[pad].length = dst_frames;
    slots_[pad].loaded = true;
    return true;
}

void AudioEngine::generate_synth_sample(int pad, SynthVoiceType type) {
    if (pad < 0 || pad >= kNumPads) return;
    if (type == SynthVoiceType::None) {
        // Pick musical defaults by row/col
        static const SynthVoiceType kDefaultMap[16] = {
            SynthVoiceType::Kick, SynthVoiceType::Kick, SynthVoiceType::Bass, SynthVoiceType::Bass,
            SynthVoiceType::Snare, SynthVoiceType::Clap, SynthVoiceType::Rim, SynthVoiceType::Snare,
            SynthVoiceType::ClosedHat, SynthVoiceType::OpenHat, SynthVoiceType::Perc, SynthVoiceType::TomHigh,
            SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::TomLow, SynthVoiceType::Perc,
        };
        type = kDefaultMap[pad];
    }

    uint32_t len = 14000;
    if (type == SynthVoiceType::ClosedHat || type == SynthVoiceType::Rim) len = 4800;
    else if (type == SynthVoiceType::OpenHat) len = 18000;
    else if (type == SynthVoiceType::Chord1 || type == SynthVoiceType::Chord2 || type == SynthVoiceType::Bass) len = 24000;

    if (pool_used_ + len > kSamplePoolCapacity) return;

    uint32_t start = pool_used_;
    uint32_t rng = 0x12345678u ^ (static_cast<uint32_t>(pad + 1) * 0x9E3779B9u);
    float phase = 0.0f;
    float hp_prev = 0.0f;

    for (uint32_t i = 0; i < len; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float out = 0.0f;

        switch (type) {
            case SynthVoiceType::Kick: {
                float pitch = 46.0f + 135.0f * expf_mq(-t * 36.0f);
                phase += kTwoPi * pitch / static_cast<float>(kSampleRate);
                float body = sinf_mq(phase) * expf_mq(-t * 6.5f);
                float click = sinf_mq(kTwoPi * 900.0f * t) * expf_mq(-t * 160.0f) * 0.35f;
                out = tanhf_mq((body + click) * 1.35f) * 0.92f;
                break;
            }
            case SynthVoiceType::Snare: {
                float tone_f = 185.0f + 70.0f * expf_mq(-t * 50.0f);
                phase += kTwoPi * tone_f / static_cast<float>(kSampleRate);
                float body = sinf_mq(phase) * expf_mq(-t * 18.0f) * 0.65f;
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.65f;
                hp_prev = n;
                float wires = hp * expf_mq(-t * 12.0f) * 0.65f;
                out = tanhf_mq((body + wires) * 1.25f) * 0.85f;
                break;
            }
            case SynthVoiceType::Clap: {
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.72f;
                hp_prev = n;
                float burst = 0.0f;
                if (t < 0.010f) burst = expf_mq(-t * 180.0f);
                else if (t < 0.020f) burst = expf_mq(-(t - 0.010f) * 180.0f);
                else if (t < 0.030f) burst = expf_mq(-(t - 0.020f) * 180.0f);
                else burst = expf_mq(-(t - 0.030f) * 14.0f);
                out = tanhf_mq(hp * burst * 1.4f) * 0.8f;
                break;
            }
            case SynthVoiceType::Rim: {
                float s = sinf_mq(kTwoPi * 440.0f * t) * 0.5f + sinf_mq(kTwoPi * 1680.0f * t) * 0.5f;
                out = tanhf_mq(s * expf_mq(-t * 65.0f) * 1.4f) * 0.8f;
                break;
            }
            case SynthVoiceType::ClosedHat: {
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.88f;
                hp_prev = n;
                float metal = sinf_mq(kTwoPi * 5400.0f * t) * 0.25f + sinf_mq(kTwoPi * 7900.0f * t) * 0.25f;
                out = (hp * 0.75f + metal) * expf_mq(-t * 48.0f) * 0.65f;
                break;
            }
            case SynthVoiceType::OpenHat: {
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.88f;
                hp_prev = n;
                float metal = sinf_mq(kTwoPi * 5200.0f * t) * 0.25f + sinf_mq(kTwoPi * 7600.0f * t) * 0.25f;
                out = (hp * 0.75f + metal) * expf_mq(-t * 8.5f) * 0.62f;
                break;
            }
            case SynthVoiceType::TomLow:
            case SynthVoiceType::TomHigh: {
                float base_f = (type == SynthVoiceType::TomLow) ? 95.0f : 165.0f;
                float f = base_f + 60.0f * expf_mq(-t * 25.0f);
                phase += kTwoPi * f / static_cast<float>(kSampleRate);
                out = sinf_mq(phase) * expf_mq(-t * 9.0f) * 0.85f;
                break;
            }
            case SynthVoiceType::Bass: {
                float f = (pad % 2 == 0) ? 55.0f : 65.41f;
                phase += kTwoPi * f / static_cast<float>(kSampleRate);
                float s = sinf_mq(phase) * 0.75f + sinf_mq(phase * 2.0f) * 0.25f;
                out = tanhf_mq(s * 1.4f) * expf_mq(-t * 4.5f) * 0.82f;
                break;
            }
            case SynthVoiceType::Chord1:
            case SynthVoiceType::Chord2: {
                // Warm Rhodes-style minor 7th / major 7th stab
                const float f1 = (type == SynthVoiceType::Chord1) ? 220.0f : 261.63f;
                const float f2 = (type == SynthVoiceType::Chord1) ? 261.63f : 329.63f;
                const float f3 = (type == SynthVoiceType::Chord1) ? 329.63f : 392.00f;
                const float f4 = (type == SynthVoiceType::Chord1) ? 392.00f : 493.88f;
                float atk = clampf(t * 140.0f, 0.0f, 1.0f);
                float env = atk * expf_mq(-t * 5.2f);
                float s = (sinf_mq(kTwoPi * f1 * t) + sinf_mq(kTwoPi * f2 * t) +
                           sinf_mq(kTwoPi * f3 * t) + sinf_mq(kTwoPi * f4 * t)) * 0.26f;
                float tine = sinf_mq(kTwoPi * f3 * 4.0f * t) * expf_mq(-t * 32.0f) * 0.14f;
                out = (s + tine) * env * 0.9f;
                break;
            }
            case SynthVoiceType::Perc:
            default: {
                float s = sinf_mq(kTwoPi * 560.0f * t) * 0.55f + sinf_mq(kTwoPi * 845.0f * t) * 0.45f;
                out = s * expf_mq(-t * 24.0f) * 0.7f;
                break;
            }
        }
        sample_pool_[pool_used_++] = float_to_s16(out);
    }

    slots_[pad].offset = start;
    slots_[pad].length = len;
    slots_[pad].loaded = true;
}

void AudioEngine::ensure_synth_fallbacks(const PadDef pads[kNumPads]) {
    for (int i = 0; i < kNumPads; ++i) {
        if (!slots_[i].loaded) {
            generate_synth_sample(i, pads[i].synth_fallback);
        }
    }
}

void AudioEngine::trigger_pad(int pad, float velocity_0_1, float pad_gain, float pan, int8_t choke_group) {
    if (pad < 0 || pad >= kNumPads) return;
    uint32_t h = q_head_.load_relaxed();
    uint32_t next = (h + 1u) & kQueueMask;
    if (next == q_tail_.load_acquire()) return; // Queue full

    TriggerCmd cmd;
    cmd.kind = 0;
    cmd.pad = static_cast<uint8_t>(pad);
    cmd.gain = clampf(velocity_0_1, 0.12f, 1.0f) * clampf(pad_gain, 0.0f, 2.0f);
    cmd.pan = clampf(pan, -1.0f, 1.0f);
    cmd.choke_group = choke_group;
    queue_[h] = cmd;
    q_head_.store_release(next);
}

void AudioEngine::trigger_click(bool accent, float gain) {
    uint32_t h = q_head_.load_relaxed();
    uint32_t next = (h + 1u) & kQueueMask;
    if (next == q_tail_.load_acquire()) return;

    TriggerCmd cmd;
    cmd.kind = 1;
    cmd.pad = accent ? 1 : 0;
    cmd.gain = clampf(gain, 0.0f, 1.5f);
    cmd.pan = 0.0f;
    cmd.choke_group = -1;
    queue_[h] = cmd;
    q_head_.store_release(next);
}

void AudioEngine::set_master_volume(float vol_0_1) {
    master_vol_.store(clampf(vol_0_1, 0.0f, 1.0f));
}

void AudioEngine::set_filter(float cutoff_norm_0_1, float reso_norm_0_1) {
    filter_cutoff_.store(clampf(cutoff_norm_0_1, 0.0f, 1.0f));
    filter_reso_.store(clampf(reso_norm_0_1, 0.0f, 1.0f));
}

void AudioEngine::drain_triggers() {
    uint32_t t = q_tail_.load_relaxed();
    uint32_t h = q_head_.load_acquire();

    while (t != h) {
        const TriggerCmd& cmd = queue_[t];
        t = (t + 1u) & kQueueMask;

        const SampleSlot* slot = nullptr;
        if (cmd.kind == 0) {
            if (cmd.pad < kNumPads && slots_[cmd.pad].loaded) {
                slot = &slots_[cmd.pad];
            }
        } else {
            slot = (cmd.pad != 0) ? &click_hi_ : &click_lo_;
            if (!slot->loaded) slot = nullptr;
        }
        if (!slot || slot->length == 0) continue;

        // Choke matching group (e.g. closed hat cuts open hat)
        if (cmd.kind == 0 && cmd.choke_group >= 0) {
            for (int i = 0; i < kMaxVoices; ++i) {
                if (voices_[i].active && voices_[i].choke_group == cmd.choke_group) {
                    voices_[i].active = false;
                }
            }
        }

        // Find free voice or steal oldest voice
        int chosen = -1;
        uint32_t max_pos = 0;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) {
                chosen = i;
                break;
            }
            if (voices_[i].pos >= max_pos) {
                max_pos = voices_[i].pos;
                chosen = i;
            }
        }
        if (chosen < 0) chosen = 0;

        float angle = (cmd.pan + 1.0f) * 0.25f * kPi; // 0 .. pi/2
        voices_[chosen].active = true;
        voices_[chosen].pad = cmd.pad;
        voices_[chosen].choke_group = (cmd.kind == 0) ? cmd.choke_group : -1;
        voices_[chosen].offset = slot->offset;
        voices_[chosen].length = slot->length;
        voices_[chosen].pos = 0;
        voices_[chosen].gain_l = cmd.gain * cosf_mq(angle) * 1.25f;
        voices_[chosen].gain_r = cmd.gain * sinf_mq(angle) * 1.25f;
    }

    q_tail_.store_release(t);
}

void AudioEngine::render(float* out_l, float* out_r, int frames) {
    drain_triggers();

    float vol = master_vol_.load();
    float cut_norm = filter_cutoff_.load();
    float res_norm = filter_reso_.load();

    // Bypass SVF when knob is wide open (> 0.97) for pristine crisp highs
    bool use_filter = (cut_norm < 0.97f);
    float g = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    if (use_filter) {
        // Exponential cutoff 140 Hz .. 16000 Hz
        float freq = 140.0f * expf_mq(cut_norm * 4.74f);
        freq = clampf(freq, 120.0f, 16500.0f);
        g = tanf_mq(kPi * freq / static_cast<float>(kSampleRate));
        k = 2.0f - 1.82f * res_norm; // resonance Q
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    for (int i = 0; i < frames; ++i) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        for (int v = 0; v < kMaxVoices; ++v) {
            Voice& vc = voices_[v];
            if (!vc.active) continue;
            float s = static_cast<float>(sample_pool_[vc.offset + vc.pos]) * (1.0f / 32768.0f);
            mix_l += s * vc.gain_l;
            mix_r += s * vc.gain_r;
            vc.pos++;
            if (vc.pos >= vc.length) {
                vc.active = false;
            }
        }

        if (use_filter) {
            float v3_l = mix_l - svf_ic2_l_;
            float v1_l = a1 * svf_ic1_l_ + a2 * v3_l;
            float v2_l = svf_ic2_l_ + a2 * svf_ic1_l_ + a3 * v3_l;
            svf_ic1_l_ = 2.0f * v1_l - svf_ic1_l_;
            svf_ic2_l_ = 2.0f * v2_l - svf_ic2_l_;
            mix_l = v2_l;

            float v3_r = mix_r - svf_ic2_r_;
            float v1_r = a1 * svf_ic1_r_ + a2 * v3_r;
            float v2_r = svf_ic2_r_ + a2 * svf_ic1_r_ + a3 * v3_r;
            svf_ic1_r_ = 2.0f * v1_r - svf_ic1_r_;
            svf_ic2_r_ = 2.0f * v2_r - svf_ic2_r_;
            mix_r = v2_r;
        }

        // Gentle soft limiter so multi-pad hits never harsh-clip
        out_l[i] = tanhf_mq(mix_l * vol);
        out_r[i] = tanhf_mq(mix_r * vol);
    }
}

void AudioEngine::render_s32_interleaved(int32_t* out_lr, int frames) {
    float buf_l[256];
    float buf_r[256];
    int offset = 0;
    while (offset < frames) {
        int chunk = frames - offset;
        if (chunk > 256) chunk = 256;
        render(buf_l, buf_r, chunk);
        for (int i = 0; i < chunk; ++i) {
            out_lr[(offset + i) * 2 + 0] = static_cast<int32_t>(clampf(buf_l[i], -1.0f, 1.0f) * 2147483520.0f);
            out_lr[(offset + i) * 2 + 1] = static_cast<int32_t>(clampf(buf_r[i], -1.0f, 1.0f) * 2147483520.0f);
        }
        offset += chunk;
    }
}

} // namespace mq
