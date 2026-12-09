// SPDX-License-Identifier: MIT
// Direct Linux DRM/KMS UAPI driver for Akai MPC Sample 1.4.0.8 (320x240 ST7796S).
// Zero external libdrm dependency.

#include "drm_display.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__has_include) && __has_include(<drm/drm.h>) && __has_include(<drm/drm_mode.h>) && __has_include(<drm/drm_fourcc.h>)
#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#else
// Minimal stable Linux kernel DRM UAPI ABI definitions for header-less cross-compiles
#define DRM_IOCTL_BASE 'd'
#define DRM_IO(nr)          _IO(DRM_IOCTL_BASE, nr)
#define DRM_IOWR(nr, type)  _IOWR(DRM_IOCTL_BASE, nr, type)

#define DRM_FORMAT_XRGB8888 0x34325258u /* 'XR24' */

struct drm_clip_rect {
    unsigned short x1, y1, x2, y2;
};

struct drm_mode_modeinfo {
    uint32_t clock;
    uint16_t hdisplay, hsync_start, hsync_end, htotal, hskew;
    uint16_t vdisplay, vsync_start, vsync_end, vtotal, vscan;
    uint32_t vrefresh;
    uint32_t flags;
    uint32_t type;
    char name[32];
};

struct drm_mode_card_res {
    uint64_t fb_id_ptr;
    uint64_t crtc_id_ptr;
    uint64_t connector_id_ptr;
    uint64_t encoder_id_ptr;
    uint32_t count_fbs;
    uint32_t count_crtcs;
    uint32_t count_connectors;
    uint32_t count_encoders;
    uint32_t min_width, max_width;
    uint32_t min_height, max_height;
};

struct drm_mode_crtc {
    uint64_t set_connectors_ptr;
    uint32_t count_connectors;
    uint32_t crtc_id;
    uint32_t fb_id;
    uint32_t x, y;
    uint32_t gamma_size;
    uint32_t mode_valid;
    struct drm_mode_modeinfo mode;
};

struct drm_mode_get_encoder {
    uint32_t encoder_id;
    uint32_t encoder_type;
    uint32_t crtc_id;
    uint32_t possible_crtcs;
    uint32_t possible_clones;
};

struct drm_mode_get_connector {
    uint64_t encoders_ptr;
    uint64_t modes_ptr;
    uint64_t props_ptr;
    uint64_t prop_values_ptr;
    uint32_t count_modes;
    uint32_t count_props;
    uint32_t count_encoders;
    uint32_t encoder_id;
    uint32_t connector_id;
    uint32_t connector_type;
    uint32_t connector_type_id;
    uint32_t connection;
    uint32_t mm_width, mm_height;
    uint32_t subpixel;
    uint32_t pad;
};

struct drm_mode_fb_cmd2 {
    uint32_t fb_id;
    uint32_t width, height;
    uint32_t pixel_format;
    uint32_t flags;
    uint32_t handles[4];
    uint32_t pitches[4];
    uint32_t offsets[4];
    uint64_t modifier[4];
};

struct drm_mode_fb_dirty_cmd {
    uint32_t fb_id;
    uint32_t flags;
    uint32_t color;
    uint32_t num_clips;
    uint64_t clips_ptr;
};

struct drm_mode_create_dumb {
    uint32_t height;
    uint32_t width;
    uint32_t bpp;
    uint32_t flags;
    uint32_t handle;
    uint32_t pitch;
    uint64_t size;
};

struct drm_mode_map_dumb {
    uint32_t handle;
    uint32_t pad;
    uint64_t offset;
};

struct drm_mode_destroy_dumb {
    uint32_t handle;
};

