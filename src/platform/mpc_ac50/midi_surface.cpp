// SPDX-License-Identifier: MIT
// Akai MPC Sample (AC50) RawMIDI control surface input + RGB pad LED driver.

#include "midi_surface.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace mq {

namespace {

// Verified AC50 Channel-10 pad MIDI note numbers (indices 0..15)
constexpr uint8_t kPadNotes[16] = {
    37, 36, 42, 82, 40, 38, 46, 44,
    48, 47, 45, 43, 49, 55, 51, 53
};

int note_to_pad(uint8_t note) {
    for (int i = 0; i < 16; ++i) {
        if (kPadNotes[i] == note) return i;
    }
    return -1;
}

enum class BtnLightKind : uint8_t {
    None = 0,     // No physical LED on AC50 (B1..B3, Shift, Minus, Plus, WheelPush)
    White = 1,    // Single-color white (PadBank, NoteRepeat, Stop)
    WhiteRed = 2, // Dual white/red (Sample, Seq, PadFx, KnobFx, Erase, Chop, Mute, Loop, 16Lvl, SmpSel, TapBpm)
    Red = 3,      // Single-color red (SampleRecord, SeqRecord)
    Green = 4,    // Single-color green (Play)
};

struct ButtonMapEntry {
    uint8_t hw_note;
    Button btn;
    BtnLightKind light_kind;
};

// Verified AC50 Channel-1 hardware button MIDI IDs & LED capabilities (Button::Power uses Linux evdev)
constexpr ButtonMapEntry kButtonMap[24] = {
    {12, Button::B1,            BtnLightKind::None},
    {13, Button::B2,            BtnLightKind::None},
    {14, Button::B3,            BtnLightKind::None},
    {82, Button::Play,          BtnLightKind::Green},
    {81, Button::Stop,          BtnLightKind::White},
    {49, Button::Shift,         BtnLightKind::None},
    {55, Button::Minus,         BtnLightKind::None},
    {54, Button::Plus,          BtnLightKind::None},
    {111, Button::WheelPush,    BtnLightKind::None},
    {1,  Button::PadFx,         BtnLightKind::WhiteRed},
    {0,  Button::KnobFx,        BtnLightKind::WhiteRed},
    {6,  Button::Sample,        BtnLightKind::WhiteRed},
    {7,  Button::Seq,           BtnLightKind::WhiteRed},
    {9,  Button::Erase,         BtnLightKind::WhiteRed},
    {11, Button::NoteRepeat,    BtnLightKind::White},
    {35, Button::PadBank,       BtnLightKind::White},
    {75, Button::Chop,          BtnLightKind::WhiteRed},
    {43, Button::Mute,          BtnLightKind::WhiteRed},
    {74, Button::Loop,          BtnLightKind::WhiteRed},
    {40, Button::SixteenLevels, BtnLightKind::WhiteRed},
    {36, Button::SampleSelect,  BtnLightKind::WhiteRed},
    {53, Button::TapTempo,      BtnLightKind::WhiteRed},
    {73, Button::SampleRecord,  BtnLightKind::Red},
    {80, Button::SeqRecord,     BtnLightKind::Red},
};

bool note_to_button(uint8_t note, Button& out) {
    for (const ButtonMapEntry& e : kButtonMap) {
        if (e.hw_note == note) {
            out = e.btn;
            return true;
        }
    }
    return false;
}

const ButtonMapEntry* find_button_entry(Button btn) {
    for (const ButtonMapEntry& e : kButtonMap) {
        if (e.btn == btn) return &e;
    }
    return nullptr;
}

// AC50 surface MCU button LED CC values are discrete enum states (NOT 0..127!):
// 0 = Off, 1 = Dim, 2 = Bright (own color), 3 = RedDim, 4 = RedBright, 6 = RedFull (WhiteRed only)
uint8_t encode_ac50_button_led(BtnLightKind kind, uint8_t level_0_255) {
    if (kind == BtnLightKind::None || level_0_255 == 0) return 0;
    if (level_0_255 < 100) return 1; // Dim
    if (kind == BtnLightKind::WhiteRed && level_0_255 >= 210) return 6; // Full Red highlight!
    return 2; // Full Bright (White, Green for Play, Red for Rec)
}

} // namespace

