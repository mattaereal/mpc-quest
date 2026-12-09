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
                    if (scale == 1) {
                        put_pixel(x + gx, y + gy, col);
                    } else {
                        fill_rect(x + gx * scale, y + gy * scale, scale, scale, col);
                    }
                }
            }
        }
    }

    int text_width(const char* s, int scale = 1) const {
        if (!s || !*s) return 0;
        int n = static_cast<int>(str_len(s));
        return n * 6 * scale - scale;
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
        int w = text_width(s, scale);
        draw_text(cx - w / 2, y, s, col, scale);
    }

    void draw_text_right(int rx, int y, const char* s, uint32_t col, int scale = 1) {
        int w = text_width(s, scale);
        draw_text(rx - w, y, s, col, scale);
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

void draw_campaign_map(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const SaveData& save = e.save();

    // Header
    c.fill_rect(0, 0, kScreenW, 20, rgb32(14, 20, 32));
    c.fill_rect(0, 19, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, "MPC QUEST", kColCyan, 1);
    c.draw_text(70, 6, cart.title, kColText, 1, 24);
    char hdr_r[24] = "T:";
    str_append_uint(hdr_r, sizeof(hdr_r), save.total_hits);
    c.draw_text_right(314, 6, hdr_r, kColDim, 1);

    // 4x4 Pad Grid (matches physical layout: row 3 top -> row 0 bottom)
    const int gx0 = 8;
    const int gy0 = 28;
    const int cell = 35;
    const int gap = 4;

    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row; // row 3 at top, row 0 at bottom
        uint32_t row_col = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);

            bool exists = pad < cart.lesson_count;
            bool unlocked = exists && e.is_lesson_unlocked(pad);
            bool selected = (pad == e.selected_lesson());

            uint32_t bg = kColPanel;
            uint32_t border = kColBorder;
            if (!exists) {
                bg = rgb32(12, 15, 22);
                border = rgb32(28, 34, 48);
            } else if (unlocked) {
                bg = scale_col(row_col, 0.22f);
                border = scale_col(row_col, 0.85f);
            } else {
                bg = rgb32(16, 18, 24);
                border = rgb32(44, 48, 60);
            }

            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, border);

            if (selected) {
                float pulse = 0.65f + 0.35f * sinf_mq(e.time_sec() * 7.0f);
                uint32_t hi = scale_col(rgb32(255, 255, 255), pulse);
                c.draw_rect(px - 1, py - 1, cell + 2, cell + 2, hi);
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
                        c.draw_text_center(px + cell / 2, py + 16, "GO!", row_col, 1);
                    }
                }
            }
        }
    }

    // Color legend strip under 4x4 grid
    c.draw_text(8, 186, "ROWS:", kColDim, 1);
    const char* rlbl[4] = {"R1", "R2", "R3", "R4"};
    for (int r = 0; r < 4; ++r) {
        int lx = 42 + r * 30;
        c.fill_rect(lx, 186, 7, 7, to_col(kRowColors[r]));
        c.draw_text(lx + 9, 186, rlbl[r], kColText, 1);
    }
    c.draw_text(8, 200, "TAP PAD OR TURN WHEEL", kColDim, 1);

    // Right info panel
    const int rx = 170;
    const int rw = 144;
    c.fill_rect(rx, 28, rw, 186, kColPanel);
    c.draw_rect(rx, 28, rw, 186, kColBorder);

    int sel = e.selected_lesson();
    if (sel >= 0 && sel < cart.lesson_count) {
        const LessonDef& l = cart.lessons[sel];
        const LessonProgress& lp = save.lessons[sel];
        uint32_t tier_col = to_col(kRowColors[clampi(l.tier - 1, 0, 3)]);

        // Tier pill
        c.fill_rect(rx + 6, 34, 50, 12, scale_col(tier_col, 0.35f));
        c.draw_rect(rx + 6, 34, 50, 12, tier_col);
        char tbuf[16] = "TIER ";
        str_append_int(tbuf, sizeof(tbuf), l.tier);
        c.draw_text(rx + 12, 37, tbuf, tier_col, 1);

        char bpmbuf[16];
        fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
        str_append(bpmbuf, sizeof(bpmbuf), " BPM");
        c.draw_text_right(rx + rw - 6, 37, bpmbuf, kColText, 1);

        // Title + subtitle
        c.draw_text(rx + 6, 52, l.title, kColText, 1, 22);
        c.draw_text_wrapped(rx + 6, 65, 22, 2, l.subtitle, kColDim);

        // Divider
        c.fill_rect(rx + 6, 89, rw - 12, 1, kColBorder);

        // Best stats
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
            char nbuf[28] = "NOTES: ";
            str_append_int(nbuf, sizeof(nbuf), l.note_count);
            str_append(nbuf, sizeof(nbuf), "  BARS: ");
            str_append_int(nbuf, sizeof(nbuf), l.bars);
            c.draw_text(rx + 6, 112, nbuf, kColDim, 1);
        } else {
            c.draw_text(rx + 6, 98, "LOCKED", kColRed, 1);
            c.draw_text_wrapped(rx + 6, 112, 22, 2, "Clear previous lesson to unlock!", kColDim);
        }

        // Tip box
        c.fill_rect(rx + 6, 138, rw - 12, 46, rgb32(13, 18, 28));
        c.draw_rect(rx + 6, 138, rw - 12, 46, kColBorder);
        c.draw_text(rx + 10, 142, "TIP:", kColAmber, 1);
        c.draw_text_wrapped(rx + 10, 154, 20, 3, l.tip, kColText);

        // Speed badge
        char spbuf[24] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "%");
        c.draw_text(rx + 6, 194, spbuf, kColDim, 1);
    }

    c.draw_softkeys("B1:HELP", "B2:SPEED", "B3:OPEN");
}

