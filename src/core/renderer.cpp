// SPDX-License-Identifier: MIT
#include "renderer.h"
#include "engine.h"
#include "font.h"
#include "lotus_sprite.h"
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
constexpr uint32_t kColCrimson   = rgb32(232, 34, 68);
constexpr uint32_t kColGold      = rgb32(255, 214, 64);
constexpr uint32_t kColCyan      = rgb32(0, 229, 255);

// 4x4 Bayer ordered dither threshold matrix (0..15) for cyberpunk lotus bloom
constexpr uint8_t kBayer4x4[16] = {
     0,  8,  2, 10,
    12,  4, 14,  6,
     3, 11,  1,  9,
    15,  7, 13,  5,
};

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

    void draw_lotus(int ox, int oy, int scale, float reveal_0_1, int scan_y) {
        int threshold = static_cast<int>(reveal_0_1 * 16.5f);
        for (int y = 0; y < kLotusH; ++y) {
            int sy = oy + y * scale;
            bool is_scan = (scan_y >= 0 && sy >= scan_y - 2 && sy <= scan_y + 2);
            for (int x = 0; x < kLotusW; ++x) {
                int idx = y * kLotusW + x;
                uint8_t b = kLotusNibbles[idx >> 1];
                uint8_t ci = (idx & 1) ? ((b >> 4) & 0x0F) : (b & 0x0F);
                if (ci == 0) continue;
                uint8_t bayer = kBayer4x4[((y & 3) << 2) | (x & 3)];
                if (bayer >= threshold) continue;
                uint32_t col = kLotusPalette[ci];
                if (is_scan) col = rgb32(255, 220, 230);
                if (scale == 1) put_pixel(ox + x, sy, col);
                else fill_rect(ox + x * scale, sy, scale, scale, col);
            }
        }
    }

    void apply_hacker_glitch(float t_rem) {
        if (t_rem <= 0.001f) return;
        float frac = clampf(t_rem / Engine::kTransitionDuration, 0.0f, 1.0f);
        int shift_mag = static_cast<int>(frac * 12.0f);
        if (shift_mag <= 0) return;

        // 4 horizontal slice-tear bands using a single 320-pixel stack row (zero extra framebuffer!)
        static const int kBandY[4][2] = {{16, 46}, {74, 112}, {136, 174}, {190, 220}};
        static const int kBandDir[4] = {1, -1, 1, -1};
        uint32_t tmp[kScreenW];

        for (int b = 0; b < 4; ++b) {
            int dx = kBandDir[b] * (shift_mag + (b % 2) * 3);
            for (int y = kBandY[b][0]; y < kBandY[b][1]; ++y) {
                uint32_t* row = fb_ + y * kScreenW;
                mem_copy(tmp, row, sizeof(tmp));
                for (int x = 0; x < kScreenW; ++x) {
                    int sx = x - dx;
                    if (sx < 0) sx += kScreenW;
                    else if (sx >= kScreenW) sx -= kScreenW;
                    row[x] = tmp[sx];
                }
            }
            // Thin crimson/cyan scanline edge at tear boundary
            fill_rect(0, kBandY[b][0], kScreenW, 1, (b & 1) ? kColCrimson : kColCyan);
        }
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

const char* hub_title(ChallengeHub h) {
    switch (h) {
        case ChallengeHub::BeatHighway: return "BEAT HIGHWAY";
        case ChallengeHub::EarDetective: return "EAR DETECTIVE";
        case ChallengeHub::BeatBuilder: return "BEAT BUILDER";
        case ChallengeHub::PostureLab: return "POSTURE LAB";
        default: return "MPC QUEST";
    }
}

void draw_boot_screen(Canvas& c, const Engine& e) {
    float p = e.boot_progress();
    c.clear(rgb32(7, 9, 14));

    // Falling hacker hex matrix columns in background
    static const char kHex[16] = {'0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F'};
    for (int col = 0; col < 26; ++col) {
        int x = col * 12 + 4;
        int head = static_cast<int>((p * 260.0f + col * 37.0f)) % 260 - 20;
        for (int k = 0; k < 5; ++k) {
            int y = head - k * 10;
            if (y < 0 || y >= 220) continue;
            char ch = kHex[(col * 7 + k * 3 + static_cast<int>(p * 30.0f)) & 15];
            uint32_t col32 = (k == 0) ? rgb32(120, 26, 44) : rgb32(34, 14, 24);
            c.draw_char(x, y, ch, col32, 1);
        }
    }

    // Crisp 2x pixel-art red lotus (128x104) blooming via Bayer 4x4 de-dither!
    float reveal = clampf(p * 1.9f, 0.0f, 1.0f);
    int scan_y = (p > 0.35f && p < 0.88f) ? static_cast<int>(28.0f + ((p - 0.35f) / 0.53f) * 116.0f) : -10;
    c.draw_lotus(96, 28, 2, reveal, scan_y);

    // Laser scanline beam
    if (scan_y >= 28 && scan_y <= 140) {
        c.fill_rect(64, scan_y, 192, 1, kColCrimson);
        c.fill_rect(96, scan_y + 1, 128, 1, kColCyan);
    }

    // Terminal boot status lines
    c.draw_text_center(160, 144, "MPC QUEST OS  v0.3.0", kColText, 1);
    if (p < 0.40f) {
        c.draw_text_center(160, 160, "> MOUNTING AC50 DRM + MIDI...", kColDim, 1);
    } else if (p < 0.78f) {
        c.draw_text_center(160, 160, "> LOADING STUDIO KIT + RHODES [OK]", kColCyan, 1);
    } else {
        c.draw_text_center(160, 160, "> READY // BOOTING CHALLENGE HUB", kColGreen, 1);
    }

    // Crimson progress bar
    c.fill_rect(50, 182, 220, 8, rgb32(22, 16, 24));
    c.draw_rect(50, 182, 220, 8, kColCrimson);
    c.fill_rect(52, 184, static_cast<int>(216.0f * p), 4, kColCrimson);

    c.draw_text_center(160, 206, "PRESS ANY PAD TO SKIP", rgb32(84, 96, 120), 1);
}

void draw_mode_select(Canvas& c, const Engine& e) {
    // Top bar with tiny lotus icon
    c.fill_rect(0, 0, kScreenW, 24, rgb32(14, 18, 28));
    c.fill_rect(0, 23, kScreenW, 1, kColCrimson);
    c.draw_text(8, 8, "MPC QUEST OS", kColCrimson, 1);
    c.draw_text(92, 8, "CHOOSE MODE", kColText, 1);
    c.draw_text_right(312, 8, e.layout_name(), kColAmber, 1);

    struct Card {
        const char* pad;
        const char* title;
        const char* line1;
        const char* line2;
        uint32_t col;
    };
    const Card cards[4] = {
        {"P1", "1. BEAT HIGHWAY", "Guitar Hero tracks", "Day-1 to Liquid DnB", to_col(kRowColors[0])},
        {"P2", "2. EAR DETECTIVE", "Listen & mimic beats", "4-step Hint Ladder", to_col(kRowColors[1])},
        {"P3", "3. BEAT BUILDER", "Record layer by layer", "Strict/Free + Mute Jam", to_col(kRowColors[2])},
        {"P4", "4. POSTURE LAB", "2-Hand POV fingers", "Standard vs Mirrored", to_col(kRowColors[3])},
    };

    int sel = static_cast<int>(e.active_hub());
    for (int i = 0; i < 4; ++i) {
        int col = i & 1;
        int row = i >> 1;
        int x = 10 + col * 154;
        int y = 34 + row * 86;
        int w = 146;
        int h = 78;
        bool active = (i == sel);

        c.fill_rect(x, y, w, h, active ? scale_col(cards[i].col, 0.22f) : kColPanel);
        c.draw_rect(x, y, w, h, active ? cards[i].col : kColBorder);
        if (active) {
            float pulse = 0.65f + 0.35f * sinf_mq(e.time_sec() * 7.0f);
            c.draw_rect(x - 1, y - 1, w + 2, h + 2, scale_col(rgb32(255, 255, 255), pulse));
        }

        // Pad badge pill
        c.fill_rect(x + 6, y + 6, 20, 11, scale_col(cards[i].col, 0.35f));
        c.draw_rect(x + 6, y + 6, 20, 11, cards[i].col);
        c.draw_text_center(x + 16, y + 8, cards[i].pad, rgb32(255, 255, 255), 1);

        c.draw_text(x + 6, y + 24, cards[i].title, cards[i].col, 1);
        c.draw_text(x + 6, y + 42, cards[i].line1, kColText, 1);
        c.draw_text(x + 6, y + 55, cards[i].line2, kColDim, 1);
    }

    c.draw_text_center(160, 208, "TAP PADS 1-4 OR WHEEL  |  POWER/SHIFT+P1: MENU", kColDim, 1);

    char b2lbl[20] = "B2:";
    str_append(b2lbl, sizeof(b2lbl), e.layout() == PadLayout::Mirrored ? "MIRROR" : "STD MAP");
    c.draw_softkeys("B1:HELP", b2lbl, "B3:ENTER");
}

void draw_campaign_map(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const SaveData& save = e.save();

    c.fill_rect(0, 0, kScreenW, 20, rgb32(14, 20, 32));
    c.fill_rect(0, 19, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, hub_title(e.active_hub()), kColCyan, 1);
    c.draw_text_right(314, 6, e.layout_name(), kColAmber, 1);

    int cnt = e.hub_lesson_count();
    const int gx0 = 8, gy0 = 28, cell = 35, gap = 4;

    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t row_col = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pos = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);

            int lidx = (pos < cnt) ? e.hub_lesson_at(pos) : -1;
            bool exists = (lidx >= 0);
            bool unlocked = exists && e.is_lesson_unlocked(lidx);
            bool selected = exists && (lidx == e.selected_lesson());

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
            fmt_int(pnum, sizeof(pnum), pos + 1);
            c.draw_text(px + 3, py + 3, pnum, exists ? kColDim : rgb32(46, 52, 66), 1);

            if (exists) {
                if (!unlocked) {
                    c.draw_text_center(px + cell / 2, py + 15, "LOCK", rgb32(84, 92, 110), 1);
                } else {
                    Rank r = save.lessons[lidx].best_rank;
                    if (r != Rank::None) {
                        c.draw_text_center(px + cell / 2, py + 12, rank_to_str(r), rank_color(r), 2);
                    } else {
                        c.draw_text_center(px + cell / 2, py + 16, "GO!", row_col, 1);
                    }
                }
            }
        }
    }

    c.draw_text(8, 190, "TAP LIT PAD OR WHEEL", kColDim, 1);
    c.draw_text(8, 204, "B1: BACK TO HUB", kColDim, 1);

    const int rx = 170, rw = 144;
    c.fill_rect(rx, 28, rw, 186, kColPanel);
    c.draw_rect(rx, 28, rw, 186, kColBorder);

    int sel = e.selected_lesson();
    if (sel >= 0 && sel < cart.lesson_count) {
        const LessonDef& l = cart.lessons[sel];
        const LessonProgress& lp = save.lessons[sel];
        uint32_t tier_col = to_col(kRowColors[clampi(l.tier - 1, 0, 3)]);

        c.fill_rect(rx + 6, 34, 52, 12, scale_col(tier_col, 0.30f));
        c.draw_rect(rx + 6, 34, 52, 12, tier_col);
        char tbuf[12] = "TIER ";
        str_append_int(tbuf, sizeof(tbuf), l.tier);
        c.draw_text_center(rx + 32, 37, tbuf, tier_col, 1);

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
            char bbuf[24] = "BARS: ";
            str_append_int(bbuf, sizeof(bbuf), l.bars);
            c.draw_text(rx + 6, 112, bbuf, kColDim, 1);
        } else {
            c.draw_text(rx + 6, 98, "LOCKED", kColRed, 1);
            c.draw_text_wrapped(rx + 6, 112, 22, 2, "Clear previous lesson to unlock!", kColDim);
        }

        c.fill_rect(rx + 6, 138, rw - 12, 52, rgb32(13, 18, 28));
        c.draw_rect(rx + 6, 138, rw - 12, 52, kColBorder);
        c.draw_text(rx + 10, 142, "TIP:", kColAmber, 1);
        c.draw_text_wrapped(rx + 10, 154, 20, 3, l.tip, kColText);
    }

    char b2lbl[20] = "B2:";
    str_append(b2lbl, sizeof(b2lbl), e.layout() == PadLayout::Mirrored ? "MIRROR" : "STD MAP");
    c.draw_softkeys("B1:HUB", b2lbl, "B3:OPEN");
}

