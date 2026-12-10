// SPDX-License-Identifier: MIT
#include "renderer.h"
#include "engine.h"
#include "font.h"
#include "lotus_sprite.h"
#include "math_util.h"

namespace mq {

namespace {

struct ThemePalette {
    uint32_t bg;
    uint32_t header;
    uint32_t panel;
    uint32_t panel_hi;
    uint32_t inset;
    uint32_t border;
    uint32_t text;
    uint32_t dim;
    uint32_t green;
    uint32_t amber;
    uint32_t red;
    uint32_t crimson;
    uint32_t gold;
    uint32_t cyan;
    bool is_light;
};

constexpr ThemePalette kThemes[static_cast<int>(UiTheme::Count)] = {
    // 0: NIGHT DECK (Default — crisp obsidian + electric cyan + warm gold)
    {
        rgb32(10, 14, 22),   // bg
        rgb32(15, 21, 34),   // header
        rgb32(18, 25, 38),   // panel
        rgb32(28, 38, 58),   // panel_hi
        rgb32(13, 18, 28),   // inset
        rgb32(52, 66, 94),   // border
        rgb32(242, 246, 252),// text
        rgb32(142, 158, 184),// dim
        rgb32(48, 232, 124), // green
        rgb32(255, 186, 42), // amber
        rgb32(255, 78, 96),  // red
        rgb32(236, 42, 78),  // crimson
        rgb32(255, 214, 68), // gold
        rgb32(20, 228, 255), // cyan
        false
    },
    // 1: MPC CLASSIC (Akai charcoal + crimson + vintage amber + warm cream)
    {
        rgb32(19, 17, 17),   // bg
        rgb32(30, 24, 24),   // header
        rgb32(32, 28, 28),   // panel
        rgb32(48, 40, 40),   // panel_hi
        rgb32(22, 19, 19),   // inset
        rgb32(84, 70, 68),   // border
        rgb32(246, 240, 230),// text
        rgb32(168, 154, 144),// dim
        rgb32(86, 224, 128), // green
        rgb32(255, 176, 36), // amber
        rgb32(244, 68, 62),  // red
        rgb32(232, 36, 48),  // crimson
        rgb32(255, 206, 72), // gold
        rgb32(255, 96, 72),  // cyan (primary Akai red-coral accent)
        false
    },
    // 2: STUDIO DAY (High-contrast daylight alabaster + cobalt + emerald)
    {
        rgb32(234, 239, 246),// bg
        rgb32(218, 226, 238),// header
        rgb32(250, 252, 255),// panel
        rgb32(226, 238, 252),// panel_hi
        rgb32(222, 229, 240),// inset
        rgb32(156, 172, 196),// border
        rgb32(18, 24, 38),   // text
        rgb32(84, 98, 122),  // dim
        rgb32(12, 148, 82),  // green
        rgb32(198, 108, 0),  // amber
        rgb32(210, 32, 54),  // red
        rgb32(196, 24, 58),  // crimson
        rgb32(184, 118, 0),  // gold
        rgb32(0, 116, 196),  // cyan (deep cobalt for daylight contrast)
        true
    },
    // 3: VINTAGE LCD (Classic MPC3000 / SP backlit sage-green monochrome LCD)
    {
        rgb32(152, 176, 138),// bg
        rgb32(130, 156, 116),// header
        rgb32(142, 166, 128),// panel
        rgb32(120, 146, 106),// panel_hi
        rgb32(132, 158, 118),// inset
        rgb32(46, 70, 40),   // border
        rgb32(18, 34, 16),   // text
        rgb32(48, 72, 42),   // dim
        rgb32(16, 62, 24),   // green
        rgb32(72, 54, 12),   // amber
        rgb32(116, 22, 22),  // red
        rgb32(104, 18, 26),  // crimson
        rgb32(58, 52, 12),   // gold
        rgb32(16, 48, 36),   // cyan (dark forest ink)
        true
    },
    // 4: SYNTHWAVE (Deep ultraviolet + hot magenta + electric aqua)
    {
        rgb32(16, 9, 30),    // bg
        rgb32(26, 14, 48),   // header
        rgb32(28, 16, 52),   // panel
        rgb32(46, 24, 82),   // panel_hi
        rgb32(20, 11, 38),   // inset
        rgb32(94, 54, 142),  // border
        rgb32(248, 238, 255),// text
        rgb32(168, 138, 206),// dim
        rgb32(52, 245, 168), // green
        rgb32(255, 180, 62), // amber
        rgb32(255, 68, 126), // red
        rgb32(244, 52, 156), // crimson
        rgb32(255, 214, 78), // gold
        rgb32(46, 232, 255), // cyan
        false
    },
    // 5: HIGH CONTRAST (Pure OLED black + crisp white + vivid yellow/green)
    {
        rgb32(0, 0, 0),      // bg
        rgb32(10, 12, 16),   // header
        rgb32(14, 16, 22),   // panel
        rgb32(28, 32, 44),   // panel_hi
        rgb32(8, 10, 14),    // inset
        rgb32(124, 134, 156),// border
        rgb32(255, 255, 255),// text
        rgb32(184, 194, 212),// dim
        rgb32(0, 245, 120),  // green
        rgb32(255, 210, 0),  // amber
        rgb32(255, 58, 58),  // red
        rgb32(255, 42, 85),  // crimson
        rgb32(255, 232, 40), // gold
        rgb32(255, 224, 0),  // cyan (vivid high-contrast yellow)
        false
    },
};

ThemePalette g_theme = kThemes[0];
UiFont g_font = UiFont::ModernSans;

#define kColBg      (g_theme.bg)
#define kColHeader  (g_theme.header)
#define kColPanel   (g_theme.panel)
#define kColPanelHi (g_theme.panel_hi)
#define kColInset   (g_theme.inset)
#define kColBorder  (g_theme.border)
#define kColText    (g_theme.text)
#define kColDim     (g_theme.dim)
#define kColGreen   (g_theme.green)
#define kColAmber   (g_theme.amber)
#define kColRed     (g_theme.red)
#define kColCrimson (g_theme.crimson)
#define kColGold    (g_theme.gold)
#define kColCyan    (g_theme.cyan)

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
        if (g_font == UiFont::RetroPixel && !g_theme.is_light && scale == 1) {
            uint32_t shad = rgb32(4, 6, 10);
            for (int gx = 0; gx < 5; ++gx) {
                uint8_t bits = glyph[gx];
                for (int gy = 0; gy < 7; ++gy) {
                    if (bits & (1u << gy)) put_pixel(x + gx + 1, y + gy + 1, shad);
                }
            }
        }
        for (int gx = 0; gx < 5; ++gx) {
            uint8_t bits = glyph[gx];
            for (int gy = 0; gy < 7; ++gy) {
                if (bits & (1u << gy)) {
                    if (scale == 1) {
                        put_pixel(x + gx, y + gy, col);
                        if (g_font == UiFont::BoldDisplay) {
                            // Thicken horizontal strokes cleanly inside the 6px cell
                            put_pixel(x + gx + 1, y + gy, col);
                        }
                    } else {
                        fill_rect(x + gx * scale, y + gy * scale, scale, scale, col);
                        if (g_font == UiFont::BoldDisplay) {
                            fill_rect(x + gx * scale + 1, y + gy * scale, scale, scale, col);
                        }
                    }
                } else if (g_font == UiFont::ModernSans && scale == 1) {
                    // Subtle inside-corner smoothing for sleek modern sans feel at 320x240
                    bool l = (gx > 0) && ((glyph[gx - 1] & (1u << gy)) != 0);
                    bool r = (gx < 4) && ((glyph[gx + 1] & (1u << gy)) != 0);
                    bool u = (gy > 0) && ((bits & (1u << (gy - 1))) != 0);
                    bool d = (gy < 6) && ((bits & (1u << (gy + 1))) != 0);
                    if ((l && u && !(r && d)) || (r && u && !(l && d)) ||
                        (l && d && !(r && u)) || (r && d && !(l && u))) {
                        int px = x + gx, py = y + gy;
                        if (px >= 0 && px < kScreenW && py >= 0 && py < kScreenH) {
                            fb_[py * kScreenW + px] = blend_pixel(fb_[py * kScreenW + px], col, 74);
                        }
                    }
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
        fill_rect(0, 224, kScreenW, 16, kColHeader);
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
        case ChallengeHub::ShortcutDojo: return "SHORTCUT DOJO";
        case ChallengeHub::KnobLab: return "KNOB & FX LAB";
        case ChallengeHub::ChopLab: return "CHOP LAB";
        case ChallengeHub::ScaleLab: return "16-LEVELS SCALE LAB";
        default: return "MPC QUEST";
    }
}

void draw_toast_banner(Canvas& c, const Engine& e) {
    if (e.toast_timer() <= 0.0f) return;
    uint32_t acc = e.toast_is_error() ? kColRed : kColGreen;
    c.fill_rect(8, 178, 304, 34, kColPanelHi);
    c.draw_rect(8, 178, 304, 34, acc);
    c.fill_rect(8, 178, 3, 34, acc);
    c.draw_text(17, 183, e.toast_line1(), acc, 1, 48);
    c.draw_text(17, 197, e.toast_line2(), kColText, 1, 48);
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
    c.draw_text_center(160, 144, "MPC QUEST OS  v0.7.0", kColText, 1);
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

// Live animated miniature challenge layout preview for Cover Flow Mode Picker
void draw_mode_preview(Canvas& c, int mode_idx, int x, int y, int w, int h, float t, bool is_hero) {
    bool is_vintage = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
    auto col_tone = [&](uint32_t raw) -> uint32_t {
        if (!is_hero) return scale_col(is_vintage ? kColDim : raw, 0.55f);
        if (is_vintage) return kColText;
        return g_theme.is_light ? scale_col(raw, 0.65f) : raw;
    };

    c.fill_rect(x, y, w, h, kColInset);

    switch (mode_idx) {
        case 0: { // BEAT HIGHWAY: 4 scrolling colored vertical lanes + hit bar
            int hw_w = is_hero ? (w - 26) : w;
            int lw = (hw_w - 6) / 4;
            int hit_y = y + h - 12;
            for (int lane = 0; lane < 4; ++lane) {
                int lx = x + 3 + lane * lw;
                c.fill_rect(lx + 1, y + 2, lw - 2, h - 4, kColPanel);
                uint32_t rc = col_tone(to_col(kRowColors[lane]));
                // Falling note blocks (animated scroll)
                for (int k = 0; k < 2; ++k) {
                    float phase = t * 0.72f + lane * 0.31f + k * 0.52f;
                    phase = phase - floorf_mq(phase);
                    int ny = y + 3 + static_cast<int>(phase * static_cast<float>(hit_y - y - 10));
                    int nh = is_hero ? 7 : 5;
                    c.fill_rect(lx + 3, ny, lw - 6, nh, rc);
                    if (is_hero) c.fill_rect(lx + 4, ny + 1, lw - 8, 1, kColText);
                }
                // Hit receptor
                c.draw_rect(lx + 2, hit_y - 3, lw - 4, 6, rc);
            }
            c.fill_rect(x + 2, hit_y, hw_w - 4, 1, kColText);
            if (is_hero) {
                int hx = x + hw_w + 3;
                c.fill_rect(hx, y + 4, 18, 4, kColGold);
                c.fill_rect(hx, y + 12, 14, 3, kColCyan);
                c.fill_rect(hx, y + 22, 16, 3, kColGreen);
                c.fill_rect(hx, y + 34, 12, 3, kColAmber);
                for (int r = 0; r < 4; ++r) {
                    c.fill_rect(hx + (r & 1) * 9, y + 48 + (r >> 1) * 9, 6, 6, col_tone(to_col(kRowColors[r])));
                }
            }
            break;
        }
        case 1: { // EAR DETECTIVE: pulsing sound waves + 4-step Hint Ladder + "?" mystery boxes
            uint32_t amb = col_tone(to_col(kHubColors[1]));
            int bars = is_hero ? 14 : 7;
            int bw = (w - 10) / bars;
            int cy = y + h / 2 - (is_hero ? 8 : 4);
            for (int b = 0; b < bars; ++b) {
                float wave = 0.25f + 0.75f * fabsf_mq(sinf_mq(t * 4.5f + b * 0.65f));
                int bh = clampi(static_cast<int>(wave * (is_hero ? 24.0f : 14.0f)), 3, 24);
                c.fill_rect(x + 5 + b * bw, cy - bh / 2, bw - 2, bh, (b % 3 == 0) ? amb : col_tone(kColCyan));
            }
            if (is_hero) {
                for (int q = 0; q < 4; ++q) {
                    int qx = x + 12 + q * 30;
                    int qy = y + h - 24;
                    bool lit = (static_cast<int>(t * 2.5f) % 4) == q;
                    c.fill_rect(qx, qy, 24, 16, lit ? kColPanelHi : kColPanel);
                    c.draw_rect(qx, qy, 24, 16, lit ? amb : kColBorder);
                    c.draw_text_center(qx + 12, qy + 5, "?", lit ? amb : kColDim, 1);
                }
            }
            break;
        }
        case 2: { // BEAT BUILDER: 4 color-locked sequencer rows + live sweeping playhead
            int steps = is_hero ? 16 : 8;
            int row_h = (h - 10) / 4;
            int gx = is_hero ? (x + 22) : (x + 4);
            int sw = (w - (gx - x) - 4) / steps;
            int head = static_cast<int>(t * 6.0f) % steps;
            static const uint16_t kPat[4] = {0x1141u, 0x1010u, 0xAAAAu, 0x0101u};
            for (int r = 0; r < 4; ++r) {
                int ry = y + 5 + r * row_h;
                uint32_t rc = col_tone(to_col(kInstrumentColors[r]));
                if (is_hero) {
                    c.fill_rect(x + 3, ry + 2, 15, row_h - 4, kColPanel);
                    c.draw_rect(x + 3, ry + 2, 15, row_h - 4, rc);
                }
                for (int s = 0; s < steps; ++s) {
                    int sx = gx + s * sw;
                    bool on = ((kPat[r] >> (s & 15)) & 1u) != 0;
                    bool is_h = (s == head);
                    c.fill_rect(sx, ry + 2, (sw > 2) ? (sw - 1) : 1, row_h - 4,
                                on ? (is_h ? kColText : rc) : (is_h ? kColPanelHi : kColPanel));
                }
            }
            break;
        }
        case 3: { // POSTURE & LAYOUT LAB: mini 4x4 pad grid + 2-hand POV finger capsules
            int cell = is_hero ? 12 : 8;
            int gap = 2;
            int gx0 = x + (is_hero ? 6 : (w - (cell * 4 + gap * 3)) / 2);
            int gy0 = y + (h - (cell * 4 + gap * 3)) / 2;
            int active_p = static_cast<int>(t * 3.0f) % 4;
            for (int row = 0; row < 4; ++row) {
                int dr = 3 - row;
                uint32_t rc = col_tone(to_col(kRowColors[row]));
                for (int col = 0; col < 4; ++col) {
                    int px = gx0 + col * (cell + gap);
                    int py = gy0 + dr * (cell + gap);
                    bool hit = (row == 0 && col == active_p);
                    c.fill_rect(px, py, cell, cell, hit ? kColText : scale_col(rc, is_hero ? 0.55f : 0.45f));
                    c.draw_rect(px, py, cell, cell, rc);
                }
            }
            if (is_hero) {
                int fx0 = x + 68;
                static const int kFh[8] = {18, 24, 28, 16, 16, 28, 24, 18};
                for (int f = 0; f < 8; ++f) {
                    int fx = fx0 + f * 8 + (f >= 4 ? 4 : 0);
                    int dip = ((f == 2 && active_p == 1) || (f == 3 && active_p == 0) ||
                               (f == 5 && active_p == 2) || (f == 6 && active_p == 3)) ? 4 : 0;
                    uint32_t fc = (f < 4) ? col_tone(kColCyan) : col_tone(kColAmber);
                    c.fill_rect(fx, y + 12 + (28 - kFh[f]) + dip, 6, kFh[f], dip ? kColText : kColPanelHi);
                    c.draw_rect(fx, y + 12 + (28 - kFh[f]) + dip, 6, kFh[f], fc);
                }
                c.fill_rect(fx0 + 2, y + 48, 28, 14, kColPanel);
                c.draw_rect(fx0 + 2, y + 48, 28, 14, col_tone(kColCyan));
                c.fill_rect(fx0 + 36, y + 48, 28, 14, kColPanel);
                c.draw_rect(fx0 + 36, y + 48, 28, 14, col_tone(kColAmber));
            }
            break;
        }
        case 4: { // SHORTCUT DOJO: [SHIFT] + [P13] keycaps + timer bar
            uint32_t vio = col_tone(to_col(kHubColors[4]));
            if (is_hero) {
                c.fill_rect(x + 10, y + 14, 48, 24, kColPanelHi);
                c.draw_rect(x + 10, y + 14, 48, 24, kColAmber);
                c.draw_text_center(x + 34, y + 23, "SHIFT", kColAmber, 1);

                c.draw_text_center(x + 68, y + 23, "+", kColText, 1);

                c.fill_rect(x + 78, y + 14, 48, 24, kColPanelHi);
                c.draw_rect(x + 78, y + 14, 48, 24, vio);
                c.draw_text_center(x + 102, y + 23, "P13", vio, 1);

                float rem = 1.0f - (t * 0.35f - floorf_mq(t * 0.35f));
                c.fill_rect(x + 10, y + 48, w - 20, 8, kColPanel);
                c.draw_rect(x + 10, y + 48, w - 20, 8, kColBorder);
                c.fill_rect(x + 12, y + 50, static_cast<int>((w - 24) * rem), 4, rem > 0.35f ? kColGreen : kColRed);
                c.draw_text_center(x + w / 2, y + 63, "TRIM -> TIGHT!", kColGreen, 1);
            } else {
                c.fill_rect(x + 6, y + 12, w - 12, 16, kColPanel);
                c.draw_rect(x + 6, y + 12, w - 12, 16, vio);
                c.draw_text_center(x + w / 2, y + 17, "SHF+P", vio, 1);
                c.fill_rect(x + 8, y + 36, w - 16, 6, kColGreen);
            }
            break;
        }
        case 5: { // KNOB & FX LAB: 3 horizontal K1..K3 meters with gold target zone
            uint32_t teal = col_tone(to_col(kHubColors[5]));
            int rows = 3;
            int rh = (h - 10) / rows;
            for (int k = 0; k < rows; ++k) {
                int ry = y + 5 + k * rh;
                int bx = is_hero ? (x + 26) : (x + 5);
                int bw = w - (bx - x) - 6;
                if (is_hero) {
                    char kl[4] = "K1";
                    kl[1] = static_cast<char>('1' + k);
                    c.draw_text(x + 6, ry + 5, kl, k == 0 ? teal : kColDim, 1);
                }
                c.fill_rect(bx, ry + 5, bw, 8, kColPanel);
                c.draw_rect(bx, ry + 5, bw, 8, kColBorder);
                float val = 0.25f + 0.60f * (0.5f + 0.5f * sinf_mq(t * (1.8f + k * 0.7f) + k * 1.4f));
                c.fill_rect(bx + 1, ry + 6, static_cast<int>((bw - 2) * val), 6, (k == 0) ? teal : col_tone(kColCyan));
                // Gold target zone bracket
                int tx = bx + static_cast<int>(bw * (0.35f + k * 0.2f));
                c.draw_rect(tx, ry + 3, is_hero ? 18 : 10, 12, kColGold);
            }
            break;
        }
        case 6: { // CHOP LAB: zoomed bipolar waveform + slice markers + zero-crossing cursor
            uint32_t coral = col_tone(to_col(kHubColors[6]));
            int cy = y + h / 2;
            c.fill_rect(x + 2, cy, w - 4, 1, kColBorder);
            for (int px = 3; px < w - 3; ++px) {
                float u = static_cast<float>(px) / static_cast<float>(w);
                float env = 0.25f + 0.75f * expf_mq(-fabsf_mq((u - 0.18f) * 8.0f)) +
                            0.70f * expf_mq(-fabsf_mq((u - 0.52f) * 9.0f)) +
                            0.65f * expf_mq(-fabsf_mq((u - 0.80f) * 9.0f));
                if (env > 1.0f) env = 1.0f;
                float osc = sinf_mq(u * 68.0f);
                int amp = clampi(static_cast<int>(env * fabsf_mq(osc) * (h * 0.38f)), 2, h / 2 - 4);
                c.fill_rect(x + px, cy - amp, 1, amp * 2 + 1, (u >= 0.18f && u <= 0.52f) ? col_tone(kColCyan) : kColDim);
            }
            // Slice markers + live green scrub needle
            int m1 = x + static_cast<int>(w * 0.18f);
            int m2 = x + static_cast<int>(w * 0.52f);
            int m3 = x + static_cast<int>(w * 0.80f);
            c.fill_rect(m1, y + 4, 2, h - 8, kColGreen);
            c.fill_rect(m2, y + 4, 1, h - 8, coral);
            c.fill_rect(m3, y + 4, 1, h - 8, coral);
            int ph = m1 + static_cast<int>((t * 1.4f - floorf_mq(t * 1.4f)) * static_cast<float>(m2 - m1));
            c.fill_rect(ph, y + 6, 1, h - 12, kColText);
            if (is_hero) {
                c.fill_rect(m1 - 5, y + 4, 13, 9, kColGreen);
                c.draw_text_center(m1 + 1, y + 5, "1", g_theme.is_light ? kColPanel : kColBg, 1);
                c.fill_rect(m2 - 5, y + 4, 13, 9, coral);
                c.draw_text_center(m2 + 1, y + 5, "2", g_theme.is_light ? kColPanel : kColBg, 1);
            }
            break;
        }
        case 7: { // 16-LEVELS SCALE LAB: mini 4x4 R/5 keyboard + ascending scale stairs
            uint32_t cobalt = col_tone(to_col(kHubColors[7]));
            int cell = is_hero ? 12 : 8;
            int gap = 2;
            int gx0 = x + (is_hero ? 6 : (w - (cell * 4 + gap * 3)) / 2);
            int gy0 = y + (h - (cell * 4 + gap * 3)) / 2;
            int cue_pad = static_cast<int>(t * 2.5f) % 8;
            for (int row = 0; row < 4; ++row) {
                int dr = 3 - row;
                for (int col = 0; col < 4; ++col) {
                    int pad = row * 4 + col;
                    int px = gx0 + col * (cell + gap);
                    int py = gy0 + dr * (cell + gap);
                    bool is_r = (pad == 0 || pad == 7 || pad == 14);
                    bool is_5 = (pad == 4 || pad == 11);
                    bool cue = (pad == cue_pad);
                    uint32_t br = cue ? kColGreen : (is_r ? kColGold : (is_5 ? col_tone(kColCyan) : cobalt));
                    c.fill_rect(px, py, cell, cell, cue ? kColPanelHi : kColPanel);
                    c.draw_rect(px, py, cell, cell, br);
                    if (is_hero && (is_r || is_5)) {
                        c.draw_text_center(px + cell / 2, py + 3, is_r ? "R" : "5", br, 1);
                    }
                }
            }
            if (is_hero) {
                // Ascending pitch steps on right half
                for (int s = 0; s < 6; ++s) {
                    int sx = x + 68 + s * 11;
                    int sh = 10 + s * 7;
                    int sy = y + h - 10 - sh;
                    bool on = (s == (cue_pad % 6));
                    c.fill_rect(sx, sy, 8, sh, on ? kColGreen : (s == 0 ? kColGold : (s == 3 ? col_tone(kColCyan) : cobalt)));
                }
            }
            break;
        }
        default:
            break;
    }
}

void draw_mode_select(Canvas& c, const Engine& e) {
    // Top bar (y=0..19)
    c.fill_rect(0, 0, kScreenW, 20, kColHeader);
    c.fill_rect(0, 19, kScreenW, 1, kColCrimson);
    c.draw_text(6, 6, "MPC QUEST OS", kColCrimson, 1);

    // Center Cartridge pill (x=86..256, y=3, h=14)
    const char* ctitle = e.cartridge().title;
    if ((!ctitle || !ctitle[0]) && e.active_cartridge_index() >= 0) {
        const CartridgeInfo* ci = e.cartridge_info(e.active_cartridge_index());
        if (ci) ctitle = ci->title;
    }
    if (!ctitle || !ctitle[0]) ctitle = "DAY ONE TO PRO";
    char cpill[32] = "CART: ";
    str_append(cpill, sizeof(cpill), ctitle);
    cpill[26] = '\0';
    int pw = clampi(c.text_width(cpill, 1) + 10, 64, 170);
    int px = 171 - pw / 2;
    c.fill_rect(px, 3, pw, 14, kColPanelHi);
    c.draw_rect(px, 3, pw, 14, (e.cartridge_count() > 1) ? kColCyan : kColBorder);
    c.draw_text_center(px + pw / 2, 6, cpill, kColText, 1);

    c.draw_text_right(314, 6, e.layout_name(), kColAmber, 1);

    struct ModePage {
        const char* pad;
        const char* tag;
        const char* title;
        const char* desc;
        uint32_t col;
    };
    const ModePage pages[8] = {
        {"P1", "RHYTHM",    "1. BEAT HIGHWAY",
         "Hit falling color-coded notes on 4 lanes. Builds pocket from Day-1 grooves to Liquid DnB.",
         to_col(kHubColors[0])},
        {"P2", "EAR TRAIN", "2. EAR DETECTIVE",
         "Listen to a looping mystery beat & mimic it by ear. Step up the 4-level Hint Ladder if stuck.",
         to_col(kHubColors[1])},
        {"P3", "STUDIO",    "3. STUDIO LAB (GROOVEBOX)",
         "Build 2/4-bar beats with real MPC Swing, Velocity, Note Repeat, 16-Lvl Bass & live Pad FX!",
         to_col(kHubColors[2])},
        {"P4", "ERGONOMICS","4. POSTURE & LAYOUT LAB",
         "Practice 2-hand piano fingers on a live POV diagram. Compare Standard vs Mirrored pads.",
         to_col(kHubColors[3])},
        {"P5", "WORKFLOW",  "5. SHORTCUT DOJO",
         "Plain-English explanation cards for MPC features plus clean recall drills so you learn the WHY.",
         to_col(kHubColors[4])},
        {"P6", "SOUND FX",  "6. KNOB & FILTER LAB",
         "Explore how LPF, Reso, HPF, Pan & Gate sound live, then match targets by ear with B3 Lock In.",
         to_col(kHubColors[5])},
        {"P7", "SAMPLING",  "7. CHOP LAB",
         "Scrub zoomed waveforms to zero-cross hits, compare clean vs clicky, then flip your chops!",
         to_col(kHubColors[6])},
        {"P8", "MELODY",    "8. 16-LEVELS SCALE LAB",
         "Play pitched bass & melody in key across 16 pads. Anchor Beat 1 roots, phrases & free jam!",
         to_col(kHubColors[7])},
    };

    const int n_modes = 8;
    int sel = clampi(static_cast<int>(e.active_hub()), 0, n_modes - 1);
    int prev_i = (sel + n_modes - 1) % n_modes;
    int next_i = (sel + 1) % n_modes;
    bool is_vintage = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
    auto mode_accent = [&](int idx) -> uint32_t {
        return is_vintage ? kColText : (g_theme.is_light ? scale_col(pages[idx].col, 0.50f) : pages[idx].col);
    };

    // Left peeking neighbor cover (x=6, y=36, w=64, h=76)
    {
        uint32_t pa = mode_accent(prev_i);
        c.fill_rect(6, 36, 64, 76, kColPanel);
        c.draw_rect(6, 36, 64, 76, kColBorder);
        draw_mode_preview(c, prev_i, 9, 39, 58, 56, e.time_sec(), false);
        c.draw_text_center(38, 100, pages[prev_i].pad, scale_col(pa, 0.75f), 1);
        c.draw_text_center(77, 70, "<", kColDim, 1);
    }

    // Right peeking neighbor cover (x=250, y=36, w=64, h=76)
    {
        uint32_t na = mode_accent(next_i);
        c.fill_rect(250, 36, 64, 76, kColPanel);
        c.draw_rect(250, 36, 64, 76, kColBorder);
        draw_mode_preview(c, next_i, 253, 39, 58, 56, e.time_sec(), false);
        c.draw_text_center(282, 100, pages[next_i].pad, scale_col(na, 0.75f), 1);
        c.draw_text_center(242, 70, ">", kColDim, 1);
    }

    // Center Hero Preview Card (x=86, y=24, w=148, h=100)
    uint32_t accent = mode_accent(sel);
    {
        c.fill_rect(86, 24, 148, 100, kColPanelHi);
        c.draw_rect(86, 24, 148, 100, accent);
        float pulse = 0.65f + 0.35f * sinf_mq(e.time_sec() * 6.5f);
        c.draw_rect(85, 23, 150, 102, scale_col(g_theme.is_light ? accent : kColText, pulse));

        // Miniature hero header bar (88, 26, 144, 13)
        c.fill_rect(88, 26, 144, 13, kColHeader);
        c.fill_rect(90, 27, 17, 11, g_theme.is_light ? accent : scale_col(pages[sel].col, 0.38f));
        c.draw_rect(90, 27, 17, 11, accent);
        c.draw_text_center(99, 29, pages[sel].pad, is_vintage ? kColBg : (g_theme.is_light ? kColPanel : kColText), 1);

        c.draw_text_center(160, 29, pages[sel].tag, accent, 1);

        char pg[8];
        fmt_int(pg, sizeof(pg), sel + 1);
        str_append(pg, sizeof(pg), "/8");
        c.draw_text_right(229, 29, pg, kColDim, 1);

        // Live animated challenge layout preview (90, 41, 140, 80)
        draw_mode_preview(c, sel, 90, 41, 140, 80, e.time_sec(), true);
        c.draw_rect(90, 41, 140, 80, kColBorder);
    }

    // 8-Dot Page Indicator centered at y=129
    {
        int x0 = 114;
        for (int i = 0; i < n_modes; ++i) {
            bool act = (i == sel);
            int dx = x0 + i * 12;
            int cnt = (i == static_cast<int>(ChallengeHub::PostureLab))
                ? 1 : e.hub_lesson_count_for(static_cast<ChallengeHub>(i));
            uint32_t dc = act ? accent : (cnt > 0 ? kColDim : kColBorder);
            if (act) {
                c.fill_rect(dx - 2, 128, 10, 5, dc);
            } else {
                c.fill_rect(dx, 129, 5, 4, dc);
            }
        }
    }

    // Full-Width Rich Info Panel (x=8, y=137, w=304, h=82)
    int mode_cnt = (sel == static_cast<int>(ChallengeHub::PostureLab))
        ? 1 : e.hub_lesson_count_for(static_cast<ChallengeHub>(sel));
    int mode_clr = (sel == static_cast<int>(ChallengeHub::PostureLab))
        ? 0 : e.hub_cleared_count_for(static_cast<ChallengeHub>(sel));

    c.fill_rect(8, 137, 304, 82, kColPanel);
    c.draw_rect(8, 137, 304, 82, accent);
    c.fill_rect(8, 137, 3, 82, accent);

    c.draw_text(16, 143, pages[sel].title, accent, 1, 27);

    char stat_buf[24];
    uint32_t stat_col = kColGreen;
    if (sel == static_cast<int>(ChallengeHub::PostureLab)) {
        str_copy(stat_buf, sizeof(stat_buf), "FREE PRACTICE");
        stat_col = kColGreen;
    } else if (mode_cnt > 0) {
        fmt_int(stat_buf, sizeof(stat_buf), mode_cnt);
        str_append(stat_buf, sizeof(stat_buf), mode_cnt == 1 ? " LESSON" : " LESSONS");
        if (mode_clr > 0) {
            str_append(stat_buf, sizeof(stat_buf), " (");
            str_append_int(stat_buf, sizeof(stat_buf), mode_clr);
            str_append(stat_buf, sizeof(stat_buf), " OK)");
        }
        stat_col = (mode_clr >= mode_cnt) ? kColGold : kColCyan;
    } else {
        str_copy(stat_buf, sizeof(stat_buf), "OTHER CART");
        stat_col = kColAmber;
    }
    c.draw_text_right(305, 143, stat_buf, stat_col, 1);

    c.fill_rect(16, 155, 288, 1, kColBorder);
    c.draw_text_wrapped(16, 161, 47, 3, pages[sel].desc, kColText);

    c.draw_text_center(160, 206, "WHEEL/P1-P8: BROWSE | B2: CART | SHF+P16: MENU", kColDim, 1);
    draw_toast_banner(c, e);

    const char* b2lbl = (e.cartridge_count() > 1) ? "B2:NEXT CART" : "B2:SETTINGS";
    const char* b3lbl = (mode_cnt == 0 && e.cartridge_count() > 1) ? "B3:NEXT CART" : "B3:ENTER";
    c.draw_softkeys("B1:SETTINGS", b2lbl, b3lbl);
}

void draw_campaign_map(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();

    c.fill_rect(0, 0, kScreenW, 20, kColHeader);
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
                    const LessonProgress* lp = e.progress_for_lesson(lidx);
                    Rank r = lp ? lp->best_rank : Rank::None;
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
        const LessonProgress* lp = e.progress_for_lesson(sel);
        uint32_t tier_col = to_col(kRowColors[clampi(l.tier - 1, 0, 3)]);

        c.fill_rect(rx + 6, 34, 52, 12, scale_col(tier_col, 0.30f));
        c.draw_rect(rx + 6, 34, 52, 12, tier_col);
        char tbuf[12] = "TIER ";
        str_append_int(tbuf, sizeof(tbuf), l.tier);
        c.draw_text_center(rx + 32, 37, tbuf, tier_col, 1);

        char rbuf[16];
        if (l.mode == LessonMode::ShortcutDojo) {
            fmt_int(rbuf, sizeof(rbuf), l.sub_count);
            str_append(rbuf, sizeof(rbuf), " STEPS");
        } else if (l.mode == LessonMode::KnobLab) {
            fmt_int(rbuf, sizeof(rbuf), l.sub_count);
            str_append(rbuf, sizeof(rbuf), " STAGES");
        } else {
            fmt_int(rbuf, sizeof(rbuf), static_cast<int>(l.bpm + 0.5f));
            str_append(rbuf, sizeof(rbuf), " BPM");
        }
        c.draw_text_right(rx + rw - 6, 37, rbuf, kColText, 1);

        c.draw_text(rx + 6, 52, l.title, kColText, 1, 22);
        c.draw_text_wrapped(rx + 6, 65, 22, 2, l.subtitle, kColDim);
        c.fill_rect(rx + 6, 89, rw - 12, 1, kColBorder);

        if (lp && lp->best_rank != Rank::None) {
            c.draw_text(rx + 6, 92, "BEST RANK:", kColDim, 1);
            c.draw_text(rx + 74, 92, rank_to_str(lp->best_rank), rank_color(lp->best_rank), 1);
            char sbuf[24] = "SCORE: ";
            str_append_uint(sbuf, sizeof(sbuf), lp->best_score);
            c.draw_text(rx + 6, 103, sbuf, kColText, 1);
            char abuf[24] = "ACC:   ";
            str_append_int(abuf, sizeof(abuf), lp->best_accuracy);
            str_append(abuf, sizeof(abuf), "%");
            c.draw_text(rx + 6, 114, abuf, kColGreen, 1);
        } else if (e.is_lesson_unlocked(sel)) {
            c.draw_text(rx + 6, 94, "STATUS: READY", kColCyan, 1);
            char bbuf[24];
            if (l.mode == LessonMode::ShortcutDojo) {
                str_copy(bbuf, sizeof(bbuf), "STEPS: ");
                str_append_int(bbuf, sizeof(bbuf), l.sub_count);
            } else if (l.mode == LessonMode::KnobLab) {
                str_copy(bbuf, sizeof(bbuf), "STAGES: ");
                str_append_int(bbuf, sizeof(bbuf), l.sub_count);
            } else {
                str_copy(bbuf, sizeof(bbuf), "BARS: ");
                str_append_int(bbuf, sizeof(bbuf), l.bars);
            }
            c.draw_text(rx + 6, 107, bbuf, kColDim, 1);
        } else {
            c.draw_text(rx + 6, 94, "LOCKED", kColRed, 1);
            c.draw_text_wrapped(rx + 6, 107, 22, 2, "Clear prev lesson to unlock!", kColDim);
        }

        c.fill_rect(rx + 6, 130, rw - 12, 66, kColInset);
        c.draw_rect(rx + 6, 130, rw - 12, 66, kColBorder);
        c.draw_text(rx + 8, 133, "TIP:", kColAmber, 1);
        c.draw_text_wrapped(rx + 8, 144, 21, 5, l.tip, kColText);
    }

    draw_toast_banner(c, e);
    c.draw_softkeys("B1:HUB", "B2:SETTINGS", "B3:OPEN");
}

void draw_posture_lab(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 20, kColHeader);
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
    c.draw_text_center(rx + rw / 2, 162, e.lab_warmup_active() ? "WARMUP DRILL: 74 BPM" : "TAP PAD TO TEST FINGER",
                       e.lab_warmup_active() ? kColGreen : kColCyan, 1);

    // Bottom guidance strip (w=304 -> max 48 chars)
    c.fill_rect(8, 188, 304, 28, kColPanel);
    c.draw_rect(8, 188, 304, 28, kColBorder);
    const char* stance = (e.layout() == PadLayout::Standard)
        ? "STANCE: L1 THUMB P1, L2 P2, R2/R3 P3/P4"
        : "STANCE: L1/R1 THUMBS P2/P3, L2/R2 P1/P4";
    c.draw_text_center(160, 193, stance, kColText, 1);
    c.draw_text_center(160, 205, "TAP PADS OR B3 FOR 74 BPM WARMUP DRILL", kColDim, 1);

    c.draw_softkeys("B1:HUB", "B2:LAYOUT", e.lab_warmup_active() ? "B3:STOP DRILL" : "B3:WARMUP");
}

void draw_lesson_intro(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];
    uint16_t mask = 0;
    if (l.mode == LessonMode::ShortcutDojo) {
        for (uint16_t i = 0; i < l.sub_count; ++i) {
            uint16_t idx = l.sub_offset + i;
            if (idx < cart.dojo_pool_count && cart.dojo_pool[idx].pad >= 0 && cart.dojo_pool[idx].pad < kNumPads) {
                mask |= static_cast<uint16_t>(1u << cart.dojo_pool[idx].pad);
            }
        }
    } else if (l.mode == LessonMode::KnobLab) {
        mask = 0xFFFFu;
    } else if (l.mode == LessonMode::ChopLab) {
        int sc = 4;
        if (l.sub_offset < cart.chop_pool_count) {
            sc = clampi(cart.chop_pool[l.sub_offset].slice_count, 1, 8);
        }
        mask = static_cast<uint16_t>((1u << sc) - 1u);
    } else if (l.mode == LessonMode::ScaleLab) {
        mask = 0xFFFFu;
    } else {
        mask = e.lesson_physical_mask(l);
    }

