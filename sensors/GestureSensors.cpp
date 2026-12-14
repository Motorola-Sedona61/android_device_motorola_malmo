// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "sensors.malmo"

#include <V2_1/SubHal.h>
#include <android-base/unique_fd.h>
#include <dirent.h>
#include <fcntl.h>
#include <log/log.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <utils/SystemClock.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include "Gestures.h"

namespace malmo {
using android::base::unique_fd;
using android::hardware::hidl_handle;
using android::hardware::hidl_string;
using android::hardware::hidl_vec;
using android::hardware::Return;
using android::hardware::Void;
using android::hardware::sensors::V1_0::OperationMode;
using android::hardware::sensors::V1_0::RateLevel;
using android::hardware::sensors::V1_0::Result;
using android::hardware::sensors::V1_0::SensorFlagBits;
using android::hardware::sensors::V1_0::SharedMemInfo;
using namespace android::hardware::sensors::V2_1;
using android::sp;
using implementation::IHalProxyCallback;
using implementation::ISensorsSubHal;

static SensorInfo sensor(int handle, const char* name, const char* type) {
    SensorInfo info{};
    info.sensorHandle = handle;
    info.name = name;
    info.vendor = "Motorola";
    info.version = 1;
    info.type =
        static_cast<SensorType>(static_cast<int>(SensorType::DEVICE_PRIVATE_BASE) + 100 + handle);
    info.typeAsString = type;
    info.maxRange = 2400;
    info.resolution = 1;
    info.power = 1;
    info.minDelay = -1;
    info.flags = SensorFlagBits::WAKE_UP | SensorFlagBits::ONE_SHOT_MODE;
    return info;
}

static unique_fd openGestureDevice() {
    auto closeDir = [](DIR* dir) { closedir(dir); };
    std::unique_ptr<DIR, decltype(closeDir)> dir(opendir("/dev/input"), closeDir);
    if (!dir) return {};
    while (auto* entry = readdir(dir.get())) {
        if (strncmp(entry->d_name, "event", 5)) continue;
        unique_fd fd(openat(dirfd(dir.get()), entry->d_name, O_RDONLY | O_CLOEXEC | O_NONBLOCK));
        char name[80]{};
        if (fd.ok() && ioctl(fd.get(), EVIOCGNAME(sizeof(name)), name) > 0 &&
            !strcmp(name, "double-tap"))
            return fd;
    }
    return {};
}

class GestureSensors final : public ISensorsSubHal {
  public:
    ~GestureSensors() override {
        {
            std::lock_guard lock(mLock);
            mStop = true;
            wake();
        }
        if (mThread.joinable()) mThread.join();
    }

    const std::string getName() override { return "Malmo gestures"; }
    Return<void> getSensorsList_2_1(getSensorsList_2_1_cb cb) override {
        cb({mSensors[0], mSensors[1]});
        return Void();
    }
    Return<Result> initialize(const sp<IHalProxyCallback>& cb) override {
        std::lock_guard lock(mLock);
        if (!mWake.ok()) return Result::NO_MEMORY;
        mCallback = cb;
        mGestures = {};
        if (!mThread.joinable()) mThread = std::thread(&GestureSensors::run, this);
        wake();
        return Result::OK;
    }
    Return<Result> activate(int32_t handle, bool enable) override {
        if (handle != kDoubleTap && handle != kFingerprint) return Result::BAD_VALUE;
        std::lock_guard lock(mLock);
        mGestures.enable(handle, enable);
        wake();
        return Result::OK;
    }
    Return<Result> batch(int32_t handle, int64_t, int64_t) override {
        return handle == kDoubleTap || handle == kFingerprint ? Result::OK : Result::BAD_VALUE;
    }
    Return<Result> setOperationMode(OperationMode mode) override {
        return mode == OperationMode::NORMAL ? Result::OK : Result::BAD_VALUE;
    }
    Return<Result> flush(int32_t) override { return Result::BAD_VALUE; }
    Return<Result> injectSensorData_2_1(const Event&) override { return Result::INVALID_OPERATION; }
    Return<void> registerDirectChannel(const SharedMemInfo&, registerDirectChannel_cb cb) override {
        cb(Result::INVALID_OPERATION, -1);
        return Void();
    }
    Return<Result> unregisterDirectChannel(int32_t) override { return Result::INVALID_OPERATION; }
    Return<void> configDirectReport(int32_t, int32_t, RateLevel,
                                    configDirectReport_cb cb) override {
        cb(Result::INVALID_OPERATION, 0);
        return Void();
    }
    Return<void> debug(const hidl_handle& fd, const hidl_vec<hidl_string>&) override {
        std::lock_guard lock(mLock);
        if (fd.getNativeHandle() && fd->numFds > 0) {
            dprintf(fd->data[0], "Malmo gestures: double tap=%d, fingerprint=%d\n",
                    mGestures.enabled(kDoubleTap), mGestures.enabled(kFingerprint));
        }
        return Void();
    }

  private:
    void wake() { TEMP_FAILURE_RETRY(eventfd_write(mWake.get(), 1)); }

    void dispatch(const input_event& key) {
        sp<IHalProxyCallback> cb;
        Event event{};
        {
            std::lock_guard lock(mLock);
            int handle = mGestures.consume(key);
            if (!handle) return;
            event.sensorHandle = handle;
            event.sensorType = mSensors[handle - 1].type;
            event.timestamp = android::elapsedRealtimeNano();
            auto values = Gestures::coordinates(handle);
            std::copy(values.begin(), values.end(), event.u.data.begin()event.u.data[0]);
            cb = mCallback;
        }
        cb->postEvents({event}, cb->createScopedWakelock(true));
    }

    void run() {
        unique_fd input;
        while (true) {
            bool listening;
            {
                std::lock_guard lock(mLock);
                if (mStop) return;
                listening = mGestures.listening();
            }
            if (!listening) input.reset();
            if (listening && !input.ok()) input = openGestureDevice();
            pollfd fds[] = {{mWake.get(), POLLIN, 0}, {input.get(), POLLIN, 0}};
            // The touch controller can finish probing after the sensors service starts.
            if (TEMP_FAILURE_RETRY(poll(fds, 2, listening && !input.ok() ? 1000 : -1)) < 0) {
                ALOGE("Gesture poll failed: %s", strerror(errno));
                return;
            }
            if (fds[0].revents & POLLIN) {
                eventfd_t count;
                TEMP_FAILURE_RETRY(eventfd_read(mWake.get(), &count));
            }
            if (fds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
                input.reset();
            } else if (fds[1].revents & POLLIN) {
                input_event events[16];
                auto n = TEMP_FAILURE_RETRY(read(input.get(), events, sizeof(events)));
                if (n == 0 || (n < 0 && errno != EAGAIN)) input.reset();
                for (int i = 0; i < n / static_cast<ssize_t>(sizeof(input_event)); ++i) {
                    dispatch(events[i]);
                }
            }
        }
    }

    const SensorInfo mSensors[2] = {
        sensor(kDoubleTap, "Double Tap", "org.lineageos.sensor.double_tap"),
        sensor(kFingerprint, "UDFPS", "org.lineageos.sensor.udfps"),
    };
    std::mutex mLock;
    Gestures mGestures;
    bool mStop = false;
    sp<IHalProxyCallback> mCallback;
    unique_fd mWake{eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)};
    std::thread mThread;
};
}  // namespace malmo

malmo::ISensorsSubHal* sensorsHalGetSubHal_2_1(uint32_t* version) {
    static malmo::GestureSensors subHal;
    *version = SUB_HAL_2_1_VERSION;
    return &subHal;
}