void draw_posture_lab(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 20, rgb32(14, 20, 32));
    c.fill_rect(0, 19, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, "POSTURE & LAYOUT LAB", kColCyan, 1);
    c.draw_text_right(314, 6, e.layout_name(), kColAmber, 1);

    // Left: 4x4 Interactive Pad Grid split into Left Hand (Cols 0-1) & Right Hand (Cols 2-3)
    const int gx0 = 10, gy0 = 32, cell = 33, gap = 3;
    c.draw_text(14, 23, "LEFT HAND", kColCyan, 1);
    c.draw_text(86, 23, "RIGHT HAND", kColAmber, 1);
    c.draw_rect(gx0 - 2, gy0 - 2, cell * 2 + gap + 4, cell * 4 + gap * 3 + 4, scale_col(kColCyan, 0.55f));
    c.draw_rect(gx0 + (cell + gap) * 2 - 2, gy0 - 2, cell * 2 + gap + 4, cell * 4 + gap * 3 + 4, scale_col(kColAmber, 0.55f));

    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t rcol = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);
            float fl = e.pad_flash(pad);

            uint32_t bg = scale_col(rcol, (pad < 8 ? 0.24f : 0.14f) + fl * 0.72f);
            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, fl > 0.2f ? rgb32(255, 255, 255) : scale_col(rcol, 0.75f));

            // Piano finger code in top-left (L2, L1, R1, R2...)
            c.draw_text(px + 3, py + 3, e.physical_pad_finger(pad), rgb32(255, 255, 255), 1);
            // Short sound name on bottom
            c.draw_text(px + 3, py + 21, e.physical_pad_label(pad), kColText, 1, 4);
        }
    }

    // Right: Clean Top-Down 2-Hand POV Capsule Diagram (5 4 3 2 1 | 1 2 3 4 5)
    const int rx = 166, ry = 28, rw = 146, rh = 152;
    c.fill_rect(rx, ry, rw, rh, kColPanel);
    c.draw_rect(rx, ry, rw, rh, kColBorder);
    c.draw_text_center(rx + rw / 2, ry + 6, "2-HAND POV FINGERS", kColText, 1);

    // Draw Left Hand (indices 0..4: L5..L1) and Right Hand (5..9: R1..R5)
    static const int kFx[10] = {174, 187, 200, 213, 226, 244, 257, 270, 283, 296};
    static const int kFy[10] = { 76,  64,  58,  64,  92,  92,  64,  58,  64,  76};
    static const int kFh[10] = { 34,  44,  50,  44,  28,  28,  44,  50,  44,  34};
    static const char* kFnum[10] = {"5","4","3","2","1","1","2","3","4","5"};

    // Palms
    c.fill_rect(176, 114, 52, 26, rgb32(26, 36, 52));
    c.draw_rect(176, 114, 52, 26, scale_col(kColCyan, 0.6f));
    c.draw_text_center(202, 123, "LEFT", kColCyan, 1);

    c.fill_rect(248, 114, 52, 26, rgb32(36, 32, 24));
    c.draw_rect(248, 114, 52, 26, scale_col(kColAmber, 0.6f));
    c.draw_text_center(274, 123, "RIGHT", kColAmber, 1);

    for (int f = 0; f < 10; ++f) {
        float anim = e.finger_anim(f);
        int dip = static_cast<int>(anim * 4.0f); // 3-4 px downward tap dip!
        int x = kFx[f];
        int y = kFy[f] + dip;
        int h = kFh[f];
        uint32_t base = (f < 5) ? kColCyan : kColAmber;
        uint32_t fill = (anim > 0.1f) ? rgb32(255, 255, 255) : scale_col(base, 0.35f);

        if (anim > 0.1f) {
            // Glowing contact halo around tapping fingertip!
            c.draw_rect(x - 2, y - 2, 14, 14, base);
        }
        c.fill_rect(x, y, 10, h, fill);
        c.draw_rect(x, y, 10, h, base);
        c.draw_text_center(x + 5, y + 3, kFnum[f], (anim > 0.1f) ? rgb32(10, 14, 20) : kColText, 1);
    }

    c.draw_text_center(rx + rw / 2, 148, "PIANO: 1=THUMB 5=PINKY", kColDim, 1);
    c.draw_text_center(rx + rw / 2, 162, e.lab_warmup_active() ? "WARMUP DRILL: 74 BPM" : "TAP ANY PAD TO SEE FINGER",
                       e.lab_warmup_active() ? kColGreen : kColCyan, 1);

    // Bottom guidance strip
    c.fill_rect(8, 188, 304, 28, kColPanel);
    c.draw_rect(8, 188, 304, 28, kColBorder);
    c.draw_text_center(160, 193, "SUGGESTED STANCE (NOT RIGID): REST THUMBS (1) ON P2/P3", kColText, 1);
    c.draw_text_center(160, 205, "INDEX (2) ON P1/P4 -> PRESS B3 FOR LIVE WARMUP DRILL!", kColDim, 1);

    c.draw_softkeys("B1:HUB", "B2:LAYOUT", e.lab_warmup_active() ? "B3:STOP DRILL" : "B3:WARMUP");
}

