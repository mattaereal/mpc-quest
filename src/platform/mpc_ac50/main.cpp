// SPDX-License-Identifier: MIT
// Akai MPC Sample 1.4.0.8 standalone entrypoint for MPC Quest OS.

#include "../../core/engine.h"
#include "alsa_audio.h"
#include "drm_display.h"
#include "midi_surface.h"

#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stop = 0;

void on_signal(int) {
    g_stop = 1;
}

double now_sec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

bool read_file_bytes(const char* path, uint8_t** out_buf, size_t* out_len) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 8 * 1024 * 1024) { fclose(f); return false; }
    rewind(f);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(sz) + 1));
    if (!buf) { fclose(f); return false; }
    size_t got = fread(buf, 1, static_cast<size_t>(sz), f);
    fclose(f);
    buf[got] = 0;
    *out_buf = buf;
    *out_len = got;
    return true;
}

bool write_file_bytes(const char* path, const char* data, size_t len) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return false;
    size_t wrote = fwrite(data, 1, len, f);
    fflush(f);
    fclose(f);
    if (wrote != len) {
        unlink(tmp);
        return false;
    }
    return rename(tmp, path) == 0;
}

void load_cartridge_dir(mq::Engine& engine, const char* dir) {
    char path[512];
    snprintf(path, sizeof(path), "%s/cartridge.json", dir);
    uint8_t* buf = nullptr;
    size_t len = 0;
    if (!read_file_bytes(path, &buf, &len)) {
        fprintf(stderr, "mpc-quest: using built-in cartridge (could not open %s)\n", path);
        return;
    }
    if (!engine.load_cartridge_json(reinterpret_cast<const char*>(buf), len)) {
        fprintf(stderr, "mpc-quest: invalid cartridge JSON at %s, using built-in\n", path);
        free(buf);
        return;
    }
    free(buf);

    int loaded = 0;
    for (int s = 0; s < mq::kTotalSampleSlots; ++s) {
        const char* rel = engine.cartridge().pads[s].sample_path;
        if (!rel || !rel[0]) continue;
        snprintf(path, sizeof(path), "%s/%s", dir, rel);
        uint8_t* wbuf = nullptr;
        size_t wlen = 0;
        if (read_file_bytes(path, &wbuf, &wlen)) {
            if (engine.load_pad_wav(s, wbuf, wlen)) ++loaded;
            free(wbuf);
        }
    }
    engine.finalize_kit_audio();
    fprintf(stderr, "mpc-quest: loaded cartridge from %s (%d WAVs)\n", dir, loaded);
}

// Monitor Linux evdev power key (/dev/input/event0..15, PMIC KEY_POWER = 116)
struct PowerKeyMonitor {
    static constexpr int kMaxEv = 16;
    int fds[kMaxEv];

    static bool has_power_key(int fd) {
        unsigned long evbits[1] = {0};
        if (ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), evbits) < 0) return true;
        if (!(evbits[0] & (1UL << EV_KEY))) return false;
        unsigned long keybits[(KEY_MAX + 8 * sizeof(unsigned long)) / (8 * sizeof(unsigned long))] = {};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits) < 0) return true;
        const size_t bits_per_word = 8 * sizeof(unsigned long);
        return (keybits[KEY_POWER / bits_per_word] & (1UL << (KEY_POWER % bits_per_word))) != 0;
    }

    void open_all() {
        for (int i = 0; i < kMaxEv; ++i) {
            fds[i] = -1;
            char p[32];
            snprintf(p, sizeof(p), "/dev/input/event%d", i);
            int fd = ::open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            if (has_power_key(fd)) {
                fds[i] = fd;
            } else {
                ::close(fd);
            }
        }
    }

    void close_all() {
        for (int i = 0; i < kMaxEv; ++i) {
            if (fds[i] >= 0) {
                ::close(fds[i]);
                fds[i] = -1;
            }
        }
    }

    bool poll_power_pressed() {
        bool pressed = false;
        struct input_event ev;
        for (int i = 0; i < kMaxEv; ++i) {
            if (fds[i] < 0) continue;
            while (::read(fds[i], &ev, sizeof(ev)) == static_cast<ssize_t>(sizeof(ev))) {
                if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) {
                    pressed = true;
                }
            }
        }
        return pressed;
    }
};

} // namespace

int main(int argc, char** argv) {
    const char* cart_dir = nullptr;
    const char* save_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--cartridge") == 0 && i + 1 < argc) {
            cart_dir = argv[++i];
        } else if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            save_path = argv[++i];
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    static mq::Engine engine;
    static uint32_t fb[mq::kScreenW * mq::kScreenH];
    engine.init();

    mq::DrmDisplay display;
    mq::MidiSurface surface;
    mq::AlsaAudio audio;
    PowerKeyMonitor pwr;
    pwr.open_all();

    if (!display.open()) {
        fprintf(stderr, "mpc-quest: DRM display failed to open\n");
        pwr.close_all();
        return 1;
    }
    surface.open();

    // Draw initial lotus boot frame immediately so SD card WAV loading feels instant!
    engine.render_frame(fb);
    display.present_xrgb8888(fb);

    if (cart_dir) {
        load_cartridge_dir(engine, cart_dir);
    }
    if (save_path) {
        uint8_t* sbuf = nullptr;
        size_t slen = 0;
        if (read_file_bytes(save_path, &sbuf, &slen)) {
            engine.load_save_json(reinterpret_cast<const char*>(sbuf), slen);
            free(sbuf);
        }
    }

    audio.start(&engine.audio());

    double last_tick = now_sec();
    double last_frame = 0.0;
    constexpr double kFrameInterval = 1.0 / 30.0;

    while (!g_stop && !engine.quit_requested()) {
        surface.poll(engine);
        if (pwr.poll_power_pressed()) {
            engine.on_button(mq::Button::Power, true);
        }

        double now = now_sec();
        float dt = static_cast<float>(now - last_tick);
        last_tick = now;
        engine.tick(dt);

        if (now - last_frame >= kFrameInterval) {
            last_frame = now;
            uint8_t leds[mq::kNumPads][3];
            engine.get_pad_leds_127(leds);
            surface.sync_pad_leds(leds);

            uint8_t btn_leds[static_cast<int>(mq::Button::Count)];
            engine.get_button_leds(btn_leds);
            surface.sync_button_leds(btn_leds);

            engine.render_frame(fb);
            display.present_xrgb8888(fb);
        }

        if (save_path && engine.consume_save_dirty()) {
            char sjson[8192];
            size_t n = engine.export_save_json(sjson, sizeof(sjson));
            if (n > 0) write_file_bytes(save_path, sjson, n);
        }

        usleep(4000);
    }

    mq::ExitAction action = engine.exit_action();
    if (save_path && engine.consume_save_dirty()) {
        char sjson[8192];
        size_t n = engine.export_save_json(sjson, sizeof(sjson));
        if (n > 0) write_file_bytes(save_path, sjson, n);
    }

    audio.stop();
    surface.close();
    display.close();
    pwr.close_all();
    sync();

    if (action == mq::ExitAction::LaunchMpcApp) {
        return 42;
    } else if (action == mq::ExitAction::Reboot) {
        int rc = system("systemctl reboot");
        (void)rc;
        return 43;
    } else if (action == mq::ExitAction::PowerOff) {
        int rc = system("systemctl poweroff");
        (void)rc;
        return 43;
    }
    return 0;
}