void draw_lesson_intro(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];

    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text(8, 7, l.title, kColCyan, 1);
    char bpmbuf[20];
    fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
    str_append(bpmbuf, sizeof(bpmbuf), " BPM");
    c.draw_text_right(312, 7, bpmbuf, kColAmber, 1);

    // Left: Mini 4x4 pad map showing required pads + live audition flash!
    c.draw_text(10, 30, "ACTIVE PADS (TAP TO TEST)", kColDim, 1);
    const int gx0 = 12;
    const int gy0 = 44;
    const int cell = 32;
    const int gap = 4;

    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t rcol = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);
            bool used = (l.required_pads_mask & (1u << pad)) != 0;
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

    // Right: Kit legend for required pads + mode info
    const int rx = 166;
    const int rw = 146;
    c.fill_rect(rx, 44, rw, 140, kColPanel);
    c.draw_rect(rx, 44, rw, 140, kColBorder);
    c.draw_text(rx + 6, 50, "KIT FOR THIS TRACK:", kColAmber, 1);

    int ly = 64;
    for (int p = 0; p < kNumPads && ly < 140; ++p) {
        if (!(l.required_pads_mask & (1u << p))) continue;
        uint32_t rcol = to_col(kRowColors[pad_row(p)]);
        c.fill_rect(rx + 6, ly, 8, 8, rcol);
        char line[28] = "P";
        str_append_int(line, sizeof(line), p + 1);
        str_append(line, sizeof(line), " ");
        str_append(line, sizeof(line), cart.pads[p].name);
        c.draw_text(rx + 18, ly + 1, line, kColText, 1, 19);
        ly += 12;
    }

    c.fill_rect(rx + 6, 144, rw - 12, 1, kColBorder);
    c.draw_text(rx + 6, 150, e.is_watch_mode() ? "MODE: WATCH DEMO" : "MODE: PLAY HIGHWAY",
                e.is_watch_mode() ? kColAmber : kColGreen, 1);
    char spbuf[24] = "SPEED: ";
    str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
    str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
    c.draw_text(rx + 6, 164, spbuf, kColDim, 1);

    // Tip strip
    c.fill_rect(10, 192, 300, 24, kColPanel);
    c.draw_rect(10, 192, 300, 24, kColBorder);
    c.draw_text(16, 200, l.tip, kColText, 1, 48);

    c.draw_softkeys("B1:BACK", e.is_watch_mode() ? "B2:PLAY MODE" : "B2:WATCH DEMO", "B3:START!");
}

