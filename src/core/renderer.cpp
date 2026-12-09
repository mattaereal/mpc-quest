// SPDX-License-Identifier: MIT
#include "renderer.h"
#include "engine.h"
#include "font.h"
#include "math_util.h"

namespace mq {

namespace {

constexpr uint32_t kColBg        = rgb32(10, 13, 20);
constexpr uint32_t kColPanel     = rgb32(18, 24, 36);
constexpr uint32_t kColPanelHi   = rgb32(28, 36, 54);
constexpr uint32_t kColBorder    = rgb32(48, 60, 84);
constexpr uint32_t kColText      = rgb32(236, 242, 250);
constexpr uint32_t kColDim       = rgb32(138, 152, 178);
constexpr uint32_t kColGreen     = rgb32(48, 232, 118);
constexpr uint32_t kColAmber     = rgb32(255, 186, 40);
constexpr uint32_t kColRed       = rgb32(255, 74, 92);
constexpr uint32_t kColGold      = rgb32(255, 214, 64);
constexpr uint32_t kColCyan      = rgb32(0, 229, 255);

inline uint32_t to_col(Rgb c) { return rgb32(c.r, c.g, c.b); }

inline uint32_t scale_col(uint32_t c, float f) {
    int r = clampi(static_cast<int>(((c >> 16) & 0xFF) * f), 0, 255);
    int g = clampi(static_cast<int>(((c >> 8) & 0xFF) * f), 0, 255);
    int b = clampi(static_cast<int>((c & 0xFF) * f), 0, 255);
    return rgb32(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
}

inline uint32_t blend_pixel(uint32_t dst, uint32_t src, uint8_t alpha) {
    uint32_t inv = 255u - alpha;
    uint32_t r = (((src >> 16) & 0xFFu) * alpha + ((dst >> 16) & 0xFFu) * inv) >> 8;
    uint32_t g = (((src >> 8) & 0xFFu) * alpha + ((dst >> 8) & 0xFFu) * inv) >> 8;
    uint32_t b = ((src & 0xFFu) * alpha + (dst & 0xFFu) * inv) >> 8;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

class Canvas {
public:
    explicit Canvas(uint32_t* fb) : fb_(fb) {}

    void clear(uint32_t col) {
        for (int i = 0; i < kScreenW * kScreenH; ++i) fb_[i] = col;
    }

    void put_pixel(int x, int y, uint32_t col) {
        if (x < 0 || x >= kScreenW || y < 0 || y >= kScreenH) return;
        fb_[y * kScreenW + x] = col;
    }

    void fill_rect(int x, int y, int w, int h, uint32_t col) {
        int x0 = clampi(x, 0, kScreenW);
        int y0 = clampi(y, 0, kScreenH);
        int x1 = clampi(x + w, 0, kScreenW);
        int y1 = clampi(y + h, 0, kScreenH);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb_ + yy * kScreenW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = col;
        }
    }

    void blend_rect(int x, int y, int w, int h, uint32_t col, uint8_t alpha) {
        int x0 = clampi(x, 0, kScreenW);
        int y0 = clampi(y, 0, kScreenH);
        int x1 = clampi(x + w, 0, kScreenW);
        int y1 = clampi(y + h, 0, kScreenH);
        for (int yy = y0; yy < y1; ++yy) {
            uint32_t* row = fb_ + yy * kScreenW;
            for (int xx = x0; xx < x1; ++xx) row[xx] = blend_pixel(row[xx], col, alpha);
        }
    }

    void draw_rect(int x, int y, int w, int h, uint32_t col) {
        fill_rect(x, y, w, 1, col);
        fill_rect(x, y + h - 1, w, 1, col);
        fill_rect(x, y, 1, h, col);
        fill_rect(x + w - 1, y, 1, h, col);
    }

    void draw_char(int x, int y, char c, uint32_t col, int scale = 1) {
        if (c < 32 || c > 126) c = '?';
        const uint8_t* glyph = kFont5x7[c - 32];
        for (int gx = 0; gx < 5; ++gx) {
            uint8_t bits = glyph[gx];
            for (int gy = 0; gy < 7; ++gy) {
                if (bits & (1u << gy)) {
                    if (scale == 1) put_pixel(x + gx, y + gy, col);
                    else fill_rect(x + gx * scale, y + gy * scale, scale, scale, col);
                }
            }
        }
    }

    int text_width(const char* s, int scale = 1) const {
        if (!s || !*s) return 0;
        return static_cast<int>(str_len(s)) * 6 * scale - scale;
    }

    void draw_text(int x, int y, const char* s, uint32_t col, int scale = 1, int max_chars = 64) {
        if (!s) return;
        int cx = x;
        for (int i = 0; s[i] && i < max_chars; ++i) {
            draw_char(cx, y, s[i], col, scale);
            cx += 6 * scale;
        }
    }

    void draw_text_center(int cx, int y, const char* s, uint32_t col, int scale = 1) {
        draw_text(cx - text_width(s, scale) / 2, y, s, col, scale);
    }

    void draw_text_right(int rx, int y, const char* s, uint32_t col, int scale = 1) {
        draw_text(rx - text_width(s, scale), y, s, col, scale);
    }

    void draw_text_wrapped(int x, int y, int max_cols, int max_lines, const char* s, uint32_t col) {
        if (!s || max_cols <= 0) return;
        int line = 0;
        size_t pos = 0;
        size_t len = str_len(s);
        while (pos < len && line < max_lines) {
            while (pos < len && s[pos] == ' ') ++pos;
            if (pos >= len) break;
            size_t end = pos + static_cast<size_t>(max_cols);
            if (end >= len) {
                end = len;
            } else {
                size_t sp = end;
                while (sp > pos && s[sp] != ' ') --sp;
                if (sp > pos) end = sp;
            }
            char buf[64];
            size_t cnt = end - pos;
            if (cnt >= sizeof(buf)) cnt = sizeof(buf) - 1;
            mem_copy(buf, s + pos, cnt);
            buf[cnt] = '\0';
            draw_text(x, y + line * 10, buf, col, 1);
            pos = end;
            ++line;
        }
    }

    void draw_softkeys(const char* b1, const char* b2, const char* b3) {
        fill_rect(0, 224, kScreenW, 16, rgb32(14, 19, 30));
        fill_rect(0, 224, kScreenW, 1, kColBorder);
        int seg = kScreenW / 3;
        draw_text_center(seg / 2, 229, b1, kColText, 1);
        fill_rect(seg, 226, 1, 12, kColBorder);
        draw_text_center(seg + seg / 2, 229, b2, kColCyan, 1);
        fill_rect(seg * 2, 226, 1, 12, kColBorder);
        draw_text_center(seg * 2 + seg / 2, 229, b3, kColGreen, 1);
    }

private:
    uint32_t* fb_;
};

uint32_t rank_color(Rank r) {
    switch (r) {
        case Rank::S: return kColGold;
        case Rank::A: return kColCyan;
        case Rank::B: return kColGreen;
        case Rank::C: return kColText;
        default: return kColDim;
    }
}

const char* mode_badge(LessonMode m) {
    switch (m) {
        case LessonMode::EarEcho: return "EAR ECHO";
        case LessonMode::LayerBuilder: return "SEQ BUILD";
        default: return "HIGHWAY";
    }
}

void draw_campaign_map(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const SaveData& save = e.save();

    c.fill_rect(0, 0, kScreenW, 20, rgb32(14, 20, 32));
    c.fill_rect(0, 19, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, "MPC QUEST", kColCyan, 1);
    c.draw_text(70, 6, cart.title, kColText, 1, 20);
    c.draw_text_right(314, 6, e.layout_name(), kColAmber, 1);

    const int gx0 = 8, gy0 = 28, cell = 35, gap = 4;
    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t row_col = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);

            bool exists = pad < cart.lesson_count;
            bool unlocked = exists && e.is_lesson_unlocked(pad);
            bool selected = (pad == e.selected_lesson());

            uint32_t bg = rgb32(12, 15, 22);
            uint32_t border = rgb32(28, 34, 48);
            if (exists) {
                bg = unlocked ? scale_col(row_col, 0.22f) : rgb32(16, 18, 24);
                border = unlocked ? scale_col(row_col, 0.85f) : rgb32(44, 48, 60);
            }

            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, border);

