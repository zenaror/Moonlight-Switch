// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

// One attempt at a time owns common-c. The main thread may cancel while
// the HTTP reply, the worker, or its completion is waiting in a queue.
class StreamStart {
    std::mutex mutex;
    std::condition_variable done;
    bool running = false;
    std::atomic_bool stopped{false};

public:
    // Queued HTTP work checks this before sending a launch request.
    bool cancelled() const { return stopped; }

    template<class Start>
    int run(Start start) {
        std::unique_lock<std::mutex> lock(mutex);
        if (stopped) return -1;
        running = true;
        lock.unlock();
        const int result = start();
        lock.lock();
        running = false;
        done.notify_one();
        return result;
    }

    template<class Interrupt>
    void cancel(Interrupt interrupt) {
        std::unique_lock<std::mutex> lock(mutex);
        stopped = true;
        // LiStartConnection clears its interrupt flag during setup. Repeat
        // if the first signal arrived too early. Don't wait for queued work.
        while (running) {
            interrupt();
            done.wait_for(lock, std::chrono::milliseconds(40));
        }
    }
};