void draw_lesson_intro(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    uint16_t mask = (l.mode == LessonMode::EarEcho) ? 0x000Fu : e.lesson_physical_mask(l);

    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text(8, 7, l.title, kColCyan, 1);
    char bpmbuf[24];
    fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
    str_append(bpmbuf, sizeof(bpmbuf), " BPM ");
    str_append(bpmbuf, sizeof(bpmbuf), e.layout_name());
    c.draw_text_right(312, 7, bpmbuf, kColAmber, 1);

    c.draw_text(10, 27, "TAP PADS  (1=THUMB 5=PINKY)", kColDim, 1);
    const int gx0 = 12, gy0 = 40, cell = 32, gap = 4;
    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        uint32_t rcol = to_col(kRowColors[row]);
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);
            bool used = (mask & (1u << pad)) != 0;
            float fl = e.pad_flash(pad);

            uint32_t bg = used ? scale_col(rcol, 0.28f + fl * 0.65f) : rgb32(15, 18, 26);
            uint32_t br = used ? rcol : rgb32(34, 42, 56);
            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, br);

            char pnum[6];
            fmt_int(pnum, sizeof(pnum), pad + 1);
            c.draw_text(px + 3, py + 3, pnum, used ? kColDim : rgb32(48, 56, 70), 1);
            if (used) {
                c.draw_text_center(px + cell / 2, py + 18, e.physical_pad_finger(pad), rgb32(255, 255, 255), 1);
            }
        }
    }

    const int rx = 166, rw = 146;
    c.fill_rect(rx, 40, rw, 144, kColPanel);
    c.draw_rect(rx, 40, rw, 144, kColBorder);

    if (l.mode == LessonMode::LayerBuilder) {
        // Pre-start Strict / Free configuration explanation screen!
        c.draw_text(rx + 6, 46, "BEAT BUILDER CONFIG:", kColAmber, 1);
        bool st = e.builder_strict_default();
        c.fill_rect(rx + 6, 60, rw - 12, 36, st ? scale_col(kColCyan, 0.22f) : rgb32(14, 18, 28));
        c.draw_rect(rx + 6, 60, rw - 12, 36, st ? kColCyan : kColBorder);
        c.draw_text(rx + 10, 64, "STRICT (RECIPE)", st ? kColCyan : kColDim, 1);
        c.draw_text_wrapped(rx + 10, 76, 20, 2, "Fill dotted classic beats. 1-step snap helps!", kColText);

        c.fill_rect(rx + 6, 102, rw - 12, 36, !st ? scale_col(kColGreen, 0.22f) : rgb32(14, 18, 28));
        c.draw_rect(rx + 6, 102, rw - 12, 36, !st ? kColGreen : kColBorder);
        c.draw_text(rx + 10, 106, "FREE (OPEN JAM)", !st ? kColGreen : kColDim, 1);
        c.draw_text_wrapped(rx + 10, 118, 20, 2, "Optional hints. Record any beat + Mute Jam!", kColText);

        c.draw_text(rx + 6, 146, l.sample_first ? "ORDER: CHORDS FIRST" : "ORDER: DRUMS FIRST", kColGold, 1);
        char spbuf[26] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
        c.draw_text(rx + 6, 162, spbuf, kColDim, 1);
    } else if (l.mode == LessonMode::EarEcho) {
        c.draw_text(rx + 6, 46, "EAR DETECTIVE RULES:", kColAmber, 1);
        c.draw_text_wrapped(rx + 6, 60, 22, 2, "1. Mystery beat loops. Tap pads on top freely!", kColText);
        c.draw_text_wrapped(rx + 6, 86, 22, 2, "2. Press B2 HINT if stuck (Pads -> LED -> Grid).", kColCyan);
        c.draw_text_wrapped(rx + 6, 114, 22, 2, "3. Press B3 MY TURN for 4-beat count-in & grade!", kColGreen);
        char spbuf[26] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
        c.draw_text(rx + 6, 162, spbuf, kColDim, 1);
    } else {
        c.draw_text(rx + 6, 46, "PADS & FINGERS:", kColAmber, 1);
        int ly = 60;
        for (int p = 0; p < kNumPads && ly < 140; ++p) {
            if (!(mask & (1u << p))) continue;
            uint32_t rcol = to_col(kRowColors[pad_row(p)]);
            c.fill_rect(rx + 6, ly, 7, 7, rcol);
            char line[30] = "P";
            str_append_int(line, sizeof(line), p + 1);
            str_append(line, sizeof(line), " ");
            str_append(line, sizeof(line), e.physical_pad_finger(p));
            str_append(line, sizeof(line), " ");
            str_append(line, sizeof(line), e.physical_pad_label(p));
            c.draw_text(rx + 16, ly, line, kColText, 1, 20);
            ly += 12;
        }
        c.fill_rect(rx + 6, 144, rw - 12, 1, kColBorder);
        c.draw_text(rx + 6, 150, e.is_watch_mode() ? "MODE: WATCH DEMO" : "MODE: PLAY (YOU!)",
                    e.is_watch_mode() ? kColAmber : kColGreen, 1);
        char spbuf[26] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
        c.draw_text(rx + 6, 164, spbuf, kColDim, 1);
    }

    c.fill_rect(10, 192, 300, 24, kColPanel);
    c.draw_rect(10, 192, 300, 24, kColBorder);
    c.draw_text(16, 200, l.tip, kColText, 1, 48);

    const char* b2 = "B2:LAYOUT";
    if (l.mode == LessonMode::BeatHighway) b2 = e.is_watch_mode() ? "B2:PLAY MODE" : "B2:WATCH DEMO";
    else if (l.mode == LessonMode::LayerBuilder) b2 = e.builder_strict_default() ? "B2:STRICT" : "B2:FREE";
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

        // Pad badge + L/R hand cue (minimal, non-cluttered)
        c.fill_rect(nx + 9, ny + 4, nw - 18, 9, rgb32(10, 14, 22));
        char pbuf[10] = "P";
        str_append_int(pbuf, sizeof(pbuf), dp + 1);
        c.draw_text_center(nx + nw / 2, ny + 5, pbuf, rgb32(255, 255, 255), 1);

        // Tiny L/R edge pip (Cyan left hand, Amber right hand)
        bool is_left = (e.physical_pad_finger_idx(dp) < 5);
        c.fill_rect(is_left ? (nx + 2) : (nx + nw - 5), ny + 5, 3, 7, is_left ? kColCyan : kColAmber);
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