            if (selected) {
                float pulse = 0.65f + 0.35f * sinf_mq(e.time_sec() * 7.0f);
                c.draw_rect(px - 1, py - 1, cell + 2, cell + 2, scale_col(rgb32(255, 255, 255), pulse));
            }

            char pnum[6];
            fmt_int(pnum, sizeof(pnum), pad + 1);
            c.draw_text(px + 3, py + 3, pnum, exists ? kColDim : rgb32(46, 52, 66), 1);

            if (exists) {
                if (!unlocked) {
                    c.draw_text_center(px + cell / 2, py + 15, "LOCK", rgb32(84, 92, 110), 1);
                } else {
                    Rank r = save.lessons[pad].best_rank;
                    if (r != Rank::None) {
                        c.draw_text_center(px + cell / 2, py + 12, rank_to_str(r), rank_color(r), 2);
                    } else {
                        const char* tag = (cart.lessons[pad].mode == LessonMode::EarEcho) ? "EAR" :
                                          (cart.lessons[pad].mode == LessonMode::LayerBuilder) ? "SEQ" : "GO!";
                        c.draw_text_center(px + cell / 2, py + 16, tag, row_col, 1);
                    }
                }
            }
        }
    }

    c.draw_text(8, 188, "PWR / SHIFT+P1: SYSTEM", kColDim, 1);
    c.draw_text(8, 202, "B2 / PAD BANK: LAYOUT", kColDim, 1);

    const int rx = 170, rw = 144;
    c.fill_rect(rx, 28, rw, 186, kColPanel);
    c.draw_rect(rx, 28, rw, 186, kColBorder);

    int sel = e.selected_lesson();
    if (sel >= 0 && sel < cart.lesson_count) {
        const LessonDef& l = cart.lessons[sel];
        const LessonProgress& lp = save.lessons[sel];
        uint32_t tier_col = to_col(kRowColors[clampi(l.tier - 1, 0, 3)]);

        c.fill_rect(rx + 6, 34, 62, 12, scale_col(tier_col, 0.30f));
        c.draw_rect(rx + 6, 34, 62, 12, tier_col);
        c.draw_text_center(rx + 37, 37, mode_badge(l.mode), tier_col, 1);

        char bpmbuf[16];
        fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
        str_append(bpmbuf, sizeof(bpmbuf), " BPM");
        c.draw_text_right(rx + rw - 6, 37, bpmbuf, kColText, 1);

        c.draw_text(rx + 6, 52, l.title, kColText, 1, 22);
        c.draw_text_wrapped(rx + 6, 65, 22, 2, l.subtitle, kColDim);
        c.fill_rect(rx + 6, 89, rw - 12, 1, kColBorder);

        if (lp.best_rank != Rank::None) {
            c.draw_text(rx + 6, 95, "BEST RANK:", kColDim, 1);
            c.draw_text(rx + 74, 95, rank_to_str(lp.best_rank), rank_color(lp.best_rank), 1);
            char sbuf[24] = "SCORE: ";
            str_append_uint(sbuf, sizeof(sbuf), lp.best_score);
            c.draw_text(rx + 6, 107, sbuf, kColText, 1);
            char abuf[24] = "ACC:   ";
            str_append_int(abuf, sizeof(abuf), lp.best_accuracy);
            str_append(abuf, sizeof(abuf), "%");
            c.draw_text(rx + 6, 119, abuf, kColGreen, 1);
        } else if (e.is_lesson_unlocked(sel)) {
            c.draw_text(rx + 6, 98, "STATUS: READY", kColCyan, 1);
            char tbuf[28] = "TIER ";
            str_append_int(tbuf, sizeof(tbuf), l.tier);
            str_append(tbuf, sizeof(tbuf), "  BARS: ");
            str_append_int(tbuf, sizeof(tbuf), l.bars);
            c.draw_text(rx + 6, 112, tbuf, kColDim, 1);
        } else {
            c.draw_text(rx + 6, 98, "LOCKED", kColRed, 1);
            c.draw_text_wrapped(rx + 6, 112, 22, 2, "Clear previous lesson to unlock!", kColDim);
        }

        c.fill_rect(rx + 6, 138, rw - 12, 48, rgb32(13, 18, 28));
        c.draw_rect(rx + 6, 138, rw - 12, 48, kColBorder);
        c.draw_text(rx + 10, 142, "TIP:", kColAmber, 1);
        c.draw_text_wrapped(rx + 10, 154, 20, 3, l.tip, kColText);

        char spbuf[28] = "PAD MAP: ";
        str_append(spbuf, sizeof(spbuf), e.layout_name());
        c.draw_text(rx + 6, 194, spbuf, kColAmber, 1);
    }

    char b2lbl[20] = "B2:";
    str_append(b2lbl, sizeof(b2lbl), e.layout() == PadLayout::Mirrored ? "MIRROR" : "STD MAP");
    c.draw_softkeys("B1:HELP", b2lbl, "B3:OPEN");
}