bool MidiSurface::write_all(const uint8_t* data, size_t len) {
    if (fd_ < 0 || !data || len == 0) return false;
    size_t sent = 0;
    int eagain_retries = 0;
    while (sent < len) {
        ssize_t n = ::write(fd_, data + sent, len - sent);
        if (n > 0) {
            sent += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (sent == 0) {
                // Abort cleanly if buffer is full before first byte so SysEx never fragments
                return false;
            }
            if (++eagain_retries > 500) {
                return false;
            }
            usleep(200);
        } else {
            return false;
        }
    }
    return true;
}

bool MidiSurface::open() {
    if (fd_ >= 0) return true;

    const char* by_path = "/dev/snd/by-path/platform-fe670000.serial";
    char target[256] = {};
    ssize_t len = readlink(by_path, target, sizeof(target) - 1);
    if (len < 0) {
        fprintf(stderr, "midi: readlink %s failed: %s\n", by_path, strerror(errno));
        return false;
    }
    target[len] = '\0';
    const char* base = strrchr(target, '/');
    base = base ? base + 1 : target;
    if (strncmp(base, "controlC", 8) != 0) {
        fprintf(stderr, "midi: unexpected control link target: %s\n", target);
        return false;
    }

    char dev[64];
    snprintf(dev, sizeof(dev), "/dev/snd/midiC%sD0", base + 8);
    fd_ = ::open(dev, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) {
        fprintf(stderr, "midi: open %s failed: %s\n", dev, strerror(errno));
        return false;
    }

    // Request current physical knob/fader/volume positions (inMusic SysEx 0x42)
    static const uint8_t kPosReq[8] = {0xF0, 0x47, 0x7F, 0x5C, 0x42, 0x00, 0x00, 0xF7};
    write_all(kPosReq, sizeof(kPosReq));
    clear_leds();
    return true;
}

void MidiSurface::close() {
    if (fd_ < 0) return;
    clear_leds();
    ::close(fd_);
    fd_ = -1;
    leds_initialized_ = false;
    btn_leds_initialized_ = false;
}

void MidiSurface::clear_leds() {
    if (fd_ < 0) return;
    bool all_btn_ok = true;
    for (const ButtonMapEntry& e : kButtonMap) {
        if (e.light_kind == BtnLightKind::None) {
            prev_btn_leds_[static_cast<int>(e.btn)] = 0;
            continue;
        }
        uint8_t msg[3] = {0xB0, e.hw_note, 0};
        if (write_all(msg, sizeof(msg))) {
            prev_btn_leds_[static_cast<int>(e.btn)] = 0;
        } else {
            all_btn_ok = false;
        }
    }
    btn_leds_initialized_ = all_btn_ok;

    bool all_pad_ok = true;
    for (int p = 0; p < kNumPads; ++p) {
        uint8_t sysex[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, static_cast<uint8_t>(p), 0, 0, 0, 0xF7};
        if (write_all(sysex, sizeof(sysex))) {
            prev_leds_[p][0] = prev_leds_[p][1] = prev_leds_[p][2] = 0;
        } else {
            all_pad_ok = false;
        }
    }
    leds_initialized_ = all_pad_ok;
}

void MidiSurface::sync_pad_leds(const uint8_t rgb_127[kNumPads][3]) {
    if (fd_ < 0) return;
    bool all_ok = true;
    for (int p = 0; p < kNumPads; ++p) {
        uint8_t r = rgb_127[p][0] & 0x7Fu;
        uint8_t g = rgb_127[p][1] & 0x7Fu;
        uint8_t b = rgb_127[p][2] & 0x7Fu;
        if (leds_initialized_ &&
            prev_leds_[p][0] == r && prev_leds_[p][1] == g && prev_leds_[p][2] == b) {
            continue;
        }
        uint8_t sysex[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, static_cast<uint8_t>(p), r, g, b, 0xF7};
        if (write_all(sysex, sizeof(sysex))) {
            prev_leds_[p][0] = r;
            prev_leds_[p][1] = g;
            prev_leds_[p][2] = b;
        } else {
            all_ok = false;
        }
    }
    if (all_ok) leds_initialized_ = true;
}