    c.fill_rect(0, 0, kScreenW, 22, kColHeader);
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text(8, 7, l.title, kColCyan, 1, 30);
    char bpmbuf[24];
    if (l.mode == LessonMode::ShortcutDojo) {
        fmt_int(bpmbuf, sizeof(bpmbuf), l.sub_count);
        str_append(bpmbuf, sizeof(bpmbuf), " SHORTCUT CARDS");
    } else if (l.mode == LessonMode::KnobLab) {
        fmt_int(bpmbuf, sizeof(bpmbuf), l.sub_count);
        str_append(bpmbuf, sizeof(bpmbuf), (l.sub_count == 1) ? " FX CHALLENGE" : " FX CHALLENGES");
    } else {
        fmt_int(bpmbuf, sizeof(bpmbuf), static_cast<int>(l.bpm + 0.5f));
        str_append(bpmbuf, sizeof(bpmbuf), " BPM ");
        str_append(bpmbuf, sizeof(bpmbuf), e.layout_name());
    }
    c.draw_text_right(312, 7, bpmbuf, kColAmber, 1);

    const char* left_hdr = "TAP PADS (1=THB 5=PNK)";
    if (l.mode == LessonMode::ShortcutDojo) left_hdr = "CARDS IN THIS DECK:";
    else if (l.mode == LessonMode::KnobLab) left_hdr = "FX IN THIS LAB:";
    else if (l.mode == LessonMode::ChopLab) left_hdr = "CHOP SLICE PADS";
    else if (l.mode == LessonMode::ScaleLab) left_hdr = "16-LVL SCALE PADS";
    c.draw_text(10, 27, left_hdr, kColDim, 1);

