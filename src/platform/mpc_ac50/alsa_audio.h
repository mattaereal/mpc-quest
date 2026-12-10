// SPDX-License-Identifier: MIT
#pragma once

#include "../../core/audio.h"
#include <atomic>
#include <pthread.h>

namespace mq {

class AlsaAudio {
public:
    ~AlsaAudio() { stop(); }

    bool start(AudioEngine* engine);
    void stop();

private:
    static void* thread_entry(void* arg);
    void run_loop();

    AudioEngine* engine_ = nullptr;
    void* dl_handle_ = nullptr;
    void* pcm_ = nullptr;
    pthread_t thread_{};
    bool thread_started_ = false;
    int period_frames_ = 128;
    std::atomic<bool> running_{false};
};

} // namespace mq
