// SPDX-License-Identifier: MIT
// Runtime-loaded libasound.so.2 backend for MPC Sample 1.4.0.8 (44.1 kHz stereo S32_LE).

#include "alsa_audio.h"

#include <dlfcn.h>
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

namespace mq {

namespace {

// Minimal ALSA ABI constants
constexpr int kSndPcmStreamPlayback = 0;
constexpr int kSndPcmAccessRwInterleaved = 3;
constexpr int kSndPcmFormatS32Le = 10;

using snd_pcm_t = void;
using snd_pcm_hw_params_t = void;
using snd_pcm_uframes_t = unsigned long;
using snd_pcm_sframes_t = long;

struct AlsaApi {
    int (*open)(snd_pcm_t**, const char*, int, int);
    int (*close)(snd_pcm_t*);
    int (*prepare)(snd_pcm_t*);
    int (*resume)(snd_pcm_t*);
    int (*drop)(snd_pcm_t*);
    int (*hw_free)(snd_pcm_t*);
    snd_pcm_sframes_t (*writei)(snd_pcm_t*, const void*, snd_pcm_uframes_t);
    int (*hw_params_malloc)(snd_pcm_hw_params_t**);
    void (*hw_params_free)(snd_pcm_hw_params_t*);
    int (*hw_params_any)(snd_pcm_t*, snd_pcm_hw_params_t*);
    int (*hw_params_set_access)(snd_pcm_t*, snd_pcm_hw_params_t*, int);
    int (*hw_params_set_format)(snd_pcm_t*, snd_pcm_hw_params_t*, int);
    int (*hw_params_set_channels)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned int);
    int (*hw_params_set_rate_near)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned int*, int*);
    int (*hw_params_set_period_size_near)(snd_pcm_t*, snd_pcm_hw_params_t*, snd_pcm_uframes_t*, int*);
    int (*hw_params_set_periods_near)(snd_pcm_t*, snd_pcm_hw_params_t*, unsigned int*, int*);
    int (*hw_params)(snd_pcm_t*, snd_pcm_hw_params_t*);
};

AlsaApi g_alsa = {};

bool load_alsa_symbols(void* h) {
    auto sym = [&](const char* name) { return dlsym(h, name); };
    g_alsa.open = reinterpret_cast<decltype(g_alsa.open)>(sym("snd_pcm_open"));
    g_alsa.close = reinterpret_cast<decltype(g_alsa.close)>(sym("snd_pcm_close"));
    g_alsa.prepare = reinterpret_cast<decltype(g_alsa.prepare)>(sym("snd_pcm_prepare"));
    g_alsa.resume = reinterpret_cast<decltype(g_alsa.resume)>(sym("snd_pcm_resume"));
    g_alsa.drop = reinterpret_cast<decltype(g_alsa.drop)>(sym("snd_pcm_drop"));
    g_alsa.hw_free = reinterpret_cast<decltype(g_alsa.hw_free)>(sym("snd_pcm_hw_free"));
    g_alsa.writei = reinterpret_cast<decltype(g_alsa.writei)>(sym("snd_pcm_writei"));
    g_alsa.hw_params_malloc = reinterpret_cast<decltype(g_alsa.hw_params_malloc)>(sym("snd_pcm_hw_params_malloc"));
    g_alsa.hw_params_free = reinterpret_cast<decltype(g_alsa.hw_params_free)>(sym("snd_pcm_hw_params_free"));
    g_alsa.hw_params_any = reinterpret_cast<decltype(g_alsa.hw_params_any)>(sym("snd_pcm_hw_params_any"));
    g_alsa.hw_params_set_access = reinterpret_cast<decltype(g_alsa.hw_params_set_access)>(sym("snd_pcm_hw_params_set_access"));
    g_alsa.hw_params_set_format = reinterpret_cast<decltype(g_alsa.hw_params_set_format)>(sym("snd_pcm_hw_params_set_format"));
    g_alsa.hw_params_set_channels = reinterpret_cast<decltype(g_alsa.hw_params_set_channels)>(sym("snd_pcm_hw_params_set_channels"));
    g_alsa.hw_params_set_rate_near = reinterpret_cast<decltype(g_alsa.hw_params_set_rate_near)>(sym("snd_pcm_hw_params_set_rate_near"));
    g_alsa.hw_params_set_period_size_near = reinterpret_cast<decltype(g_alsa.hw_params_set_period_size_near)>(sym("snd_pcm_hw_params_set_period_size_near"));
    g_alsa.hw_params_set_periods_near = reinterpret_cast<decltype(g_alsa.hw_params_set_periods_near)>(sym("snd_pcm_hw_params_set_periods_near"));
    g_alsa.hw_params = reinterpret_cast<decltype(g_alsa.hw_params)>(sym("snd_pcm_hw_params"));

    return g_alsa.open && g_alsa.close && g_alsa.prepare && g_alsa.writei &&
           g_alsa.hw_params_malloc && g_alsa.hw_params_free && g_alsa.hw_params_any &&
           g_alsa.hw_params_set_access && g_alsa.hw_params_set_format &&
           g_alsa.hw_params_set_channels && g_alsa.hw_params_set_rate_near &&
           g_alsa.hw_params_set_period_size_near && g_alsa.hw_params_set_periods_near &&
           g_alsa.hw_params;
}

} // namespace

