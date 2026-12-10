// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"

namespace mq {

class Engine;

// Pure C++17 zero-allocation WAV & Akai MPC .xpm exporter (works identically on AC50 & WASM32).
size_t write_wav_16bit_mono(const int16_t* pcm, uint32_t frames, uint8_t* out, size_t cap);
size_t write_wav_16bit_stereo_f32(const float* l, const float* r, uint32_t frames, uint8_t* out, size_t cap);

// Offline mixdown of current Beat Builder / Chop Lab / Scale Lab session into a 44.1 kHz 16-bit WAV.
// Never touches live AudioEngine voices or SVF state (uses stack-local OfflineMixer).
size_t export_project_wav(const Engine& engine, int channels, uint8_t* out, size_t cap);

// Export a single Chop Lab slice (idx 0..7) or a sample slot (idx 0..23) as a standalone 16-bit mono WAV.
size_t export_slice_or_pad_wav(const Engine& engine, int idx, bool is_chop_slice, uint8_t* out, size_t cap);

// Generate an Akai MPC 2.1/1.4 compatible .xpm Drum or Keygroup Program XML referencing sibling WAVs.
size_t export_project_xpm(const Engine& engine, const char* program_name, char* out, size_t cap);

// Sanitize a lesson/program slug to FAT32/exFAT-safe [A-Za-z0-9_-] (<= 24 chars).
void sanitize_export_slug(const char* src, char* out, size_t cap);

} // namespace mq