void draw_lesson_intro(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    uint16_t mask = e.lesson_physical_mask(l);

    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text(8, 7, l.title, kColCyan, 1);
    char bpmbuf[24];
    fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
    str_append(bpmbuf, sizeof(bpmbuf), " BPM ");
    str_append(bpmbuf, sizeof(bpmbuf), e.layout_name());
    c.draw_text_right(312, 7, bpmbuf, kColAmber, 1);

    c.draw_text(10, 28, "ACTIVE PADS (TAP TO TEST)", kColDim, 1);
    const int gx0 = 12, gy0 = 42, cell = 32, gap = 4;
    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t rcol = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);
            bool used = (mask & (1u << pad)) != 0;
            float fl = e.pad_flash(pad);

            uint32_t bg = used ? scale_col(rcol, 0.30f + fl * 0.65f) : rgb32(15, 18, 26);
            uint32_t br = used ? rcol : rgb32(34, 42, 56);
            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, br);

            char pnum[6];
            fmt_int(pnum, sizeof(pnum), pad + 1);
            c.draw_text_center(px + cell / 2, py + 12, pnum, used ? kColText : rgb32(55, 64, 80), 1);
        }
    }

    const int rx = 166, rw = 146;
    c.fill_rect(rx, 42, rw, 142, kColPanel);
    c.draw_rect(rx, 42, rw, 142, kColBorder);
    c.draw_text(rx + 6, 48, "PADS USED:", kColAmber, 1);

    int ly = 62;
    for (int p = 0; p < kNumPads && ly < 140; ++p) {
        if (!(mask & (1u << p))) continue;
        uint32_t rcol = to_col(kRowColors[pad_row(p)]);
        c.fill_rect(rx + 6, ly, 8, 8, rcol);
        char line[28] = "P";
        str_append_int(line, sizeof(line), p + 1);
        str_append(line, sizeof(line), " ");
        str_append(line, sizeof(line), e.physical_pad_label(p));
        c.draw_text(rx + 18, ly + 1, line, kColText, 1, 19);
        ly += 12;
    }

    c.fill_rect(rx + 6, 146, rw - 12, 1, kColBorder);
    if (l.mode == LessonMode::BeatHighway) {
        c.draw_text(rx + 6, 152, e.is_watch_mode() ? "MODE: WATCH DEMO" : "MODE: PLAY (YOU!)",
                    e.is_watch_mode() ? kColAmber : kColGreen, 1);
    } else {
        c.draw_text(rx + 6, 152, mode_badge(l.mode), kColCyan, 1);
    }
    char spbuf[26] = "SPEED: ";
    str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
    str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
    c.draw_text(rx + 6, 166, spbuf, kColDim, 1);

    c.fill_rect(10, 192, 300, 24, kColPanel);
    c.draw_rect(10, 192, 300, 24, kColBorder);
    c.draw_text(16, 200, l.tip, kColText, 1, 48);

    const char* b2 = (l.mode == LessonMode::BeatHighway)
                         ? (e.is_watch_mode() ? "B2:PLAY MODE" : "B2:WATCH DEMO")
                         : "B2:LAYOUT";
    c.draw_softkeys("B1:BACK", b2, "B3:START!");
}

