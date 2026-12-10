// SPDX-License-Identifier: MIT
#pragma once

#include "../../core/engine.h"
#include <stdint.h>

namespace mq {

class MidiSurface {
public:
    ~MidiSurface() { close(); }

    bool open();
    void close();

    // Read pending raw MIDI packets and dispatch to Engine
    void poll(Engine& engine);

    // Push changed RGB pad LEDs (0..127) over Akai SysEx
    void sync_pad_leds(const uint8_t rgb_127[kNumPads][3]);

    // Push changed hardware button LEDs (0..255 -> 0..127 CC)
    void sync_button_leds(const uint8_t btn_leds[static_cast<int>(Button::Count)]);

    // Clear all button & pad LEDs
    void clear_leds();

private:
    bool write_all(const uint8_t* data, size_t len);
    void dispatch_msg(Engine& engine, uint8_t status, uint8_t d1, uint8_t d2);

    int fd_ = -1;
    uint8_t status_ = 0;
    uint8_t data_[2] = {};
    uint8_t data_cnt_ = 0;
    uint8_t prev_leds_[kNumPads][3] = {};
    bool leds_initialized_ = false;
    uint8_t prev_btn_leds_[static_cast<int>(Button::Count)] = {};
    bool btn_leds_initialized_ = false;
};

} // namespace mq