#define DRM_IOCTL_SET_MASTER          DRM_IO(0x1e)
#define DRM_IOCTL_DROP_MASTER         DRM_IO(0x1f)
#define DRM_IOCTL_MODE_GETRESOURCES   DRM_IOWR(0xA0, struct drm_mode_card_res)
#define DRM_IOCTL_MODE_SETCRTC        DRM_IOWR(0xA2, struct drm_mode_crtc)
#define DRM_IOCTL_MODE_GETENCODER     DRM_IOWR(0xA6, struct drm_mode_get_encoder)
#define DRM_IOCTL_MODE_GETCONNECTOR   DRM_IOWR(0xA7, struct drm_mode_get_connector)
#define DRM_IOCTL_MODE_RMFB           DRM_IOWR(0xAF, unsigned int)
#define DRM_IOCTL_MODE_DIRTYFB        DRM_IOWR(0xB1, struct drm_mode_fb_dirty_cmd)
#define DRM_IOCTL_MODE_CREATE_DUMB    DRM_IOWR(0xB2, struct drm_mode_create_dumb)
#define DRM_IOCTL_MODE_MAP_DUMB       DRM_IOWR(0xB3, struct drm_mode_map_dumb)
#define DRM_IOCTL_MODE_DESTROY_DUMB   DRM_IOWR(0xB4, struct drm_mode_destroy_dumb)
#define DRM_IOCTL_MODE_ADDFB2         DRM_IOWR(0xB8, struct drm_mode_fb_cmd2)
#endif