void draw_right_hud(Canvas& c, const Engine& e) {
    const RunStats& st = e.stats();
    const int hx = 250;
    c.fill_rect(246, 18, 74, 206, kColPanel);

    c.draw_text(hx, 24, "SCORE", kColDim, 1);
    char sbuf[16];
    fmt_uint(sbuf, sizeof(sbuf), st.score);
    c.draw_text(hx, 34, sbuf, kColText, 1);

    c.draw_text(hx, 49, "COMBO", kColDim, 1);
    char cbuf[16];
    fmt_int(cbuf, sizeof(cbuf), st.combo);
    int mult = Engine::combo_multiplier(st.combo);
    if (mult > 1) {
        str_append(cbuf, sizeof(cbuf), " x");
        str_append_int(cbuf, sizeof(cbuf), mult);
    }
    c.draw_text(hx, 59, cbuf, (st.combo >= 10) ? kColGold : kColCyan, 1);

    c.draw_text(hx, 74, "ACC", kColDim, 1);
    uint16_t judged = st.perfect_count + st.good_count + st.miss_count;
    uint8_t acc = (judged > 0) ? Engine::compute_accuracy(st.perfect_count, st.good_count, judged) : 100;
    char abuf[12];
    fmt_int(abuf, sizeof(abuf), acc);
    str_append(abuf, sizeof(abuf), "%");
    c.draw_text(hx, 84, abuf, (acc >= 85) ? kColGreen : kColAmber, 1);

    c.fill_rect(hx, 98, 64, 1, kColBorder);
    char spbuf[16] = "SPD ";
    str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
    str_append(spbuf, sizeof(spbuf), "%");
    c.draw_text(hx, 104, spbuf, kColText, 1);

    c.draw_text(hx, 118, "K1 GHOST", kColDim, 1);
    c.fill_rect(hx, 128, 62, 5, rgb32(28, 36, 52));
    c.fill_rect(hx, 128, static_cast<int>(62.0f * e.ghost_mix()), 5, kColCyan);

    c.draw_text(hx, 138, "K2 BACK", kColDim, 1);
    c.fill_rect(hx, 148, 62, 5, rgb32(28, 36, 52));
    c.fill_rect(hx, 148, static_cast<int>(62.0f * e.backing_vol()), 5, kColGreen);

    c.draw_text(hx, 158, "K3 FILT", kColDim, 1);
    c.fill_rect(hx, 168, 62, 5, rgb32(28, 36, 52));
    c.fill_rect(hx, 168, static_cast<int>(62.0f * e.filter_cutoff()), 5, kColAmber);

    // Compact 4-row color key
    c.fill_rect(hx, 180, 64, 1, kColBorder);
    const char* rlbl[4] = {"R1", "R2", "R3", "R4"};
    for (int r = 0; r < 4; ++r) {
        int col = r & 1;
        int row = r >> 1;
        int lx = hx + col * 32;
        int ly = 186 + row * 14;
        c.fill_rect(lx, ly, 7, 7, to_col(kRowColors[r]));
        c.draw_text(lx + 10, ly, rlbl[r], kColDim, 1);
    }
}

