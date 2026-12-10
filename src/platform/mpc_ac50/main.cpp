// SPDX-License-Identifier: MIT
// Akai MPC Sample 1.4.0.8 standalone entrypoint for MPC Quest OS.

#include "../../core/engine.h"
#include "../../core/exporter.h"
#include "alsa_audio.h"
#include "drm_display.h"
#include "midi_surface.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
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
    char tmp[1300];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n <= 0 || static_cast<size_t>(n) >= sizeof(tmp)) return false;
    FILE* f = fopen(tmp, "wb");
    if (!f) return false;
    size_t wrote = fwrite(data, 1, len, f);
    bool flush_ok = (fflush(f) == 0);
    bool sync_ok = (fsync(fileno(f)) == 0);
    bool close_ok = (fclose(f) == 0);
    if (wrote != len || !flush_ok || !sync_ok || !close_ok) {
        unlink(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

bool mkdir_p(const char* dir) {
    if (!dir || !dir[0]) return false;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    size_t len = strlen(tmp);
    if (len > 1 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char* p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return false;
    return true;
}

const char* path_basename(const char* path) {
    if (!path) return "";
    const char* slash = strrchr(path, '/');
    return slash ? (slash + 1) : path;
}

void save_progress_if_dirty(mq::Engine& engine, const char* save_path) {
    if (!save_path || !engine.consume_save_dirty()) return;
    char sjson[24576];
    size_t n = engine.export_save_json(sjson, sizeof(sjson));
    if (n > 0) write_file_bytes(save_path, sjson, n);
}

void load_cartridge_dir(mq::Engine& engine, const char* dir) {
    char path[1024];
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

int discover_cartridges(mq::Engine& engine, const char* carts_dir) {
    engine.clear_cartridge_registry();
    if (!carts_dir || !carts_dir[0]) return 0;

    DIR* d = opendir(carts_dir);
    if (!d) return 0;

    constexpr int kMaxScan = 32;
    mq::CartridgeInfo found[kMaxScan] = {};
    int count = 0;

    while (struct dirent* ent = readdir(d)) {
        if (ent->d_name[0] == '.') continue;
        char dir_path[1024];
        snprintf(dir_path, sizeof(dir_path), "%s/%s", carts_dir, ent->d_name);
        struct stat st;
        if (stat(dir_path, &st) != 0 || !S_ISDIR(st.st_mode)) continue;

        char json_path[1024];
        snprintf(json_path, sizeof(json_path), "%s/cartridge.json", dir_path);
        struct stat jst;
        if (stat(json_path, &jst) != 0 || !S_ISREG(jst.st_mode)) continue;

        uint8_t* buf = nullptr;
        size_t len = 0;
        if (!read_file_bytes(json_path, &buf, &len)) continue;

        mq::CartridgeInfo info = {};
        bool ok = mq::parse_cartridge_header_json(reinterpret_cast<const char*>(buf), len, info);
        free(buf);
        if (!ok) continue;

        snprintf(info.slug, sizeof(info.slug), "%s", ent->d_name);
        info.loaded_ok = true;
        if (count < kMaxScan) {
            found[count++] = info;
        }
    }
    closedir(d);

    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            if (strcmp(found[j].slug, found[i].slug) < 0) {
                mq::CartridgeInfo tmp = found[i];
                found[i] = found[j];
                found[j] = tmp;
            }
        }
    }

    int registered = 0;
    for (int i = 0; i < count && registered < mq::kMaxCartridges; ++i) {
        if (engine.register_cartridge_info(found[i])) ++registered;
    }
    return registered;
}

void handle_cartridge_switch(mq::Engine& engine, const char* carts_dir, bool audio_running) {
    int req_idx = engine.requested_cartridge_idx();
    if (req_idx < 0) return;
    engine.clear_cartridge_request();

    const mq::CartridgeInfo* ci = engine.cartridge_info(req_idx);
    if (!ci || !carts_dir || !carts_dir[0]) {
        engine.show_toast("SWITCH FAILED", "CARTRIDGE NOT FOUND", true, 3.0f);
        return;
    }

    char dir[1024];
    snprintf(dir, sizeof(dir), "%s/%s", carts_dir, ci->slug);
    char jpath[1024];
    snprintf(jpath, sizeof(jpath), "%s/cartridge.json", dir);

    uint8_t* jbuf = nullptr;
    size_t jlen = 0;
    if (!read_file_bytes(jpath, &jbuf, &jlen)) {
        engine.show_toast("SWITCH FAILED", "CANNOT READ CARTRIDGE", true, 3.0f);
        return;
    }

    mq::Cartridge* tmp_cart = static_cast<mq::Cartridge*>(malloc(sizeof(mq::Cartridge)));
    bool prep_ok = tmp_cart &&
                   mq::parse_cartridge_json(reinterpret_cast<const char*>(jbuf), jlen, *tmp_cart) &&
                   engine.prepare_cartridge_json(reinterpret_cast<const char*>(jbuf), jlen);
    free(jbuf);
    if (!prep_ok) {
        free(tmp_cart);
        engine.show_toast("SWITCH FAILED", "INVALID CARTRIDGE JSON", true, 3.0f);
        return;
    }

    // Read all WAVs into RAM while old audio continues uninterrupted!
    uint8_t* wav_bufs[mq::kTotalSampleSlots] = {};
    size_t wav_lens[mq::kTotalSampleSlots] = {};
    for (int s = 0; s < mq::kTotalSampleSlots; ++s) {
        const char* rel = tmp_cart->pads[s].sample_path;
        if (!rel || !rel[0]) continue;
        char wpath[1024];
        snprintf(wpath, sizeof(wpath), "%s/%s", dir, rel);
        read_file_bytes(wpath, &wav_bufs[s], &wav_lens[s]);
    }
    free(tmp_cart);

    // Quiesce audio thread briefly for race-free sample pool reload
    engine.audio().begin_sample_reload();
    if (audio_running) {
        for (int w = 0; w < 300 && !engine.audio().is_quiesced(); ++w) {
            usleep(500);
        }
        if (!engine.audio().is_quiesced()) {
            engine.audio().end_sample_reload();
            for (int s = 0; s < mq::kTotalSampleSlots; ++s) {
                if (wav_bufs[s]) free(wav_bufs[s]);
            }
            engine.show_toast("SWITCH ABORTED", "AUDIO BUSY - TRY AGAIN", true, 3.0f);
            return;
        }
    }

    engine.commit_prepared_cartridge();
    int loaded = 0;
    for (int s = 0; s < mq::kTotalSampleSlots; ++s) {
        if (wav_bufs[s]) {
            if (engine.load_pad_wav(s, wav_bufs[s], wav_lens[s])) ++loaded;
            free(wav_bufs[s]);
            wav_bufs[s] = nullptr;
        }
    }
    engine.finalize_kit_audio();
    engine.audio().end_sample_reload();

    engine.set_active_cartridge_index(req_idx);
    engine.show_toast("CARTRIDGE LOADED", engine.cartridge().title, false, 2.5f);
    fprintf(stderr, "mpc-quest: switched cartridge to %s (%d WAVs)\n", dir, loaded);
}

void handle_sandbox_export(mq::Engine& engine, const char* sandbox_dir) {
    if (!engine.consume_export_request()) return;

    const char* sdir = (sandbox_dir && sandbox_dir[0]) ? sandbox_dir : "/tmp/mpc_quest_sandbox";
    if (!mkdir_p(sdir)) {
        engine.notify_export_complete(false, "CANNOT CREATE SANDBOX");
        return;
    }

    const mq::Cartridge& cart = engine.cartridge();
    int lidx = engine.selected_lesson();
    if (lidx < 0 || lidx >= cart.lesson_count) {
        engine.notify_export_complete(false, "NO ACTIVE PROJECT");
        return;
    }
    const mq::LessonDef& l = cart.lessons[lidx];

    char slug[32];
    mq::sanitize_export_slug(l.id, slug, sizeof(slug));

    char folder[48] = {};
    char export_dir[1024] = {};
    bool dir_ok = false;
    for (int n = 1; n <= 999; ++n) {
        snprintf(folder, sizeof(folder), "%s_%03d", slug, n);
        snprintf(export_dir, sizeof(export_dir), "%s/%s", sdir, folder);
        struct stat st;
        if (stat(export_dir, &st) != 0) {
            if (mkdir(export_dir, 0755) == 0) dir_ok = true;
            break;
        }
    }
    if (!dir_ok) {
        engine.notify_export_complete(false, "EXPORT DIR FULL");
        return;
    }

    constexpr size_t kExportBufCap = 2560u * 1024u; // 2.5 MiB on main thread only
    uint8_t* xbuf = static_cast<uint8_t*>(malloc(kExportBufCap));
    if (!xbuf) {
        engine.notify_export_complete(false, "OUT OF MEMORY");
        return;
    }

    bool ok = true;
    char fpath[1280];

    // 1. Mixdown WAV
    size_t mix_sz = mq::export_project_wav(engine, 2, xbuf, kExportBufCap);
    snprintf(fpath, sizeof(fpath), "%s/%s_mix.wav", export_dir, slug);
    if (mix_sz <= 44 || !write_file_bytes(fpath, reinterpret_cast<const char*>(xbuf), mix_sz)) {
        ok = false;
    }

    // 2. Akai MPC .xpm program XML
    if (ok) {
        char xpm[16384];
        size_t xpm_sz = mq::export_project_xpm(engine, slug, xpm, sizeof(xpm));
        snprintf(fpath, sizeof(fpath), "%s/%s.xpm", export_dir, slug);
        if (xpm_sz == 0 || !write_file_bytes(fpath, xpm, xpm_sz)) {
            ok = false;
        }
    }

    // 3. Companion slice / pad WAVs matching .xpm <SampleName> tags
    if (ok) {
        if (l.mode == mq::LessonMode::ScaleLab && l.sub_offset < cart.scale_pool_count) {
            const mq::ScaleLabMeta& sm = cart.scale_pool[l.sub_offset];
            size_t bsz = mq::export_slice_or_pad_wav(engine, sm.base_slot, false, xbuf, kExportBufCap);
            if (bsz > 44) {
                snprintf(fpath, sizeof(fpath), "%s/%s_base.wav", export_dir, slug);
                if (!write_file_bytes(fpath, reinterpret_cast<const char*>(xbuf), bsz)) ok = false;
            }
        } else if (l.mode == mq::LessonMode::ChopLab) {
            int cnt = engine.chop_lab().slice_count;
            for (int i = 0; i < cnt && i < 8; ++i) {
                size_t csz = mq::export_slice_or_pad_wav(engine, i, true, xbuf, kExportBufCap);
                if (csz > 44) {
                    snprintf(fpath, sizeof(fpath), "%s/%s_chop_%d.wav", export_dir, slug, i + 1);
                    if (!write_file_bytes(fpath, reinterpret_cast<const char*>(xbuf), csz)) {
                        ok = false;
                        break;
                    }
                }
            }
        } else {
            for (int p = 0; p < mq::kNumPads; ++p) {
                size_t psz = mq::export_slice_or_pad_wav(engine, p, false, xbuf, kExportBufCap);
                if (psz > 44) {
                    snprintf(fpath, sizeof(fpath), "%s/%s_pad_%d.wav", export_dir, slug, p + 1);
                    if (!write_file_bytes(fpath, reinterpret_cast<const char*>(xbuf), psz)) {
                        ok = false;
                        break;
                    }
                }
            }
        }
    }

    free(xbuf);
    sync();

    char short_path[52];
    snprintf(short_path, sizeof(short_path), "sandbox/%s", folder);
    engine.notify_export_complete(ok, ok ? short_path : "EXPORT WRITE ERR");
    fprintf(stderr, "mpc-quest: sandbox export %s -> %s\n", ok ? "OK" : "FAIL", export_dir);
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
    const char* carts_dir = nullptr;
    const char* sandbox_dir = nullptr;
    const char* save_path = nullptr;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--cartridge") == 0 && i + 1 < argc) {
            cart_dir = argv[++i];
        } else if (strcmp(argv[i], "--cartridges") == 0 && i + 1 < argc) {
            carts_dir = argv[++i];
        } else if (strcmp(argv[i], "--sandbox") == 0 && i + 1 < argc) {
            sandbox_dir = argv[++i];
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

    if (carts_dir) {
        discover_cartridges(engine, carts_dir);
    }

    char initial_dir[1024] = {};
    if (cart_dir && cart_dir[0]) {
        snprintf(initial_dir, sizeof(initial_dir), "%s", cart_dir);
    } else if (carts_dir && engine.cartridge_count() > 0) {
        const mq::CartridgeInfo* ci = engine.cartridge_info(0);
        if (ci) snprintf(initial_dir, sizeof(initial_dir), "%s/%s", carts_dir, ci->slug);
    }

    if (initial_dir[0]) {
        load_cartridge_dir(engine, initial_dir);
        const char* base = path_basename(initial_dir);
        for (int i = 0; i < engine.cartridge_count(); ++i) {
            const mq::CartridgeInfo* ci = engine.cartridge_info(i);
            if (ci && (strcmp(ci->slug, base) == 0 || strcmp(ci->id, engine.cartridge().id) == 0)) {
                engine.set_active_cartridge_index(i);
                break;
            }
        }
    }

    if (save_path) {
        uint8_t* sbuf = nullptr;
        size_t slen = 0;
        if (read_file_bytes(save_path, &sbuf, &slen)) {
            engine.load_save_json(reinterpret_cast<const char*>(sbuf), slen);
            free(sbuf);
        }
    }

    bool audio_running = audio.start(&engine.audio());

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

        if (engine.requested_cartridge_idx() >= 0) {
            handle_cartridge_switch(engine, carts_dir, audio_running);
            last_tick = now_sec();
        }
        if (engine.export_requested()) {
            handle_sandbox_export(engine, sandbox_dir);
            last_tick = now_sec();
        }

        save_progress_if_dirty(engine, save_path);

        usleep(4000);
    }

    mq::ExitAction action = engine.exit_action();
    save_progress_if_dirty(engine, save_path);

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
