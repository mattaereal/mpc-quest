// SPDX-License-Identifier: MIT
#pragma once

#include "types.h"

namespace mq {

class Engine;

void render_engine_frame(const Engine& engine, uint32_t* fb_xrgb8888);

} // namespace mq