void draw_highway(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();

    c.fill_rect(0, 0, kScreenW, 18, rgb32(14, 19, 30));
    c.draw_text(6, 5, l.title, kColText, 1, 24);
    if (e.is_watch_mode()) {
        c.fill_rect(182, 3, 58, 12, scale_col(kColAmber, 0.35f));
        c.draw_rect(182, 3, 58, 12, kColAmber);
        c.draw_text_center(211, 6, "WATCH", kColAmber, 1);
    } else {
        c.fill_rect(182, 3, 58, 12, scale_col(kColGreen, 0.25f));
        c.draw_rect(182, 3, 58, 12, kColGreen);
        c.draw_text_center(211, 6, "PLAY", kColGreen, 1);
    }

    float total_beats = static_cast<float>(l.bars * 4);
    float prog = clampf(e.song_beat() / (total_beats > 0.0f ? total_beats : 1.0f), 0.0f, 1.0f);
    c.fill_rect(0, 16, 246, 2, rgb32(28, 36, 52));
    c.fill_rect(0, 16, static_cast<int>(246.0f * prog), 2, kColCyan);

    const int hw_top = 18, hw_bot = 223, hit_y = 196;
    const float beats_visible = 2.5f;
    const float px_per_beat = static_cast<float>(hit_y - hw_top) / beats_visible;
    const int lane_x[4] = {4, 64, 124, 184};
    const int lane_w = 56;

    for (int lane = 0; lane < 4; ++lane) {
        c.fill_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, rgb32(13, 17, 26));
        float fl = e.lane_flash(lane);
        if (fl > 0.01f) {
            uint8_t a = static_cast<uint8_t>(clampi(static_cast<int>(fl * 90.0f), 0, 90));
            c.blend_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, e.lane_flash_color(lane), a);
        }
        c.fill_rect(lane_x[lane] - 2, hw_top, 1, hw_bot - hw_top, rgb32(26, 33, 48));
    }
    c.fill_rect(244, hw_top, 2, hw_bot - hw_top, kColBorder);

    float cur_beat = e.song_beat();
    int first_b = static_cast<int>(floorf_mq(cur_beat - 0.5f));
    int last_b = static_cast<int>(floorf_mq(cur_beat + beats_visible + 1.0f));
    for (int b = first_b; b <= last_b; ++b) {
        float db = static_cast<float>(b) - cur_beat;
        int y = hit_y - static_cast<int>(db * px_per_beat);
        if (y >= hw_top && y < hw_bot) {
            bool is_bar = (b >= 0 && (b % 4 == 0));
            c.fill_rect(4, y, 236, is_bar ? 2 : 1, is_bar ? rgb32(58, 74, 104) : rgb32(25, 32, 46));
        }
        int yh = hit_y - static_cast<int>((db + 0.5f) * px_per_beat);
        if (yh >= hw_top && yh < hw_bot) c.fill_rect(4, yh, 236, 1, rgb32(19, 24, 36));
    }

    c.fill_rect(4, hit_y - 2, 236, 4, rgb32(42, 54, 78));
    for (int lane = 0; lane < 4; ++lane) {
        float fl = e.lane_flash(lane);
        uint32_t rc = (fl > 0.05f) ? e.lane_flash_color(lane) : rgb32(90, 108, 140);
        c.fill_rect(lane_x[lane] + 2, hit_y - 7, lane_w - 4, 14, rgb32(18, 24, 36));
        c.draw_rect(lane_x[lane] + 2, hit_y - 7, lane_w - 4, 14, rc);
        char clbl[8] = "C";
        str_append_int(clbl, sizeof(clbl), lane + 1);
        c.draw_text_center(lane_x[lane] + lane_w / 2, hit_y + 11, clbl, kColDim, 1);
    }

    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit) continue;
        float db = n.beat - cur_beat;
        if (db < -0.35f || db > beats_visible + 0.2f) continue;

        uint8_t dp = n.display_pad;
        int y = hit_y - static_cast<int>(db * px_per_beat);
        int lane = pad_col(dp);
        int row = pad_row(dp);
        int nx = lane_x[lane] + 4;
        int nw = lane_w - 8;
        int nh = 16;
        int ny = y - nh / 2;

        uint32_t col = to_col(kRowColors[row]);
        if (n.missed) col = scale_col(kColRed, 0.5f);

        c.fill_rect(nx, ny, nw, nh, col);
        c.fill_rect(nx + 1, ny + 1, nw - 2, 3, rgb32(255, 255, 255));
        c.draw_rect(nx, ny, nw, nh, rgb32(12, 16, 24));

        c.fill_rect(nx + 11, ny + 4, nw - 22, 9, rgb32(10, 14, 22));
        char pbuf[6] = "P";
        str_append_int(pbuf, sizeof(pbuf), dp + 1);
        c.draw_text_center(nx + nw / 2, ny + 5, pbuf, rgb32(255, 255, 255), 1);

        for (int d = 0; d <= row; ++d) {
            c.fill_rect(nx + 3, ny + 12 - d * 3, 3, 2, rgb32(10, 14, 22));
        }
    }

    if (cur_beat < 0.0f) {
        int count_num = static_cast<int>(floorf_mq(-cur_beat)) + 1;
        c.blend_rect(44, 72, 160, 56, rgb32(8, 12, 20), 215);
        c.draw_rect(44, 72, 160, 56, kColCyan);
        c.draw_text_center(124, 80, e.is_watch_mode() ? "WATCH & LISTEN" : "GET READY", kColAmber, 1);
        char cbuf[8];
        fmt_int(cbuf, sizeof(cbuf), count_num);
        c.draw_text_center(124, 98, cbuf, rgb32(255, 255, 255), 2);
    }

    if (!e.is_watch_mode() && st.grade_timer > 0.0f && st.last_grade != HitGrade::None) {
        const char* gtxt = "PERFECT!";
        uint32_t gcol = kColGreen;
        if (st.last_grade == HitGrade::Good) {
            gtxt = (st.last_offset_ms < 0.0f) ? "GOOD EARLY" : "GOOD LATE";
            gcol = kColAmber;
        } else if (st.last_grade == HitGrade::Miss) {
            gtxt = "MISS";
            gcol = kColRed;
        }
        c.blend_rect(58, 152, 132, 24, rgb32(10, 13, 20), 205);
        c.draw_text_center(124, 156, gtxt, gcol, 1);

        if (st.last_grade != HitGrade::Miss) {
            int bx = 74, bw = 100, by = 169;
            c.fill_rect(bx, by, bw, 3, rgb32(36, 46, 66));
            c.fill_rect(bx + bw / 2, by - 1, 1, 5, kColText);
            float norm = clampf(st.last_offset_ms / 65.0f, -1.0f, 1.0f);
            int mx = bx + bw / 2 + static_cast<int>(norm * (bw / 2 - 2));
            c.fill_rect(mx - 2, by - 1, 5, 5, gcol);
        }
    }

    draw_right_hud(c, e);
    c.draw_softkeys("B1:MAP", e.is_watch_mode() ? "B2:PLAY!" : "B2:WATCH", "B3:RETRY");
}