    if (l.mode == LessonMode::ShortcutDojo) {
        const int lx = 10, ly0 = 40, lw = 148, lh = 144;
        bool is_vint = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
        uint32_t v_acc = is_vint ? kColText : (g_theme.is_light ? scale_col(to_col(kHubColors[4]), 0.50f) : to_col(kHubColors[4]));
        c.fill_rect(lx, ly0, lw, lh, kColPanel);
        c.draw_rect(lx, ly0, lw, lh, kColBorder);

        int shown = (l.sub_count < 4) ? static_cast<int>(l.sub_count) : 4;
        for (int i = 0; i < shown; ++i) {
            uint16_t pidx = static_cast<uint16_t>(l.sub_offset + i);
            if (pidx >= cart.dojo_pool_count) break;
            const ShortcutStep& st = cart.dojo_pool[pidx];
            int ry = ly0 + 6 + i * 33;
            c.fill_rect(lx + 5, ry, lw - 10, 29, kColInset);
            c.draw_rect(lx + 5, ry, lw - 10, 29, kColBorder);
            c.fill_rect(lx + 5, ry, 2, 29, v_acc);

            char ft[26];
            fmt_int(ft, sizeof(ft), i + 1);
            str_append(ft, sizeof(ft), ". ");
            str_append(ft, sizeof(ft), st.feature);
            c.draw_text(lx + 11, ry + 4, ft, kColText, 1, 21);
            c.draw_text(lx + 11, ry + 16, st.hint, v_acc, 1, 21);
        }
    } else if (l.mode == LessonMode::KnobLab) {
        const int lx = 10, ly0 = 40, lw = 148, lh = 144;
        bool is_vint = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
        uint32_t t_acc = is_vint ? kColText : (g_theme.is_light ? scale_col(to_col(kHubColors[5]), 0.48f) : to_col(kHubColors[5]));
        c.fill_rect(lx, ly0, lw, lh, kColPanel);
        c.draw_rect(lx, ly0, lw, lh, kColBorder);

        Knob uk[3] = {Knob::K1, Knob::K2, Knob::K3};
        KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::Resonance, KnobFxParam::HighPass};
        int ucnt = e.knob_lab_unique_fx(l, uk, ufx);
        for (int i = 0; i < ucnt && i < 3; ++i) {
            int ry = ly0 + 6 + i * 36;
            c.fill_rect(lx + 5, ry, lw - 10, 32, kColInset);
            c.draw_rect(lx + 5, ry, lw - 10, 32, kColBorder);
            c.fill_rect(lx + 5, ry, 2, 32, t_acc);

            int kn = static_cast<int>(uk[i]) - static_cast<int>(Knob::K1) + 1;
            char khdr[12] = "KNOB K";
            str_append_int(khdr, sizeof(khdr), kn);
            c.draw_text(lx + 11, ry + 4, khdr, t_acc, 1);
            c.draw_text(lx + 11, ry + 17, Engine::fx_full_name(ufx[i]), kColText, 1, 21);
        }

        bool needs_hp = false;
        for (uint16_t i = 0; i < l.sub_count; ++i) {
            uint16_t idx = l.sub_offset + i;
            if (idx < cart.knob_pool_count && cart.knob_pool[idx].needs_headphones) {
                needs_hp = true;
                break;
            }
        }
        if (needs_hp) {
            c.fill_rect(lx + 6, ly0 + 120, lw - 12, 18, g_theme.is_light ? kColPanelHi : scale_col(kColAmber, 0.22f));
            c.draw_rect(lx + 6, ly0 + 120, lw - 12, 18, kColAmber);
            c.draw_text_center(lx + lw / 2, ly0 + 126, "USE HEADPHONES!", kColAmber, 1);
        } else {
            c.draw_text_center(lx + lw / 2, ly0 + 125, "TAP PADS TO TEST LIVE", kColDim, 1);
        }
    } else {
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

                uint32_t bg = used
                    ? (g_theme.is_light ? kColPanelHi : scale_col(rcol, 0.28f + fl * 0.65f))
                    : kColInset;
                uint32_t br = used ? (g_theme.is_light ? kColText : rcol) : kColBorder;
                c.fill_rect(px, py, cell, cell, bg);
                c.draw_rect(px, py, cell, cell, br);

                char pnum[6];
                fmt_int(pnum, sizeof(pnum), pad + 1);
                c.draw_text(px + 2, py + 3, pnum, used ? kColText : kColDim, 1);
                if (used) {
                    if (l.mode == LessonMode::ChopLab || l.mode == LessonMode::ScaleLab) {
                        c.draw_text_center(px + cell / 2, py + 18, e.physical_pad_finger(pad), kColText, 1);
                    } else {
                        c.draw_text_right(px + cell - 2, py + 3, e.physical_pad_finger(pad), kColAmber, 1);
                        c.draw_text(px + 3, py + 19, e.physical_pad_label(pad), kColText, 1, 4);
                    }
                }
            }
        }
    }

    const int rx = 166, rw = 146;
    c.fill_rect(rx, 40, rw, 144, kColPanel);
    c.draw_rect(rx, 40, rw, 144, kColBorder);

    if (l.mode == LessonMode::LayerBuilder) {
        c.draw_text(rx + 6, 46, "BEAT BUILDER CONFIG:", kColAmber, 1);
        bool st = e.builder_strict_default();
        c.fill_rect(rx + 6, 60, rw - 12, 36, st ? (g_theme.is_light ? kColPanelHi : scale_col(kColCyan, 0.22f)) : kColInset);
        c.draw_rect(rx + 6, 60, rw - 12, 36, st ? kColCyan : kColBorder);
        c.draw_text(rx + 10, 64, "STRICT (RECIPE)", st ? kColCyan : kColDim, 1);
        c.draw_text_wrapped(rx + 10, 76, 20, 2, "Fill dotted beats. 1-step snap helps!", kColText);

        c.fill_rect(rx + 6, 102, rw - 12, 36, !st ? (g_theme.is_light ? kColPanelHi : scale_col(kColGreen, 0.22f)) : kColInset);
        c.draw_rect(rx + 6, 102, rw - 12, 36, !st ? kColGreen : kColBorder);
        c.draw_text(rx + 10, 106, "FREE (OPEN JAM)", !st ? kColGreen : kColDim, 1);
        c.draw_text_wrapped(rx + 10, 118, 20, 2, "Record any beat freely + Mute Jam!", kColText);

        c.draw_text(rx + 6, 146, l.sample_first ? "ORDER: CHORDS FIRST" : "ORDER: DRUMS FIRST", kColGold, 1);
        char spbuf[26] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
        c.draw_text(rx + 6, 162, spbuf, kColDim, 1);
    } else if (l.mode == LessonMode::EarEcho) {
        c.draw_text(rx + 6, 46, "EAR DETECTIVE RULES:", kColAmber, 1);
        c.draw_text_wrapped(rx + 6, 60, 22, 2, "1. Beat loops. Tap pads on top freely!", kColText);
        c.draw_text_wrapped(rx + 6, 86, 22, 2, "2. B2 HINT if stuck (Pads->LED->Grid).", kColCyan);
        c.draw_text_wrapped(rx + 6, 114, 22, 2, "3. B3 MY TURN: 4-beat count-in & grade!", kColGreen);
        char spbuf[26] = "SPEED: ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "% (WHEEL)");
        c.draw_text(rx + 6, 162, spbuf, kColDim, 1);
    } else if (l.mode == LessonMode::ShortcutDojo) {
        bool study = e.dojo().study_mode;
        uint8_t dstg = e.dojo().stage;
        c.draw_text(rx + 6, 45, "START WITH (B2/WHL):", kColAmber, 1);

        struct DojoOpt { const char* title; const char* sub; uint32_t col; bool sel; };
        const DojoOpt opts[4] = {
            {"1. STUDY CARDS", "What & when + try it",    kColGreen,   study},
            {"2. STUDIO DRILL","Untimed, combo shown",   kColCyan,    !study && dstg == 0},
            {"3. REFLEX DRILL","Timed + B2 Info Card",   kColAmber,   !study && dstg == 1},
            {"4. BLITZ DRILL", "3 hearts, fast recall",  kColCrimson, !study && dstg == 2},
        };
        for (int i = 0; i < 4; ++i) {
            int oy = 58 + i * 30;
            uint32_t bg = opts[i].sel ? (g_theme.is_light ? kColPanelHi : scale_col(opts[i].col, 0.22f)) : kColInset;
            uint32_t br = opts[i].sel ? opts[i].col : kColBorder;
            c.fill_rect(rx + 6, oy, rw - 12, 26, bg);
            c.draw_rect(rx + 6, oy, rw - 12, 26, br);
            c.draw_text(rx + 10, oy + 3, opts[i].title, opts[i].sel ? opts[i].col : kColDim, 1);
            c.draw_text(rx + 10, oy + 14, opts[i].sub, opts[i].sel ? kColText : kColDim, 1, 21);
        }
    } else if (l.mode == LessonMode::KnobLab) {
        bool explore = e.knob_lab().explore_mode;
        bool blind = e.knob_lab().blind_mode;
        c.draw_text(rx + 6, 45, "START WITH (B2/WHL):", kColAmber, 1);

        struct LabOpt { const char* title; const char* sub; uint32_t col; bool sel; };
        const LabOpt opts[3] = {
            {"1. FX SANDBOX",   "Hear & tweak each FX", kColGreen, explore},
            {"2. BLIND EAR (S)","A/B ear + B3 Lock In", kColGold,  !explore && blind},
            {"3. GUIDED (A)",   "Visual + B3 Lock In",  kColCyan,  !explore && !blind},
        };
        for (int i = 0; i < 3; ++i) {
            int oy = 60 + i * 38;
            uint32_t bg = opts[i].sel ? (g_theme.is_light ? kColPanelHi : scale_col(opts[i].col, 0.22f)) : kColInset;
            uint32_t br = opts[i].sel ? opts[i].col : kColBorder;
            c.fill_rect(rx + 6, oy, rw - 12, 33, bg);
            c.draw_rect(rx + 6, oy, rw - 12, 33, br);
            c.draw_text(rx + 10, oy + 5, opts[i].title, opts[i].sel ? opts[i].col : kColDim, 1);
            c.draw_text(rx + 10, oy + 18, opts[i].sub, opts[i].sel ? kColText : kColDim, 1, 21);
        }
    } else if (l.mode == LessonMode::ChopLab) {
        int sc = 4;
        if (l.sub_offset < cart.chop_pool_count) {
            sc = clampi(cart.chop_pool[l.sub_offset].slice_count, 1, 8);
        }
        uint32_t coral = g_theme.is_light ? scale_col(to_col(kHubColors[6]), 0.52f) : to_col(kHubColors[6]);
        c.draw_text(rx + 6, 46, "CHOP LAB WORKFLOW:", coral, 1);

        c.fill_rect(rx + 6, 60, rw - 12, 36, kColPanelHi);
        c.draw_rect(rx + 6, 60, rw - 12, 36, coral);
        c.draw_text(rx + 10, 64, "PART A: SNIPER", coral, 1);
        c.draw_text_wrapped(rx + 10, 76, 20, 2, "Zero-cross scrub & lock hits", kColText);

        c.fill_rect(rx + 6, 102, rw - 12, 36, kColInset);
        c.draw_rect(rx + 6, 102, rw - 12, 36, kColCyan);
        c.draw_text(rx + 10, 106, "PART B: FLIP HWY", kColCyan, 1);
        c.draw_text_wrapped(rx + 10, 118, 20, 2, "Flip your slices on 4 lanes!", kColText);

        char scbuf[26] = "SLICES: ";
        str_append_int(scbuf, sizeof(scbuf), sc);
        str_append(scbuf, sizeof(scbuf), " CHOPS");
        c.draw_text(rx + 6, 146, scbuf, kColGold, 1);
        c.draw_text(rx + 6, 162, "WHEEL:SCRUB  B3:GO!", kColDim, 1);
    } else if (l.mode == LessonMode::ScaleLab) {
        const char* sname = "MINOR PENTATONIC";
        const char* rname = "D";
        if (l.sub_offset < cart.scale_pool_count) {
            const ScaleLabMeta& sm = cart.scale_pool[l.sub_offset];
            if (sm.scale_name[0]) sname = sm.scale_name;
            if (sm.root_name[0]) rname = sm.root_name;
        }
        uint32_t cobalt = g_theme.is_light ? scale_col(to_col(kHubColors[7]), 0.52f) : to_col(kHubColors[7]);
        c.draw_text(rx + 6, 46, "16-LEVELS SCALE:", cobalt, 1);
        c.draw_text(rx + 6, 59, sname, kColText, 1, 21);

        char rbuf[24] = "ROOT: ";
        str_append(rbuf, sizeof(rbuf), rname);
        c.draw_text(rx + 6, 72, rbuf, kColGold, 1);

        c.fill_rect(rx + 6, 86, rw - 12, 22, kColPanelHi);
        c.draw_rect(rx + 6, 86, rw - 12, 22, kColGold);
        c.draw_text(rx + 10, 93, "1. ROOT (BEAT 1)", kColGold, 1);

        c.fill_rect(rx + 6, 112, rw - 12, 22, kColInset);
        c.draw_rect(rx + 6, 112, rw - 12, 22, kColCyan);
        c.draw_text(rx + 10, 119, "2. PHRASE (IN KEY)", kColCyan, 1);

        c.fill_rect(rx + 6, 138, rw - 12, 22, kColInset);
        c.draw_rect(rx + 6, 138, rw - 12, 22, kColGreen);
        c.draw_text(rx + 10, 145, "3. JAM (16-LEVELS)", kColGreen, 1);

        c.draw_text(rx + 6, 166, "16LVL:DEG/NOTE B3:GO", kColDim, 1);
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
    if (str_len(l.tip) <= 48) {
        c.draw_text_center(160, 200, l.tip, kColText, 1);
    } else {
        c.draw_text_wrapped(16, 195, 48, 2, l.tip, kColText);
    }

    const char* b2 = "B2:LAYOUT";
    const char* b3 = "B3:START!";
    if (l.mode == LessonMode::BeatHighway) b2 = e.is_watch_mode() ? "B2:PLAY MODE" : "B2:WATCH DEMO";
    else if (l.mode == LessonMode::LayerBuilder) b2 = e.builder_strict_default() ? "B2:STRICT" : "B2:FREE";
    else if (l.mode == LessonMode::KnobLab) {
        if (e.knob_lab().explore_mode) {
            b2 = "B2:FX SANDBOX";
            b3 = "B3:EXPLORE FX";
        } else {
            b2 = e.knob_lab().blind_mode ? "B2:BLIND(S)" : "B2:GUIDED(A)";
            b3 = "B3:START LAB";
        }
    }
    else if (l.mode == LessonMode::ShortcutDojo) {
        if (e.dojo().study_mode) {
            b2 = "B2:STUDY CARDS";
            b3 = "B3:OPEN CARDS";
        } else {
            uint8_t dstg = e.dojo().stage;
            b2 = (dstg == 0) ? "B2:STUDIO" : (dstg == 1 ? "B2:REFLEX" : "B2:BLITZ");
            b3 = "B3:START DRILL";
        }
    } else if (l.mode == LessonMode::ChopLab || l.mode == LessonMode::ScaleLab) {
        b2 = "B2:FIXED MAP";
    }
    draw_toast_banner(c, e);
    c.draw_softkeys("B1:BACK", b2, b3);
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
    c.fill_rect(hx, 128, 62, 5, kColInset);
    c.draw_rect(hx, 128, 62, 5, kColBorder);
    c.fill_rect(hx + 1, 129, static_cast<int>(60.0f * e.ghost_mix()), 3, kColCyan);

    c.draw_text(hx, 138, "K2 BACK", kColDim, 1);
    c.fill_rect(hx, 148, 62, 5, kColInset);
    c.draw_rect(hx, 148, 62, 5, kColBorder);
    c.fill_rect(hx + 1, 149, static_cast<int>(60.0f * e.backing_vol()), 3, kColGreen);

    c.draw_text(hx, 158, "K3 FILT", kColDim, 1);
    c.fill_rect(hx, 168, 62, 5, kColInset);
    c.draw_rect(hx, 168, 62, 5, kColBorder);
    c.fill_rect(hx + 1, 169, static_cast<int>(60.0f * e.filter_cutoff()), 3, kColAmber);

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

    c.fill_rect(0, 0, kScreenW, 18, kColHeader);
    c.draw_text(6, 5, l.title, kColText, 1, 24);
    if (e.is_watch_mode()) {
        c.fill_rect(182, 3, 58, 12, scale_col(kColAmber, 0.35f));
        c.draw_rect(182, 3, 58, 12, kColAmber);
        c.draw_text_center(211, 6, "WATCH", kColAmber, 1);
    } else if (e.is_loop_section()) {
        int b1 = static_cast<int>(e.loop_start_beat() / 4.0f) + 1;
        char ltxt[12] = "LP B";
        str_append_int(ltxt, sizeof(ltxt), b1);
        str_append(ltxt, sizeof(ltxt), "-");
        str_append_int(ltxt, sizeof(ltxt), b1 + 1);
        c.fill_rect(182, 3, 58, 12, scale_col(kColRed, 0.35f));
        c.draw_rect(182, 3, 58, 12, kColAmber);
        c.draw_text_center(211, 6, ltxt, kColAmber, 1);
    } else {
        c.fill_rect(182, 3, 58, 12, scale_col(kColGreen, 0.25f));
        c.draw_rect(182, 3, 58, 12, kColGreen);
        c.draw_text_center(211, 6, "PLAY", kColGreen, 1);
    }

    float total_beats = static_cast<float>(l.bars * 4);
    float prog = clampf(e.song_beat() / (total_beats > 0.0f ? total_beats : 1.0f), 0.0f, 1.0f);
    c.fill_rect(0, 16, 246, 2, rgb32(28, 36, 52));
    if (e.is_loop_section() && total_beats > 0.0f) {
        int lx0 = static_cast<int>(246.0f * clampf(e.loop_start_beat() / total_beats, 0.0f, 1.0f));
        int lx1 = static_cast<int>(246.0f * clampf((e.loop_start_beat() + 8.0f) / total_beats, 0.0f, 1.0f));
        if (lx1 > lx0) c.fill_rect(lx0, 16, lx1 - lx0, 2, kColAmber);
    }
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
        char gbuf[24];
        uint32_t gcol = kColGreen;
        if (st.last_grade == HitGrade::Perfect) {
            str_copy(gbuf, sizeof(gbuf), "IN THE POCKET!");
            gcol = kColGreen;
        } else if (st.last_grade == HitGrade::Good) {
            int ms = static_cast<int>(st.last_offset_ms + (st.last_offset_ms >= 0.0f ? 0.5f : -0.5f));
            str_copy(gbuf, sizeof(gbuf), (ms < 0) ? "RUSHING " : "LAID BACK +");
            str_append_int(gbuf, sizeof(gbuf), ms);
            str_append(gbuf, sizeof(gbuf), "ms");
            gcol = kColAmber;
        } else {
            str_copy(gbuf, sizeof(gbuf), "MISS");
            gcol = kColRed;
        }
        c.blend_rect(54, 152, 140, 24, rgb32(10, 13, 20), 205);
        c.draw_text_center(124, 156, gbuf, gcol, 1);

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

    c.fill_rect(0, 0, kScreenW, 18, kColHeader);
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
    int sc = (seq.step_count >= kSeqSteps && seq.step_count <= kSeqMaxSteps) ? seq.step_count : kSeqSteps;

    // Header: Title | BPM | SWING % | Mode/Bars
    c.fill_rect(0, 0, kScreenW, 18, kColHeader);
    c.draw_text(6, 5, l.title, kColCyan, 1, 20);
    {
        char stat[36];
        fmt_int(stat, sizeof(stat), static_cast<int>(seq.studio_bpm + 0.5f));
        str_append(stat, sizeof(stat), "B SW");
        str_append_int(stat, sizeof(stat), static_cast<int>(seq.swing_pct + 0.5f));
        str_append(stat, sizeof(stat), "% ");
        if (seq.pad_fx_view) str_append(stat, sizeof(stat), "PADFX");
        else if (seq.bass_16lvl) str_append(stat, sizeof(stat), "16LVL");
        else if (seq.lofi_mode) str_append(stat, sizeof(stat), "12BIT");
        else if (e.is_note_repeat_held()) {
            str_append(stat, sizeof(stat), "NR");
            str_append(stat, sizeof(stat), Engine::note_repeat_name(e.note_repeat_div()));
        } else {
            str_append(stat, sizeof(stat), sc >= 64 ? "4BAR" : "2BAR");
        }
        uint32_t scol = seq.pad_fx_view ? kColAmber : (seq.bass_16lvl ? kColGold : (seq.lofi_mode ? kColRed : kColGreen));
        c.draw_text_right(314, 5, stat, scol, 1);
    }

    // LIVE PAD FX PERFORMANCE DECK VIEW (Fred Again / SP-404 style momentary performance!)
    if (seq.pad_fx_view) {
        c.fill_rect(6, 22, 308, 18, kColPanelHi);
        c.draw_rect(6, 22, 308, 18, kColAmber);
        if (e.active_pad_fx() != PadFxMode::None) {
            char fxmsg[36] = "LIVE FX ACTIVE: ";
            str_append(fxmsg, sizeof(fxmsg), Engine::pad_fx_name(e.active_pad_fx()));
            c.draw_text_center(160, 27, fxmsg, kColGreen, 1);
        } else {
            c.draw_text_center(160, 27, "HOLD P1-P6 FOR LIVE FX  |  P9-P12 MUTE", kColAmber, 1);
        }

        struct FxTile { const char* pad; const char* name; const char* sub; uint32_t col; PadFxMode mode; };
        const FxTile tiles[6] = {
            {"P1", "1/8 STUTTER", "Beat repeat",  kColCyan,  PadFxMode::Repeat8},
            {"P2", "1/16 ROLL",   "Tight roll",   kColCyan,  PadFxMode::Repeat16},
            {"P3", "1/32 BUZZ",   "Trap buzz",    kColCyan,  PadFxMode::Repeat32},
            {"P4", "TAPE STOP",   "Vinyl brake",  kColRed,   PadFxMode::TapeStop},
            {"P5", "DUB THROW",   "Echo throw",   kColGreen, PadFxMode::DubThrow},
            {"P6", "SP-1200",     "12-bit grit",  kColAmber, PadFxMode::Lofi12Bit},
        };
        for (int i = 0; i < 6; ++i) {
            int col_i = i % 3;
            int row_i = i / 3;
            int tx = 8 + col_i * 103;
            int ty = 46 + row_i * 56;
            bool on = (e.active_pad_fx() == tiles[i].mode);
            uint32_t bg = on ? (g_theme.is_light ? kColPanelHi : scale_col(tiles[i].col, 0.35f)) : kColPanel;
            c.fill_rect(tx, ty, 98, 50, bg);
            c.draw_rect(tx, ty, 98, 50, on ? kColText : tiles[i].col);
            c.draw_text(tx + 5, ty + 5, tiles[i].pad, tiles[i].col, 1);
            c.draw_text_center(tx + 49, ty + 19, tiles[i].name, on ? kColText : tiles[i].col, 1);
            c.draw_text_center(tx + 49, ty + 34, tiles[i].sub, kColDim, 1);
        }

        // Mute Layer status strip (P9..P12)
        for (int ly = 0; ly < 4; ++ly) {
            int mx = 8 + ly * 77;
            bool muted = seq.layer_muted[ly];
            uint32_t lcol = to_col(Engine::builder_layer_color(l.sample_first, ly));
            c.fill_rect(mx, 162, 73, 24, muted ? kColInset : kColPanelHi);
            c.draw_rect(mx, 162, 73, 24, muted ? kColRed : lcol);
            char ml[12] = "P";
            str_append_int(ml, sizeof(ml), 9 + ly);
            str_append(ml, sizeof(ml), muted ? " OFF" : " ON");
            c.draw_text_center(mx + 36, 170, ml, muted ? kColRed : lcol, 1);
        }

        c.fill_rect(6, 192, 308, 24, kColPanel);
        c.draw_rect(6, 192, 308, 24, kColBorder);
        c.draw_text_center(160, 200, "K1:SWING  K2:SPACE  K3:FILTER  P13-16:CHORDS", kColDim, 1);
        c.draw_softkeys("B1:MAP", "PADFX:EXIT", "B3:FINISH!");
        return;
    }

    // Active prompt / Producer Mentor / Layer Ready banner
    bool layer_ready = (seq.phase == BuilderPhase::Recording && seq.strict_mode &&
                        e.builder_layer_recipe_complete(seq.active_layer));
    uint32_t banner_col = (seq.phase == BuilderPhase::MuteJam || layer_ready)
                              ? kColGreen
                              : (seq.bass_16lvl ? kColGold : to_col(Engine::builder_layer_color(l.sample_first, seq.active_layer)));
    c.fill_rect(6, 22, 308, 20, kColPanelHi);
    c.draw_rect(6, 22, 308, 20, banner_col);
    if (seq.feedback_timer > 0.0f && seq.feedback_msg[0]) {
        c.draw_text_center(160, 28, seq.feedback_msg, kColGold, 1);
    } else if (seq.bass_16lvl) {
        c.draw_text_center(160, 28, "16-LVL BASS! GOLD=ROOT CYAN=5TH (16LVL:EXIT)", kColGold, 1);
    } else if (seq.phase == BuilderPhase::MuteJam) {
        c.draw_text_center(160, 28, "P9-P12 MUTE LAYERS! PAD FX: LIVE STUTTER!", kColGreen, 1);
    } else if (layer_ready) {
        const char* rmsg = (seq.active_layer + 1 < kSeqLayers)
            ? "LAYER COMPLETE! PRESS B3 -> NEXT LAYER"
            : "ALL 4 LAYERS COMPLETE! PRESS B3 -> MUTE JAM!";
        c.draw_text_center(160, 28, rmsg, kColGreen, 1);
    } else if (!seq.strict_mode) {
        // Real Producer Mentor craft goals (zero arcade score!)
        static const char* kGoals[4] = {"BKB", "KICK", "DYN", "SWG"};
        for (int g = 0; g < 4; ++g) {
            bool done = (seq.mentor_mask & (1u << g)) != 0;
            char gb[12] = "[";
            str_append(gb, sizeof(gb), done ? "X] " : " ] ");
            str_append(gb, sizeof(gb), kGoals[g]);
            c.draw_text(14 + g * 76, 28, gb, done ? kColGreen : kColDim, 1);
        }
    } else {
        c.draw_text_center(160, 28, Engine::builder_layer_prompt(l.sample_first, seq.active_layer), kColText, 1);
    }

    // Swing-aware playhead step & automatic 2-bar paging for 4-bar (64-step) sequences!
    int cur_step = (seq.last_step >= 0 && seq.last_step < sc) ? seq.last_step : -1;
    int page_offset = (sc > kSeqSteps && cur_step >= kSeqSteps) ? kSeqSteps : 0;
    if (seq.edit_cursor >= kSeqSteps && sc > kSeqSteps) page_offset = kSeqSteps;

    const int gx0 = 76;
    const int step_w = 7;

    for (int ly = 0; ly < kSeqLayers; ++ly) {
        int ry = 48 + ly * 35;
        bool active = (seq.phase == BuilderPhase::Recording && ly == seq.active_layer);
        bool muted = seq.layer_muted[ly];
        uint32_t rcol = to_col(Engine::builder_layer_color(l.sample_first, ly));

        c.fill_rect(6, ry, 308, 30, active ? kColPanelHi : kColPanel);
        c.draw_rect(6, ry, 308, 30, active ? rcol : (muted ? kColRed : kColBorder));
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
            str_append(hcnt, sizeof(hcnt), sc > kSeqSteps ? (page_offset ? " B3-4" : " B1-2") : " HIT");
            c.draw_text(10, ry + 17, hcnt, seq.layer_hits[ly] > 0 ? kColGreen : kColDim, 1);
        }

        for (int s_vis = 0; s_vis < kSeqSteps; ++s_vis) {
            int s = page_offset + s_vis;
            int sx = gx0 + s_vis * step_w + (s_vis / 4) * 2;
            bool has_note = (seq.steps[ly][s] != 0);
            bool is_target = (seq.target_mask[ly][s] != 0);
            bool is_head = (s == cur_step);

            uint32_t bg = (s_vis % 4 == 0) ? kColHeader : kColInset;
            if (is_head) bg = scale_col(kColCyan, 0.45f);
            c.fill_rect(sx, ry + 5, 5, 20, bg);

            if (has_note) {
                // Velocity-scaled step bar height (ghost notes = short, accents = full tall!)
                uint8_t v = (seq.step_vel[ly][s] >= 12) ? seq.step_vel[ly][s] : 108;
                int bh = clampi(6 + (static_cast<int>(v) * 14) / 127, 6, 20);
                int by = ry + 25 - bh;
                uint32_t nc = muted ? scale_col(rcol, 0.30f) : (is_head ? kColText : rcol);
                c.fill_rect(sx, by, 5, bh, nc);
                if (seq.strict_mode && (!is_target || (seq.steps[ly][s] & seq.target_mask[ly][s]) == 0)) {
                    c.fill_rect(sx + 1, ry + 22, 3, 2, kColRed);
                }
            } else if (is_target && seq.strict_mode) {
                uint32_t tc = active ? kColText : scale_col(rcol, 0.55f);
                c.draw_rect(sx, ry + 5, 5, 20, tc);
                c.fill_rect(sx + 2, ry + 13, 1, 4, tc);
            }

            if (active && seq.edit_cursor >= 0 && seq.edit_cursor < sc && s == seq.edit_cursor) {
                c.fill_rect(sx, ry + 1, 5, 2, kColGold);
                c.draw_rect(sx - 1, ry + 3, 7, 24, kColText);
                c.fill_rect(sx, ry + 27, 5, 2, kColGold);
            }
        }
    }

    // Bottom info / Studio controls legend
    c.fill_rect(6, 192, 308, 24, kColPanel);
    c.draw_rect(6, 192, 308, 24, kColBorder);
    if (seq.phase == BuilderPhase::MuteJam) {
        c.draw_text_center(160, 200, "P9-P12:MUTE  PADFX:STUTTER  KNOBFX:12BIT", kColText, 1);
        c.draw_softkeys("B1:EDIT LYR", "B2:ALL ON", "B3:FINISH!");
    } else {
        c.draw_text_center(160, 200, "K1:SWING K2:SPACE PADFX 16LVL NR SHF+P3:4BAR", kColDim, 1);
        const char* b3 = (seq.active_layer + 1 < kSeqLayers) ? "B3:NEXT LYR" : "B3:MUTE JAM!";
        c.draw_softkeys("B1:MAP", "B2:UNDO/CLR", b3);
    }
}