namespace mq {

namespace {

int drm_ioctl(int fd, unsigned long req, void* arg) {
    int r;
    do {
        r = ioctl(fd, req, arg);
    } while (r < 0 && errno == EINTR);
    return r;
}

} // namespace

void DrmDisplay::close() {
    if (fd_ < 0) return;
    if (scanout_active_) {
        struct drm_mode_crtc off = {};
        off.crtc_id = crtc_id_;
        drm_ioctl(fd_, DRM_IOCTL_MODE_SETCRTC, &off);
    }
    if (mapped_) {
        munmap(mapped_, mapped_bytes_);
    }
    if (fb_id_) {
        unsigned int fid = fb_id_;
        drm_ioctl(fd_, DRM_IOCTL_MODE_RMFB, &fid);
    }
    if (dumb_handle_) {
        struct drm_mode_destroy_dumb d = {};
        d.handle = dumb_handle_;
        drm_ioctl(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
    }
    if (is_master_) {
        drm_ioctl(fd_, DRM_IOCTL_DROP_MASTER, nullptr);
    }
    ::close(fd_);
    fd_ = -1;
    is_master_ = false;
    scanout_active_ = false;
    fb_id_ = 0;
    dumb_handle_ = 0;
    crtc_id_ = 0;
    mapped_ = nullptr;
    mapped_bytes_ = 0;
    stride_px_ = 0;
}

bool DrmDisplay::open() {
    if (fd_ >= 0) return mapped_ != nullptr;

    fd_ = ::open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd_ < 0) {
        fprintf(stderr, "drm: open /dev/dri/card0 failed: %s\n", strerror(errno));
        return false;
    }
    if (drm_ioctl(fd_, DRM_IOCTL_SET_MASTER, nullptr) < 0) {
        fprintf(stderr, "drm: SET_MASTER failed (stop ac50 first): %s\n", strerror(errno));
        close();
        return false;
    }
    is_master_ = true;

    uint32_t crtcs[16] = {};
    uint32_t connectors[16] = {};
    struct drm_mode_card_res res = {};
    res.crtc_id_ptr = reinterpret_cast<uintptr_t>(crtcs);
    res.connector_id_ptr = reinterpret_cast<uintptr_t>(connectors);
    res.count_crtcs = 16;
    res.count_connectors = 16;
    if (drm_ioctl(fd_, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) {
        fprintf(stderr, "drm: GETRESOURCES failed\n");
        close();
        return false;
    }

    uint32_t chosen_conn = 0;
    struct drm_mode_modeinfo chosen_mode = {};

    for (uint32_t i = 0; i < res.count_connectors && i < 16 && !chosen_conn; ++i) {
        struct drm_mode_get_connector probe = {};
        probe.connector_id = connectors[i];
        if (drm_ioctl(fd_, DRM_IOCTL_MODE_GETCONNECTOR, &probe) < 0) continue;
        if (probe.connection != 1 || probe.count_modes == 0 || probe.count_modes > 16 ||
            probe.count_encoders == 0 || probe.count_encoders > 16) {
            continue;
        }

        struct drm_mode_modeinfo modes[16] = {};
        uint32_t encoders[16] = {};
        struct drm_mode_get_connector conn = {};
        conn.connector_id = connectors[i];
        conn.modes_ptr = reinterpret_cast<uintptr_t>(modes);
        conn.count_modes = probe.count_modes;
        conn.encoders_ptr = reinterpret_cast<uintptr_t>(encoders);
        conn.count_encoders = probe.count_encoders;
        if (drm_ioctl(fd_, DRM_IOCTL_MODE_GETCONNECTOR, &conn) < 0) continue;

        for (uint32_t m = 0; m < conn.count_modes && m < 16 && !chosen_conn; ++m) {
            if (modes[m].hdisplay != 320 || modes[m].vdisplay != 240) continue;
            for (uint32_t e = 0; e < conn.count_encoders && e < 16 && !chosen_conn; ++e) {
                struct drm_mode_get_encoder enc = {};
                enc.encoder_id = encoders[e];
                if (drm_ioctl(fd_, DRM_IOCTL_MODE_GETENCODER, &enc) < 0) continue;
                for (uint32_t c = 0; c < res.count_crtcs && c < 16; ++c) {
                    if (enc.possible_crtcs & (1u << c)) {
                        crtc_id_ = crtcs[c];
                        chosen_conn = conn.connector_id;
                        chosen_mode = modes[m];
                        break;
                    }
                }
            }
        }
    }

    if (!chosen_conn) {
        fprintf(stderr, "drm: 320x240 connected mode not found\n");
        close();
        return false;
    }

    struct drm_mode_create_dumb dumb = {};
    dumb.width = 320;
    dumb.height = 240;
    dumb.bpp = 32;
    if (drm_ioctl(fd_, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) < 0) {
        fprintf(stderr, "drm: CREATE_DUMB failed\n");
        close();
        return false;
    }
    dumb_handle_ = dumb.handle;

    struct drm_mode_fb_cmd2 add = {};
    add.width = 320;
    add.height = 240;
    add.pixel_format = DRM_FORMAT_XRGB8888;
    add.handles[0] = dumb.handle;
    add.pitches[0] = dumb.pitch;
    if (drm_ioctl(fd_, DRM_IOCTL_MODE_ADDFB2, &add) < 0) {
        fprintf(stderr, "drm: ADDFB2 failed\n");
        close();
        return false;
    }
    fb_id_ = add.fb_id;

    struct drm_mode_map_dumb map = {};
    map.handle = dumb.handle;
    if (drm_ioctl(fd_, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
        fprintf(stderr, "drm: MAP_DUMB failed\n");
        close();
        return false;
    }

    void* ptr = mmap(nullptr, dumb.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, static_cast<off_t>(map.offset));
    if (ptr == MAP_FAILED) {
        fprintf(stderr, "drm: mmap failed: %s\n", strerror(errno));
        close();
        return false;
    }
    mapped_ = static_cast<uint32_t*>(ptr);
    mapped_bytes_ = static_cast<size_t>(dumb.size);
    stride_px_ = dumb.pitch / 4;
    memset(mapped_, 0, mapped_bytes_);

    struct drm_mode_crtc set = {};
    set.crtc_id = crtc_id_;
    set.fb_id = fb_id_;
    set.set_connectors_ptr = reinterpret_cast<uintptr_t>(&chosen_conn);
    set.count_connectors = 1;
    set.mode = chosen_mode;
    set.mode_valid = 1;
    if (drm_ioctl(fd_, DRM_IOCTL_MODE_SETCRTC, &set) < 0) {
        fprintf(stderr, "drm: SETCRTC failed\n");
        close();
        return false;
    }
    scanout_active_ = true;
    return true;
}

bool DrmDisplay::present_xrgb8888(const uint32_t* pixels_320x240) {
    if (!mapped_ || !pixels_320x240) return false;
    for (int y = 0; y < 240; ++y) {
        memcpy(mapped_ + static_cast<size_t>(y) * stride_px_, pixels_320x240 + y * 320, 320 * sizeof(uint32_t));
    }
    struct drm_clip_rect clip = {0, 0, 320, 240};
    struct drm_mode_fb_dirty_cmd dirty = {};
    dirty.fb_id = fb_id_;
    dirty.num_clips = 1;
    dirty.clips_ptr = reinterpret_cast<uintptr_t>(&clip);
    return drm_ioctl(fd_, DRM_IOCTL_MODE_DIRTYFB, &dirty) == 0;
}

} // namespace mq