void draw_ear_echo(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();

    c.fill_rect(0, 0, kScreenW, 18, rgb32(14, 19, 30));
    c.draw_text(6, 5, l.title, kColCyan, 1, 24);
    c.draw_text_right(240, 5, "EAR ECHO", kColAmber, 1);

    bool is_call = e.ear_is_call_phase();
    int round = e.ear_round();
    float beat = e.song_beat();

    // Main Call & Response Stage (x=6..240, y=24..216)
    c.fill_rect(6, 24, 234, 192, kColPanel);
    uint32_t phase_col = (beat < 0.0f) ? kColCyan : (is_call ? kColAmber : kColGreen);
    c.draw_rect(6, 24, 234, 192, phase_col);

    char rbuf[24] = "ROUND ";
    str_append_int(rbuf, sizeof(rbuf), round + 1);
    str_append(rbuf, sizeof(rbuf), round == 0 ? " (PAD HINTS)" : " (PURE EAR!)");
    c.draw_text_center(123, 34, rbuf, kColDim, 1);

    if (beat < 0.0f) {
        c.draw_text_center(123, 66, "GET READY", kColCyan, 2);
        int cnt = static_cast<int>(floorf_mq(-beat)) + 1;
        char cb[8];
        fmt_int(cb, sizeof(cb), cnt);
        c.draw_text_center(123, 98, cb, kColText, 3);
    } else if (is_call) {
        c.draw_text_center(123, 60, "LISTEN!", kColAmber, 2);
        c.draw_text_center(123, 86, "MEMORIZE THIS 2-BAR BEAT", kColText, 1);
    } else {
        c.draw_text_center(123, 60, "YOUR TURN!", kColGreen, 2);
        c.draw_text_center(123, 86, "REPRODUCE IT FROM MEMORY", kColText, 1);
    }

    // 8-beat phrase progress boxes (2 bars x 4 beats)
    int phase_beat = (beat >= 0.0f) ? (static_cast<int>(floorf_mq(beat)) % 8) : -1;
    for (int b = 0; b < 8; ++b) {
        int bx = 18 + b * 27;
        int by = 114;
        bool active = (b == phase_beat);
        bool past = (b < phase_beat);
        uint32_t bc = active ? phase_col : (past ? scale_col(phase_col, 0.35f) : rgb32(24, 30, 44));
        c.fill_rect(bx, by, 22, 18, bc);
        c.draw_rect(bx, by, 22, 18, active ? rgb32(255, 255, 255) : kColBorder);
        char bn[4];
        fmt_int(bn, sizeof(bn), (b % 4) + 1);
        c.draw_text_center(bx + 11, by + 5, bn, active ? rgb32(10, 14, 20) : kColDim, 1);
    }

    // Live feedback banner
    if (!is_call && st.grade_timer > 0.0f && st.last_grade != HitGrade::None) {
        const char* gt = (st.last_grade == HitGrade::Perfect) ? "PERFECT!" :
                         (st.last_grade == HitGrade::Good) ? "GOOD!" : "MISS";
        uint32_t gc = (st.last_grade == HitGrade::Perfect) ? kColGreen :
                      (st.last_grade == HitGrade::Good) ? kColAmber : kColRed;
        c.draw_text_center(123, 152, gt, gc, 2);
    } else {
        c.draw_text_center(123, 160, "NO LANES: TRUST YOUR EARS!", kColDim, 1);
    }

    draw_right_hud(c, e);
    c.draw_softkeys("B1:MAP", "", "B3:RETRY");
}