void draw_heart(Canvas& c, int x, int y, uint32_t col) {
    static const uint8_t kHeart[6] = {0x36, 0x7F, 0x7F, 0x3E, 0x1C, 0x08};
    for (int r = 0; r < 6; ++r) {
        for (int b = 0; b < 7; ++b) {
            if (kHeart[r] & (1u << (6 - b))) c.put_pixel(x + b, y + r, col);
        }
    }
}

void draw_keycaps(Canvas& c, int cx, int y, const char* hint, uint32_t border_col, bool highlight) {
    if (!hint || !hint[0]) return;
    // Check for " + " separator (e.g. "SHIFT + P13") to render tactile 2-key combo caps
    int sep = -1;
    for (int i = 0; hint[i] && hint[i + 1] && hint[i + 2]; ++i) {
        if (hint[i] == ' ' && hint[i + 1] == '+' && hint[i + 2] == ' ') {
            sep = i;
            break;
        }
    }

    uint32_t cap_bg = highlight
        ? (g_theme.is_light ? kColPanelHi : scale_col(border_col, 0.28f))
        : kColInset;
    uint32_t txt_col = highlight ? border_col : kColText;

    if (sep > 0) {
        char left[16], right[16];
        int lcnt = (sep < 15) ? sep : 15;
        for (int i = 0; i < lcnt; ++i) left[i] = hint[i];
        left[lcnt] = '\0';
        str_copy(right, sizeof(right), hint + sep + 3);

        int lw = c.text_width(left, 1) + 14;
        int rw = c.text_width(right, 1) + 14;
        int plus_w = 16;
        int total_w = lw + plus_w + rw;
        int x0 = cx - total_w / 2;

        c.fill_rect(x0, y, lw, 18, cap_bg);
        c.draw_rect(x0, y, lw, 18, border_col);
        c.draw_text_center(x0 + lw / 2, y + 5, left, txt_col, 1);

        c.draw_text_center(x0 + lw + plus_w / 2, y + 5, "+", kColDim, 1);

        int rx = x0 + lw + plus_w;
        c.fill_rect(rx, y, rw, 18, cap_bg);
        c.draw_rect(rx, y, rw, 18, border_col);
        c.draw_text_center(rx + rw / 2, y + 5, right, txt_col, 1);
    } else {
        int w = c.text_width(hint, 1) + 18;
        if (w > 240) w = 240;
        int x0 = cx - w / 2;
        c.fill_rect(x0, y, w, 18, cap_bg);
        c.draw_rect(x0, y, w, 18, border_col);
        c.draw_text_center(cx, y + 5, hint, txt_col, 1);
    }
}

void draw_shortcut_dojo(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];
    const DojoState& dojo = e.dojo();
    const RunStats& st = e.stats();

    bool is_vintage = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
    uint32_t v_accent = is_vintage ? kColText
                                   : (g_theme.is_light ? scale_col(to_col(kHubColors[4]), 0.48f)
                                                       : to_col(kHubColors[4]));

    uint16_t total_steps = (l.sub_count > 0) ? l.sub_count : 1;
    uint16_t cur_idx = (dojo.step_idx < total_steps) ? dojo.step_idx : 0;
    uint16_t pool_idx = l.sub_offset + cur_idx;

    static const char* kPayoffBanners[13] = {
        "RESULT: SOFT HIT -> FULL PUNCH!",
        "RESULT: DEAD AIR -> TIGHT ATTACK!",
        "RESULT: BAD NOTE -> CLEAN TRACK!",
        "RESULT: STATIC HAT -> 16TH ROLL!",
        "RESULT: 1 LONG BAR -> 4-PAD CHOP!",
        "RESULT: ONE NOTE -> 16-LVL BASS!",
        "RESULT: FULL WALL -> DYNAMIC DROP!",
        "RESULT: BRIGHT MIX -> WARM SWEEP!",
        "RESULT: SAME KIT -> FRESH SOUND!",
        "RESULT: UNSAVED -> PROJECT SAFE!",
        "RESULT: LOOSE HIT -> GRID LOCKED!",
        "RESULT: 2-BAR LOOP -> 4-BAR EXPAND!",
        "RESULT: RAW LAYERS -> PRINTED PAD!",
    };

    if (l.sub_count == 0 || pool_idx >= cart.dojo_pool_count) {
        c.fill_rect(0, 0, kScreenW, 19, kColHeader);
        c.fill_rect(0, 18, kScreenW, 1, kColBorder);
        c.draw_text(8, 6, l.title, v_accent, 1, 30);
        c.fill_rect(10, 26, 300, 190, kColPanel);
        c.draw_rect(10, 26, 300, 190, kColBorder);
        c.draw_text_center(160, 114, "NO DOJO CARDS LOADED", kColDim, 1);
        c.draw_softkeys("B1:MAP", "B2:NEXT", "B3:DRILL");
        return;
    }

    const ShortcutStep& step = cart.dojo_pool[pool_idx];

    // =========================================================================
    // VIEW A: CALM EXPLANATION CARD (Study Mode OR B2 Info Card Peek in Drill)
    // =========================================================================
    if (dojo.study_mode || dojo.peek_card) {
        c.fill_rect(0, 0, kScreenW, 19, kColHeader);
        c.fill_rect(0, 18, kScreenW, 1, kColBorder);
        c.draw_text(8, 6, dojo.peek_card ? "INFO CARD (TIMER PAUSED)" : l.title,
                    dojo.peek_card ? kColAmber : v_accent, 1, 28);

        // Clean card dots + counter on right of header
        char cnum[12];
        fmt_int(cnum, sizeof(cnum), cur_idx + 1);
        str_append(cnum, sizeof(cnum), "/");
        str_append_int(cnum, sizeof(cnum), total_steps);
        c.draw_text_right(312, 6, cnum, kColText, 1);

        int dots = (total_steps <= 8) ? static_cast<int>(total_steps) : 8;
        int dx0 = 282 - dots * 8;
        for (int i = 0; i < dots; ++i) {
            bool act = (i == static_cast<int>(cur_idx));
            bool done = ((dojo.tried_mask & (1u << i)) != 0);
            uint32_t dc = act ? v_accent : (done ? kColGreen : kColBorder);
            c.fill_rect(dx0 + i * 8, act ? 7 : 8, act ? 5 : 4, act ? 5 : 3, dc);
        }

        // Single calm, airy flashcard (x=10, y=24, w=300, h=194)
        bool tried = (cur_idx < 32) && ((dojo.tried_mask & (1u << cur_idx)) != 0);
        uint32_t card_border = dojo.payoff_active ? kColGreen : v_accent;
        c.fill_rect(10, 24, 300, 194, kColPanel);
        c.draw_rect(10, 24, 300, 194, card_border);
        c.fill_rect(10, 24, 3, 194, card_border);

        // Feature Name header + optional TRIED badge
        c.draw_text(20, 32, step.feature, card_border, 1, 24);
        if (tried) {
            c.fill_rect(252, 29, 50, 13, g_theme.is_light ? kColPanelHi : scale_col(kColGreen, 0.24f));
            c.draw_rect(252, 29, 50, 13, kColGreen);
            c.draw_text_center(277, 32, "TRIED!", kColGreen, 1);
        } else {
            c.draw_text_right(302, 32, step.needs_shift ? "SHIFT COMBO" : "DIRECT BTN", kColDim, 1);
        }

        // Tactile keycap combo right under title
        draw_keycaps(c, 160, 49, step.hint, dojo.payoff_active ? kColGreen : kColGold, tried || dojo.payoff_active);

        c.fill_rect(20, 74, 280, 1, kColBorder);

        // Section 1: WHAT IT DOES
        const char* what_txt = step.what[0] ? step.what : step.scenario;
        c.draw_text(20, 81, "WHAT IT DOES", kColCyan, 1);
        c.draw_text_wrapped(20, 93, 46, 3, what_txt, kColText);

        // Section 2: WHEN TO USE IT
        const char* when_txt = step.when[0] ? step.when : kPayoffBanners[(step.payoff_fx < 13) ? step.payoff_fx : 0];
        c.draw_text(20, 132, "WHEN TO USE IT", kColAmber, 1);
        c.draw_text_wrapped(20, 144, 46, 3, when_txt, kColText);

        // Calm interactive footer inside card (y=183..213)
        c.fill_rect(20, 183, 280, 1, kColBorder);
        uint8_t pidx = (step.payoff_fx < 13) ? step.payoff_fx : 0;
        if (dojo.payoff_active || dojo.effect_live) {
            c.fill_rect(18, 189, 284, 22, g_theme.is_light ? kColPanelHi : scale_col(kColGreen, 0.16f));
            c.draw_rect(18, 189, 284, 22, kColGreen);
            const char* live_msg = kPayoffBanners[pidx];
            if (pidx == 5) live_msg = "16 LEVELS LIVE! PLAY PADS P1-P16 BASS!";
            else if (pidx == 6) live_msg = dojo.mute_active ? "TRACK MUTED! TAP MUTE OR P1-P4 TO UNMUTE" : "TRACK LIVE! TAP MUTE OR P1-P4 TO DROP";
            else if (!dojo.payoff_active) live_msg = "EFFECT LIVE! TAP PADS TO TEST | B2: NEXT";
            c.draw_text_center(160, 196, live_msg, kColGreen, 1);
        } else if (dojo.feedback_timer > 0.0f && dojo.feedback_msg[0]) {
            c.draw_text_center(160, 196, dojo.feedback_msg, kColAmber, 1);
        } else if (dojo.peek_card) {
            c.draw_text_center(160, 196, "PRESS THE SHORTCUT NOW, OR B2 TO RESUME", kColDim, 1);
        } else if (tried) {
            c.draw_text_center(160, 196, "NICE! WHEEL/B2: NEXT CARD  |  B3: DRILL!", kColGreen, 1);
        } else {
            c.draw_text_center(160, 196, "TRY PRESSING IT NOW!  (WHEEL/B2: NEXT)", kColDim, 1);
        }

        if (dojo.peek_card) {
            c.draw_softkeys("B1:MAP", "B2:RESUME", "B3:SKIP");
        } else {
            c.draw_softkeys("B1:MAP", "B2:NEXT CARD", "B3:DRILL!");
        }
        return;
    }

    // =========================================================================
    // VIEW B: CLEAN, DISTRACTION-FREE DRILL
    // =========================================================================
    c.fill_rect(0, 0, kScreenW, 19, kColHeader);
    c.fill_rect(0, 18, kScreenW, 1, kColBorder);

    const char* stg_name = (dojo.stage == 0) ? "STUDIO DRILL" : (dojo.stage == 1 ? "REFLEX DRILL" : "BLITZ DRILL");
    uint32_t stg_col = (dojo.stage == 0) ? kColCyan : (dojo.stage == 1 ? kColAmber : kColCrimson);
    c.draw_text(8, 6, stg_name, stg_col, 1);

    char step_buf[16] = "STEP ";
    str_append_int(step_buf, sizeof(step_buf), cur_idx + 1);
    str_append(step_buf, sizeof(step_buf), "/");
    str_append_int(step_buf, sizeof(step_buf), total_steps);
    c.draw_text_center(160, 6, step_buf, kColText, 1);

    if (dojo.stage == 2) {
        for (int h = 0; h < 3; ++h) {
            draw_heart(c, 272 + h * 13, 6, (h < dojo.hearts) ? kColCrimson : kColBorder);
        }
    } else {
        uint16_t judged = st.perfect_count + st.good_count + st.miss_count;
        uint8_t acc = (judged > 0) ? Engine::compute_accuracy(st.perfect_count, st.good_count, judged) : 100;
        char accbuf[12] = "ACC ";
        str_append_int(accbuf, sizeof(accbuf), acc);
        str_append(accbuf, sizeof(accbuf), "%");
        c.draw_text_right(312, 6, accbuf, acc >= 85 ? kColGreen : kColAmber, 1);
    }

    // Sleek 3px timer strip ONLY when timed (no boxy timer clutter!)
    if (dojo.stage > 0) {
        float eff_limit = (dojo.stage == 2)
            ? ((step.time_limit_s > 0.1f && step.time_limit_s <= 6.0f) ? (step.time_limit_s + 1.5f) : 6.0f)
            : 10.0f;
        float rem = clampf(1.0f - dojo.step_timer / eff_limit, 0.0f, 1.0f);
        uint32_t tcol = (rem > 0.50f) ? kColGreen : (rem > 0.25f ? kColAmber : kColRed);
        c.fill_rect(0, 19, kScreenW, 3, kColInset);
        c.fill_rect(0, 19, static_cast<int>(static_cast<float>(kScreenW) * rem), 3, tcol);
    }

    // Single clean Drill Card (x=12, y=28, w=296, h=154)
    bool self_paced_live = (dojo.stage == 0 && dojo.effect_live);
    uint32_t d_border = (dojo.payoff_active || self_paced_live) ? kColGreen : v_accent;
    c.fill_rect(12, 28, 296, 154, kColPanel);
    c.draw_rect(12, 28, 296, 154, d_border);
    c.fill_rect(12, 28, 3, 154, d_border);

    c.draw_text_center(160, 38, self_paced_live ? "EFFECT LIVE - TRY IT OUT!" : (dojo.payoff_active ? "LOCKED!" : "STUDIO SITUATION"),
                       (dojo.payoff_active || self_paced_live) ? kColGreen : kColDim, 1);

    // Musical scenario prompt
    size_t slen = str_len(step.scenario);
    if (slen <= 42) {
        c.draw_text_center(160, 56, step.scenario, kColText, 1);
    } else {
        c.draw_text_wrapped(24, 52, 44, 2, step.scenario, kColText);
    }

    // Feature name centered clearly
    c.draw_text_center(160, 82, step.feature, d_border, 1);
    c.fill_rect(28, 102, 264, 1, kColBorder);

    // Action area: clean keycaps in Studio/Payoff, or calm recall cue in Reflex/Blitz
    uint8_t pidx = (step.payoff_fx < 13) ? step.payoff_fx : 0;
    if (self_paced_live) {
        const char* try_hint = "PLAY PADS TO HEAR IT, THEN PRESS B3 ->";
        if (pidx == 5) try_hint = "PLAY ANY PAD P1-P16 FOR 16-LVL BASS!";
        else if (pidx == 6) try_hint = dojo.mute_active ? "MUTED! TAP MUTE OR P1-P4 TO UNMUTE!" : "LIVE! TAP MUTE OR P1-P4 TO DROP!";
        c.draw_text_center(160, 112, try_hint, kColGreen, 1);
        draw_keycaps(c, 160, 128, step.hint, kColGreen, true);
        c.draw_text_center(160, 156, "GOT IT? PRESS B3: NEXT -> WHEN READY", kColAmber, 1);
    } else if (dojo.stage == 0 || dojo.payoff_active) {
        c.draw_text_center(160, 112, dojo.payoff_active ? "EXECUTED:" : "PRESS SHORTCUT:",
                           dojo.payoff_active ? kColGreen : kColDim, 1);
        draw_keycaps(c, 160, 128, step.hint, dojo.payoff_active ? kColGreen : kColGold, true);
    } else {
        c.draw_text_center(160, 124, "RECALL & PRESS THE SHORTCUT", kColAmber, 1);
        c.draw_text_center(160, 142, step.needs_shift ? "HINT: USES SHIFT + PAD" : "HINT: SINGLE MPC BUTTON", kColDim, 1);
    }

    // Single clean bottom feedback zone (y=190..216) - no noisy score/combo/acc strip!
    if (dojo.payoff_active || self_paced_live) {
        c.fill_rect(12, 190, 296, 26, g_theme.is_light ? kColPanelHi : scale_col(kColGreen, 0.16f));
        c.draw_rect(12, 190, 296, 26, kColGreen);
        c.draw_text_center(160, 199, kPayoffBanners[pidx], kColGreen, 1);
    } else if (dojo.feedback_timer > 0.0f && dojo.feedback_msg[0]) {
        c.fill_rect(12, 190, 296, 26, g_theme.is_light ? kColPanelHi : scale_col(kColAmber, 0.14f));
        c.draw_rect(12, 190, 296, 26, kColAmber);
        c.draw_text_center(160, 199, dojo.feedback_msg, kColAmber, 1);
    } else {
        c.draw_text_center(160, 199, "B2 / WHEEL: OPEN EXPLANATION CARD", kColDim, 1);
    }

    c.draw_softkeys("B1:MAP", "B2:INFO CARD", self_paced_live ? "B3:NEXT ->" : "B3:RESTART");
}