void draw_ear_detective(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();
    const EarState& ear = e.ear();

    c.fill_rect(0, 0, kScreenW, 18, rgb32(14, 19, 30));
    c.draw_text(6, 5, l.title, kColCyan, 1, 22);
    c.draw_text_right(240, 5, "EAR DETECTIVE", kColAmber, 1);

    bool listening = (ear.phase == EarPhase::Listen);
    float beat = e.song_beat();
    uint32_t frame_col = listening ? kColAmber : (beat < 0.0f ? kColCyan : kColGreen);

    c.fill_rect(6, 24, 234, 194, kColPanel);
    c.draw_rect(6, 24, 234, 194, frame_col);

    // Hint level & Rank Cap pill
    static const char* kHintTxt[4] = {
        "HINT 0: BLIND (MAX S)",
        "HINT 1: PADS LIT (MAX A)",
        "HINT 2: LED RHYTHM (MAX B)",
        "HINT 3: ANSWER GRID (MAX C)",
    };
    c.fill_rect(14, 30, 218, 14, rgb32(14, 19, 30));
    c.draw_rect(14, 30, 218, 14, kColBorder);
    c.draw_text_center(123, 34, kHintTxt[clampi(ear.hint_level, 0, 3)],
                       ear.hint_level == 0 ? kColGold : kColCyan, 1);

    if (listening) {
        c.draw_text_center(123, 52, "LISTEN & TRY ON TOP!", kColAmber, 1);
        c.draw_text_center(123, 64, "TAP ANY PAD FREELY  |  B3 WHEN READY", kColDim, 1);

        // If Hint == 3, reveal the 2-bar answer step grid right on screen!
        if (ear.hint_level >= 3) {
            int cur_step = (beat >= 0.0f) ? (static_cast<int>(floorf_mq(beat * 4.0f)) % 32) : -1;
            const int gx = 16;
            // Show up to 4 active pads as clean rows
            int rows_drawn = 0;
            uint16_t mask = e.lesson_physical_mask(l);
            for (int p = 0; p < kNumPads && rows_drawn < 4; ++p) {
                if (!(mask & (1u << p))) continue;
                int ry = 82 + rows_drawn * 24;
                uint32_t rcol = to_col(kRowColors[pad_row(p)]);
                char pl[6] = "P";
                str_append_int(pl, sizeof(pl), p + 1);
                c.draw_text(gx, ry + 5, pl, rcol, 1);
                for (int s = 0; s < 32; ++s) {
                    bool hit = false;
                    for (uint16_t i = 0; i < l.note_count; ++i) {
                        int ns = static_cast<int>(floorf_mq(l.notes[i].beat * 4.0f + 0.5f)) % 32;
                        if (ns == s && l.notes[i].display_pad == p) { hit = true; break; }
                    }
                    int sx = gx + 20 + s * 6 + (s / 8) * 2;
                    uint32_t sc = hit ? rcol : ((s % 4 == 0) ? rgb32(34, 44, 62) : rgb32(20, 26, 38));
                    if (s == cur_step) sc = hit ? rgb32(255, 255, 255) : scale_col(kColCyan, 0.5f);
                    c.fill_rect(sx, ry + 2, 4, 14, sc);
                }
                rows_drawn++;
            }
        } else {
            // 8-beat phrase tracker (2 bars x 4 beats)
            int pb = (beat >= 0.0f) ? (static_cast<int>(floorf_mq(beat)) % 8) : -1;
            for (int b = 0; b < 8; ++b) {
                int bx = 18 + b * 27;
                int by = 92;
                bool active = (b == pb);
                c.fill_rect(bx, by, 22, 22, active ? kColAmber : rgb32(22, 28, 42));
                c.draw_rect(bx, by, 22, 22, active ? rgb32(255, 255, 255) : kColBorder);
                char bn[4];
                fmt_int(bn, sizeof(bn), (b % 4) + 1);
                c.draw_text_center(bx + 11, by + 7, bn, active ? rgb32(10, 14, 20) : kColDim, 1);
            }
            if (ear.hint_level == 0) {
                c.draw_text_center(123, 134, "FIND THE SOUNDS BY EAR!", kColText, 1);
                c.draw_text_center(123, 150, "PRESS B2 FOR A HINT ANYTIME", kColDim, 1);
            } else if (ear.hint_level == 1) {
                c.draw_text_center(123, 134, "LIT PADS = SOUNDS IN THIS BEAT", kColCyan, 1);
                c.draw_text_center(123, 150, "PRESS B2 AGAIN TO SEE RHYTHM LEDS", kColDim, 1);
            } else {
                c.draw_text_center(123, 134, "WATCH THE PADS PULSE IN TIME!", kColGreen, 1);
                c.draw_text_center(123, 150, "PRESS B2 AGAIN TO REVEAL ANSWER", kColDim, 1);
            }
        }
    } else {
        // ProveIt phase: 4-beat count-in then 2-bar solo!
        if (beat < 0.0f) {
            c.draw_text_center(123, 64, "GET READY!", kColCyan, 2);
            int cnt = static_cast<int>(floorf_mq(-beat)) + 1;
            char cb[8];
            fmt_int(cb, sizeof(cb), cnt);
            c.draw_text_center(123, 98, cb, rgb32(255, 255, 255), 3);
            c.draw_text_center(123, 146, "DRUMS MUTED - PLAY IT SOLO!", kColAmber, 1);
        } else {
            c.draw_text_center(123, 56, "YOUR TURN!", kColGreen, 2);
            int pb = static_cast<int>(floorf_mq(beat)) % 8;
            for (int b = 0; b < 8; ++b) {
                int bx = 18 + b * 27;
                int by = 92;
                bool active = (b == pb);
                c.fill_rect(bx, by, 22, 22, active ? kColGreen : rgb32(22, 28, 42));
                c.draw_rect(bx, by, 22, 22, active ? rgb32(255, 255, 255) : kColBorder);
                char bn[4];
                fmt_int(bn, sizeof(bn), (b % 4) + 1);
                c.draw_text_center(bx + 11, by + 7, bn, active ? rgb32(10, 14, 20) : kColDim, 1);
            }
            if (st.grade_timer > 0.0f && st.last_grade != HitGrade::None) {
                const char* gt = (st.last_grade == HitGrade::Perfect) ? "PERFECT!" :
                                 (st.last_grade == HitGrade::Good) ? "GOOD!" : "MISS";
                uint32_t gc = (st.last_grade == HitGrade::Perfect) ? kColGreen :
                              (st.last_grade == HitGrade::Good) ? kColAmber : kColRed;
                c.draw_text_center(123, 142, gt, gc, 2);
            } else {
                c.draw_text_center(123, 146, "LOST THE GROOVE? B2 TO RE-LISTEN!", kColDim, 1);
            }
        }
    }

    draw_right_hud(c, e);
    if (listening) {
        c.draw_softkeys("B1:MAP", ear.hint_level < 3 ? "B2:HINT" : "B2:MAX HINT", "B3:MY TURN!");
    } else {
        c.draw_softkeys("B1:MAP", "B2:RE-LISTEN", "B3:RESTART");
    }
}

