// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"

namespace mq {

struct AtomicU32 {
    uint32_t v;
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
    uint32_t length;
    bool loaded;
};

struct Voice {
    bool active;
    uint8_t slot;
    int8_t choke_group;
    uint32_t offset;
    uint32_t length;
    uint32_t pos;
    float gain_l;
    float gain_r;
};

struct TriggerCmd {
    uint8_t kind;     // 0 = sample slot (0..23), 1 = click
    uint8_t slot;
    float gain;
    float pan;
    int8_t choke_group;
};

class AudioEngine {
public:
    void init();
    void reset_samples();

    // Load a WAV file from raw bytes into sample slot 0..23 (32-bit overflow & NaN safe).
    bool load_wav(int slot, const uint8_t* data, size_t size);
    void ensure_synth_fallbacks(const PadDef pads[kTotalSampleSlots]);

    void trigger_pad(int slot, float velocity_0_1, float pad_gain, float pan, int8_t choke_group);
    void trigger_click(bool accent, float gain = 0.45f);

    // Master & KnobLab FX parameters (smoothed per-sample on audio thread!)
    void set_master_volume(float vol_0_1);
    void set_filter(float lpf_norm_0_1, float reso_norm_0_1);
    void set_highpass(float hpf_norm_0_1);
    void set_master_pan(float pan_m1_p1); // -1.0 L .. 0.0 C .. +1.0 R
    void set_slicer(float rate_hz, float depth_0_1);
    void reset_fx();

    void render(float* out_l, float* out_r, int frames);
    void render_s32_interleaved(int32_t* out_lr, int frames);

    bool is_pad_loaded(int slot) const {
        return (slot >= 0 && slot < kTotalSampleSlots) ? slots_[slot].loaded : false;
    }

private:
    void generate_synth_sample(int slot, SynthVoiceType type);
    void generate_click_samples();
    void drain_triggers();

    static constexpr uint32_t kQueueCap = 64;
    static constexpr uint32_t kQueueMask = kQueueCap - 1;

    int16_t sample_pool_[kSamplePoolCapacity];
    uint32_t pool_used_;

    SampleSlot slots_[kTotalSampleSlots];
    SampleSlot click_hi_;
    SampleSlot click_lo_;

    Voice voices_[kMaxVoices];

    TriggerCmd queue_[kQueueCap];
    AtomicU32 q_head_;
    AtomicU32 q_tail_;

    AtomicF32 master_vol_;
    AtomicF32 filter_lpf_;
    AtomicF32 filter_reso_;
    AtomicF32 filter_hpf_;
    AtomicF32 master_pan_;
    AtomicF32 slicer_rate_hz_;
    AtomicF32 slicer_depth_;

    // Smoothed DSP state (audio-thread owned, zero clicks/zipper noise!)
    float sm_lpf_, sm_reso_, sm_hpf_, sm_pan_, sm_slicer_depth_;
    float svf_lp_ic1_l_, svf_lp_ic2_l_;
    float svf_lp_ic1_r_, svf_lp_ic2_r_;
    float svf_hp_ic1_l_, svf_hp_ic2_l_;
    float svf_hp_ic1_r_, svf_hp_ic2_r_;
    float slicer_phase_;
    float slicer_env_;
};

} // namespace mq