void MidiSurface::sync_button_leds(const uint8_t btn_leds[static_cast<int>(Button::Count)]) {
    if (fd_ < 0) return;
    constexpr int kBtnCount = static_cast<int>(Button::Count);
    bool all_ok = true;
    for (int i = 0; i < kBtnCount; ++i) {
        const ButtonMapEntry* entry = find_button_entry(static_cast<Button>(i));
        if (!entry || entry->light_kind == BtnLightKind::None) continue;
        uint8_t ac50_val = encode_ac50_button_led(entry->light_kind, btn_leds[i]);
        if (btn_leds_initialized_ && prev_btn_leds_[i] == ac50_val) {
            continue;
        }
        uint8_t msg[3] = {0xB0, entry->hw_note, ac50_val};
        if (write_all(msg, sizeof(msg))) {
            prev_btn_leds_[i] = ac50_val;
        } else {
            all_ok = false;
        }
    }
    if (all_ok) btn_leds_initialized_ = true;
}

void MidiSurface::dispatch_msg(Engine& engine, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t kind = status & 0xF0u;
    uint8_t ch = status & 0x0Fu;

    // Channel 10 (index 9): 16 RGB Pads (Note On/Off + Poly-Aftertouch + Channel Pressure!)
    if (ch == 9) {
        if (kind == 0x90 || kind == 0x80) {
            int pad = note_to_pad(d1);
            if (pad >= 0) {
                bool pressed = (kind == 0x90 && d2 > 0);
                engine.on_pad(pad, d2, pressed);
            }
        } else if (kind == 0xA0) {
            int pad = note_to_pad(d1);
            if (pad >= 0) {
                engine.on_aftertouch(pad, d2);
            }
        } else if (kind == 0xD0) {
            engine.on_aftertouch(-1, d1);
        }
        return;
    }

    // Channel 1 (index 0): Buttons & Knobs/Encoder
    if (ch == 0) {
        if (kind == 0x90 || kind == 0x80) {
            Button btn;
            if (note_to_button(d1, btn)) {
                bool pressed = (kind == 0x90 && d2 > 0);
                engine.on_button(btn, pressed);
            }
        } else if (kind == 0xB0) {
            if (d1 == 100) {
                int delta = (d2 < 64) ? static_cast<int>(d2) : static_cast<int>(d2) - 128;
                engine.on_encoder(delta);
            } else if (d1 == 19) {
                engine.on_knob(Knob::MainVolume, d2);
            } else if (d1 == 16) {
                engine.on_knob(Knob::K1, d2);
            } else if (d1 == 17) {
                engine.on_knob(Knob::K2, d2);
            } else if (d1 == 18) {
                engine.on_knob(Knob::K3, d2);
            } else if (d1 == 20) {
                engine.on_knob(Knob::Fader, d2);
            }
        }
    }
}

void MidiSurface::poll(Engine& engine) {
    if (fd_ < 0) return;
    uint8_t buf[256];
    for (;;) {
        ssize_t n = ::read(fd_, buf, sizeof(buf));
        if (n <= 0) break;
        for (ssize_t i = 0; i < n; ++i) {
            uint8_t b = buf[i];
            if (b >= 0xF8) continue; // Ignore MIDI realtime clock bytes
            if (b & 0x80) {
                status_ = (b < 0xF0) ? b : 0;
                data_cnt_ = 0;
                continue;
            }
            if (status_ == 0) continue;
            uint8_t needed = ((status_ & 0xE0) == 0xC0) ? 1 : 2;
            data_[data_cnt_++] = b;
            if (data_cnt_ >= needed) {
                dispatch_msg(engine, status_, data_[0], needed == 2 ? data_[1] : 0);
                data_cnt_ = 0;
            }
        }
    }
}

} // namespace mq