void draw_layer_builder(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const LayerSeqState& seq = e.seq();

    c.fill_rect(0, 0, kScreenW, 18, rgb32(14, 19, 30));
    c.draw_text(6, 5, l.title, kColCyan, 1, 20);
    if (seq.phase == BuilderPhase::MuteJam) {
        c.draw_text_right(312, 5, "LIVE MUTE JAM!", kColGreen, 1);
    } else {
        char lhdr[28];
        str_copy(lhdr, sizeof(lhdr), seq.strict_mode ? "STRICT " : "FREE ");
        str_append(lhdr, sizeof(lhdr), "L");
        str_append_int(lhdr, sizeof(lhdr), seq.active_layer + 1);
        str_append(lhdr, sizeof(lhdr), "/4");
        c.draw_text_right(312, 5, lhdr, seq.strict_mode ? kColCyan : kColGreen, 1);
    }

    // Active prompt or toast feedback banner
    uint32_t banner_col = (seq.phase == BuilderPhase::MuteJam) ? kColGreen : to_col(kRowColors[seq.active_layer]);
    c.fill_rect(6, 22, 308, 20, kColPanelHi);
    c.draw_rect(6, 22, 308, 20, banner_col);
    if (seq.feedback_timer > 0.0f && seq.feedback_msg[0]) {
        c.draw_text_center(160, 28, seq.feedback_msg, kColGold, 1);
    } else if (seq.phase == BuilderPhase::MuteJam) {
        c.draw_text_center(160, 28, "TAP P9-P12 TO MUTE/UNMUTE LAYERS! OTHER PADS LIVE!", kColGreen, 1);
    } else {
        c.draw_text_center(160, 28, Engine::builder_layer_prompt(l.sample_first, seq.active_layer), kColText, 1);
    }

    int cur_step = (e.song_beat() >= 0.0f) ? (static_cast<int>(floorf_mq(e.song_beat() * 4.0f)) % kSeqSteps) : -1;
    const int gx0 = 76;
    const int step_w = 7;

    for (int ly = 0; ly < kSeqLayers; ++ly) {
        int ry = 48 + ly * 35;
        bool active = (seq.phase == BuilderPhase::Recording && ly == seq.active_layer);
        bool muted = seq.layer_muted[ly];
        uint32_t rcol = to_col(kRowColors[ly]);

        c.fill_rect(6, ry, 308, 30, active ? rgb32(22, 30, 46) : kColPanel);
        c.draw_rect(6, ry, 308, 30, active ? rcol : (muted ? rgb32(46, 30, 36) : kColBorder));
        c.draw_text(10, ry + 5, Engine::builder_layer_name(l.sample_first, ly),
                    muted ? kColRed : (active ? rcol : kColDim), 1, 10);

        if (seq.phase == BuilderPhase::MuteJam) {
            char mlbl[14] = "P";
            str_append_int(mlbl, sizeof(mlbl), 9 + ly);
            str_append(mlbl, sizeof(mlbl), muted ? " MUTED" : " ON");
            c.draw_text(10, ry + 17, mlbl, muted ? kColRed : kColGreen, 1);
        } else {
            char hcnt[12];
            fmt_int(hcnt, sizeof(hcnt), seq.layer_hits[ly]);
            str_append(hcnt, sizeof(hcnt), " HIT");
            c.draw_text(10, ry + 17, hcnt, seq.layer_hits[ly] > 0 ? kColGreen : kColDim, 1);
        }

        for (int s = 0; s < kSeqSteps; ++s) {
            int sx = gx0 + s * step_w + (s / 4) * 2;
            bool has_note = (seq.steps[ly][s] != 0);
            bool is_target = (seq.target_mask[ly][s] != 0);
            bool is_head = (s == cur_step);

            uint32_t bg = (s % 4 == 0) ? rgb32(30, 38, 54) : rgb32(18, 23, 34);
            if (is_head) bg = scale_col(kColCyan, 0.45f);
            c.fill_rect(sx, ry + 5, 5, 20, bg);

            if (has_note) {
                uint32_t nc = muted ? scale_col(rcol, 0.25f) : (is_head ? rgb32(255, 255, 255) : rcol);
                c.fill_rect(sx, ry + 5, 5, 20, nc);
                // Mark off-recipe extra hits in Strict mode with tiny bottom amber dot
                if (seq.strict_mode && !is_target) {
                    c.fill_rect(sx + 1, ry + 22, 3, 2, kColRed);
                }
            } else if (is_target) {
                // Hollow dotted target pin so user sees classic recipe spots clearly!
                uint32_t tc = active ? rgb32(220, 232, 250) : scale_col(rcol, 0.45f);
                c.draw_rect(sx, ry + 5, 5, 20, tc);
                c.fill_rect(sx + 2, ry + 13, 1, 4, tc);
            }
        }
    }

    // Bottom info / MuteJam strip
    c.fill_rect(6, 192, 308, 24, kColPanel);
    c.draw_rect(6, 192, 308, 24, kColBorder);
    if (seq.phase == BuilderPhase::MuteJam) {
        c.draw_text_center(160, 200, "[P9:L1]  [P10:L2]  [P11:L3]  [P12:L4]  TOGGLE MUTE", kColText, 1);
        c.draw_softkeys("B1:EDIT LYR", "B2:ALL ON", "B3:FINISH!");
    } else {
        c.draw_text_center(160, 200, "DOTTED = RECIPE  |  B2 TAP:UNDO  HOLD:CLEAR  |  K2:BASS", kColDim, 1);
        const char* b3 = (seq.active_layer + 1 < kSeqLayers) ? "B3:NEXT LYR" : "B3:MUTE JAM!";
        c.draw_softkeys("B1:MAP", "B2:UNDO/CLR", b3);
    }
}

