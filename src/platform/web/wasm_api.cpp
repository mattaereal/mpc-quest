// SPDX-License-Identifier: MIT
// Thin WASM32 freestanding bridge for the Browser Simulator.
// Never compiled or linked into the MPC Sample ARM64 binary.

#include "../../core/engine.h"
#include "../../core/exporter.h"
#include "../../core/cartridge.h"
#include "../../core/math_util.h"

#define MQ_EXPORT __attribute__((visibility("default")))

namespace {

mq::Engine g_engine;
uint32_t g_fb_xrgb[mq::kScreenW * mq::kScreenH];
uint8_t g_fb_rgba[mq::kScreenW * mq::kScreenH * 4];
uint8_t g_pad_leds[mq::kNumPads * 3];
uint8_t g_btn_leds[static_cast<int>(mq::Button::Count)];

constexpr uint32_t kIoBufCap = 2621440u; // 2.5 MiB transfer buffer (within 16 MiB WASM budget)
uint8_t g_io_buf[kIoBufCap];

constexpr int kAudioMaxFrames = 2048;
float g_audio_l[kAudioMaxFrames];
float g_audio_r[kAudioMaxFrames];

size_t copy_delim_field(const char* buf, size_t len, size_t pos, char delim, char* out, size_t cap) {
    size_t w = 0;
    while (pos < len && buf[pos] != delim && buf[pos] != '\n' && buf[pos] != '\r') {
        if (w + 1 < cap) out[w++] = buf[pos];
        ++pos;
    }
    if (cap > 0) out[w] = '\0';
    if (pos < len && buf[pos] == delim) ++pos;
    return pos;
}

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

MQ_EXPORT void mq_begin_sample_reload() {
    g_engine.audio().begin_sample_reload();
}

MQ_EXPORT void mq_end_sample_reload() {
    g_engine.audio().end_sample_reload();
}

MQ_EXPORT void mq_clear_cartridge_registry() {
    g_engine.clear_cartridge_registry();
}

MQ_EXPORT int mq_register_cartridge(int len) {
    if (len <= 0 || static_cast<uint32_t>(len) > kIoBufCap) return 0;
    const char* buf = reinterpret_cast<const char*>(g_io_buf);
    const size_t n = static_cast<size_t>(len);

    mq::CartridgeInfo info;
    mq::mem_zero(&info, sizeof(info));

    // Check for "slug\n{...}" header JSON format
    size_t nl_pos = n;
    for (size_t i = 0; i < n; ++i) {
        if (buf[i] == '\n') { nl_pos = i; break; }
    }
    if (nl_pos < n) {
        size_t jstart = nl_pos + 1;
        while (jstart < n && (buf[jstart] == ' ' || buf[jstart] == '\t' || buf[jstart] == '\r' || buf[jstart] == '\n')) {
            ++jstart;
        }
        if (jstart < n && buf[jstart] == '{') {
            char slug[64];
            copy_delim_field(buf, nl_pos, 0, '\n', slug, sizeof(slug));
            if (!slug[0]) return 0;
            if (!mq::parse_cartridge_header_json(buf + jstart, n - jstart, info)) return 0;
            mq::str_copy(info.slug, sizeof(info.slug), slug);
            if (!info.id[0]) mq::str_copy(info.id, sizeof(info.id), slug);
            info.loaded_ok = true;
            return g_engine.register_cartridge_info(info) ? 1 : 0;
        }
    }

    // Delimited format: "slug\tTitle\tAuthor\tLessonCount" (or '|' delimited)
    char delim = '\t';
    bool has_tab = false;
    bool has_pipe = false;
    for (size_t i = 0; i < n; ++i) {
        if (buf[i] == '\t') { has_tab = true; break; }
        if (buf[i] == '|') has_pipe = true;
    }
    if (!has_tab && has_pipe) delim = '|';

    char cnt_str[16];
    mq::mem_zero(cnt_str, sizeof(cnt_str));
    size_t pos = 0;
    pos = copy_delim_field(buf, n, pos, delim, info.slug, sizeof(info.slug));
    pos = copy_delim_field(buf, n, pos, delim, info.title, sizeof(info.title));
    pos = copy_delim_field(buf, n, pos, delim, info.author, sizeof(info.author));
    copy_delim_field(buf, n, pos, delim, cnt_str, sizeof(cnt_str));

    if (!info.slug[0]) return 0;
    mq::str_copy(info.id, sizeof(info.id), info.slug);
    if (!info.title[0]) mq::str_copy(info.title, sizeof(info.title), info.slug);
    if (!info.author[0]) mq::str_copy(info.author, sizeof(info.author), "MPC Quest");

    uint32_t lessons = 0;
    for (size_t i = 0; cnt_str[i]; ++i) {
        if (cnt_str[i] >= '0' && cnt_str[i] <= '9') {
            lessons = lessons * 10u + static_cast<uint32_t>(cnt_str[i] - '0');
            if (lessons > 255u) { lessons = 255u; break; }
        }
    }
    info.lesson_count = static_cast<uint8_t>(lessons);
    info.loaded_ok = true;
    return g_engine.register_cartridge_info(info) ? 1 : 0;
}

MQ_EXPORT void mq_set_active_cartridge(int idx) {
    g_engine.set_active_cartridge_index(idx);
}

MQ_EXPORT int mq_get_cartridge_request() {
    return g_engine.requested_cartridge_idx();
}

MQ_EXPORT void mq_clear_cartridge_request() {
    g_engine.clear_cartridge_request();
}

MQ_EXPORT int mq_get_export_request() {
    return g_engine.export_requested() ? 1 : 0;
}

MQ_EXPORT void mq_clear_export_request() {
    g_engine.clear_export_request();
}

MQ_EXPORT uint32_t mq_export_project_wav(int channels) {
    return static_cast<uint32_t>(mq::export_project_wav(g_engine, channels, g_io_buf, kIoBufCap));
}

MQ_EXPORT uint32_t mq_export_project_xpm() {
    return static_cast<uint32_t>(mq::export_project_xpm(
        g_engine, nullptr, reinterpret_cast<char*>(g_io_buf), kIoBufCap));
}

MQ_EXPORT uint32_t mq_export_slice_wav(int idx, int is_chop_slice) {
    return static_cast<uint32_t>(mq::export_slice_or_pad_wav(
        g_engine, idx, is_chop_slice != 0, g_io_buf, kIoBufCap));
}

MQ_EXPORT uint32_t mq_get_export_meta() {
    const mq::Cartridge& cart = g_engine.cartridge();
    int lidx = g_engine.selected_lesson();
    if (lidx < 0 || lidx >= cart.lesson_count) return 0;
    const mq::LessonDef& l = cart.lessons[lidx];

    char slug[32];
    mq::sanitize_export_slug(l.id, slug, sizeof(slug));
    char meta[96] = {};
    mq::str_copy(meta, sizeof(meta), slug);
    mq::str_append(meta, sizeof(meta), "\t");
    if (l.mode == mq::LessonMode::ChopLab) {
        mq::str_append(meta, sizeof(meta), "chop\t");
        mq::str_append_int(meta, sizeof(meta), g_engine.chop_lab().slice_count);
        mq::str_append(meta, sizeof(meta), "\t");
        mq::str_append_int(meta, sizeof(meta), g_engine.chop_lab().source_slot);
    } else if (l.mode == mq::LessonMode::ScaleLab && l.sub_offset < cart.scale_pool_count) {
        mq::str_append(meta, sizeof(meta), "scale\t1\t");
        mq::str_append_int(meta, sizeof(meta), cart.scale_pool[l.sub_offset].base_slot);
    } else {
        mq::str_append(meta, sizeof(meta), "drums\t16\t0");
    }
    size_t n = mq::str_len(meta);
    mq::mem_copy(g_io_buf, meta, n);
    g_io_buf[n] = 0;
    return static_cast<uint32_t>(n);
}

MQ_EXPORT void mq_notify_export_complete(int ok) {
    g_engine.notify_export_complete(
        ok != 0,
        ok != 0 ? "Browser Download (.wav + .xpm)" : "Browser Export Failed");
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