void draw_highway(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();

    // Top bar (0..18)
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

    // Progress bar across top
    float total_beats = static_cast<float>(l.bars * 4);
    float prog = clampf(e.song_beat() / (total_beats > 0.0f ? total_beats : 1.0f), 0.0f, 1.0f);
    c.fill_rect(0, 16, 246, 2, rgb32(28, 36, 52));
    c.fill_rect(0, 16, static_cast<int>(246.0f * prog), 2, kColCyan);

    // 4-Lane Highway Area: x=0..245, y=18..223
    const int hw_top = 18;
    const int hw_bot = 223;
    const int hit_y = 196;
    const float beats_visible = 2.5f;
    const float px_per_beat = static_cast<float>(hit_y - hw_top) / beats_visible;
    const int lane_x[4] = {4, 64, 124, 184};
    const int lane_w = 56;

    // Lane backgrounds + hit glow
    for (int lane = 0; lane < 4; ++lane) {
        c.fill_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, rgb32(13, 17, 26));
        float fl = e.lane_flash(lane);
        if (fl > 0.01f) {
            uint8_t a = static_cast<uint8_t>(clampi(static_cast<int>(fl * 90.0f), 0, 90));
            c.blend_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, e.lane_flash_color(lane), a);
        }
        // Divider lines
        c.fill_rect(lane_x[lane] - 2, hw_top, 1, hw_bot - hw_top, rgb32(26, 33, 48));
    }
    c.fill_rect(244, hw_top, 2, hw_bot - hw_top, kColBorder);

    // Beat grid lines scrolling downward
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
        // Half-beat subtle line
        int yh = hit_y - static_cast<int>((db + 0.5f) * px_per_beat);
        if (yh >= hw_top && yh < hw_bot) {
            c.fill_rect(4, yh, 236, 1, rgb32(19, 24, 36));
        }
    }

    // Hit zone receptor bar
    c.fill_rect(4, hit_y - 2, 236, 4, rgb32(42, 54, 78));
    for (int lane = 0; lane < 4; ++lane) {
        float fl = e.lane_flash(lane);
        uint32_t rc = (fl > 0.05f) ? e.lane_flash_color(lane) : rgb32(90, 108, 140);
        c.fill_rect(lane_x[lane] + 2, hit_y - 7, lane_w - 4, 14, rgb32(18, 24, 36));
        c.draw_rect(lane_x[lane] + 2, hit_y - 7, lane_w - 4, 14, rc);
        char clbl[6] = "C";
        str_append_int(clbl, sizeof(clbl), lane + 1);
        c.draw_text_center(lane_x[lane] + lane_w / 2, hit_y + 11, clbl, kColDim, 1);
    }

    // Draw notes (4 lanes x 4 row colors!)
    for (uint16_t i = 0; i < l.note_count; ++i) {
        const NoteEvent& n = l.notes[i];
        if (n.hit) continue;
        float db = n.beat - cur_beat;
        if (db < -0.35f || db > beats_visible + 0.2f) continue;

        int y = hit_y - static_cast<int>(db * px_per_beat);
        int lane = pad_col(n.pad);
        int row = pad_row(n.pad);
        int nx = lane_x[lane] + 4;
        int nw = lane_w - 8;
        int nh = 16;
        int ny = y - nh / 2;

        uint32_t col = to_col(kRowColors[row]);
        if (n.missed) col = scale_col(kColRed, 0.5f);

        // Shadow + body + bright top highlight
        c.fill_rect(nx, ny, nw, nh, col);
        c.fill_rect(nx + 1, ny + 1, nw - 2, 3, rgb32(255, 255, 255));
        c.draw_rect(nx, ny, nw, nh, rgb32(12, 16, 24));

        // Dark center badge with 1-based physical pad number (P1..P16)
        c.fill_rect(nx + 11, ny + 4, nw - 22, 9, rgb32(10, 14, 22));
        char pbuf[6] = "P";
        str_append_int(pbuf, sizeof(pbuf), n.pad + 1);
        c.draw_text_center(nx + nw / 2, ny + 5, pbuf, rgb32(255, 255, 255), 1);

        // Row indicator dots on left edge (1..4 dots)
        for (int d = 0; d <= row; ++d) {
            c.fill_rect(nx + 3, ny + 12 - d * 3, 3, 2, rgb32(10, 14, 22));
        }
    }

    // Count-in overlay when song_beat < 0
    if (cur_beat < 0.0f) {
        int count_num = static_cast<int>(floorf_mq(-cur_beat)) + 1;
        c.blend_rect(44, 72, 160, 56, rgb32(8, 12, 20), 210);
        c.draw_rect(44, 72, 160, 56, kColCyan);
        c.draw_text_center(124, 80, e.is_watch_mode() ? "WATCH & LISTEN" : "GET READY", kColAmber, 1);
        char cbuf[8];
        fmt_int(cbuf, sizeof(cbuf), count_num);
        c.draw_text_center(124, 98, cbuf, rgb32(255, 255, 255), 2);
    }

    // Hit judgment + timing error bar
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
        c.blend_rect(58, 152, 132, 24, rgb32(10, 13, 20), 200);
        c.draw_text_center(124, 156, gtxt, gcol, 1);

        // Timing bar (-65ms .. +65ms)
        if (st.last_grade != HitGrade::Miss) {
            int bx = 74, bw = 100, by = 169;
            c.fill_rect(bx, by, bw, 3, rgb32(36, 46, 66));
            c.fill_rect(bx + bw / 2, by - 1, 1, 5, kColText);
            float norm = clampf(st.last_offset_ms / 65.0f, -1.0f, 1.0f);
            int mx = bx + bw / 2 + static_cast<int>(norm * (bw / 2 - 2));
            c.fill_rect(mx - 2, by - 1, 5, 5, gcol);
        }
    }

    // Right HUD panel (x=246..319, y=18..223)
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

    // Practice speed
    c.fill_rect(hx, 98, 64, 1, kColBorder);
    char spbuf[16] = "SPD ";
    str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
    str_append(spbuf, sizeof(spbuf), "%");
    c.draw_text(hx, 104, spbuf, kColText, 1);

    // K1 Ghost Beat bar
    c.draw_text(hx, 120, "K1 GHOST", kColDim, 1);
    c.fill_rect(hx, 130, 62, 6, rgb32(28, 36, 52));
    c.fill_rect(hx, 130, static_cast<int>(62.0f * e.ghost_mix()), 6, kColCyan);

    // K2 Filter bar
    c.draw_text(hx, 142, "K2 FILT", kColDim, 1);
    c.fill_rect(hx, 152, 62, 6, rgb32(28, 36, 52));
    c.fill_rect(hx, 152, static_cast<int>(62.0f * e.filter_cutoff()), 6, kColAmber);

    // Row Color Legend (4 rows stacked top-to-bottom like pads!)
    c.fill_rect(hx, 166, 64, 1, kColBorder);
    const char* rshort[4] = {"R1 KICK", "R2 SNAR", "R3 HATS", "R4 CHRD"};
    for (int r = 3; r >= 0; --r) {
        int ry = 172 + (3 - r) * 12;
        c.fill_rect(hx, ry, 7, 7, to_col(kRowColors[r]));
        c.draw_text(hx + 10, ry, rshort[r], kColDim, 1);
    }

    c.draw_softkeys("B1:MAP", e.is_watch_mode() ? "B2:PLAY!" : "B2:WATCH", "B3:RETRY");
}

