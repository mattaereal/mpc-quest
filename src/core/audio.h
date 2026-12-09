// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"

namespace mq {

struct AtomicU32 {
    uint32_t v = 0;
    uint32_t load_acquire() const {
#if defined(__wasm__)
        return v;
#else
        return __atomic_load_n(&v, __ATOMIC_ACQUIRE);
#endif
    }
    uint32_t load_relaxed() const {
#if defined(__wasm__)
        return v;
#else
        return __atomic_load_n(&v, __ATOMIC_RELAXED);
#endif
    }
    void store_release(uint32_t x) {
#if defined(__wasm__)
        v = x;
#else
        __atomic_store_n(&v, x, __ATOMIC_RELEASE);
#endif
    }
    void store_relaxed(uint32_t x) {
#if defined(__wasm__)
        v = x;
#else
        __atomic_store_n(&v, x, __ATOMIC_RELAXED);
#endif
    }
};

struct AtomicF32 {
    float v;
    float load() const {
#if defined(__wasm__)
        return v;
#else
        float out = 0.0f;
        __atomic_load(&v, &out, __ATOMIC_RELAXED);
        return out;
#endif
    }
    void store(float x) {
#if defined(__wasm__)
        v = x;
#else
        __atomic_store(&v, &x, __ATOMIC_RELAXED);
#endif
    }
};

struct SampleSlot {
    uint32_t offset;
    uint32_t length; // samples at 44100 Hz
    bool loaded;
};

struct Voice {
    bool active;
    uint8_t pad;
    int8_t choke_group;
    uint32_t offset;
    uint32_t length;
    uint32_t pos;
    float gain_l;
    float gain_r;
};

struct TriggerCmd {
    uint8_t kind;     // 0 = pad, 1 = click
    uint8_t pad;      // 0..15 or 0/1 for click accent
    float gain;
    float pan;
    int8_t choke_group;
};

class AudioEngine {
public:
    void init();
    void reset_samples();

    // Load a WAV file from raw bytes into pad slot 0..15 (mono resampled to 44.1 kHz).
    // Returns true on success. Call when audio is idle or before starting a cartridge.
    bool load_wav(int pad, const uint8_t* data, size_t size);

    // Generate synthesized fallback samples for any pad without a loaded WAV.
    void ensure_synth_fallbacks(const PadDef pads[kNumPads]);

    // Thread-safe lock-free triggers (called from UI/MIDI thread)
    void trigger_pad(int pad, float velocity_0_1, float pad_gain, float pan, int8_t choke_group);
    void trigger_click(bool accent, float gain = 0.45f);

    // Master parameters (atomic-friendly floats)
    void set_master_volume(float vol_0_1);
    void set_filter(float cutoff_norm_0_1, float reso_norm_0_1);

    // Real-time audio thread render (zero allocation, zero locks)
    void render(float* out_l, float* out_r, int frames);
    void render_s32_interleaved(int32_t* out_lr, int frames);

    bool is_pad_loaded(int pad) const {
        return (pad >= 0 && pad < kNumPads) ? slots_[pad].loaded : false;
    }

private:
    void generate_synth_sample(int pad, SynthVoiceType type);
    void generate_click_samples();
    void drain_triggers();

    static constexpr uint32_t kQueueCap = 64;
    static constexpr uint32_t kQueueMask = kQueueCap - 1;

    int16_t sample_pool_[kSamplePoolCapacity];
    uint32_t pool_used_ = 0;

    SampleSlot slots_[kNumPads];
    SampleSlot click_hi_;
    SampleSlot click_lo_;

    Voice voices_[kMaxVoices];

    TriggerCmd queue_[kQueueCap];
    AtomicU32 q_head_{};
    AtomicU32 q_tail_{};

    AtomicF32 master_vol_;
    AtomicF32 filter_cutoff_;
    AtomicF32 filter_reso_;

    // Stereo 2-pole State Variable Filter state
    float svf_ic1_l_ = 0.0f, svf_ic2_l_ = 0.0f;
    float svf_ic1_r_ = 0.0f, svf_ic2_r_ = 0.0f;
};

} // namespace mq
