// SPDX-License-Identifier: MIT
// Thin WASM32 freestanding bridge for the Browser Simulator.
// Never compiled or linked into the MPC Sample ARM64 binary.

#include "../../core/engine.h"
#include "../../core/math_util.h"

#define MQ_EXPORT __attribute__((visibility("default")))

namespace {

mq::Engine g_engine;
uint32_t g_fb_xrgb[mq::kScreenW * mq::kScreenH];
uint8_t g_fb_rgba[mq::kScreenW * mq::kScreenH * 4];
uint8_t g_pad_leds[mq::kNumPads * 3];
uint8_t g_btn_leds[static_cast<int>(mq::Button::Count)];

constexpr uint32_t kIoBufCap = 1024u * 1024u; // 1 MB transfer buffer
uint8_t g_io_buf[kIoBufCap];

constexpr int kAudioMaxFrames = 512;
float g_audio_l[kAudioMaxFrames];
float g_audio_r[kAudioMaxFrames];

} // namespace

// Provide minimal freestanding memcpy/memset/memmove symbols if compiler emits calls
extern "C" {

void* memset(void* dst, int val, size_t n) {
    uint8_t* p = static_cast<uint8_t*>(dst);
    for (size_t i = 0; i < n; ++i) p[i] = static_cast<uint8_t>(val);
    return dst;
}

void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = static_cast<uint8_t*>(dst);
    const uint8_t* s = static_cast<const uint8_t*>(src);
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = static_cast<uint8_t*>(dst);
    const uint8_t* s = static_cast<const uint8_t*>(src);
    if (d < s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

MQ_EXPORT void mq_init() {
    g_engine.init();
}

MQ_EXPORT uint8_t* mq_io_buf_ptr() {
    return g_io_buf;
}

MQ_EXPORT uint32_t mq_io_buf_cap() {
    return kIoBufCap;
}

MQ_EXPORT int mq_load_cartridge(uint32_t len) {
    if (len > kIoBufCap) return 0;
    return g_engine.load_cartridge_json(reinterpret_cast<const char*>(g_io_buf), len) ? 1 : 0;
}

MQ_EXPORT int mq_load_pad_wav(int pad, uint32_t len) {
    if (len > kIoBufCap) return 0;
    return g_engine.load_pad_wav(pad, g_io_buf, len) ? 1 : 0;
}

MQ_EXPORT void mq_finalize_kit() {
    g_engine.finalize_kit_audio();
}

MQ_EXPORT uint32_t mq_get_pad_sample_path(int slot) {
    if (slot < 0 || slot >= mq::kTotalSampleSlots) return 0;
    const char* p = g_engine.cartridge().pads[slot].sample_path;
    size_t n = mq::str_len(p);
    if (n >= kIoBufCap) n = kIoBufCap - 1;
    mq::mem_copy(g_io_buf, p, n);
    g_io_buf[n] = 0;
    return static_cast<uint32_t>(n);
}

MQ_EXPORT uint32_t mq_get_physical_pad_label(int pad) {
    if (pad < 0 || pad >= mq::kNumPads) return 0;
    const char* p = g_engine.physical_pad_label(pad);
    size_t n = mq::str_len(p);
    if (n >= kIoBufCap) n = kIoBufCap - 1;
    mq::mem_copy(g_io_buf, p, n);
    g_io_buf[n] = 0;
    return static_cast<uint32_t>(n);
}

MQ_EXPORT void mq_toggle_layout() {
    g_engine.toggle_layout();
}

MQ_EXPORT int mq_get_layout() {
    return static_cast<int>(g_engine.layout());
}

MQ_EXPORT int mq_load_save(uint32_t len) {
    if (len > kIoBufCap) return 0;
    return g_engine.load_save_json(reinterpret_cast<const char*>(g_io_buf), len) ? 1 : 0;
}

MQ_EXPORT uint32_t mq_export_save() {
    return static_cast<uint32_t>(g_engine.export_save_json(reinterpret_cast<char*>(g_io_buf), kIoBufCap));
}

MQ_EXPORT int mq_consume_save_dirty() {
    return g_engine.consume_save_dirty() ? 1 : 0;
}

MQ_EXPORT void mq_pad_event(int pad, int vel, int pressed) {
    g_engine.on_pad(pad, static_cast<uint8_t>(mq::clampi(vel, 0, 127)), pressed != 0);
}

MQ_EXPORT void mq_button_event(int btn, int pressed) {
    if (btn < 0 || btn >= static_cast<int>(mq::Button::Count)) return;
    g_engine.on_button(static_cast<mq::Button>(btn), pressed != 0);
}

MQ_EXPORT void mq_knob_event(int knob, int val) {
    if (knob < 0 || knob >= static_cast<int>(mq::Knob::Count)) return;
    g_engine.on_knob(static_cast<mq::Knob>(knob), static_cast<uint8_t>(mq::clampi(val, 0, 127)));
}

MQ_EXPORT void mq_encoder_event(int delta) {
    g_engine.on_encoder(delta);
}

MQ_EXPORT void mq_tick(float dt) {
    g_engine.tick(dt);
}

MQ_EXPORT uint8_t* mq_render_rgba() {
    g_engine.render_frame(g_fb_xrgb);
    for (int i = 0; i < mq::kScreenW * mq::kScreenH; ++i) {
        uint32_t p = g_fb_xrgb[i];
        g_fb_rgba[i * 4 + 0] = static_cast<uint8_t>((p >> 16) & 0xFFu); // R
        g_fb_rgba[i * 4 + 1] = static_cast<uint8_t>((p >> 8) & 0xFFu);  // G
        g_fb_rgba[i * 4 + 2] = static_cast<uint8_t>(p & 0xFFu);         // B
        g_fb_rgba[i * 4 + 3] = 255u;                                    // A
    }
    return g_fb_rgba;
}

MQ_EXPORT uint8_t* mq_get_pad_leds() {
    uint8_t rgb[mq::kNumPads][3];
    g_engine.get_pad_leds_255(rgb);
    for (int i = 0; i < mq::kNumPads; ++i) {
        g_pad_leds[i * 3 + 0] = rgb[i][0];
        g_pad_leds[i * 3 + 1] = rgb[i][1];
        g_pad_leds[i * 3 + 2] = rgb[i][2];
    }
    return g_pad_leds;
}

MQ_EXPORT uint8_t* mq_get_button_leds() {
    g_engine.get_button_leds(g_btn_leds);
    return g_btn_leds;
}

MQ_EXPORT uint32_t mq_get_knob_label(int k_idx) {
    if (k_idx < 0 || k_idx > 2) return 0;
    const char* p = g_engine.knob_hud_label(k_idx);
    size_t n = mq::str_len(p);
    if (n >= kIoBufCap) n = kIoBufCap - 1;
    mq::mem_copy(g_io_buf, p, n);
    g_io_buf[n] = 0;
    return static_cast<uint32_t>(n);
}

MQ_EXPORT int mq_get_exit_action() {
    return static_cast<int>(g_engine.exit_action());
}

MQ_EXPORT void mq_clear_exit_action() {
    g_engine.clear_exit_action();
}

MQ_EXPORT void mq_render_audio(int frames) {
    if (frames <= 0) return;
    if (frames > kAudioMaxFrames) frames = kAudioMaxFrames;
    g_engine.audio().render(g_audio_l, g_audio_r, frames);
}

MQ_EXPORT float* mq_audio_l_ptr() { return g_audio_l; }
MQ_EXPORT float* mq_audio_r_ptr() { return g_audio_r; }

} // extern "C"