float knob_lab_fx_value(const KnobLabState& kl, KnobFxParam fx) {
    switch (fx) {
        case KnobFxParam::LowPass: return kl.cur_lpf;
        case KnobFxParam::Resonance: return kl.cur_reso;
        case KnobFxParam::HighPass: return kl.cur_hpf;
        case KnobFxParam::Pan: return kl.cur_pan;
        case KnobFxParam::GateRate: return kl.cur_gate_rate;
        case KnobFxParam::GateDepth: return kl.cur_gate_depth;
        default: return 0.0f;
    }
}

void draw_fx_curve(Canvas& c, int x, int y, int w, int h, KnobFxParam fx,
                   const KnobLabState& kl, uint32_t accent, float time_s) {
    c.fill_rect(x, y, w, h, kColInset);
    c.draw_rect(x, y, w, h, kColBorder);
    int inner_x = x + 2, inner_y = y + 2, inner_w = w - 4, inner_h = h - 4;
    if (inner_w < 16 || inner_h < 12) return;

    // Subtle mid baseline
    int base_y = inner_y + inner_h - 3;
    c.fill_rect(inner_x, inner_y + inner_h / 2, inner_w, 1, kColBorder);

    uint32_t fill_col = g_theme.is_light ? scale_col(accent, 0.35f) : scale_col(accent, 0.25f);

    if (fx == KnobFxParam::Pan) {
        int mid_x = inner_x + inner_w / 2;
        int cy = inner_y + inner_h / 2;
        c.fill_rect(mid_x, inner_y + 2, 1, inner_h - 4, kColBorder);
        c.draw_text(inner_x + 4, cy - 4, "L", kl.cur_pan < 0.42f ? accent : kColDim, 1);
        c.draw_text_right(inner_x + inner_w - 4, cy - 4, "R", kl.cur_pan > 0.58f ? accent : kColDim, 1);

        int track_x0 = inner_x + 16;
        int track_w = inner_w - 32;
        c.fill_rect(track_x0, cy - 1, track_w, 3, kColBorder);
        int px = track_x0 + static_cast<int>(clampf(kl.cur_pan, 0.0f, 1.0f) * static_cast<float>(track_w));
        int sx0 = (px < mid_x) ? px : mid_x;
        int sw = (px < mid_x) ? (mid_x - px) : (px - mid_x);
        if (sw > 0) c.fill_rect(sx0, cy - 2, sw, 5, fill_col);
        c.fill_rect(px - 4, cy - 5, 9, 11, accent);
        c.draw_rect(px - 4, cy - 5, 9, 11, kColText);
        return;
    }

    if (fx == KnobFxParam::GateRate || fx == KnobFxParam::GateDepth) {
        int slices = 2 + static_cast<int>(clampf(kl.cur_gate_rate, 0.0f, 1.0f) * 8.0f + 0.5f);
        float depth = clampf(kl.cur_gate_depth, 0.0f, 1.0f);
        int top_y = inner_y + 5;
        int full_h = base_y - top_y;
        int prev_py = top_y;
        for (int i = 0; i < inner_w; ++i) {
            float ph = (static_cast<float>(i) / static_cast<float>(inner_w)) * static_cast<float>(slices);
            float frac = ph - floorf_mq(ph);
            float env = (frac < 0.52f) ? 1.0f : (1.0f - depth * 0.92f);
            int py = base_y - static_cast<int>(env * static_cast<float>(full_h));
            if (py < base_y) c.fill_rect(inner_x + i, py, 1, base_y - py, fill_col);
            int y0 = (py < prev_py) ? py : prev_py;
            int y1 = (py > prev_py) ? py : prev_py;
            c.fill_rect(inner_x + i, y0, 1, y1 - y0 + 2, accent);
            prev_py = py;
        }
        // Subtle animated playhead dot
        float sweep = (time_s * (0.4f + kl.cur_gate_rate * 0.9f));
        sweep -= floorf_mq(sweep);
        int phx = inner_x + static_cast<int>(sweep * static_cast<float>(inner_w - 2));
        c.fill_rect(phx, inner_y + 2, 1, inner_h - 4, kColText);
        return;
    }

    // Frequency response curve: LowPass / Resonance / HighPass
    bool is_hpf = (fx == KnobFxParam::HighPass);
    float cut = is_hpf ? (0.08f + 0.78f * clampf(kl.cur_hpf, 0.0f, 1.0f))
                       : (0.12f + 0.78f * clampf(kl.cur_lpf, 0.0f, 1.0f));
    float reso = clampf(kl.cur_reso, 0.0f, 1.0f);
    int pass_h = static_cast<int>(static_cast<float>(inner_h - 8) * 0.58f);
    int prev_py = base_y;

    for (int i = 0; i < inner_w; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(inner_w - 1);
        float d = is_hpf ? (cut - u) : (u - cut);
        float mag = 1.0f;
        if (d > 0.0f) {
            float k = d * 6.5f;
            mag = 1.0f / (1.0f + k * k);
        }
        // Resonant peak right at cutoff frequency!
        float dist = fabsf_mq(u - cut);
        float peak = reso * 0.82f / (1.0f + (dist * 16.0f) * (dist * 16.0f));
        float total = clampf(mag * 0.62f + peak * 0.65f, 0.0f, 1.0f);
        int py = base_y - static_cast<int>(total * static_cast<float>(inner_h - 6));
        if (py < inner_y + 2) py = inner_y + 2;
        if (py < base_y) c.fill_rect(inner_x + i, py, 1, base_y - py, fill_col);
        if (i == 0) prev_py = py;
        int y0 = (py < prev_py) ? py : prev_py;
        int y1 = (py > prev_py) ? py : prev_py;
        c.fill_rect(inner_x + i, y0, 1, y1 - y0 + 2, accent);
        prev_py = py;
    }
    (void)pass_h;
    if (w >= 160) {
        c.draw_text(inner_x + 3, inner_y + 2, "BASS", kColDim, 1);
        c.draw_text_right(inner_x + inner_w - 3, inner_y + 2, "HIGHS", kColDim, 1);
    }
}

void draw_knob_lab(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];
    const KnobLabState& klab = e.knob_lab();

    bool is_vintage = g_theme.is_light && (((g_theme.bg >> 16) & 0xFFu) < 200u);
    uint32_t accent = is_vintage ? kColText
                                 : (g_theme.is_light ? scale_col(to_col(kHubColors[5]), 0.46f)
                                                     : to_col(kHubColors[5]));

    uint16_t total_st = (l.sub_count > 0) ? l.sub_count : 1;
    uint16_t cur_st = (klab.stage_idx < total_st) ? static_cast<uint16_t>(klab.stage_idx + 1) : total_st;
    uint16_t pool_idx = l.sub_offset + (klab.stage_idx < l.sub_count ? klab.stage_idx : 0);

    if (l.sub_count == 0 || pool_idx >= cart.knob_pool_count) {
        c.fill_rect(0, 0, kScreenW, 19, kColHeader);
        c.fill_rect(0, 18, kScreenW, 1, kColBorder);
        c.draw_text(8, 6, l.title, accent, 1, 30);
        c.fill_rect(10, 26, 300, 190, kColPanel);
        c.draw_rect(10, 26, 300, 190, kColBorder);
        c.draw_text_center(160, 114, "NO KNOB STAGES LOADED", kColDim, 1);
        c.draw_softkeys("B1:MAP", "B2:HEAR TARGET", "B3:LOCK IN!");
        return;
    }

    // =========================================================================
    // VIEW A: CALM FX SANDBOX OR INLINE FX INFO CARD (Learn + Hear Live!)
    // =========================================================================
    if (klab.explore_mode || klab.peek_info) {
        Knob uk[3] = {Knob::K1, Knob::K2, Knob::K3};
        KnobFxParam ufx[3] = {KnobFxParam::LowPass, KnobFxParam::Resonance, KnobFxParam::HighPass};
        int ucnt = e.knob_lab_unique_fx(l, uk, ufx);
        if (ucnt <= 0) ucnt = 1;

        int fi = klab.explore_mode ? (klab.explore_fx_idx % ucnt) : 0;
        Knob focus_knob = uk[fi];
        KnobFxParam focus_fx = ufx[fi];
        if (klab.peek_info) {
            const KnobTarget& kt = cart.knob_pool[pool_idx];
            focus_knob = kt.knob;
            focus_fx = kt.fx;
        }
        int knum = static_cast<int>(focus_knob) - static_cast<int>(Knob::K1) + 1;
        float val = clampf(knob_lab_fx_value(klab, focus_fx), 0.0f, 1.0f);

        c.fill_rect(0, 0, kScreenW, 19, kColHeader);
        c.fill_rect(0, 18, kScreenW, 1, kColBorder);
        c.draw_text(8, 6, klab.peek_info ? "FX INFO CARD" : "FX SANDBOX (EXPLORE)",
                    klab.peek_info ? kColAmber : accent, 1, 26);

        if (klab.explore_mode && ucnt > 1) {
            char fnum[12];
            fmt_int(fnum, sizeof(fnum), fi + 1);
            str_append(fnum, sizeof(fnum), "/");
            str_append_int(fnum, sizeof(fnum), ucnt);
            c.draw_text_right(312, 6, fnum, kColText, 1);
            int dx0 = 282 - ucnt * 9;
            for (int i = 0; i < ucnt; ++i) {
                bool act = (i == fi);
                c.fill_rect(dx0 + i * 9, act ? 7 : 8, act ? 5 : 4, act ? 5 : 3, act ? accent : kColBorder);
            }
        } else {
            c.draw_text_right(312, 6, klab.explore_beat ? "BEAT LOOP" : "CLEAN CHORD",
                              klab.explore_beat ? kColAmber : kColGreen, 1);
        }

        // Single calm FX Sandbox card (x=10, y=24, w=300, h=194)
        c.fill_rect(10, 24, 300, 194, kColPanel);
        c.draw_rect(10, 24, 300, 194, accent);
        c.fill_rect(10, 24, 3, 194, accent);

        c.draw_text(20, 31, Engine::fx_full_name(focus_fx), accent, 1, 26);

        // Live active knob value pill on top right
        char kpill[16] = "K";
        str_append_int(kpill, sizeof(kpill), knum);
        str_append(kpill, sizeof(kpill), ": ");
        str_append_int(kpill, sizeof(kpill), static_cast<int>(val * 100.0f + 0.5f));
        str_append(kpill, sizeof(kpill), "%");
        c.fill_rect(236, 28, 66, 13, kColPanelHi);
        c.draw_rect(236, 28, 66, 13, accent);
        c.draw_text_center(269, 31, kpill, kColText, 1);

        // Live Sound-Shape Visualizer (x=20, y=46, w=280, h=42)
        draw_fx_curve(c, 20, 46, 280, 42, focus_fx, klab, accent, e.time_sec());

        // Plain-English WHAT IT DOES & HOW IT SOUNDS
        c.draw_text(20, 95, "WHAT IT DOES", kColCyan, 1);
        c.draw_text_wrapped(20, 107, 46, 2, Engine::fx_what_desc(focus_fx), kColText);

        c.draw_text(20, 137, "HOW IT SOUNDS", kColAmber, 1);
        c.draw_text_wrapped(20, 149, 46, 2, Engine::fx_sound_desc(focus_fx), kColText);

        c.fill_rect(20, 181, 280, 1, kColBorder);
        if (klab.peek_info) {
            c.draw_text_center(160, 195, "PRESS B2, B3 OR WHEEL TO RETURN", kColDim, 1);
            c.draw_softkeys("B1:MAP", "B2:RESUME", "B3:RESUME");
        } else if (klab.feedback_timer > 0.0f && klab.feedback_msg[0]) {
            c.draw_text_center(160, 195, klab.feedback_msg, kColAmber, 1);
            c.draw_softkeys("B1:MAP", klab.explore_beat ? "B2:CHORD" : "B2:BEAT", "B3:CHALLENGE!");
        } else if (klab.explore_swept) {
            const char* msg = (ucnt > 1)
                ? "HEAR THAT? WHEEL: NEXT FX  |  B3: TEST EAR!"
                : "HEAR THAT? PRESS B3 FOR THE EAR CHALLENGE!";
            c.draw_text_center(160, 195, msg, kColGreen, 1);
            c.draw_softkeys("B1:MAP", klab.explore_beat ? "B2:CHORD" : "B2:BEAT", "B3:CHALLENGE!");
        } else {
            char hint[48] = "TWIST K";
            str_append_int(hint, sizeof(hint), knum);
            str_append(hint, sizeof(hint), (ucnt > 1) ? " TO HEAR IT!  WHEEL: NEXT FX" : " TO HEAR IT!  TAP PADS TO PLAY");
            c.draw_text_center(160, 195, hint, kColDim, 1);
            c.draw_softkeys("B1:MAP", klab.explore_beat ? "B2:CHORD" : "B2:BEAT", "B3:CHALLENGE!");
        }
        return;
    }

    // =========================================================================
    // VIEW B: ANTI-BRUTE-FORCE EAR CHALLENGE (A/B Listen + B3 Lock In!)
    // =========================================================================
    const KnobTarget& kt = cart.knob_pool[pool_idx];

    c.fill_rect(0, 0, kScreenW, 19, kColHeader);
    c.fill_rect(0, 18, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, l.title, accent, 1, 24);

    char stbuf[12];
    fmt_int(stbuf, sizeof(stbuf), cur_st);
    str_append(stbuf, sizeof(stbuf), "/");
    str_append_int(stbuf, sizeof(stbuf), total_st);
    c.draw_text_center(176, 6, stbuf, kColText, 1);

    char trbuf[24];
    str_copy(trbuf, sizeof(trbuf), klab.blind_mode ? "BLIND  T:" : "GUIDED T:");
    str_append_int(trbuf, sizeof(trbuf), klab.tries_left);
    c.draw_text_right(314, 6, trbuf, klab.blind_mode ? kColGold : kColCyan, 1);

    // Top Prompt + Live Curve Card (x=8, y=23, w=304, h=64)
    c.fill_rect(8, 23, 304, 64, kColPanel);
    c.draw_rect(8, 23, 304, 64, klab.reveal_active ? (klab.reveal_passed ? kColGreen : kColRed) : accent);
    c.fill_rect(8, 23, 3, 64, accent);

    c.draw_text(16, 28, kt.label, accent, 1, 24);
    c.draw_text_wrapped(16, 41, 28, 3, kt.cue, kColText);
    if (kt.needs_headphones) {
        c.draw_text(16, 74, "HEADPHONES RECOMMENDED", kColAmber, 1);
    } else {
        c.draw_text(16, 74, klab.peeking_target ? "HEARING TARGET (B)" : "HEARING YOUR MIX (A)",
                    klab.peeking_target ? kColAmber : kColDim, 1);
    }

    // Right-side live FX curve for YOUR current knob position (never reveals target in Blind!)
    draw_fx_curve(c, 190, 28, 116, 54, kt.fx, klab, klab.peeking_target ? kColAmber : accent, e.time_sec());

    // Active-Only Knob Meter(s) (y=93..180) - ZERO "UNUSED ON STAGE" clutter!
    const int active_cnt = (kt.knob2 != Knob::Count) ? 2 : 1;
    const int card_h = (active_cnt == 1) ? 62 : 40;
    const int start_y = (active_cnt == 1) ? 104 : 94;

    for (int idx = 0; idx < active_cnt; ++idx) {
        Knob knob_enum = (idx == 0) ? kt.knob : kt.knob2;
        KnobFxParam fx = (idx == 0) ? kt.fx : kt.fx2;
        float tgt = (idx == 0) ? kt.target : kt.target2;
        int k = clampi(static_cast<int>(knob_enum) - static_cast<int>(Knob::K1), 0, 2);
        float val = clampf(knob_lab_fx_value(klab, fx), 0.0f, 1.0f);
        float tol = (kt.tolerance > 0.02f) ? kt.tolerance : 0.09f;
        float eff_tol = klab.blind_mode ? (tol + 0.02f) : tol;
        bool in_zone = (fabsf_mq(val - tgt) <= eff_tol);
        bool hooked = klab.hooked[k];
        bool show_target = (!klab.blind_mode) || klab.reveal_active;

        int ry = start_y + idx * (card_h + 6);
        uint32_t rbr = klab.reveal_active
            ? (klab.reveal_passed ? kColGreen : kColRed)
            : ((show_target && in_zone && hooked) ? kColGreen : kColCyan);

        c.fill_rect(8, ry, 304, card_h, kColPanelHi);
        c.draw_rect(8, ry, 304, card_h, rbr);

        char klbl[28] = "K";
        str_append_int(klbl, sizeof(klbl), k + 1);
        str_append(klbl, sizeof(klbl), " ");
        str_append(klbl, sizeof(klbl), Engine::fx_param_name(fx));
        c.draw_text(16, ry + 6, klbl, kColText, 1);

        if (!hooked) {
            char hmsg[24] = "TWIST K";
            str_append_int(hmsg, sizeof(hmsg), k + 1);
            str_append(hmsg, sizeof(hmsg), " TO START");
            c.draw_text_right(302, ry + 6, hmsg, kColAmber, 1);
        } else if (klab.reveal_active) {
            char rmsg[24] = "TARGET: ";
            str_append_int(rmsg, sizeof(rmsg), static_cast<int>(tgt * 100.0f + 0.5f));
            str_append(rmsg, sizeof(rmsg), "%");
            c.draw_text_right(302, ry + 6, rmsg, kColGold, 1);
        } else if (klab.blind_mode) {
            c.draw_text_right(302, ry + 6, "DIAL BY EAR -> B3 LOCK", kColGold, 1);
        } else {
            c.draw_text_right(302, ry + 6, in_zone ? "IN TARGET! B3 LOCK" : "AIM GOLD ZONE",
                              in_zone ? kColGreen : kColGold, 1);
        }

        const int bx = 16, by = ry + (active_cnt == 1 ? 26 : 21), bw = 244, bh = (active_cnt == 1 ? 16 : 12);
        c.fill_rect(bx, by, bw, bh, kColInset);
        c.draw_rect(bx, by, bw, bh, kColBorder);

        int fill_w = static_cast<int>(static_cast<float>(bw - 4) * val);
        uint32_t bar_col = (show_target && in_zone && hooked) ? kColGreen : kColCyan;
        if (fill_w > 0) c.fill_rect(bx + 2, by + 2, fill_w, bh - 4, bar_col);

        if (show_target) {
            float lo = clampf(tgt - eff_tol, 0.0f, 1.0f);
            float hi = clampf(tgt + eff_tol, 0.0f, 1.0f);
            int zx0 = bx + 2 + static_cast<int>(static_cast<float>(bw - 4) * lo);
            int zx1 = bx + 2 + static_cast<int>(static_cast<float>(bw - 4) * hi);
            int zw = (zx1 - zx0 < 6) ? 6 : (zx1 - zx0);
            if (zx0 + zw > bx + bw - 1) zx0 = bx + bw - 1 - zw;
            uint32_t zcol = (in_zone && hooked) ? kColGreen : kColGold;
            c.draw_rect(zx0, by - 2, zw, bh + 4, zcol);
            c.fill_rect(zx0, by - 2, 2, bh + 4, zcol);
            c.fill_rect(zx0 + zw - 2, by - 2, 2, bh + 4, zcol);
        }

        char pbuf[8];
        fmt_int(pbuf, sizeof(pbuf), static_cast<int>(val * 100.0f + 0.5f));
        str_append(pbuf, sizeof(pbuf), "%");
        c.draw_text_right(302, by + (bh - 8) / 2, pbuf, kColText, 1);

        if (active_cnt == 1) {
            c.draw_text(16, ry + 48, "B2: HEAR TARGET  |  WHEEL: FX INFO CARD", kColDim, 1);
        }
    }

    // Single Clean Coaching / A-B Feedback Strip (y=188..216)
    bool has_fb = (klab.feedback_timer > 0.0f && klab.feedback_msg[0]);
    uint32_t fb_border = klab.reveal_active ? (klab.reveal_passed ? kColGreen : kColRed)
                                            : (klab.peeking_target ? kColAmber : (has_fb ? kColGold : kColBorder));
    uint32_t fb_bg = klab.reveal_active
        ? (g_theme.is_light ? kColPanelHi : scale_col(klab.reveal_passed ? kColGreen : kColRed, 0.16f))
        : (klab.peeking_target ? (g_theme.is_light ? kColPanelHi : scale_col(kColAmber, 0.22f)) : kColPanel);

    c.fill_rect(8, 188, 304, 28, fb_bg);
    c.draw_rect(8, 188, 304, 28, fb_border);
    if (klab.reveal_active) {
        c.draw_text_center(160, 198,
                           klab.reveal_passed ? (klab.feedback_msg[0] ? klab.feedback_msg : "NAILED IT! GREAT EAR!")
                                              : "OUT OF TRIES - SEE GOLD TARGET ABOVE!",
                           klab.reveal_passed ? kColGreen : kColRed, 1);
    } else if (klab.peeking_target) {
        c.draw_text_center(160, 198, "HEARING TARGET (B) - LISTEN CLOSELY!", kColAmber, 1);
    } else if (has_fb) {
        c.draw_text_center(160, 198, klab.feedback_msg, kColGold, 1);
    } else {
        c.draw_text_center(160, 198, "B2: HEAR TARGET  |  B3: LOCK IN!  |  WHEEL: INFO", kColDim, 1);
    }

    c.draw_softkeys("B1:MAP", "B2:HEAR TARGET", klab.reveal_active ? "B3:NEXT" : "B3:LOCK IN!");
}

