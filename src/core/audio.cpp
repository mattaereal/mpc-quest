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

inline float sanitize_f32(float x) {
    // Reject NaN/Inf safely without <cmath>
    if (!(x == x) || x < -10.0f || x > 10.0f) return 0.0f;
    return clampf(x, -1.0f, 1.0f);
}

inline int16_t float_to_s16(float x) {
    x = sanitize_f32(x);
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
    mem_zero(slot_peaks_, sizeof(slot_peaks_));
    mem_zero(voices_, sizeof(voices_));
    pool_used_ = 0;
    q_head_.store_relaxed(0);
    q_tail_.store_relaxed(0);
    quiesce_seq_.store_relaxed(0);
    quiesce_ack_.store_relaxed(0);
    master_vol_.store(0.85f);
    reset_fx();
    sm_lpf_ = 1.0f;
    sm_reso_ = 0.14f;
    sm_hpf_ = 0.0f;
    sm_pan_ = 0.0f;
    sm_slicer_depth_ = 0.0f;
    svf_lp_ic1_l_ = svf_lp_ic2_l_ = svf_lp_ic1_r_ = svf_lp_ic2_r_ = 0.0f;
    svf_hp_ic1_l_ = svf_hp_ic2_l_ = svf_hp_ic1_r_ = svf_hp_ic2_r_ = 0.0f;
    slicer_phase_ = 0.0f;
    slicer_env_ = 1.0f;
    generate_click_samples();
}

void AudioEngine::reset_fx() {
    filter_lpf_.store(1.0f);
    filter_reso_.store(0.14f);
    filter_hpf_.store(0.0f);
    master_pan_.store(0.0f);
    slicer_rate_hz_.store(4.0f);
    slicer_depth_.store(0.0f);
}

void AudioEngine::reset_samples() {
    for (int i = 0; i < kMaxVoices; ++i) voices_[i].active = false;
    mem_zero(slots_, sizeof(slots_));
    mem_zero(slot_peaks_, sizeof(slot_peaks_));
    pool_used_ = 0;
    svf_lp_ic1_l_ = svf_lp_ic2_l_ = svf_lp_ic1_r_ = svf_lp_ic2_r_ = 0.0f;
    svf_hp_ic1_l_ = svf_hp_ic2_l_ = svf_hp_ic1_r_ = svf_hp_ic2_r_ = 0.0f;
    generate_click_samples();
}

