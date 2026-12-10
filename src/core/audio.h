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
    uint8_t bus;               // 0 = Kick/Sub (sidechain trigger), 1 = Drums/Perc, 2 = Melodic/Loop
    uint32_t offset;           // Base offset in sample_pool_
    uint32_t end_frame;        // Relative to slot start (<= slot->length)
    uint32_t pos_int;          // Slot-relative integer index [start_frame .. end_frame)
    uint32_t frames_played;    // Output samples rendered
    float pos_frac;            // Sub-frame fraction [0.0f, 1.0f)
    float playback_rate;       // 1.0f normal; semitones_to_rate() for 16-Levels
    float gain_l;
    float gain_r;
    float rev_send;            // Per-voice plate reverb send
    float dly_send;            // Per-voice ping-pong delay send
    float vel_lp_alpha;        // Per-voice velocity-to-LPF brightness (0.18..1.0)
    float lp_state;            // Per-voice 1-pole LPF state
    uint16_t atk_frames;       // 0 = raw transient; 132 = 3 ms linear ramp-in
    float inv_atk_frames;
    float rel_src_frames;      // Natural region fade-out
    float inv_rel_src_frames;
    uint16_t choke_rem;        // Always-on 3ms zero-click choke/steal fade countdown (0 = not choking)
    float inv_choke_total;
};

struct TriggerCmd {
    uint8_t kind;              // 0 = sample slot (0..23), 1 = click
    uint8_t slot;
    int8_t choke_group;
    uint8_t declick;           // 0 = raw attack, 1 = 3 ms attack/release ramp
    float velocity;            // 0..1 raw normalized velocity for tone shaping
    float gain;                // Final musical amplitude gain
    float pan;
    float playback_rate;
    uint32_t start_frame;
    uint32_t end_frame;        // 0 = play until slot->length
};

class AudioEngine {
public:
    void init();
    void reset_samples();

    // Lock-free monotonic sequence handshake for race-free runtime cartridge switching
    void begin_sample_reload() {
        uint32_t cur = quiesce_seq_.load_relaxed();
        uint32_t next_odd = (cur & ~1u) + 1u;
        if (next_odd <= cur) next_odd = cur + 2u;
        quiesce_seq_.store_release(next_odd);
    }
    void end_sample_reload() {
        uint32_t cur = quiesce_seq_.load_relaxed();
        uint32_t next_even = (cur + 1u) & ~1u;
        if (next_even == 0u) next_even = 2u;
        quiesce_seq_.store_release(next_even);
    }
    bool is_quiesced() const {
        uint32_t req = quiesce_seq_.load_acquire();
        return ((req & 1u) != 0u) && (quiesce_ack_.load_acquire() == req);
    }

    // Load a WAV file from raw bytes into sample slot 0..23 (32-bit overflow & NaN safe).
    bool load_wav(int slot, const uint8_t* data, size_t size);
    void ensure_synth_fallbacks(const PadDef pads[kTotalSampleSlots]);

    void trigger_pad(int slot, float velocity_0_1, float pad_gain, float pan, int8_t choke_group);
    void trigger_pad_ex(int slot, float velocity_0_1, float pad_gain, float pan, int8_t choke_group,
                        float playback_rate, uint32_t start_frame, uint32_t end_frame, bool declick);
    void trigger_click(bool accent, float gain = 0.45f);

    // Master, Studio Bus & Live Pad FX parameters (smoothed per-sample on audio thread!)
    void set_master_volume(float vol_0_1);
    void set_filter(float lpf_norm_0_1, float reso_norm_0_1);
    void set_highpass(float hpf_norm_0_1);
    void set_master_pan(float pan_m1_p1); // -1.0 L .. 0.0 C .. +1.0 R
    void set_slicer(float rate_hz, float depth_0_1);
    void set_studio_fx(float reverb_0_1, float delay_0_1, float lofi_0_1, float bpm);
    void set_pad_fx(PadFxMode mode, float bpm);
    void reset_fx();

    void render(float* out_l, float* out_r, int frames);
    void render_s32_interleaved(int32_t* out_lr, int frames);