void draw_chop_lab(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];
    const ChopLabState& cl = e.chop_lab();
    const RunStats& st = e.stats();

    uint32_t coral = g_theme.is_light ? scale_col(to_col(kHubColors[6]), 0.50f) : to_col(kHubColors[6]);
    int slice_count = clampi(cl.slice_count > 0 ? cl.slice_count : 4, 1, 8);
    const WaveformPeaks* pk = e.audio().backing_peaks(cl.source_slot);
    const SampleSlot& ss = e.audio().slot_info(cl.source_slot);
    float total_ms = (ss.loaded && ss.length > 0)
        ? (static_cast<float>(ss.length) * 1000.0f / static_cast<float>(kSampleRate))
        : 2000.0f;
    if (cl.end_ms[slice_count - 1] > total_ms) total_ms = cl.end_ms[slice_count - 1];
    if (total_ms < 100.0f) total_ms = 100.0f;

    if (cl.phase == ChopPhase::Snipe) {
        int cur = clampi(cl.cur_slice, 0, slice_count - 1);
        const ChopSliceDef* sdef = nullptr;
        if (l.sub_offset < cart.chop_pool_count) {
            const ChopLabMeta& cm = cart.chop_pool[l.sub_offset];
            uint16_t si = static_cast<uint16_t>(cm.slice_offset + cur);
            if (si < cart.chop_slice_count) sdef = &cart.chop_slices[si];
        }

        float marker_ms = clampf(cl.marker_ms[cur], 0.0f, total_ms);
        float target_ms = sdef ? sdef->target_ms : marker_ms;
        float end_ms = clampf(cl.end_ms[cur] > marker_ms ? cl.end_ms[cur] : total_ms, marker_ms + 10.0f, total_ms);
        float err_ms = marker_ms - target_ms;
        float abs_err = fabsf_mq(err_ms);
        int err_i = static_cast<int>(err_ms >= 0.0f ? (err_ms + 0.5f) : (err_ms - 0.5f));

        // Header (y=0..19)
        c.fill_rect(0, 0, kScreenW, 19, kColHeader);
        c.fill_rect(0, 18, kScreenW, 1, kColBorder);
        c.draw_text(6, 6, l.title, coral, 1, 24);

        char cpill[16] = "CHOP ";
        str_append_int(cpill, sizeof(cpill), cur + 1);
        str_append(cpill, sizeof(cpill), "/");
        str_append_int(cpill, sizeof(cpill), slice_count);
        c.fill_rect(158, 2, 64, 14, kColPanelHi);
        c.draw_rect(158, 2, 64, 14, coral);
        c.draw_text_center(190, 5, cpill, kColText, 1);
        c.draw_text_right(314, 6, "PART A: CHOP", kColAmber, 1);

        // Zoom window [win_start, win_end] (320ms window centered around marker_ms)
        float win_ms = (total_ms < 320.0f) ? total_ms : 320.0f;
        float win_start = (total_ms > win_ms)
            ? clampf(marker_ms - win_ms * 0.5f, 0.0f, total_ms - win_ms)
            : 0.0f;
        float win_end = win_start + win_ms;
        if (win_end <= win_start) win_end = win_start + 1.0f;

        // Overview bar (8, 22, 228, 17)
        c.fill_rect(8, 22, 228, 17, kColInset);
        c.draw_rect(8, 22, 228, 17, kColBorder);
        if (pk && pk->valid) {
            const int ocy = 30;
            for (int ox = 0; ox < 226; ++ox) {
                int b = clampi((ox * kPeakBins) / 226, 0, kPeakBins - 1);
                int ty = clampi(ocy - (pk->max_val[b] * 6) / 127, 23, 37);
                int by = clampi(ocy - (pk->min_val[b] * 6) / 127, 23, 37);
                if (by < ty) by = ty;
                c.fill_rect(9 + ox, ty, 1, by - ty + 1, kColDim);
            }
        }
        for (int s = 0; s < slice_count; ++s) {
            int tx = 9 + clampi(static_cast<int>((cl.marker_ms[s] / total_ms) * 225.0f), 0, 225);
            uint32_t tc = (s == cur) ? kColGold : (cl.slice_grade[s] > 0 ? kColGreen : kColBorder);
            c.fill_rect(tx, 23, (s == cur) ? 2 : 1, 15, tc);
        }
        {
            int zx0 = 9 + clampi(static_cast<int>((win_start / total_ms) * 225.0f), 0, 225);
            int zx1 = 9 + clampi(static_cast<int>((win_end / total_ms) * 225.0f), 0, 225);
            int zw = (zx1 - zx0 < 8) ? 8 : (zx1 - zx0);
            if (zx0 + zw > 235) zx0 = 235 - zw;
            c.draw_rect(zx0, 22, zw, 17, kColCyan);
        }

        // Right A/B badge (240, 22, 72, 17)
        uint32_t ab_col = cl.ab_sloppy_mode ? kColRed : kColGreen;
        c.fill_rect(240, 22, 72, 17, kColPanelHi);
        c.draw_rect(240, 22, 72, 17, ab_col);
        c.draw_text_center(276, 27, cl.ab_sloppy_mode ? "B:SLOPPY" : "A:CLEAN", ab_col, 1);

        // Zoomed waveform card (8, 41, 304, 116)
        c.fill_rect(8, 41, 304, 116, kColPanel);
        c.draw_rect(8, 41, 304, 116, kColBorder);

        c.draw_text(14, 44, "WIN: 320ms", kColDim, 1);

        uint32_t acc_col = (abs_err <= 12.0f) ? kColGreen : (abs_err <= 22.0f ? kColAmber : kColRed);
        char abuf[22];
        str_copy(abuf, sizeof(abuf), (abs_err <= 12.0f) ? "CLEAN " : (abs_err <= 22.0f ? "CLOSE " : "CLICK! "));
        if (err_i >= 0) str_append(abuf, sizeof(abuf), "+");
        str_append_int(abuf, sizeof(abuf), err_i);
        str_append(abuf, sizeof(abuf), "ms");
        c.fill_rect(104, 42, 112, 11, kColPanelHi);
        c.draw_rect(104, 42, 112, 11, acc_col);
        c.draw_text_center(160, 44, abuf, acc_col, 1);

        bool zc_ok = (abs_err <= 12.0f);
        c.draw_text_right(306, 44, zc_ok ? "0-CROSS: OK" : "MID-CYCLE!", zc_ok ? kColGreen : kColRed, 1);

        // O(W) bipolar zoomed waveform canvas (10, 54, 300, 88) reading ONLY backing_peaks!
        c.fill_rect(10, 54, 300, 88, kColInset);
        c.draw_rect(10, 54, 300, 88, kColBorder);
        const int mid_y = 98;
        c.fill_rect(11, mid_y, 298, 1, kColBorder);

        if (target_ms >= win_start && target_ms <= win_end) {
            int tgx = 10 + clampi(static_cast<int>(((target_ms - win_start) / (win_end - win_start)) * 299.0f), 1, 298);
            int zgw = clampi(static_cast<int>((24.0f / (win_end - win_start)) * 299.0f), 8, 36);
            int zgx = clampi(tgx - zgw / 2, 11, 309 - zgw);
            c.fill_rect(zgx, mid_y - 2, zgw, 5, kColPanelHi);
            c.draw_rect(zgx, mid_y - 2, zgw, 5, kColGreen);
            for (int dy = 56; dy < 140; dy += 4) c.put_pixel(tgx, dy, kColCyan);
        }

        // Sample-accurate raw waveform zoom (renders true audio cycles & zero-crossings!)
        const SampleSlot& src_ss = e.audio().slot_info(cl.source_slot);
        if (src_ss.loaded && src_ss.length > 0) {
            float sr_ms = static_cast<float>(kSampleRate) * 0.001f;
            for (int px = 0; px < 300; ++px) {
                float t0_ms = win_start + (static_cast<float>(px) / 300.0f) * (win_end - win_start);
                float t1_ms = win_start + (static_cast<float>(px + 1) / 300.0f) * (win_end - win_start);
                uint32_t f0 = static_cast<uint32_t>(clampf(t0_ms, 0.0f, total_ms) * sr_ms);
                uint32_t f1 = static_cast<uint32_t>(clampf(t1_ms, 0.0f, total_ms) * sr_ms);
                if (f1 <= f0) f1 = f0 + 1;
                if (f1 > src_ss.length) f1 = src_ss.length;
                int32_t lo = 32767, hi = -32768;
                uint32_t stride = (f1 - f0 > 48u) ? ((f1 - f0) / 48u) : 1u;
                for (uint32_t f = f0; f < f1; f += stride) {
                    int32_t sv = e.audio().raw_sample(cl.source_slot, f);
                    if (sv < lo) lo = sv;
                    if (sv > hi) hi = sv;
                }
                if (hi < lo) { lo = 0; hi = 0; }
                int yt = mid_y - clampi((hi * 40) / 32768, -40, 40);
                int yb = mid_y - clampi((lo * 40) / 32768, -40, 40);
                if (yb < yt) yb = yt;
                bool in_slice = (t0_ms >= marker_ms && t0_ms <= end_ms);
                c.fill_rect(10 + px, yt, 1, yb - yt + 1, in_slice ? kColCyan : kColDim);
            }
        } else if (pk && pk->valid) {
            for (int px = 0; px < 300; ++px) {
                float t_ms = win_start + (static_cast<float>(px) / 299.0f) * (win_end - win_start);
                float fbin = clampf((t_ms / total_ms) * static_cast<float>(kPeakBins - 1),
                                    0.0f, static_cast<float>(kPeakBins - 1));
                int b0 = static_cast<int>(fbin);
                int b1 = (b0 + 1 < kPeakBins) ? (b0 + 1) : b0;
                float frac = fbin - static_cast<float>(b0);
                float maxv = static_cast<float>(pk->max_val[b0]) * (1.0f - frac) +
                             static_cast<float>(pk->max_val[b1]) * frac;
                float minv = static_cast<float>(pk->min_val[b0]) * (1.0f - frac) +
                             static_cast<float>(pk->min_val[b1]) * frac;
                int yt = mid_y - clampi(static_cast<int>(maxv * 38.0f / 127.0f), 0, 40);
                int yb = mid_y - clampi(static_cast<int>(minv * 38.0f / 127.0f), -40, 0);
                if (yb < yt) yb = yt;
                bool in_slice = (t_ms >= marker_ms && t_ms <= end_ms);
                c.fill_rect(10 + px, yt, 1, yb - yt + 1, in_slice ? kColCyan : kColDim);
            }
        }

        // Placed slice markers [1]..[N]
        for (int s = 0; s < slice_count; ++s) {
            if (s == cur) continue;
            if (cl.marker_ms[s] < win_start || cl.marker_ms[s] > win_end) continue;
            int sx = 10 + clampi(static_cast<int>(((cl.marker_ms[s] - win_start) / (win_end - win_start)) * 299.0f), 1, 297);
            uint32_t scol = (cl.slice_grade[s] == 3) ? kColGreen : (cl.slice_grade[s] == 2 ? kColAmber : kColDim);
            c.fill_rect(sx, 55, 1, 86, scol);
            char mb[6] = "[";
            str_append_int(mb, sizeof(mb), s + 1);
            str_append(mb, sizeof(mb), "]");
            int bx = clampi(sx - 8, 12, 290);
            c.fill_rect(bx, 56, 19, 10, kColPanelHi);
            c.draw_rect(bx, 56, 19, 10, scol);
            c.draw_text_center(bx + 9, 58, mb, scol, 1);
        }

        // Color-coded active scrub bar
        {
            int mx = 10 + clampi(static_cast<int>(((marker_ms - win_start) / (win_end - win_start)) * 299.0f), 2, 297);
            c.fill_rect(mx - 1, 55, 2, 86, acc_col);
            char cur_b[6] = "[";
            str_append_int(cur_b, sizeof(cur_b), cur + 1);
            str_append(cur_b, sizeof(cur_b), "]");
            int bx = clampi(mx - 9, 12, 290);
            c.fill_rect(bx, 129, 19, 11, acc_col);
            c.draw_text_center(bx + 9, 131, cur_b, g_theme.is_light ? kColPanel : kColBg, 1);
        }

        if (cl.ab_sloppy_mode) {
            float slp_ms = clampf(target_ms + 38.0f, 0.0f, total_ms);
            if (slp_ms >= win_start && slp_ms <= win_end) {
                int bx = 10 + clampi(static_cast<int>(((slp_ms - win_start) / (win_end - win_start)) * 299.0f), 2, 297);
                c.fill_rect(bx, 55, 2, 86, kColRed);
                c.fill_rect(clampi(bx - 5, 12, 296), 56, 11, 10, kColRed);
                c.draw_text_center(clampi(bx, 17, 301), 58, "B", g_theme.is_light ? kColPanel : kColBg, 1);
            }
        }

        // Live sweeping playhead (preview_timer)
        if (cl.preview_timer > 0.0f && cl.preview_len_ms > 1.0f) {
            float len_s = clampf(cl.preview_len_ms * 0.001f, 0.05f, 2.0f);
            float elapsed_ms = clampf((len_s - cl.preview_timer) * 1000.0f, 0.0f, cl.preview_len_ms);
            float ph_ms = cl.preview_start_ms + elapsed_ms;
            if (ph_ms >= win_start && ph_ms <= win_end) {
                int phx = 10 + clampi(static_cast<int>(((ph_ms - win_start) / (win_end - win_start)) * 299.0f), 1, 298);
                c.fill_rect(phx, 55, 2, 86, kColText);
            }
        }

        // Accuracy tuning bar (14, 144, 292, 9)
        c.fill_rect(14, 144, 292, 9, kColInset);
        c.draw_rect(14, 144, 292, 9, kColBorder);
        c.fill_rect(141, 145, 38, 7, kColPanelHi);
        c.fill_rect(160, 143, 1, 11, kColText);
        float norm_err = clampf(err_ms / 60.0f, -1.0f, 1.0f);
        int nx = 160 + static_cast<int>(norm_err * 140.0f);
        c.fill_rect(clampi(nx - 3, 15, 300), 145, 6, 7, acc_col);

        // A/B compare strip (8, 159, 304, 27)
        c.fill_rect(8, 159, 304, 27, kColPanel);
        c.draw_rect(8, 159, 304, 27, cl.ab_sloppy_mode ? kColRed : kColBorder);
        c.fill_rect(13, 161, 68, 11, !cl.ab_sloppy_mode ? kColPanelHi : kColInset);
        c.draw_rect(13, 161, 68, 11, !cl.ab_sloppy_mode ? kColGreen : kColBorder);
        c.draw_text_center(47, 163, "A:CLEAN", !cl.ab_sloppy_mode ? kColGreen : kColDim, 1);

        c.fill_rect(85, 161, 58, 11, cl.ab_sloppy_mode ? kColPanelHi : kColInset);
        c.draw_rect(85, 161, 58, 11, cl.ab_sloppy_mode ? kColAmber : kColBorder);
        c.draw_text_center(114, 163, "B:YOURS", cl.ab_sloppy_mode ? kColAmber : kColDim, 1);

        if (sdef && sdef->label[0]) {
            char slbl[24] = "SLICE: ";
            str_append(slbl, sizeof(slbl), sdef->label);
            c.draw_text_right(306, 164, slbl, coral, 1);
        } else {
            c.draw_text_right(306, 164, "B2 TO COMPARE", kColDim, 1);
        }

        if (cl.feedback_timer > 0.0f && cl.feedback_msg[0]) {
            c.draw_text_center(160, 175, cl.feedback_msg, kColGold, 1);
        } else {
            c.draw_text_center(160, 175, "WHY: 0-CROSS = CLEAN HIT, MID-CYCLE = CLICK!", kColDim, 1);
        }

        // Bottom instruction strip (8, 189, 304, 30)
        c.fill_rect(8, 189, 304, 30, kColPanel);
        c.draw_rect(8, 189, 304, 30, kColBorder);
        c.draw_text_center(160, 194, "WHEEL:SCRUB  SHIFT:10ms  PAD1-8:PREVIEW", kColText, 1);
        c.draw_text_center(160, 206, "GREEN = CLEAN ZERO-CROSS | B3:LOCK SLICE!", kColGreen, 1);

        c.draw_softkeys("B1:MAP", "B2:A/B HEAR", (cur + 1 >= slice_count) ? "B3:FLIP IT!" : "B3:SLICE!");
        return;
    }

    // Part B: ChopPhase::Flip & ChopPhase::Jam
    bool is_jam = (cl.phase == ChopPhase::Jam);
    c.fill_rect(0, 0, kScreenW, 18, kColHeader);
    c.draw_text(6, 5, l.title, coral, 1, 24);
    c.fill_rect(158, 2, 62, 12, kColPanelHi);
    c.draw_rect(158, 2, 62, 12, is_jam ? kColGreen : kColCyan);
    c.draw_text_center(189, 4, is_jam ? "FREE JAM" : "FLIP HWY", is_jam ? kColGreen : kColCyan, 1);
    c.draw_text_right(314, 5, is_jam ? "JAM MODE" : "PART B: FLIP", kColAmber, 1);

    float total_beats = static_cast<float>((l.bars > 0 ? l.bars : 2) * 4);
    float prog = is_jam ? 1.0f : clampf(e.song_beat() / (total_beats > 0.0f ? total_beats : 1.0f), 0.0f, 1.0f);
    c.fill_rect(0, 16, 246, 2, kColInset);
    c.fill_rect(0, 16, static_cast<int>(246.0f * prog), 2, is_jam ? kColGreen : kColCyan);

    // 4-lane highway (y=18..169, hit_y=158)
    const int hw_top = 18, hw_bot = 169, hit_y = 158;
    const float beats_visible = 2.2f;
    const float px_per_beat = static_cast<float>(hit_y - hw_top) / beats_visible;
    const int lane_x[4] = {4, 64, 124, 184};
    const int lane_w = 56;

    for (int lane = 0; lane < 4; ++lane) {
        c.fill_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, kColInset);
        float fl = e.lane_flash(lane);
        if (fl > 0.01f) {
            uint8_t a = static_cast<uint8_t>(clampi(static_cast<int>(fl * 90.0f), 0, 90));
            c.blend_rect(lane_x[lane], hw_top, lane_w, hw_bot - hw_top, e.lane_flash_color(lane), a);
        }
        c.fill_rect(lane_x[lane] - 2, hw_top, 1, hw_bot - hw_top, kColBorder);
    }
    c.fill_rect(244, hw_top, 2, hw_bot - hw_top, kColBorder);

    float cur_beat = e.song_beat();
    if (is_jam) {
        int pb = (cur_beat >= 0.0f) ? (static_cast<int>(floorf_mq(cur_beat)) % 4) : 0;
        c.fill_rect(12, 32, 222, 68, kColPanel);
        c.draw_rect(12, 32, 222, 68, kColGreen);
        c.draw_text_center(123, 40, "FREE CHOP JAM!", kColGreen, 2);
        c.draw_text_center(123, 64, "TAP C1-C8 TO RE-FLIP YOUR CHOPS!", kColText, 1);
        for (int b = 0; b < 4; ++b) {
            int bx = 58 + b * 34;
            bool act = (b == pb);
            c.fill_rect(bx, 79, 26, 14, act ? kColGreen : kColInset);
            c.draw_rect(bx, 79, 26, 14, act ? kColText : kColBorder);
            char bn[4];
            fmt_int(bn, sizeof(bn), b + 1);
            c.draw_text_center(bx + 13, 82, bn, act ? (g_theme.is_light ? kColPanel : kColBg) : kColDim, 1);
        }
        if (cl.feedback_timer > 0.0f && cl.feedback_msg[0]) {
            c.fill_rect(24, 114, 198, 22, kColPanelHi);
            c.draw_rect(24, 114, 198, 22, kColGold);
            c.draw_text_center(123, 121, cl.feedback_msg, kColGold, 1);
        }
    } else {
        int first_b = static_cast<int>(floorf_mq(cur_beat - 0.5f));
        int last_b = static_cast<int>(floorf_mq(cur_beat + beats_visible + 1.0f));
        for (int b = first_b; b <= last_b; ++b) {
            float db = static_cast<float>(b) - cur_beat;
            int y = hit_y - static_cast<int>(db * px_per_beat);
            if (y >= hw_top && y < hw_bot) {
                bool is_bar = (b >= 0 && (b % 4 == 0));
                c.fill_rect(4, y, 236, is_bar ? 2 : 1, is_bar ? kColDim : kColBorder);
            }
        }

        c.fill_rect(4, hit_y - 2, 236, 4, kColBorder);
        for (int lane = 0; lane < 4; ++lane) {
            float fl = e.lane_flash(lane);
            uint32_t rc = (fl > 0.05f) ? e.lane_flash_color(lane) : kColDim;
            c.fill_rect(lane_x[lane] + 2, hit_y - 6, lane_w - 4, 12, kColPanel);
            c.draw_rect(lane_x[lane] + 2, hit_y - 6, lane_w - 4, 12, rc);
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
            int nh = 15;
            int ny = y - nh / 2;

            uint32_t col = to_col(kRowColors[row]);
            if (n.missed) col = scale_col(kColRed, 0.5f);
            else if (g_theme.is_light) col = scale_col(col, 0.65f);

            c.fill_rect(nx, ny, nw, nh, col);
            c.draw_rect(nx, ny, nw, nh, kColBorder);
            c.fill_rect(nx + 9, ny + 3, nw - 18, 9, kColPanel);
            char pbuf[10] = "C";
            str_append_int(pbuf, sizeof(pbuf), dp + 1);
            c.draw_text_center(nx + nw / 2, ny + 4, pbuf, kColText, 1);
        }

        if (cur_beat < 0.0f) {
            int count_num = static_cast<int>(floorf_mq(-cur_beat)) + 1;
            c.blend_rect(44, 58, 160, 52, kColPanel, 225);
            c.draw_rect(44, 58, 160, 52, kColCyan);
            c.draw_text_center(124, 66, cl.demo_flip ? "DEMO FLIP" : "GET READY", kColAmber, 1);
            char cbuf[8];
            fmt_int(cbuf, sizeof(cbuf), count_num);
            c.draw_text_center(124, 83, cbuf, kColText, 2);
        }

        if (!cl.demo_flip && st.grade_timer > 0.0f && st.last_grade != HitGrade::None) {
            const char* gtxt = (st.last_grade == HitGrade::Perfect) ? "PERFECT!" :
                               (st.last_grade == HitGrade::Good) ? "GOOD!" : "MISS";
            uint32_t gcol = (st.last_grade == HitGrade::Perfect) ? kColGreen :
                            (st.last_grade == HitGrade::Good) ? kColAmber : kColRed;
            c.blend_rect(58, 126, 132, 18, kColPanel, 220);
            c.draw_rect(58, 126, 132, 18, gcol);
            c.draw_text_center(124, 131, gtxt, gcol, 1);
        }
    }

    // Compact Right HUD (x=246..319, y=18..169)
    {
        const int hx = 250;
        c.fill_rect(246, 18, 74, 151, kColPanel);
        c.draw_text(hx, 23, "SCORE", kColDim, 1);
        char sbuf[16];
        fmt_uint(sbuf, sizeof(sbuf), st.score);
        c.draw_text(hx, 33, sbuf, kColText, 1);

        c.draw_text(hx, 47, "COMBO", kColDim, 1);
        char cbuf[16];
        fmt_int(cbuf, sizeof(cbuf), st.combo);
        c.draw_text(hx, 57, cbuf, (st.combo >= 10) ? kColGold : kColCyan, 1);

        c.draw_text(hx, 71, "ACC", kColDim, 1);
        uint16_t judged = st.perfect_count + st.good_count + st.miss_count;
        uint8_t acc = (judged > 0) ? Engine::compute_accuracy(st.perfect_count, st.good_count, judged) : 100;
        char abuf[12];
        fmt_int(abuf, sizeof(abuf), acc);
        str_append(abuf, sizeof(abuf), "%");
        c.draw_text(hx, 81, abuf, (acc >= 85) ? kColGreen : kColAmber, 1);

        char spbuf[16] = "SPD ";
        str_append_int(spbuf, sizeof(spbuf), e.speed_percent());
        str_append(spbuf, sizeof(spbuf), "%");
        c.draw_text(hx, 96, spbuf, kColDim, 1);

        c.fill_rect(hx, 108, 64, 1, kColBorder);
        c.draw_text(hx, 113, "CHOPS", kColDim, 1);
        for (int s = 0; s < slice_count; ++s) {
            int cx = hx + (s & 3) * 16;
            int cy = 125 + (s >> 2) * 18;
            uint32_t gcol = (cl.slice_grade[s] == 3) ? kColGreen :
                            (cl.slice_grade[s] == 2) ? kColAmber :
                            (cl.slice_grade[s] == 1) ? kColRed : kColBorder;
            c.fill_rect(cx, cy, 14, 14, kColInset);
            c.draw_rect(cx, cy, 14, 14, gcol);
            char cn[4];
            fmt_int(cn, sizeof(cn), s + 1);
            c.draw_text_center(cx + 7, cy + 4, cn, gcol, 1);
        }
    }

    // Docked live chop pad strip (y=171..218)
    c.fill_rect(4, 171, 312, 48, kColPanel);
    c.draw_rect(4, 171, 312, 48, kColBorder);
    if (slice_count <= 4) {
        for (int s = 0; s < slice_count; ++s) {
            int cx = 8 + s * 77;
            int cy = 174;
            int cw = 74;
            int ch = 42;
            float fl = e.pad_flash(s);
            uint32_t rcol = to_col(kRowColors[pad_row(s)]);
            uint32_t accent = g_theme.is_light ? scale_col(rcol, 0.55f) : rcol;
            c.fill_rect(cx, cy, cw, ch, fl > 0.1f ? kColPanelHi : kColInset);
            c.draw_rect(cx, cy, cw, ch, fl > 0.1f ? kColText : accent);

            char clbl[6] = "C";
            str_append_int(clbl, sizeof(clbl), s + 1);
            c.draw_text(cx + 4, cy + 3, clbl, accent, 1);

            if (pk && pk->valid) {
                float s0 = cl.marker_ms[s];
                float s1 = (cl.end_ms[s] > s0) ? cl.end_ms[s] : total_ms;
                int wy = cy + 26;
                for (int wx = 0; wx < cw - 10; ++wx) {
                    float t_ms = s0 + (static_cast<float>(wx) / static_cast<float>(cw - 11)) * (s1 - s0);
                    int b = clampi(static_cast<int>((t_ms / total_ms) * kPeakBins), 0, kPeakBins - 1);
                    int yt = clampi(wy - (pk->max_val[b] * 11) / 127, cy + 14, cy + ch - 3);
                    int yb = clampi(wy - (pk->min_val[b] * 11) / 127, cy + 14, cy + ch - 3);
                    if (yb < yt) yb = yt;
                    c.fill_rect(cx + 5 + wx, yt, 1, yb - yt + 1, fl > 0.1f ? kColText : accent);
                }
            }
        }
    } else {
        for (int s = 0; s < slice_count; ++s) {
            int col = s & 3;
            int row = s >> 2;
            int disp_row = 1 - row;
            int cx = 8 + col * 77;
            int cy = 174 + disp_row * 22;
            int cw = 74;
            int ch = 20;
            float fl = e.pad_flash(s);
            uint32_t rcol = to_col(kRowColors[pad_row(s)]);
            uint32_t accent = g_theme.is_light ? scale_col(rcol, 0.55f) : rcol;
            c.fill_rect(cx, cy, cw, ch, fl > 0.1f ? kColPanelHi : kColInset);
            c.draw_rect(cx, cy, cw, ch, fl > 0.1f ? kColText : accent);

            char clbl[6] = "C";
            str_append_int(clbl, sizeof(clbl), s + 1);
            c.draw_text(cx + 3, cy + 6, clbl, accent, 1);

            if (pk && pk->valid) {
                float s0 = cl.marker_ms[s];
                float s1 = (cl.end_ms[s] > s0) ? cl.end_ms[s] : total_ms;
                int wy = cy + 10;
                for (int wx = 0; wx < 44; ++wx) {
                    float t_ms = s0 + (static_cast<float>(wx) / 43.0f) * (s1 - s0);
                    int b = clampi(static_cast<int>((t_ms / total_ms) * kPeakBins), 0, kPeakBins - 1);
                    int yt = clampi(wy - (pk->max_val[b] * 7) / 127, cy + 2, cy + ch - 3);
                    int yb = clampi(wy - (pk->min_val[b] * 7) / 127, cy + 2, cy + ch - 3);
                    if (yb < yt) yb = yt;
                    c.fill_rect(cx + 25 + wx, yt, 1, yb - yt + 1, fl > 0.1f ? kColText : accent);
                }
            }
        }
    }

    c.draw_softkeys("B1:RE-CHOP",
                    cl.demo_flip ? "B2:PLAY FLIP" : "B2:DEMO FLIP",
                    is_jam ? "B3:DONE!" : "B3:FREE JAM");
}