void AudioEngine::compute_peaks_for_slot(int slot) {
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    WaveformPeaks& pk = slot_peaks_[slot];
    mem_zero(&pk, sizeof(pk));
    const SampleSlot& ss = slots_[slot];
    if (!ss.loaded || ss.length == 0) return;

    for (int b = 0; b < kPeakBins; ++b) {
        uint32_t f0 = static_cast<uint32_t>((static_cast<uint64_t>(b) * ss.length) / kPeakBins);
        uint32_t f1 = static_cast<uint32_t>((static_cast<uint64_t>(b + 1) * ss.length) / kPeakBins);
        if (f1 <= f0) f1 = f0 + 1;
        if (f1 > ss.length) f1 = ss.length;
        int lo = 0;
        int hi = 0;
        for (uint32_t f = f0; f < f1; ++f) {
            int v = static_cast<int>(sample_pool_[ss.offset + f]) >> 8;
            if (v < -127) v = -127;
            if (v > 127) v = 127;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        pk.min_val[b] = static_cast<int8_t>(lo);
        pk.max_val[b] = static_cast<int8_t>(hi);
    }
    pk.valid = true;
}

uint32_t AudioEngine::find_zero_crossing(int slot, uint32_t frame, int search_radius) const {
    if (slot < 0 || slot >= kTotalSampleSlots) return frame;
    const SampleSlot& ss = slots_[slot];
    if (!ss.loaded || ss.length < 2) return frame;
    if (frame >= ss.length) frame = ss.length - 1;

    uint32_t best = frame;
    int best_dist = search_radius + 1;
    int best_amp = 32768;

    int lo = static_cast<int>(frame) - search_radius;
    int hi = static_cast<int>(frame) + search_radius;
    if (lo < 1) lo = 1;
    if (hi >= static_cast<int>(ss.length)) hi = static_cast<int>(ss.length) - 1;

    for (int f = lo; f <= hi; ++f) {
        int s_prev = sample_pool_[ss.offset + static_cast<uint32_t>(f - 1)];
        int s_cur = sample_pool_[ss.offset + static_cast<uint32_t>(f)];
        int dist = f - static_cast<int>(frame);
        if (dist < 0) dist = -dist;
        int amp = (s_cur < 0) ? -s_cur : s_cur;
        bool crossed = (s_prev <= 0 && s_cur >= 0) || (s_prev >= 0 && s_cur <= 0);
        if (crossed) {
            if (dist < best_dist || (dist == best_dist && amp < best_amp)) {
                best_dist = dist;
                best_amp = amp;
                best = static_cast<uint32_t>(f);
            }
        }
    }
    return best;
}

void AudioEngine::generate_click_samples() {
    const uint32_t len = 1235;
    if (pool_used_ + len * 2 > kSamplePoolCapacity) return;

    click_hi_.offset = pool_used_;
    click_hi_.length = len;
    click_hi_.loaded = true;
    for (uint32_t i = 0; i < len; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float env = expf_mq(-t * 140.0f);
        float s = (sinf_mq(kTwoPi * 1550.0f * t) * 0.7f + sinf_mq(kTwoPi * 3100.0f * t) * 0.3f) * env;
        sample_pool_[pool_used_++] = float_to_s16(s * 0.85f);
    }

    click_lo_.offset = pool_used_;
    click_lo_.length = len;
    click_lo_.loaded = true;
    for (uint32_t i = 0; i < len; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        float env = expf_mq(-t * 155.0f);
        float s = (sinf_mq(kTwoPi * 1000.0f * t) * 0.75f + sinf_mq(kTwoPi * 2000.0f * t) * 0.25f) * env;
        sample_pool_[pool_used_++] = float_to_s16(s * 0.7f);
    }
}

bool AudioEngine::load_wav(int slot, const uint8_t* data, size_t size) {
    if (slot < 0 || slot >= kTotalSampleSlots || !data || size < 44) return false;
    if (data[0] != 'R' || data[1] != 'I' || data[2] != 'F' || data[3] != 'F') return false;
    if (data[8] != 'W' || data[9] != 'A' || data[10] != 'V' || data[11] != 'E') return false;

    uint16_t audio_fmt = 0;
    uint16_t channels = 0;
    uint32_t sr = 0;
    uint16_t bits = 0;
    const uint8_t* pcm_data = nullptr;
    size_t pcm_bytes = 0;

    size_t pos = 12;
    while (pos <= size && size - pos >= 8) {
        const uint8_t* cid = data + pos;
        uint32_t raw_csize = rd_u32_le(data + pos + 4);
        pos += 8;
        size_t rem = size - pos;
        size_t csize = (static_cast<size_t>(raw_csize) > rem) ? rem : static_cast<size_t>(raw_csize);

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
        size_t step = csize + (csize & 1u);
        if (step > size - pos) break;
        pos += step;
    }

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
    uint32_t src_frames = static_cast<uint32_t>(pcm_bytes / frame_bytes);
    if (src_frames == 0) return false;

    uint32_t max_dst_frames = static_cast<uint32_t>(kSampleRate * 6);
    double ratio = static_cast<double>(sr) / static_cast<double>(kSampleRate);
    uint32_t dst_frames = static_cast<uint32_t>(static_cast<double>(src_frames) / ratio);
    if (dst_frames == 0) dst_frames = 1;
    if (dst_frames > max_dst_frames) dst_frames = max_dst_frames;
    if (pool_used_ >= kSamplePoolCapacity) return false;
    if (dst_frames > kSamplePoolCapacity - pool_used_) {
        dst_frames = kSamplePoolCapacity - pool_used_;
    }

    auto read_frame_mono = [&](uint32_t frame_idx) -> float {
        if (frame_idx >= src_frames) frame_idx = src_frames - 1;
        const uint8_t* f = pcm_data + static_cast<size_t>(frame_idx) * frame_bytes;
        float sum = 0.0f;
        for (uint16_t ch = 0; ch < channels; ++ch) {
            const uint8_t* s = f + static_cast<size_t>(ch) * bytes_per_sample;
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
                v = sanitize_f32(fv);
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
        sample_pool_[pool_used_++] = float_to_s16(s0 + (s1 - s0) * frac);
    }

    slots_[slot].offset = start;
    slots_[slot].length = dst_frames;
    slots_[slot].loaded = true;
    compute_peaks_for_slot(slot);
    return true;
}

void AudioEngine::generate_synth_sample(int slot, SynthVoiceType type) {
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    if (type == SynthVoiceType::None) {
        static const SynthVoiceType kStdMap[kTotalSampleSlots] = {
            SynthVoiceType::Kick, SynthVoiceType::Snare, SynthVoiceType::ClosedHat, SynthVoiceType::OpenHat,
            SynthVoiceType::Kick, SynthVoiceType::Clap, SynthVoiceType::ClosedHat, SynthVoiceType::Ride,
            SynthVoiceType::TomLow, SynthVoiceType::Rim, SynthVoiceType::TomHigh, SynthVoiceType::Perc,
            SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::Chord1, SynthVoiceType::Chord2,
            SynthVoiceType::Bass, SynthVoiceType::Bass, SynthVoiceType::Bass, SynthVoiceType::Bass,
            SynthVoiceType::Chord1, SynthVoiceType::Chord2, SynthVoiceType::Perc, SynthVoiceType::Ride,
        };
        type = kStdMap[slot];
    }

    uint32_t len = 14000;
    if (type == SynthVoiceType::ClosedHat || type == SynthVoiceType::Rim) len = 4800;
    else if (type == SynthVoiceType::OpenHat || type == SynthVoiceType::Ride) len = 20000;
    else if (type == SynthVoiceType::Chord1 || type == SynthVoiceType::Chord2 || type == SynthVoiceType::Bass) len = 28000;

    if (pool_used_ + len > kSamplePoolCapacity) return;

    uint32_t start = pool_used_;
    uint32_t rng = 0x12345678u ^ (static_cast<uint32_t>(slot + 1) * 0x9E3779B9u);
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
                out = tanhf_mq((body + click) * 1.45f) * 0.92f;
                break;
            }
            case SynthVoiceType::Snare: {
                float tone_f = 185.0f + 70.0f * expf_mq(-t * 50.0f);
                phase += kTwoPi * tone_f / static_cast<float>(kSampleRate);
                float body = sinf_mq(phase) * expf_mq(-t * 18.0f) * 0.65f;
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.65f;
                hp_prev = n;
                float wires = hp * expf_mq(-t * 12.0f) * 0.68f;
                out = tanhf_mq((body + wires) * 1.3f) * 0.88f;
                break;
            }
            case SynthVoiceType::Clap: {
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.72f;
                hp_prev = n;
                float burst = (t < 0.010f) ? expf_mq(-t * 180.0f)
                            : (t < 0.020f) ? expf_mq(-(t - 0.010f) * 180.0f)
                            : (t < 0.030f) ? expf_mq(-(t - 0.020f) * 180.0f)
                            : expf_mq(-(t - 0.030f) * 14.0f);
                out = tanhf_mq(hp * burst * 1.45f) * 0.82f;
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
            case SynthVoiceType::OpenHat:
            case SynthVoiceType::Ride: {
                float n = xorshift_noise(rng);
                float hp = n - hp_prev * 0.88f;
                hp_prev = n;
                float f1 = (type == SynthVoiceType::Ride) ? 4600.0f : 5200.0f;
                float metal = sinf_mq(kTwoPi * f1 * t) * 0.30f + sinf_mq(kTwoPi * 7400.0f * t) * 0.25f;
                out = (hp * 0.68f + metal) * expf_mq(-t * 6.5f) * 0.58f;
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
                static const float kBassFreqs[4] = {73.42f, 98.00f, 65.41f, 55.00f};
                float f = kBassFreqs[slot & 3];
                phase += kTwoPi * f / static_cast<float>(kSampleRate);
                float s = sinf_mq(phase) * 0.75f + sinf_mq(phase * 2.0f) * 0.25f;
                out = tanhf_mq(s * 1.4f) * expf_mq(-t * 3.0f) * 0.82f;
                break;
            }
            case SynthVoiceType::Chord1:
            case SynthVoiceType::Chord2: {
                const float f1 = (type == SynthVoiceType::Chord1) ? 293.66f : 196.00f;
                const float f2 = (type == SynthVoiceType::Chord1) ? 349.23f : 246.94f;
                const float f3 = (type == SynthVoiceType::Chord1) ? 440.00f : 293.66f;
                const float f4 = (type == SynthVoiceType::Chord1) ? 523.25f : 349.23f;
                float atk = clampf(t * 120.0f, 0.0f, 1.0f);
                float env = atk * expf_mq(-t * 3.8f);
                float s = (sinf_mq(kTwoPi * f1 * t) + sinf_mq(kTwoPi * f2 * t) +
                           sinf_mq(kTwoPi * f3 * t) + sinf_mq(kTwoPi * f4 * t)) * 0.25f;
                float tine = sinf_mq(kTwoPi * f3 * 3.0f * t) * expf_mq(-t * 28.0f) * 0.12f;
                out = (s + tine) * env * 0.88f;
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

    slots_[slot].offset = start;
    slots_[slot].length = len;
    slots_[slot].loaded = true;
    compute_peaks_for_slot(slot);
}

void AudioEngine::ensure_synth_fallbacks(const PadDef pads[kTotalSampleSlots]) {
    for (int i = 0; i < kTotalSampleSlots; ++i) {
        if (!slots_[i].loaded) generate_synth_sample(i, pads[i].synth_fallback);
    }
}

void AudioEngine::trigger_pad(int slot, float velocity_0_1, float pad_gain, float pan, int8_t choke_group) {
    trigger_pad_ex(slot, velocity_0_1, pad_gain, pan, choke_group, 1.0f, 0, 0, false);
}

void AudioEngine::trigger_pad_ex(int slot, float velocity_0_1, float pad_gain, float pan, int8_t choke_group,
                                 float playback_rate, uint32_t start_frame, uint32_t end_frame, bool declick) {
    if (slot < 0 || slot >= kTotalSampleSlots) return;
    uint32_t h = q_head_.load_relaxed();
    uint32_t next = (h + 1u) & kQueueMask;
    if (next == q_tail_.load_acquire()) return;

    TriggerCmd cmd;
    cmd.kind = 0;
    cmd.slot = static_cast<uint8_t>(slot);
    cmd.choke_group = choke_group;
    cmd.declick = declick ? 1 : 0;
    cmd.gain = clampf(velocity_0_1, 0.12f, 1.0f) * clampf(pad_gain, 0.0f, 2.0f);
    cmd.pan = clampf(pan, -1.0f, 1.0f);
    cmd.playback_rate = clampf(playback_rate, 0.125f, 8.0f);
    cmd.start_frame = start_frame;
    cmd.end_frame = end_frame;
    queue_[h] = cmd;
    q_head_.store_release(next);
}

void AudioEngine::trigger_click(bool accent, float gain) {
    uint32_t h = q_head_.load_relaxed();
    uint32_t next = (h + 1u) & kQueueMask;
    if (next == q_tail_.load_acquire()) return;

    TriggerCmd cmd;
    cmd.kind = 1;
    cmd.slot = accent ? 1 : 0;
    cmd.choke_group = -1;
    cmd.declick = 0;
    cmd.gain = clampf(gain, 0.0f, 1.5f);
    cmd.pan = 0.0f;
    cmd.playback_rate = 1.0f;
    cmd.start_frame = 0;
    cmd.end_frame = 0;
    queue_[h] = cmd;
    q_head_.store_release(next);
}

void AudioEngine::set_master_volume(float vol_0_1) {
    master_vol_.store(clampf(vol_0_1, 0.0f, 1.0f));
}

void AudioEngine::set_filter(float lpf_norm_0_1, float reso_norm_0_1) {
    filter_lpf_.store(clampf(lpf_norm_0_1, 0.0f, 1.0f));
    filter_reso_.store(clampf(reso_norm_0_1, 0.0f, 1.0f));
}

void AudioEngine::set_highpass(float hpf_norm_0_1) {
    filter_hpf_.store(clampf(hpf_norm_0_1, 0.0f, 1.0f));
}

void AudioEngine::set_master_pan(float pan_m1_p1) {
    master_pan_.store(clampf(pan_m1_p1, -1.0f, 1.0f));
}

void AudioEngine::set_slicer(float rate_hz, float depth_0_1) {
    slicer_rate_hz_.store(clampf(rate_hz, 0.5f, 32.0f));
    slicer_depth_.store(clampf(depth_0_1, 0.0f, 1.0f));
}

void AudioEngine::drain_triggers() {
    uint32_t t = q_tail_.load_relaxed();
    uint32_t h = q_head_.load_acquire();

    while (t != h) {
        const TriggerCmd& cmd = queue_[t];
        t = (t + 1u) & kQueueMask;

        const SampleSlot* slot = nullptr;
        if (cmd.kind == 0) {
            if (cmd.slot < kTotalSampleSlots && slots_[cmd.slot].loaded) slot = &slots_[cmd.slot];
        } else {
            slot = (cmd.slot != 0) ? &click_hi_ : &click_lo_;
            if (!slot->loaded) slot = nullptr;
        }
        if (!slot || slot->length == 0) continue;

        uint32_t sf = (cmd.kind == 0) ? cmd.start_frame : 0u;
        uint32_t ef = (cmd.kind == 0 && cmd.end_frame > 0 && cmd.end_frame <= slot->length)
            ? cmd.end_frame : slot->length;
        if (sf >= ef) continue;
        uint32_t reg_len = ef - sf;
        float rate = (cmd.kind == 0) ? clampf(cmd.playback_rate, 0.125f, 8.0f) : 1.0f;

        if (cmd.kind == 0 && cmd.choke_group >= 0) {
            for (int i = 0; i < kMaxVoices; ++i) {
                if (voices_[i].active && voices_[i].choke_group == cmd.choke_group) {
                    if (voices_[i].rel_src_frames > 0.0f) {
                        uint32_t fade_end = voices_[i].pos_int + static_cast<uint32_t>(132.0f * voices_[i].playback_rate);
                        if (fade_end < voices_[i].end_frame) voices_[i].end_frame = fade_end;
                        voices_[i].choke_group = -1;
                    } else {
                        voices_[i].active = false;
                    }
                }
            }
        }

        int chosen = -1;
        uint32_t max_played = 0;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (!voices_[i].active) { chosen = i; break; }
            if (voices_[i].frames_played >= max_played) { max_played = voices_[i].frames_played; chosen = i; }
        }
        if (chosen < 0) chosen = 0;

        float angle = (cmd.pan + 1.0f) * 0.25f * kPi;
        Voice& vc = voices_[chosen];
        vc.active = true;
        vc.slot = cmd.slot;
        vc.choke_group = (cmd.kind == 0) ? cmd.choke_group : -1;
        vc.offset = slot->offset;
        vc.end_frame = ef;
        vc.pos_int = sf;
        vc.frames_played = 0;
        vc.pos_frac = 0.0f;
        vc.playback_rate = rate;
        vc.gain_l = cmd.gain * cosf_mq(angle) * 1.25f;
        vc.gain_r = cmd.gain * sinf_mq(angle) * 1.25f;
        if (cmd.kind == 0 && cmd.declick != 0) {
            constexpr uint16_t kDeclickFrames = 132; // ~3 ms at 44.1 kHz
            uint32_t max_half_out = static_cast<uint32_t>(static_cast<float>(reg_len) / (2.0f * rate));
            vc.atk_frames = (kDeclickFrames <= max_half_out)
                ? kDeclickFrames : static_cast<uint16_t>(max_half_out);
            vc.inv_atk_frames = (vc.atk_frames > 0) ? (1.0f / static_cast<float>(vc.atk_frames)) : 0.0f;
            vc.rel_src_frames = clampf(static_cast<float>(kDeclickFrames) * rate, 0.0f, static_cast<float>(reg_len) * 0.5f);
            vc.inv_rel_src_frames = (vc.rel_src_frames > 1.0f) ? (1.0f / vc.rel_src_frames) : 0.0f;
        } else {
            vc.atk_frames = 0;
            vc.inv_atk_frames = 0.0f;
            vc.rel_src_frames = 0.0f;
            vc.inv_rel_src_frames = 0.0f;
        }
    }

    q_tail_.store_release(t);
}

void AudioEngine::render(float* out_l, float* out_r, int frames) {
    uint32_t seq = quiesce_seq_.load_acquire();
    if ((seq & 1u) != 0u) {
        for (int v = 0; v < kMaxVoices; ++v) voices_[v].active = false;
        q_tail_.store_release(q_head_.load_acquire());
        for (int i = 0; i < frames; ++i) {
            out_l[i] = 0.0f;
            out_r[i] = 0.0f;
        }
        quiesce_ack_.store_release(seq);
        return;
    }
    quiesce_ack_.store_relaxed(seq);

    drain_triggers();

    float vol = master_vol_.load();
    float tgt_lpf = filter_lpf_.load();
    float tgt_reso = filter_reso_.load();
    float tgt_hpf = filter_hpf_.load();
    float tgt_pan = master_pan_.load();
    float rate_hz = slicer_rate_hz_.load();
    float tgt_depth = slicer_depth_.load();

    const float phase_inc = rate_hz / static_cast<float>(kSampleRate);

    for (int i = 0; i < frames; ++i) {
        // Smooth parameters per-sample to eliminate clicks & zipper noise
        sm_lpf_ += 0.0028f * (tgt_lpf - sm_lpf_);
        sm_reso_ += 0.0028f * (tgt_reso - sm_reso_);
        sm_hpf_ += 0.0028f * (tgt_hpf - sm_hpf_);
        sm_pan_ += 0.0028f * (tgt_pan - sm_pan_);
        sm_slicer_depth_ += 0.0040f * (tgt_depth - sm_slicer_depth_);

        float mix_l = 0.0f;
        float mix_r = 0.0f;

        for (int v = 0; v < kMaxVoices; ++v) {
            Voice& vc = voices_[v];
            if (!vc.active) continue;
            uint32_t i0 = vc.pos_int;
            uint32_t i1 = (i0 + 1u < vc.end_frame) ? (i0 + 1u) : i0;
            float s0 = static_cast<float>(sample_pool_[vc.offset + i0]);
            float s1 = static_cast<float>(sample_pool_[vc.offset + i1]);
            float s = (s0 + (s1 - s0) * vc.pos_frac) * (1.0f / 32768.0f);

            if (vc.atk_frames > 0 && vc.frames_played < vc.atk_frames) {
                s *= static_cast<float>(vc.frames_played) * vc.inv_atk_frames;
            }
            if (vc.rel_src_frames > 0.0f) {
                float rem = static_cast<float>(vc.end_frame - i0) - vc.pos_frac;
                if (rem < vc.rel_src_frames) {
                    s *= clampf(rem * vc.inv_rel_src_frames, 0.0f, 1.0f);
                }
            }

            mix_l += s * vc.gain_l;
            mix_r += s * vc.gain_r;
            vc.frames_played++;

            float next_frac = vc.pos_frac + vc.playback_rate;
            uint32_t adv = static_cast<uint32_t>(next_frac);
            vc.pos_int += adv;
            vc.pos_frac = next_frac - static_cast<float>(adv);
            if (vc.pos_int >= vc.end_frame) vc.active = false;
        }

        // 1. Smoothed Cytomic Low-Pass SVF (musical headroom for high resonance)
        if (sm_lpf_ < 0.992f || sm_reso_ > 0.22f) {
            float freq = 130.0f * expf_mq(sm_lpf_ * 4.95f); // 130 Hz .. ~18.4 kHz
            freq = clampf(freq, 110.0f, 18500.0f);
            float g = tanf_mq(kPi * freq / static_cast<float>(kSampleRate));
            float k = 2.0f - 1.84f * sm_reso_;
            float a1 = 1.0f / (1.0f + g * (g + k));
            float a2 = g * a1;
            float a3 = g * a2;

            float in_l = mix_l * 0.78f;
            float v3_l = in_l - svf_lp_ic2_l_;
            float v1_l = a1 * svf_lp_ic1_l_ + a2 * v3_l;
            float v2_l = svf_lp_ic2_l_ + a2 * svf_lp_ic1_l_ + a3 * v3_l;
            svf_lp_ic1_l_ = tanhf_mq(2.0f * v1_l - svf_lp_ic1_l_);
            svf_lp_ic2_l_ = 2.0f * v2_l - svf_lp_ic2_l_;
            mix_l = v2_l * 1.25f;

            float in_r = mix_r * 0.78f;
            float v3_r = in_r - svf_lp_ic2_r_;
            float v1_r = a1 * svf_lp_ic1_r_ + a2 * v3_r;
            float v2_r = svf_lp_ic2_r_ + a2 * svf_lp_ic1_r_ + a3 * v3_r;
            svf_lp_ic1_r_ = tanhf_mq(2.0f * v1_r - svf_lp_ic1_r_);
            svf_lp_ic2_r_ = 2.0f * v2_r - svf_lp_ic2_r_;
            mix_r = v2_r * 1.25f;
        } else {
            svf_lp_ic1_l_ *= 0.99f; svf_lp_ic2_l_ *= 0.99f;
            svf_lp_ic1_r_ *= 0.99f; svf_lp_ic2_r_ *= 0.99f;
        }

        // 2. Smoothed High-Pass SVF (for subtractive mixing / DJ buildup)
        if (sm_hpf_ > 0.015f) {
            float hfreq = 35.0f * expf_mq(sm_hpf_ * 4.85f); // 35 Hz .. ~4.5 kHz
            hfreq = clampf(hfreq, 30.0f, 5200.0f);
            float g = tanf_mq(kPi * hfreq / static_cast<float>(kSampleRate));
            float k = 1.45f;
            float a1 = 1.0f / (1.0f + g * (g + k));
            float a2 = g * a1;
            float a3 = g * a2;

            float v3_l = mix_l - svf_hp_ic2_l_;
            float v1_l = a1 * svf_hp_ic1_l_ + a2 * v3_l;
            float v2_l = svf_hp_ic2_l_ + a2 * svf_hp_ic1_l_ + a3 * v3_l;
            svf_hp_ic1_l_ = 2.0f * v1_l - svf_hp_ic1_l_;
            svf_hp_ic2_l_ = 2.0f * v2_l - svf_hp_ic2_l_;
            mix_l = mix_l - k * v1_l - v2_l;

            float v3_r = mix_r - svf_hp_ic2_r_;
            float v1_r = a1 * svf_hp_ic1_r_ + a2 * v3_r;
            float v2_r = svf_hp_ic2_r_ + a2 * svf_hp_ic1_r_ + a3 * v3_r;
            svf_hp_ic1_r_ = 2.0f * v1_r - svf_hp_ic1_r_;
            svf_hp_ic2_r_ = 2.0f * v2_r - svf_hp_ic2_r_;
            mix_r = mix_r - k * v1_r - v2_r;
        } else {
            svf_hp_ic1_l_ *= 0.99f; svf_hp_ic2_l_ *= 0.99f;
            svf_hp_ic1_r_ *= 0.99f; svf_hp_ic2_r_ *= 0.99f;
        }

        // 3. Stereo Cross-Panner (preserves panned elements across stereo field)
        if (fabsf_mq(sm_pan_) > 0.01f) {
            if (sm_pan_ < 0.0f) {
                float amt = -sm_pan_;
                float nl = mix_l + amt * 0.65f * mix_r;
                float nr = mix_r * (1.0f - amt);
                mix_l = nl; mix_r = nr;
            } else {
                float amt = sm_pan_;
                float nr = mix_r + amt * 0.65f * mix_l;
                float nl = mix_l * (1.0f - amt);
                mix_l = nl; mix_r = nr;
            }
        }

        // 4. Sample-Clocked Smooth Rhythmic Slicer/Gate (zero audio-thread races!)
        slicer_phase_ += phase_inc;
        if (slicer_phase_ >= 1.0f) slicer_phase_ -= 1.0f;
        if (sm_slicer_depth_ > 0.01f) {
            float target_gate = (slicer_phase_ < 0.52f) ? 1.0f : 0.0f;
            slicer_env_ += 0.014f * (target_gate - slicer_env_); // ~5ms anti-click slew
            float g = 1.0f - sm_slicer_depth_ * (1.0f - slicer_env_);
            mix_l *= g;
            mix_r *= g;
        } else {
            slicer_env_ = 1.0f;
        }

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
