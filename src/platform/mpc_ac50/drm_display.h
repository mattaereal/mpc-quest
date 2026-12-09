// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace mq {

class DrmDisplay {
public:
    ~DrmDisplay() { close(); }

    bool open();
    bool present_xrgb8888(const uint32_t* pixels_320x240);
    void close();

private:
    int fd_ = -1;
    bool is_master_ = false;
    bool scanout_active_ = false;
    uint32_t fb_id_ = 0;
    uint32_t dumb_handle_ = 0;
    uint32_t crtc_id_ = 0;
    uint32_t* mapped_ = nullptr;
    size_t mapped_bytes_ = 0;
    size_t stride_px_ = 0;
};

} // namespace mq