void draw_results(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();
    Rank r = e.current_run_rank();
    uint8_t acc = e.current_run_accuracy();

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
        c.draw_text_center(160, 190, "NEXT CHALLENGE UNLOCKED! PRESS B3", kColGreen, 1);
    } else if (st.new_best) {
        c.draw_text_center(160, 190, "NEW PERSONAL BEST SAVED!", kColGold, 1);
    } else {
        c.draw_text_center(160, 190, "TRY FEWER HINTS OR POSTURE LAB!", kColDim, 1);
    }

    const char* b2 = (l.mode == LessonMode::EarEcho) ? "B2:LISTEN" : "B2:RETRY";
    c.draw_softkeys("B1:LIST", b2, "B3:NEXT");
}

void draw_help(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 22, rgb32(14, 20, 32));
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 7, "MPC QUEST v0.3 GUIDE", kColCyan, 1);

    char lline[48] = "PAD LAYOUT: ";
    str_append(lline, sizeof(lline), e.layout_name());
    str_append(lline, sizeof(lline), "  (1=THUMB 5=PINKY)");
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
    c.draw_text(12, 146, "K2 KNOB     : BACKING RHODES & BASS VOL", kColGreen, 1);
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
        case Screen::Boot:
            draw_boot_screen(c, engine);
            break;
        case Screen::ModeSelect:
            draw_mode_select(c, engine);
            break;
        case Screen::CampaignMap:
            draw_campaign_map(c, engine);
            break;
        case Screen::LessonIntro:
            draw_lesson_intro(c, engine);
            break;
        case Screen::PostureLab:
            draw_posture_lab(c, engine);
            break;
        case Screen::Playing: {
            LessonMode m = engine.cartridge().lessons[engine.selected_lesson()].mode;
            if (m == LessonMode::EarEcho) draw_ear_detective(c, engine);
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

    // Stateless cyberpunk slice-tear transition overlay (2-3 frames, zero input block!)
    if (engine.screen() != Screen::Boot && engine.transition_timer() > 0.0f) {
        c.apply_hacker_glitch(engine.transition_timer());
    }
}

} // namespace mq