void draw_scale_lab(Canvas& c, const Engine& e) {
    const Cartridge& cart = e.cartridge();
    const LessonDef& l = cart.lessons[e.selected_lesson()];
    const ScaleLabState& slab = e.scale_lab();
    const RunStats& st = e.stats();

    const ScaleLabMeta* sm = (l.sub_offset < cart.scale_pool_count) ? &cart.scale_pool[l.sub_offset] : nullptr;
    uint32_t cobalt = g_theme.is_light ? scale_col(to_col(kHubColors[7]), 0.50f) : to_col(kHubColors[7]);

    // Header (y=0..19)
    c.fill_rect(0, 0, kScreenW, 19, kColHeader);
    c.fill_rect(0, 18, kScreenW, 1, kColBorder);
    c.draw_text(6, 6, l.title, cobalt, 1, 24);

    c.fill_rect(154, 2, 78, 14, kColPanelHi);
    c.draw_rect(154, 2, 78, 14, cobalt);
    c.draw_text_center(193, 5, "16-LVL SCALE", kColText, 1);

    char rinfo[20];
    fmt_int(rinfo, sizeof(rinfo), static_cast<int>(l.bpm + 0.5f));
    str_append(rinfo, sizeof(rinfo), " BPM ");
    str_append(rinfo, sizeof(rinfo), (sm && sm->root_name[0]) ? sm->root_name : "D2");
    c.draw_text_right(314, 6, rinfo, kColAmber, 1);

    // Left 4x4 Scale Keyboard (gx0=8, gy0=36, cell=34, gap=3, disp_row = 3 - row)
    c.draw_text(8, 24, slab.show_degrees ? "PADS: DEGREES" : "PADS: NOTES", kColDim, 1);
    if (slab.octave_shift != 0) {
        char obuf[10] = "OCT";
        if (slab.octave_shift > 0) str_append(obuf, sizeof(obuf), "+");
        str_append_int(obuf, sizeof(obuf), slab.octave_shift);
        c.draw_text_right(153, 24, obuf, kColGold, 1);
    }

    float cur_beat = e.song_beat();
    float loop_beats = static_cast<float>((l.bars > 0 ? l.bars : 2) * 4);
    float loop_pos = -1.0f;
    if (cur_beat >= 0.0f && loop_beats > 0.1f) {
        if (!slab.demo_playing && slab.stage == ScaleStage::Phrase && cur_beat >= loop_beats) {
            loop_pos = loop_beats - 0.001f;
        } else {
            loop_pos = cur_beat - floorf_mq(cur_beat / loop_beats) * loop_beats;
        }
    }

    int active_target_pad = -1;
    if (slab.stage == ScaleStage::Phrase && loop_pos >= 0.0f) {
        for (uint16_t i = 0; i < l.note_count; ++i) {
            if (!slab.demo_playing && (l.notes[i].hit || l.notes[i].missed)) continue;
            float db = l.notes[i].beat - loop_pos;
            if (db >= -0.15f && db <= 0.45f) {
                active_target_pad = l.notes[i].display_pad;
                break;
            }
        }
    }

    const int gx0 = 8, gy0 = 36, cell = 34, gap = 3;
    for (int row = 0; row < 4; ++row) {
        int disp_row = 3 - row;
        for (int col = 0; col < 4; ++col) {
            int pad = row * 4 + col;
            int px = gx0 + col * (cell + gap);
            int py = gy0 + disp_row * (cell + gap);
            bool is_root = sm ? ((sm->root_mask & (1u << pad)) != 0) : (pad == 0);
            bool is_fifth = sm ? ((sm->fifth_mask & (1u << pad)) != 0) : (pad == 4);
            float fl = e.pad_flash(pad);
            bool is_target = (pad == active_target_pad);

            uint32_t bg = kColPanel;
            uint32_t br = kColBorder;
            if (fl > 0.05f) {
                bg = kColPanelHi;
                br = (e.pad_flash_grade(pad) == HitGrade::Miss) ? kColRed : kColText;
            } else if (is_target) {
                bg = kColPanelHi;
                br = kColGreen;
            } else if (is_root) {
                bg = kColPanelHi;
                br = kColGold;
            } else if (is_fifth) {
                bg = kColPanelHi;
                br = kColCyan;
            }

            c.fill_rect(px, py, cell, cell, bg);
            c.draw_rect(px, py, cell, cell, br);

            char pnum[4];
            fmt_int(pnum, sizeof(pnum), pad + 1);
            c.draw_text(px + 2, py + 2, pnum, kColDim, 1);

            if (is_root) {
                c.fill_rect(px + cell - 10, py + 2, 8, 9, kColGold);
                c.draw_text_center(px + cell - 6, py + 3, "R", g_theme.is_light ? kColPanel : kColBg, 1);
            } else if (is_fifth) {
                c.fill_rect(px + cell - 10, py + 2, 8, 9, kColCyan);
                c.draw_text_center(px + cell - 6, py + 3, "5", g_theme.is_light ? kColPanel : kColBg, 1);
            }

            int base_semi = sm ? sm->semitones[pad] : pad;
            int semi = base_semi + slab.octave_shift * 12;
            uint32_t ncol = is_root ? kColGold : (is_fifth ? kColCyan : kColText);
            if (slab.show_degrees) {
                c.draw_text_center(px + cell / 2, py + 19, Engine::scale_degree_label(base_semi), ncol, 1);
            } else {
                char nbuf[10];
                Engine::format_scale_note((sm && sm->root_name[0]) ? sm->root_name : "D2", semi, nbuf, sizeof(nbuf));
                c.draw_text_center(px + cell / 2, py + 19, nbuf, ncol, 1);
            }
        }
    }

    // Right panel (x=159..312, y=24..180)
    // Stage stepper pills (1.ROOT, 2.PHRASE, 3.JAM)
    {
        const char* stg_names[3] = {"1.ROOT", "2.PHRASE", "3.JAM"};
        const int stg_x[3] = {159, 210, 265};
        const int stg_w[3] = {48, 52, 47};
        const uint32_t stg_c[3] = {kColGold, kColCyan, kColGreen};
        int cur_s = static_cast<int>(slab.stage);
        for (int s = 0; s < 3; ++s) {
            bool act = (s == cur_s);
            bool done = (s < cur_s);
            uint32_t sc = act ? stg_c[s] : (done ? kColGreen : kColBorder);
            c.fill_rect(stg_x[s], 24, stg_w[s], 16, act ? kColPanelHi : kColInset);
            c.draw_rect(stg_x[s], 24, stg_w[s], 16, sc);
            c.draw_text_center(stg_x[s] + stg_w[s] / 2, 29, stg_names[s], act ? sc : (done ? kColGreen : kColDim), 1);
        }
    }

    // Current Chord card (x=159, y=44, w=153, h=38)
    c.fill_rect(159, 44, 153, 38, kColPanel);
    c.draw_rect(159, 44, 153, 38, kColBorder);
    {
        int bar = (cur_beat >= 0.0f) ? ((static_cast<int>(floorf_mq(cur_beat)) / 4) % 4) : 0;
        int next_bar = (bar + 1) % 4;
        const char* ch0 = (sm && sm->chords[bar][0]) ? sm->chords[bar] : "Dm9";
        const char* ch1 = (sm && sm->chords[next_bar][0]) ? sm->chords[next_bar] : "G13";

        c.draw_text(165, 48, "CHORD", kColDim, 1);
        char btxt[12] = "BAR ";
        str_append_int(btxt, sizeof(btxt), bar + 1);
        str_append(btxt, sizeof(btxt), "/4");
        c.draw_text_right(306, 48, btxt, kColCyan, 1);

        char chline[28];
        str_copy(chline, sizeof(chline), ch0);
        str_append(chline, sizeof(chline), " -> ");
        str_append(chline, sizeof(chline), ch1);
        c.draw_text(165, 59, chline, kColText, 1, 22);

        int b_in_bar = (cur_beat >= 0.0f) ? (static_cast<int>(floorf_mq(cur_beat)) % 4) : -1;
        for (int b = 0; b < 4; ++b) {
            int dx = 165 + b * 11;
            bool act = (b == b_in_bar);
            uint32_t dc = (b == 0) ? kColGold : kColCyan;
            c.fill_rect(dx, 71, 8, 6, act ? dc : kColInset);
            c.draw_rect(dx, 71, 8, 6, act ? dc : kColBorder);
        }
        char sname_short[16];
        str_copy(sname_short, sizeof(sname_short), (sm && sm->scale_name[0]) ? sm->scale_name : "PENTATONIC");
        c.draw_text_right(306, 70, sname_short, kColDim, 1);
    }

    // Legend & guidance box (x=159, y=86, w=153, h=64)
    c.fill_rect(159, 86, 153, 64, kColPanel);
    c.draw_rect(159, 86, 153, 64, kColBorder);
    c.fill_rect(165, 91, 8, 8, kColGold);
    c.draw_text(176, 92, "ROOT", kColGold, 1);
    c.fill_rect(214, 91, 8, 8, kColCyan);
    c.draw_text(225, 92, "5TH", kColCyan, 1);
    c.draw_text_right(306, 92, "16LVL", kColDim, 1);

    if (slab.feedback_timer > 0.0f && slab.feedback_msg[0]) {
        c.draw_text_wrapped(165, 106, 22, 2, slab.feedback_msg, kColGold);
    } else if (slab.stage == ScaleStage::Root) {
        char rmsg[32] = "ROOT ON BEAT 1 (";
        str_append_int(rmsg, sizeof(rmsg), slab.root_locks);
        str_append(rmsg, sizeof(rmsg), "/4)");
        c.draw_text(165, 106, rmsg, kColGold, 1, 22);
        c.draw_text_wrapped(165, 119, 22, 2, "Anchor the groove with Root pads!", kColText);
    } else if (slab.stage == ScaleStage::Phrase) {
        c.draw_text(165, 106, "PLAY GUIDED PHRASE", kColCyan, 1, 22);
        c.draw_text_wrapped(165, 119, 22, 2, "Follow lit green pads & cue bar!", kColText);
    } else {
        char jmsg[28] = "ANCHORED BARS: ";
        str_append_int(jmsg, sizeof(jmsg), slab.jam_bars_grounded);
        c.draw_text(165, 106, jmsg, kColGreen, 1, 22);
        c.draw_text_wrapped(165, 119, 22, 2, "Improvise! WHEEL=Octave, R/5=Home", kColText);
    }

    // Score / Acc box (x=159, y=154, w=153, h=26)
    c.fill_rect(159, 154, 153, 26, kColPanel);
    c.draw_rect(159, 154, 153, 26, kColBorder);
    {
        c.draw_text(165, 158, "SCORE", kColDim, 1);
        char sbuf[12];
        fmt_uint(sbuf, sizeof(sbuf), st.score);
        c.draw_text(165, 168, sbuf, kColGold, 1);

        c.draw_text(220, 158, "COMBO", kColDim, 1);
        char cbuf[10];
        fmt_int(cbuf, sizeof(cbuf), st.combo);
        c.draw_text(220, 168, cbuf, kColCyan, 1);

        c.draw_text_right(306, 158, "ACC", kColDim, 1);
        uint16_t judged = st.perfect_count + st.good_count + st.miss_count;
        uint8_t acc = (judged > 0) ? Engine::compute_accuracy(st.perfect_count, st.good_count, judged) : 100;
        char abuf[8];
        fmt_int(abuf, sizeof(abuf), acc);
        str_append(abuf, sizeof(abuf), "%");
        c.draw_text_right(306, 168, abuf, (acc >= 85) ? kColGreen : kColAmber, 1);
    }

    // Bottom live bass/melody 8-slot step cue bar (8, 185, 304, 34)
    c.fill_rect(8, 185, 304, 34, kColPanel);
    c.draw_rect(8, 185, 304, 34, kColBorder);
    {
        int bar_idx = (loop_pos >= 0.0f) ? (static_cast<int>(floorf_mq(loop_pos)) / 4) : 0;
        float bar0 = static_cast<float>(bar_idx * 4);
        int cur_slot = (loop_pos >= 0.0f) ? (static_cast<int>(floorf_mq((loop_pos - bar0) * 2.0f)) % 8) : -1;
        static const char* kBeatSub[8] = {"1", "+", "2", "+", "3", "+", "4", "+"};

        for (int s = 0; s < 8; ++s) {
            int sx = 15 + s * 37;
            int sy = 190;
            int sw = 34;
            int sh = 24;
            bool is_now = (s == cur_slot);

            const NoteEvent* matched = nullptr;
            if (slab.stage == ScaleStage::Phrase) {
                float sb = bar0 + static_cast<float>(s) * 0.5f;
                for (uint16_t i = 0; i < l.note_count; ++i) {
                    if (fabsf_mq(l.notes[i].beat - sb) < 0.22f) {
                        matched = &l.notes[i];
                        break;
                    }
                }
            }

            bool slot_root = (slab.stage != ScaleStage::Phrase && s == 0);
            bool slot_fifth = (slab.stage == ScaleStage::Jam && s == 4);
            uint32_t sbg = is_now ? kColPanelHi : kColInset;
            uint32_t sbr = kColBorder;
            if (matched) {
                if (matched->hit) sbr = kColGreen;
                else if (matched->missed) sbr = kColRed;
                else sbr = kColCyan;
            } else if (slot_root) {
                sbr = kColGold;
            } else if (slot_fifth) {
                sbr = kColCyan;
            } else if (is_now) {
                sbr = kColText;
            }

            c.fill_rect(sx, sy, sw, sh, sbg);
            c.draw_rect(sx, sy, sw, sh, sbr);
            c.draw_text_center(sx + sw / 2, sy + 3, kBeatSub[s], is_now ? kColText : kColDim, 1);

            if (matched) {
                int pad = clampi(matched->display_pad, 0, kNumPads - 1);
                int semi = sm ? sm->semitones[pad] : pad;
                char nbuf[10];
                if (slab.show_degrees) {
                    str_copy(nbuf, sizeof(nbuf), Engine::scale_degree_label(semi));
                } else {
                    Engine::format_scale_note((sm && sm->root_name[0]) ? sm->root_name : "D2",
                                              semi + slab.octave_shift * 12, nbuf, sizeof(nbuf));
                }
                c.draw_text_center(sx + sw / 2, sy + 13, nbuf, sbr, 1);
            } else if (slot_root) {
                c.draw_text_center(sx + sw / 2, sy + 13, "R", kColGold, 1);
            } else if (slot_fifth) {
                c.draw_text_center(sx + sw / 2, sy + 13, "5", kColCyan, 1);
            } else {
                c.draw_text_center(sx + sw / 2, sy + 13, "-", kColDim, 1);
            }
        }
    }

    const char* b2_scale = (slab.stage == ScaleStage::Jam)
        ? (slab.show_degrees ? "B2:NOTES" : "B2:DEGREES")
        : (slab.demo_playing ? "B2:STOP DEMO" : "B2:HEAR DEMO");
    c.draw_softkeys("B1:MAP",
                    b2_scale,
                    (slab.stage == ScaleStage::Jam) ? "B3:DONE!" : "B3:NEXT STAGE");
}