void draw_results(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();
    Rank r = Engine::compute_rank(st.perfect_count, st.good_count, st.miss_count, st.total_notes);
    uint8_t acc = Engine::compute_accuracy(st.perfect_count, st.good_count, st.total_notes);

    c.fill_rect(0, 0, kScreenW, 24, rgb32(14, 20, 32));
    c.fill_rect(0, 23, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 8, l.title, kColCyan, 1);

    // Big Rank Box (left)
    c.fill_rect(18, 38, 102, 128, kColPanel);
    c.draw_rect(18, 38, 102, 128, rank_color(r));
    c.draw_text_center(69, 48, "RANK", kColDim, 1);
    c.draw_text_center(69, 70, rank_to_str(r), rank_color(r), 5);
    char abuf[16];
    fmt_int(abuf, sizeof(abuf), acc);
    str_append(abuf, sizeof(abuf), "% ACC");
    c.draw_text_center(69, 148, abuf, kColText, 1);

    // Breakdown panel (right)
    c.fill_rect(134, 38, 168, 128, kColPanel);
    c.draw_rect(134, 38, 168, 128, kColBorder);

    char buf[32];
    c.draw_text(146, 50, "SCORE", kColDim, 1);
    fmt_uint(buf, sizeof(buf), st.score);
    c.draw_text_right(290, 50, buf, kColGold, 1);

    c.draw_text(146, 68, "MAX COMBO", kColDim, 1);
    fmt_int(buf, sizeof(buf), st.max_combo);
    c.draw_text_right(290, 68, buf, kColCyan, 1);

    c.fill_rect(146, 84, 144, 1, kColBorder);

    c.draw_text(146, 94, "PERFECT", kColGreen, 1);
    fmt_int(buf, sizeof(buf), st.perfect_count);
    c.draw_text_right(290, 94, buf, kColText, 1);

    c.draw_text(146, 112, "GOOD", kColAmber, 1);
    fmt_int(buf, sizeof(buf), st.good_count);
    c.draw_text_right(290, 112, buf, kColText, 1);

    c.draw_text(146, 130, "MISS", kColRed, 1);
    fmt_int(buf, sizeof(buf), st.miss_count);
    c.draw_text_right(290, 130, buf, kColText, 1);

    // Celebration banner
    c.fill_rect(18, 178, 284, 32, kColPanelHi);
    c.draw_rect(18, 178, 284, 32, st.unlocked_next ? kColGreen : (st.new_best ? kColGold : kColBorder));
    if (st.unlocked_next) {
        c.draw_text_center(160, 190, "NEXT LESSON UNLOCKED! PRESS B3", kColGreen, 1);
    } else if (st.new_best) {
        c.draw_text_center(160, 190, "NEW PERSONAL BEST SAVED!", kColGold, 1);
    } else {
        c.draw_text_center(160, 190, "TRY 100% SPEED OR FADE K1 GHOST!", kColDim, 1);
    }

    c.draw_softkeys("B1:MAP", "B2:RETRY", "B3:NEXT");
}

