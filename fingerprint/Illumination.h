// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace malmo {
// Only the JIIOV AIDL service sends these extension commands on pointer events.
constexpr int kDown = 13;
constexpr int kUp = 14;

class Illumination {
  public:
    using Clock = std::chrono::steady_clock;
    using SetMode = bool (*)(bool);

    explicit Illumination(SetMode setMode, std::chrono::milliseconds limit =
                                               std::chrono::milliseconds(400))
        : mSetMode(setMode), mLimit(limit), mThread(&Illumination::run, this) {}

    ~Illumination() {
        {
            std::lock_guard lock(mLock);
            mStop = true;
            mChanged.notify_one();
        }
        mThread.join();
    }

    void down() {
        std::lock_guard lock(mLock);
        if (mActive) return;
        mSetMode(true);
        // Even an unsuccessful binder call may have changed the panel state.
        mActive = true;
        mDeadline = Clock::now() + mLimit;
        mChanged.notify_one();
    }

    void up() {
        std::lock_guard lock(mLock);
        off();
        mChanged.notify_one();
    }

  private:
    void off() {
        if (!mActive) return;
        if (!mSetMode(false)) mSetMode(false);
        mActive = false;
    }

    void run() {
        std::unique_lock lock(mLock);
        while (!mStop) {
            if (!mActive) {
                mChanged.wait(lock);
            } else {
                const auto deadline = mDeadline;
                mChanged.wait_until(lock, deadline);
                if (mActive && Clock::now() >= mDeadline) off();
            }
        }
        off();
    }

    SetMode mSetMode;
    std::chrono::milliseconds mLimit;
    Clock::time_point mDeadline;
    std::mutex mLock;
    std::condition_variable mChanged;
    bool mActive = false;
    bool mStop = false;
    std::thread mThread;
};
}  // namespace malmo