void draw_layer_builder(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const LayerSeqState& seq = e.seq();

    c.fill_rect(0, 0, kScreenW, 18, rgb32(14, 19, 30));
    c.draw_text(6, 5, l.title, kColCyan, 1, 22);
    char lhdr[24] = "LAYER ";
    str_append_int(lhdr, sizeof(lhdr), seq.active_layer + 1);
    str_append(lhdr, sizeof(lhdr), "/4");
    c.draw_text_right(312, 5, lhdr, kColGold, 1);

    static const char* kLayerTitles[4] = {
        "1: KICKS",
        "2: SNARE/CLAP",
        "3: HI-HATS",
        "4: RHODES CHORDS",
    };
    static const char* kLayerPrompts[4] = {
        "RECORD KICKS (P1/P5) OVER THE BASS!",
        "ADD SNARE & CLAP (P2/P6) ON 2 & 4!",
        "ADD HI-HATS (P3/P4) FOR THE GROOVE!",
        "FLIP RHODES CHORDS (P13-P16) ON TOP!",
    };

    // Active prompt banner
    c.fill_rect(6, 22, 308, 22, kColPanelHi);
    c.draw_rect(6, 22, 308, 22, to_col(kRowColors[seq.active_layer]));
    c.draw_text_center(160, 29, kLayerPrompts[seq.active_layer], kColText, 1);

    // 4-Layer x 32-Step live MPC Step Sequencer Grid!
    int cur_step = (e.song_beat() >= 0.0f) ? (static_cast<int>(floorf_mq(e.song_beat() * 4.0f)) % kSeqSteps) : -1;
    const int gx0 = 76;
    const int step_w = 7;

    for (int ly = 0; ly < kSeqLayers; ++ly) {
        int ry = 52 + ly * 34;
        bool active = (ly == seq.active_layer);
        uint32_t rcol = to_col(kRowColors[ly]);

        c.fill_rect(6, ry, 308, 28, active ? rgb32(22, 30, 46) : kColPanel);
        c.draw_rect(6, ry, 308, 28, active ? rcol : kColBorder);
        c.draw_text(10, ry + 5, kLayerTitles[ly], active ? rcol : kColDim, 1, 10);

        char hcnt[12];
        fmt_int(hcnt, sizeof(hcnt), seq.layer_hits[ly]);
        str_append(hcnt, sizeof(hcnt), " HIT");
        c.draw_text(10, ry + 16, hcnt, seq.layer_hits[ly] > 0 ? kColGreen : kColDim, 1);

        // 32 sixteenth-note steps (2 bars)
        for (int s = 0; s < kSeqSteps; ++s) {
            int sx = gx0 + s * step_w + (s / 4) * 2; // subtle beat grouping
            bool has_note = (seq.steps[ly][s] != 0);
            bool is_head = (s == cur_step);
            uint32_t sc = has_note ? rcol : ((s % 4 == 0) ? rgb32(34, 44, 62) : rgb32(20, 26, 38));
            if (is_head) sc = has_note ? rgb32(255, 255, 255) : scale_col(kColCyan, 0.55f);
            c.fill_rect(sx, ry + 5, 5, 18, sc);
        }
    }

    // Bottom info strip
    c.fill_rect(6, 192, 308, 24, kColPanel);
    c.draw_rect(6, 192, 308, 24, kColBorder);
    char info[48] = "LOOPING 2 BARS  |  K2 BACKING  |  ";
    str_append(info, sizeof(info), e.layout_name());
    c.draw_text_center(160, 200, info, kColDim, 1);

    const char* b3 = (seq.active_layer + 1 < kSeqLayers) ? "B3:NEXT LAYER" : "B3:FINISH!";
    c.draw_softkeys("B1:MAP", "B2:CLEAR LYR", b3);
}

void draw_results(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();
    Rank r = Engine::compute_rank(st.perfect_count, st.good_count, st.miss_count, st.total_notes);
    uint8_t acc = Engine::compute_accuracy(st.perfect_count, st.good_count, st.total_notes);

    c.fill_rect(0, 0, kScreenW, 24, rgb32(14, 20, 32));
    c.fill_rect(0, 23, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 8, l.title, kColCyan, 1);

    c.fill_rect(18, 38, 102, 128, kColPanel);
    c.draw_rect(18, 38, 102, 128, rank_color(r));
    c.draw_text_center(69, 48, "RANK", kColDim, 1);
    c.draw_text_center(69, 70, rank_to_str(r), rank_color(r), 5);
    char abuf[16];
    fmt_int(abuf, sizeof(abuf), acc);
    str_append(abuf, sizeof(abuf), "% ACC");
    c.draw_text_center(69, 148, abuf, kColText, 1);

    c.fill_rect(134, 38, 168, 128, kColPanel);
    c.draw_rect(134, 38, 168, 128, kColBorder);

    char buf[32];
    c.draw_text(146, 50, "SCORE", kColDim, 1);
    fmt_uint(buf, sizeof(buf), st.score);
    c.draw_text_right(290, 50, buf, kColGold, 1);

    c.draw_text(146, 68, (l.mode == LessonMode::LayerBuilder) ? "REC NOTES" : "MAX COMBO", kColDim, 1);
    fmt_int(buf, sizeof(buf), st.max_combo);
    c.draw_text_right(290, 68, buf, kColCyan, 1);

    c.fill_rect(146, 84, 144, 1, kColBorder);

    c.draw_text(146, 94, (l.mode == LessonMode::LayerBuilder) ? "LAYERS" : "PERFECT", kColGreen, 1);
    fmt_int(buf, sizeof(buf), st.perfect_count);
    c.draw_text_right(290, 94, buf, kColText, 1);

    c.draw_text(146, 112, "GOOD", kColAmber, 1);
    fmt_int(buf, sizeof(buf), st.good_count);
    c.draw_text_right(290, 112, buf, kColText, 1);

    c.draw_text(146, 130, "MISS", kColRed, 1);
    fmt_int(buf, sizeof(buf), st.miss_count);
    c.draw_text_right(290, 130, buf, kColText, 1);

    c.fill_rect(18, 178, 284, 32, kColPanelHi);
    c.draw_rect(18, 178, 284, 32, st.unlocked_next ? kColGreen : (st.new_best ? kColGold : kColBorder));
    if (st.unlocked_next) {
        c.draw_text_center(160, 190, "NEXT LESSON UNLOCKED! PRESS B3", kColGreen, 1);
    } else if (st.new_best) {
        c.draw_text_center(160, 190, "NEW PERSONAL BEST SAVED!", kColGold, 1);
    } else {
        c.draw_text_center(160, 190, "TRY MIRRORED LAYOUT OR 100% SPEED!", kColDim, 1);
    }

    c.draw_softkeys("B1:MAP", "B2:RETRY", "B3:NEXT");
}

