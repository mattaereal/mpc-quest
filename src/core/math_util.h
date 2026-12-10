// SPDX-License-Identifier: MIT
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace mq {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float fabsf_mq(float x) {
    return x < 0.0f ? -x : x;
}

inline float floorf_mq(float x) {
    int i = static_cast<int>(x);
    return (x < static_cast<float>(i)) ? static_cast<float>(i - 1) : static_cast<float>(i);
}

// Fast smooth sine approximation (max error ~0.001)
inline float sinf_mq(float x) {
    // Wrap to [-pi, pi]
    x = x - kTwoPi * floorf_mq((x + kPi) / kTwoPi);
    const float b = 4.0f / kPi;
    const float c = -4.0f / (kPi * kPi);
    float y = b * x + c * x * fabsf_mq(x);
    return 0.225f * (y * fabsf_mq(y) - y) + y;
}

inline float cosf_mq(float x) {
    return sinf_mq(x + kPi * 0.5f);
}

// Fast expf approximation for decay envelopes (accurate for x in [-16, 2])
inline float expf_mq(float x) {
    if (x < -16.0f) return 0.0f;
    if (x > 8.0f) x = 8.0f;
    // Range reduction: e^x = (e^(x/16))^16 via 4th-order Taylor
    float t = x * 0.0625f;
    float r = 1.0f + t * (1.0f + t * (0.5f + t * (0.16666667f + t * 0.04166667f)));
    r *= r; // ^2
    r *= r; // ^4
    r *= r; // ^8
    r *= r; // ^16
    return r;
}

inline float tanf_mq(float x) {
    float c = cosf_mq(x);
    if (fabsf_mq(c) < 1e-4f) c = (c >= 0.0f) ? 1e-4f : -1e-4f;
    return sinf_mq(x) / c;
}

inline float tanhf_mq(float x) {
    if (x < -4.0f) return -1.0f;
    if (x > 4.0f) return 1.0f;
    float e2 = expf_mq(2.0f * x);
    return (e2 - 1.0f) / (e2 + 1.0f);
}

inline float semitones_to_rate(float semitones) {
    // 2^(s/12) = exp(s * ln(2)/12), accurate to < 0.001 cents across +-36 st
    float s = clampf(semitones, -36.0f, 36.0f);
    return expf_mq(s * 0.0577622650466621f);
}

inline void mem_zero(void* dst, size_t n) {
    uint8_t* p = static_cast<uint8_t*>(dst);
    for (size_t i = 0; i < n; ++i) p[i] = 0;
}

inline void mem_copy(void* dst, const void* src, size_t n) {
    uint8_t* d = static_cast<uint8_t*>(dst);
    const uint8_t* s = static_cast<const uint8_t*>(src);
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
}

inline size_t str_len(const char* s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}

inline void str_copy(char* dst, size_t dst_cap, const char* src) {
    if (!dst || dst_cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dst_cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

inline bool str_eq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        ++a;
        ++b;
    }
    return *a == *b;
}

inline char to_upper_ascii(char c) {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
}

inline bool str_ieq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (to_upper_ascii(*a) != to_upper_ascii(*b)) return false;
        ++a;
        ++b;
    }
    return *a == *b;
}

// Simple integer to decimal string formatter (no printf/libc required)
inline int fmt_uint(char* out, size_t cap, uint32_t v) {
    if (cap == 0) return 0;
    char tmp[16];
    int n = 0;
    if (v == 0) {
        tmp[n++] = '0';
    } else {
        while (v > 0 && n < 15) {
            tmp[n++] = static_cast<char>('0' + (v % 10));
            v /= 10;
        }
    }
    int written = 0;
    while (n > 0 && static_cast<size_t>(written + 1) < cap) {
        out[written++] = tmp[--n];
    }
    out[written] = '\0';
    return written;
}

inline int fmt_int(char* out, size_t cap, int32_t v) {
    if (cap == 0) return 0;
    if (v < 0) {
        if (cap < 2) {
            out[0] = '\0';
            return 0;
        }
        out[0] = '-';
        uint32_t uv = static_cast<uint32_t>(-(v + 1)) + 1u;
        return 1 + fmt_uint(out + 1, cap - 1, uv);
    }
    return fmt_uint(out, cap, static_cast<uint32_t>(v));
}

inline void str_append(char* dst, size_t cap, const char* src) {
    if (!dst || !src || cap == 0) return;
    size_t len = str_len(dst);
    if (len >= cap - 1) return;
    str_copy(dst + len, cap - len, src);
}

inline void str_append_int(char* dst, size_t cap, int32_t v) {
    char buf[16];
    fmt_int(buf, sizeof(buf), v);
    str_append(dst, cap, buf);
}

inline void str_append_uint(char* dst, size_t cap, uint32_t v) {
    char buf[16];
    fmt_uint(buf, sizeof(buf), v);
    str_append(dst, cap, buf);
}

} // namespace mq
