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

bool note_to_button(uint8_t note, Button& out) {
    switch (note) {
        case 12: out = Button::B1; return true;
        case 13: out = Button::B2; return true;
        case 14: out = Button::B3; return true;
        case 82: out = Button::Play; return true;
        case 81: out = Button::Stop; return true;
        case 49: out = Button::Shift; return true;
        case 55: out = Button::Minus; return true;
        case 54: out = Button::Plus; return true;
        case 111: out = Button::WheelPush; return true;
        case 1: out = Button::PadFx; return true;
        case 0: out = Button::KnobFx; return true;
        case 6: out = Button::Sample; return true;
        case 7: out = Button::Seq; return true;
        case 9: out = Button::Erase; return true;
        case 11: out = Button::NoteRepeat; return true;
        case 35: out = Button::PadBank; return true;
        case 75: out = Button::Chop; return true;
        case 43: out = Button::Mute; return true;
        case 74: out = Button::Loop; return true;
        case 40: out = Button::SixteenLevels; return true;
        case 36: out = Button::SampleSelect; return true;
        case 53: out = Button::TapTempo; return true;
        case 73: out = Button::SampleRecord; return true;
        case 80: out = Button::SeqRecord; return true;
        default: return false;
    }
}

} // namespace

bool MidiSurface::write_all(const uint8_t* data, size_t len) {
    if (fd_ < 0) return false;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = ::write(fd_, data + sent, len - sent);
        if (n > 0) {
            sent += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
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
}

void MidiSurface::clear_leds() {
    if (fd_ < 0) return;
    static const uint8_t kBtnIds[24] = {
        6, 7, 1, 0, 49, 35, 9, 11, 12, 14, 75, 74,
        73, 55, 54, 13, 36, 40, 43, 53, 80, 81, 82, 111
    };
    for (uint8_t id : kBtnIds) {
        uint8_t msg[3] = {0xB0, id, 0};
        write_all(msg, sizeof(msg));
    }
    for (int p = 0; p < kNumPads; ++p) {
        uint8_t sysex[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, static_cast<uint8_t>(p), 0, 0, 0, 0xF7};
        write_all(sysex, sizeof(sysex));
        prev_leds_[p][0] = prev_leds_[p][1] = prev_leds_[p][2] = 0;
    }
    leds_initialized_ = true;
}

void MidiSurface::sync_pad_leds(const uint8_t rgb_127[kNumPads][3]) {
    if (fd_ < 0) return;
    for (int p = 0; p < kNumPads; ++p) {
        uint8_t r = rgb_127[p][0] & 0x7Fu;
        uint8_t g = rgb_127[p][1] & 0x7Fu;
        uint8_t b = rgb_127[p][2] & 0x7Fu;
        if (leds_initialized_ &&
            prev_leds_[p][0] == r && prev_leds_[p][1] == g && prev_leds_[p][2] == b) {
            continue;
        }
        uint8_t sysex[12] = {0xF0, 0x47, 0x7F, 0x5C, 0x65, 0x00, 0x04, static_cast<uint8_t>(p), r, g, b, 0xF7};
        write_all(sysex, sizeof(sysex));
        prev_leds_[p][0] = r;
        prev_leds_[p][1] = g;
        prev_leds_[p][2] = b;
    }
    leds_initialized_ = true;
}

void MidiSurface::dispatch_msg(Engine& engine, uint8_t status, uint8_t d1, uint8_t d2) {
    uint8_t kind = status & 0xF0u;
    uint8_t ch = status & 0x0Fu;

    // Channel 10 (index 9): 16 RGB Pads
    if (ch == 9 && (kind == 0x90 || kind == 0x80)) {
        int pad = note_to_pad(d1);
        if (pad >= 0) {
            bool pressed = (kind == 0x90 && d2 > 0);
            engine.on_pad(pad, d2, pressed);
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