void draw_help(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 7, "MPC QUEST GUIDE", kColCyan, 1);

    char lline[48] = "ACTIVE PAD LAYOUT: ";
    str_append(lline, sizeof(lline), e.layout_name());
    c.draw_text(12, 30, lline, kColAmber, 1);

    const char* const* roles = (e.layout() == PadLayout::Mirrored) ? kRowRoleNamesMir : kRowRoleNamesStd;
    for (int r = 0; r < 4; ++r) {
        int y = 46 + r * 14;
        c.fill_rect(14, y, 10, 9, to_col(kRowColors[r]));
        char line[48] = "R";
        str_append_int(line, sizeof(line), r + 1);
        str_append(line, sizeof(line), ": ");
        str_append(line, sizeof(line), roles[r]);
        c.draw_text(28, y + 1, line, kColText, 1);
    }

    c.fill_rect(12, 108, 296, 1, kColBorder);
    c.draw_text(12, 118, "WHEEL / - + : PRACTICE SPEED (60/80/100%)", kColCyan, 1);
    c.draw_text(12, 132, "K1 KNOB     : GHOST GUIDE (0% OFF DEFAULT)", kColCyan, 1);
    c.draw_text(12, 146, "K2 KNOB     : BACKING CHORDS & BASS VOL", kColGreen, 1);
    c.draw_text(12, 160, "K3 KNOB     : LIVE MASTER FILTER CUTOFF", kColAmber, 1);
    c.draw_text(12, 174, "PAD BANK/B2 : SWITCH STANDARD / MIRRORED", kColText, 1);
    c.draw_text(12, 192, "POWER / SHIFT+P1 / SHIFT+STOP: SYSTEM MENU", kColRed, 1);

    c.draw_softkeys("B1:CLOSE", "B2:LAYOUT", "B3:CLOSE");
}

void draw_power_menu(Canvas& c) {
    c.fill_rect(0, 0, kScreenW, 24, rgb32(28, 16, 22));
    c.fill_rect(0, 23, kScreenW, 1, kColRed);
    c.draw_text_center(160, 8, "SYSTEM & POWER MENU", kColRed, 1);

    c.fill_rect(20, 42, 280, 152, kColPanel);
    c.draw_rect(20, 42, 280, 152, kColBorder);

    c.draw_text_center(160, 56, "CHOOSE AN ACTION:", kColText, 1);
    c.draw_text(38, 82,  "B1 : EXIT TO MP SELECTOR / STOCK OS", kColCyan, 1);
    c.draw_text(38, 106, "B2 : REBOOT MPC SAMPLE", kColAmber, 1);
    c.draw_text(38, 130, "B3 : SHUT DOWN (POWER OFF)", kColRed, 1);
    c.draw_text_center(160, 166, "PRESS STOP OR ANY PAD TO CANCEL", kColDim, 1);

    c.draw_softkeys("B1:EXIT", "B2:REBOOT", "B3:POWER OFF");
}

} // namespace

void render_engine_frame(const Engine& engine, uint32_t* fb_xrgb8888) {
    if (!fb_xrgb8888) return;
    Canvas c(fb_xrgb8888);
    c.clear(kColBg);

    switch (engine.screen()) {
        case Screen::CampaignMap:
            draw_campaign_map(c, engine);
            break;
        case Screen::LessonIntro:
            draw_lesson_intro(c, engine);
            break;
        case Screen::Playing: {
            LessonMode m = engine.cartridge().lessons[engine.selected_lesson()].mode;
            if (m == LessonMode::EarEcho) draw_ear_echo(c, engine);
            else if (m == LessonMode::LayerBuilder) draw_layer_builder(c, engine);
            else draw_highway(c, engine);
            break;
        }
        case Screen::Results:
            draw_results(c, engine);
            break;
        case Screen::HelpOverlay:
            draw_help(c, engine);
            break;
        case Screen::PowerMenu:
            draw_power_menu(c);
            break;
    }
}

} // namespace mq