bool AlsaAudio::start(AudioEngine* engine) {
    engine_ = engine;
    dl_handle_ = dlopen("libasound.so.2", RTLD_LAZY);
    if (!dl_handle_) {
        fprintf(stderr, "alsa: dlopen libasound.so.2 failed: %s\n", dlerror());
        return false;
    }
    if (!load_alsa_symbols(dl_handle_)) {
        fprintf(stderr, "alsa: missing required ALSA symbols\n");
        stop();
        return false;
    }

    const char* candidates[] = {
        "hw:CARD=I2S,DEV=0",
        "plughw:CARD=I2S,DEV=0",
        "default",
    };

    for (const char* dev : candidates) {
        if (g_alsa.open(&pcm_, dev, kSndPcmStreamPlayback, 0) == 0) {
            fprintf(stderr, "alsa: opened %s\n", dev);
            break;
        }
        pcm_ = nullptr;
    }
    if (!pcm_) {
        fprintf(stderr, "alsa: could not open any playback PCM device\n");
        stop();
        return false;
    }

    snd_pcm_hw_params_t* hw = nullptr;
    if (g_alsa.hw_params_malloc(&hw) < 0) {
        stop();
        return false;
    }

    unsigned int rate = kSampleRate;
    snd_pcm_uframes_t period_frames = 128;
    unsigned int periods = 3;
    int dir = 0;

    bool ok = true;
    ok = ok && (g_alsa.hw_params_any(pcm_, hw) >= 0);
    ok = ok && (g_alsa.hw_params_set_access(pcm_, hw, kSndPcmAccessRwInterleaved) >= 0);
    ok = ok && (g_alsa.hw_params_set_format(pcm_, hw, kSndPcmFormatS32Le) >= 0);
    ok = ok && (g_alsa.hw_params_set_channels(pcm_, hw, 2) >= 0);
    ok = ok && (g_alsa.hw_params_set_rate_near(pcm_, hw, &rate, &dir) >= 0);
    ok = ok && (g_alsa.hw_params_set_period_size_near(pcm_, hw, &period_frames, &dir) >= 0);
    ok = ok && (g_alsa.hw_params_set_periods_near(pcm_, hw, &periods, &dir) >= 0);
    ok = ok && (g_alsa.hw_params(pcm_, hw) >= 0);
    g_alsa.hw_params_free(hw);

    if (!ok || g_alsa.prepare(pcm_) < 0) {
        fprintf(stderr, "alsa: failed to configure 44.1 kHz stereo S32_LE\n");
        stop();
        return false;
    }
    if (rate != static_cast<unsigned int>(kSampleRate)) {
        fprintf(stderr, "alsa: warning: negotiated sample rate %u Hz != %d Hz\n", rate, kSampleRate);
    }

    int neg_p = static_cast<int>(period_frames);
    if (neg_p < 64) neg_p = 64;
    if (neg_p > 512) neg_p = 512;
    period_frames_ = neg_p;

    running_.store(true, std::memory_order_release);
    if (pthread_create(&thread_, nullptr, &AlsaAudio::thread_entry, this) != 0) {
        running_.store(false, std::memory_order_release);
        stop();
        return false;
    }
    struct sched_param sp = {};
    sp.sched_priority = 45;
    (void)pthread_setschedparam(thread_, SCHED_FIFO, &sp);
    thread_started_ = true;
    return true;
}

void AlsaAudio::stop() {
    running_.store(false, std::memory_order_release);
    if (thread_started_) {
        pthread_join(thread_, nullptr);
        thread_started_ = false;
    }
    if (pcm_) {
        if (g_alsa.drop) g_alsa.drop(pcm_);
        if (g_alsa.hw_free) g_alsa.hw_free(pcm_);
        g_alsa.close(pcm_);
        pcm_ = nullptr;
    }
    if (dl_handle_) {
        dlclose(dl_handle_);
        dl_handle_ = nullptr;
    }
}

void* AlsaAudio::thread_entry(void* arg) {
    static_cast<AlsaAudio*>(arg)->run_loop();
    return nullptr;
}

void AlsaAudio::run_loop() {
    const int block = period_frames_;
    int32_t buf[512 * 2];

    while (running_.load(std::memory_order_acquire)) {
        engine_->render_s32_interleaved(buf, block);
        int written = 0;
        while (written < block && running_.load(std::memory_order_acquire)) {
            snd_pcm_sframes_t r = g_alsa.writei(pcm_, buf + written * 2, static_cast<snd_pcm_uframes_t>(block - written));
            if (r > 0) {
                written += static_cast<int>(r);
            } else if (r == -EPIPE) {
                g_alsa.prepare(pcm_);
            } else if (r == -ESTRPIPE) {
                if (g_alsa.resume) {
                    while (g_alsa.resume(pcm_) == -EAGAIN && running_.load(std::memory_order_acquire)) {
                        usleep(10000);
                    }
                }
                g_alsa.prepare(pcm_);
            } else if (r == -EINTR) {
                continue;
            } else {
                g_alsa.prepare(pcm_);
                break;
            }
        }
    }
}

} // namespace mq