void draw_results(Canvas& c, const Engine& e) {
    const LessonDef& l = e.cartridge().lessons[e.selected_lesson()];
    const RunStats& st = e.stats();
    Rank r = e.current_run_rank();
    uint8_t acc = e.current_run_accuracy();

    c.fill_rect(0, 0, kScreenW, 24, kColHeader);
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

    if (e.toast_timer() > 0.0f) {
        draw_toast_banner(c, e);
    } else {
        c.fill_rect(18, 178, 284, 32, kColPanelHi);
        c.draw_rect(18, 178, 284, 32, st.unlocked_next ? kColGreen : (st.new_best ? kColGold : kColBorder));
        if (st.unlocked_next) {
            c.draw_text_center(160, 190, "NEXT CHALLENGE UNLOCKED! PRESS B3", kColGreen, 1);
        } else if (st.new_best) {
            c.draw_text_center(160, 190, "NEW PERSONAL BEST SAVED!", kColGold, 1);
        } else {
            c.draw_text_center(160, 190, "TRY FEWER HINTS OR POSTURE LAB!", kColDim, 1);
        }
    }

    const char* b2 = "B2:RETRY";
    if (l.mode == LessonMode::EarEcho) {
        b2 = "B2:LISTEN";
    } else if ((l.mode == LessonMode::LayerBuilder ||
                l.mode == LessonMode::ChopLab ||
                l.mode == LessonMode::ScaleLab) &&
               !e.export_done_for_run()) {
        b2 = "B2:EXPORT MPC";
    }
    c.draw_softkeys("B1:LIST", b2, "B3:NEXT");
}

void draw_help(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 22, kColHeader);
    c.fill_rect(0, 21, kScreenW, 1, kColBorder);
    c.draw_text_center(160, 7, "MPC QUEST v0.7 GUIDE", kColCyan, 1);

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
    c.draw_text(12, 174, "SHIFT + P16 : SETTINGS (THEMES & FONTS)", kColCyan, 1);
    c.draw_text(12, 192, "POWER / SHIFT+STOP: POWER & MPC APP MENU", kColRed, 1);

    c.draw_softkeys("B1:CLOSE", "B2:LAYOUT", "B3:CLOSE");
}

void draw_settings(Canvas& c, const Engine& e) {
    c.fill_rect(0, 0, kScreenW, 22, kColHeader);
    c.fill_rect(0, 21, kScreenW, 1, kColCyan);
    c.draw_text(8, 7, "SETTINGS & SYSTEM", kColCyan, 1);
    c.fill_rect(248, 4, 64, 13, kColPanelHi);
    c.draw_rect(248, 4, 64, 13, kColBorder);
    c.draw_text_center(280, 7, "SHIFT+P16", kColAmber, 1);

    const char* labels[9] = {
        "CARTRIDGE",
        "COLOR THEME",
        "FONT STYLE",
        "PAD LAYOUT",
        "BEAT BUILDER",
        "KNOB LAB MODE",
        "CONTROLS GUIDE",
        "POWER / MPC APP",
        "RESET PROGRESS",
    };

    char vals[9][32];
    {
        int ccnt = (e.cartridge_count() > 0) ? e.cartridge_count() : 1;
        int cidx = (e.cartridge_count() > 0 && e.active_cartridge_index() >= 0) ? e.active_cartridge_index() : 0;
        const char* ctitle = e.cartridge().title;
        if ((!ctitle || !ctitle[0]) && e.cartridge_info(cidx)) ctitle = e.cartridge_info(cidx)->title;
        if (!ctitle || !ctitle[0]) ctitle = "BUILTIN";
        str_copy(vals[0], sizeof(vals[0]), "[");
        str_append_int(vals[0], sizeof(vals[0]), cidx + 1);
        str_append(vals[0], sizeof(vals[0]), "/");
        str_append_int(vals[0], sizeof(vals[0]), ccnt);
        str_append(vals[0], sizeof(vals[0]), "] ");
        str_append(vals[0], sizeof(vals[0]), ctitle);
        vals[0][26] = '\0';
    }
    str_copy(vals[1], sizeof(vals[1]), e.theme_name());
    str_copy(vals[2], sizeof(vals[2]), e.font_name());
    str_copy(vals[3], sizeof(vals[3]), e.layout_name());
    str_copy(vals[4], sizeof(vals[4]), e.builder_strict_default() ? "STRICT RECIPE" : "FREE JAM");
    str_copy(vals[5], sizeof(vals[5]), e.knob_blind_default() ? "BLIND EAR (S)" : "GUIDED (A)");
    str_copy(vals[6], sizeof(vals[6]), "OPEN >");
    str_copy(vals[7], sizeof(vals[7]), "OPEN >");
    str_copy(vals[8], sizeof(vals[8]), e.settings_reset_confirm() ? "CONFIRM WIPE!" : "CLEAR SAVE");

    int cur = e.settings_cursor();
    for (int i = 0; i < 9; ++i) {
        int y = 24 + i * 22;
        bool active = (i == cur);
        bool danger = (i == 8);
        uint32_t accent = danger ? kColRed : (i == 7 ? kColAmber : kColCyan);

        c.fill_rect(8, y, 304, 19, active ? kColPanelHi : kColPanel);
        c.draw_rect(8, y, 304, 19, active ? accent : kColBorder);
        if (active) {
            c.fill_rect(8, y, 3, 19, accent);
        }

        c.draw_text(16, y + 6, labels[i], active ? kColText : kColDim, 1);

        // Live 5-swatch palette preview on COLOR THEME row
        if (i == 1) {
            const ThemePalette& tp = kThemes[static_cast<int>(e.theme())];
            uint32_t sw[5] = {tp.bg, tp.panel_hi, tp.cyan, tp.amber, tp.green};
            for (int s = 0; s < 5; ++s) {
                int sx = 128 + s * 11;
                c.fill_rect(sx, y + 5, 8, 9, sw[s]);
                c.draw_rect(sx, y + 5, 8, 9, kColBorder);
            }
        }

        uint32_t vcol = danger ? (e.settings_reset_confirm() ? kColRed : kColDim)
                               : (active ? accent : kColText);
        if (active && (i <= 5)) {
            char pill[36] = "< ";
            str_append(pill, sizeof(pill), vals[i]);
            str_append(pill, sizeof(pill), " >");
            pill[30] = '\0';
            c.draw_text_right(304, y + 6, pill, vcol, 1);
        } else {
            c.draw_text_right(304, y + 6, vals[i], vcol, 1);
        }
    }

    draw_toast_banner(c, e);

    const char* b3 = (cur == 8)
        ? (e.settings_reset_confirm() ? "B3:WIPE NOW!" : "B3:RESET")
        : ((cur == 6 || cur == 7) ? "B3:OPEN" : "B3:CHANGE");
    c.draw_softkeys("B1:CLOSE", "B2:POWER MENU", b3);
}

void draw_power_menu(Canvas& c, const Engine& e) {
    // Dimmed modal scrim over the previous screen
    c.blend_rect(0, 0, kScreenW, kScreenH, rgb32(4, 6, 12), 185);

    const int mx = 22, my = 20, mw = 276, mh = 194;
    c.fill_rect(mx, my, mw, mh, kColPanel);
    c.draw_rect(mx, my, mw, mh, e.power_confirm() ? kColRed : kColCyan);
    c.fill_rect(mx, my, mw, 3, e.power_confirm() ? kColRed : kColCyan);

    // Header band inside modal
    c.fill_rect(mx + 1, my + 3, mw - 2, 22, kColHeader);
    c.fill_rect(mx + 1, my + 25, mw - 2, 1, kColBorder);

    if (e.power_confirm()) {
        bool is_off = (e.power_cursor() == 4);
        c.draw_text_center(160, my + 10, is_off ? "CONFIRM POWER OFF" : "CONFIRM REBOOT", kColRed, 1);

        c.fill_rect(mx + 14, my + 40, mw - 28, 72, kColInset);
        c.draw_rect(mx + 14, my + 40, mw - 28, 72, kColRed);
        c.draw_text_center(160, my + 52, is_off ? "SHUT DOWN MPC SAMPLE?" : "REBOOT MPC SAMPLE?", kColText, 1);
        c.draw_text_center(160, my + 70, "Progress, theme & font will", kColDim, 1);
        c.draw_text_center(160, my + 84, "be saved safely before exit.", kColDim, 1);

        c.draw_text_center(160, my + 132, "B3 / WHEEL PUSH : CONFIRM", kColRed, 1);
        c.draw_text_center(160, my + 150, "B1 / STOP / POWER : CANCEL", kColCyan, 1);

        c.draw_softkeys("B1:CANCEL", "B2:---", is_off ? "B3:YES, OFF" : "B3:YES, REBOOT");
        return;
    }

    c.draw_text(mx + 10, my + 10, "POWER & SYSTEM", kColText, 1);
    c.draw_text_right(mx + mw - 10, my + 10, "WHEEL + B3", kColDim, 1);

    struct PowerItem {
        const char* title;
        const char* desc;
        uint32_t col;
    };
    const PowerItem items[5] = {
        {"STAY IN MPC QUEST",   "Resume",     kColGreen},
        {"LAUNCH MPC APP",      "No reboot!", kColCyan},
        {"EXIT TO MP SELECTOR", "Launcher",   kColText},
        {"REBOOT MPC SAMPLE",   "Confirm",    kColAmber},
        {"POWER OFF MPC",       "Confirm",    kColRed},
    };

    int cur = e.power_cursor();
    for (int i = 0; i < 5; ++i) {
        int ry = my + 34 + i * 28;
        bool active = (i == cur);
        c.fill_rect(mx + 10, ry, mw - 20, 24, active ? kColPanelHi : kColInset);
        c.draw_rect(mx + 10, ry, mw - 20, 24, active ? items[i].col : kColBorder);
        if (active) {
            c.fill_rect(mx + 10, ry, 3, 24, items[i].col);
        }
        c.draw_text(mx + 18, ry + 8, items[i].title, active ? items[i].col : kColText, 1);
        c.draw_text_right(mx + mw - 18, ry + 8, items[i].desc, active ? kColText : kColDim, 1);
    }

    c.draw_text_center(160, my + 178, "POWER / STOP: CANCEL  |  SHIFT+P16: SETTINGS", kColDim, 1);

    const char* b3 = (cur == 1) ? "B3:MPC APP" : ((cur == 0) ? "B3:STAY" : "B3:SELECT");
    c.draw_softkeys("B1:STAY", "B2:POWER OFF", b3);
}

void draw_screen_by_id(Canvas& c, const Engine& engine, Screen scr) {
    switch (scr) {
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
            else if (m == LessonMode::ShortcutDojo) draw_shortcut_dojo(c, engine);
            else if (m == LessonMode::KnobLab) draw_knob_lab(c, engine);
            else if (m == LessonMode::ChopLab) draw_chop_lab(c, engine);
            else if (m == LessonMode::ScaleLab) draw_scale_lab(c, engine);
            else draw_highway(c, engine);

            if (engine.is_paused()) {
                c.blend_rect(28, 86, 264, 62, kColBg, 225);
                c.draw_rect(28, 86, 264, 62, kColAmber);
                c.draw_rect(30, 88, 260, 58, kColBorder);
                c.draw_text_center(160, 98, "PAUSED", kColAmber, 2);
                c.draw_text_center(160, 124, "PAUSED - PRESS PLAY TO RESUME", kColText, 1);
            }
            break;
        }
        case Screen::Results:
            draw_results(c, engine);
            break;
        case Screen::HelpOverlay:
            draw_help(c, engine);
            break;
        case Screen::Settings:
            draw_settings(c, engine);
            break;
        case Screen::PowerMenu:
            draw_mode_select(c, engine);
            break;
    }
}

} // namespace

void render_engine_frame(const Engine& engine, uint32_t* fb_xrgb8888) {
    if (!fb_xrgb8888) return;
    int tidx = clampi(static_cast<int>(engine.theme()), 0, static_cast<int>(UiTheme::Count) - 1);
    g_theme = kThemes[tidx];
    g_font = engine.font();

    Canvas c(fb_xrgb8888);
    c.clear(kColBg);

    if (engine.screen() == Screen::PowerMenu) {
        Screen bg_scr = engine.prev_screen();
        if (bg_scr == Screen::PowerMenu || bg_scr == Screen::Boot) bg_scr = Screen::ModeSelect;
        draw_screen_by_id(c, engine, bg_scr);
        draw_power_menu(c, engine);
    } else {
        draw_screen_by_id(c, engine, engine.screen());
    }

    // Stateless cyberpunk slice-tear transition overlay (2-3 frames, zero input block!)
    if (engine.screen() != Screen::Boot && engine.transition_timer() > 0.0f) {
        c.apply_hacker_glitch(engine.transition_timer());
    }
}

} // namespace mq