void draw_help(Canvas& c) {
    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 7, "HOW TO PLAY MPC QUEST", kColCyan, 1);

    c.draw_text(12, 32, "4 LANES = 4 PAD COLUMNS (LEFT -> RIGHT)", kColText, 1);
    c.draw_text(12, 46, "4 COLORS = 4 PAD ROWS (BOTTOM -> TOP):", kColText, 1);

    for (int r = 0; r < 4; ++r) {
        int y = 62 + r * 14;
        c.fill_rect(16, y, 10, 9, to_col(kRowColors[r]));
        char line[48] = "ROW ";
        str_append_int(line, sizeof(line), r + 1);
        str_append(line, sizeof(line), " (PADS ");
        str_append_int(line, sizeof(line), r * 4 + 1);
        str_append(line, sizeof(line), "-");
        str_append_int(line, sizeof(line), r * 4 + 4);
        str_append(line, sizeof(line), "): ");
        str_append(line, sizeof(line), kRowRoleNames[r]);
        c.draw_text(32, y + 1, line, kColText, 1);
    }

    c.fill_rect(12, 124, 296, 1, kColBorder);
    c.draw_text(12, 134, "WHEEL / - + : PRACTICE SPEED (60/80/100%)", kColCyan, 1);
    c.draw_text(12, 148, "K1 KNOB     : GHOST BEAT GUIDE VOLUME", kColCyan, 1);
    c.draw_text(12, 162, "K2 / K3     : LIVE FILTER CUTOFF & RESO", kColAmber, 1);
    c.draw_text(12, 176, "B2 IN TRACK : TOGGLE WATCH DEMO / PLAY", kColGreen, 1);
    c.draw_text(12, 194, "SHIFT + STOP: EXIT TO MP SELECTOR / STOCK", kColDim, 1);

    c.draw_softkeys("B1:CLOSE", "", "B3:CLOSE");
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
        case Screen::Playing:
            draw_highway(c, engine);
            break;
        case Screen::Results:
            draw_results(c, engine);
            break;
        case Screen::HelpOverlay:
            draw_help(c);
            break;
    }
}

} // namespace mq