    bool is_pad_loaded(int slot) const {
        return (slot >= 0 && slot < kTotalSampleSlots) ? slots_[slot].loaded : false;
    }
    bool is_loop_slot(int slot) const {
        return (slot >= 0 && slot < kTotalSampleSlots && slots_[slot].loaded &&
                slots_[slot].length > static_cast<uint32_t>(kSampleRate * 2));
    }
    const SampleSlot& slot_info(int slot) const {
        static const SampleSlot kEmpty{0, 0, false};
        return (slot >= 0 && slot < kTotalSampleSlots) ? slots_[slot] : kEmpty;
    }
    const int16_t* sample_pool() const { return sample_pool_; }
    // Sample-accurate reader for Chop Lab zoomed zero-crossing waveform rendering
    int16_t raw_sample(int slot, uint32_t frame) const {
        if (slot < 0 || slot >= kTotalSampleSlots || !slots_[slot].loaded) return 0;
        if (frame >= slots_[slot].length) return 0;
        return sample_pool_[slots_[slot].offset + frame];
    }
    const WaveformPeaks* backing_peaks(int slot) const {
        if (slot < 0 || slot >= kTotalSampleSlots) return nullptr;
        return &slot_peaks_[slot];
    }
    // Snap a frame index to nearest zero-crossing within +/- search_radius samples
    uint32_t find_zero_crossing(int slot, uint32_t frame, int search_radius = 66) const;

private:
    void compute_peaks_for_slot(int slot);
    void generate_synth_sample(int slot, SynthVoiceType type);
    void generate_click_samples();
    void drain_triggers();

    static constexpr uint32_t kQueueCap = 64;
    static constexpr uint32_t kQueueMask = kQueueCap - 1;

    // 4-Tap Hadamard Plate/Room Reverb (~33 KB .bss)
    static constexpr int kRevL0 = 1481;
    static constexpr int kRevL1 = 1877;
    static constexpr int kRevL2 = 2243;
    static constexpr int kRevL3 = 2719;

    // Tempo-Synced Stereo Ping-Pong Dub Delay (1.0s max, ~352 KB .bss)
    static constexpr uint32_t kDelayCap = 44100;

    // Live Performance Pad FX Ring Buffer (Beat Repeat + Vinyl Tape Stop, ~262 KB .bss)
    static constexpr uint32_t kFxRingCap = 32768;
    static constexpr uint32_t kFxRingMask = kFxRingCap - 1;

    int16_t sample_pool_[kSamplePoolCapacity];
    uint32_t pool_used_;

    SampleSlot slots_[kTotalSampleSlots];
    WaveformPeaks slot_peaks_[kTotalSampleSlots];
    SampleSlot click_hi_;
    SampleSlot click_lo_;

    Voice voices_[kMaxVoices];

    TriggerCmd queue_[kQueueCap];
    AtomicU32 q_head_;
    AtomicU32 q_tail_;
    AtomicU32 quiesce_seq_;
    AtomicU32 quiesce_ack_;

    AtomicF32 master_vol_;
    AtomicF32 filter_lpf_;
    AtomicF32 filter_reso_;
    AtomicF32 filter_hpf_;
    AtomicF32 master_pan_;
    AtomicF32 slicer_rate_hz_;
    AtomicF32 slicer_depth_;
    AtomicF32 reverb_mix_;
    AtomicF32 delay_mix_;
    AtomicF32 lofi_amt_;
    AtomicF32 fx_bpm_;
    AtomicU32 pad_fx_mode_;

    // Smoothed DSP state (audio-thread owned, zero clicks/zipper noise!)
    float sm_lpf_, sm_reso_, sm_hpf_, sm_pan_, sm_slicer_depth_;
    float sm_rev_, sm_dly_, sm_lofi_;
    float svf_lp_ic1_l_, svf_lp_ic2_l_;
    float svf_lp_ic1_r_, svf_lp_ic2_r_;
    float svf_hp_ic1_l_, svf_hp_ic2_l_;
    float svf_hp_ic1_r_, svf_hp_ic2_r_;
    float slicer_phase_;
    float slicer_env_;

    // Kick-triggered sidechain envelope + Master Drum Bus Glue Compressor + SP-1200 Lo-Fi
    float sc_target_;
    float sc_env_;
    float comp_env_;
    float lofi_hold_l_, lofi_hold_r_;
    int lofi_cnt_;

    // 4-Tap Hadamard FDN Plate Reverb buffers & damping filters
    float rev_buf0_[kRevL0];
    float rev_buf1_[kRevL1];
    float rev_buf2_[kRevL2];
    float rev_buf3_[kRevL3];
    int rev_i0_, rev_i1_, rev_i2_, rev_i3_;
    float rev_lp0_, rev_lp1_, rev_lp2_, rev_lp3_;

    // Tempo-Synced Stereo Ping-Pong Dub Delay
    float dly_buf_l_[kDelayCap];
    float dly_buf_r_[kDelayCap];
    uint32_t dly_wr_;
    float dly_lp_l_, dly_lp_r_;
    float sm_dly_samples_;
    uint32_t dly_tail_rem_;

    // Live Pad FX Ring Buffer (Beat Repeat Stutter + Vinyl Tape Stop!)
    float fx_ring_l_[kFxRingCap];
    float fx_ring_r_[kFxRingCap];
    uint32_t fx_wr_;
    PadFxMode active_fx_;
    uint32_t repeat_start_;
    uint32_t repeat_len_;
    uint32_t repeat_pos_;
    float tape_read_;
    float tape_speed_;
    float fx_wet_env_;
    float last_fx_l_, last_fx_r_;
};

} // namespace mq
