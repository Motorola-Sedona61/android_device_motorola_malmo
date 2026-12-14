// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <linux/input.h>

#include <array>

namespace malmo {
constexpr int kDoubleTap = 1;
constexpr int kFingerprint = 2;

// touchscreen_mmi emits press/release pairs for each gesture on "double-tap".
// Doze expects a one-shot sensor, with x/y and major/minor for UDFPS.
class Gestures {
  public:
    bool enabled(int handle) const { return armed[handle - 1]; }
    void enable(int handle, bool value) { armed[handle - 1] = value; }
    bool listening() const { return armed[0] || armed[1]; }

    int consume(const input_event& key) {
        if (key.type != EV_KEY || key.value != 1) return 0;
        int handle;
        switch (key.code) {
            case BTN_TRIGGER_HAPPY6:
                handle = kDoubleTap;
                break;
            case BTN_TRIGGER_HAPPY4:
                handle = kFingerprint;
                break;
            default:
                return 0;
        }
        if (!enabled(handle)) return 0;
        enable(handle, false);
        return handle;
    }

    static constexpr std::array<float, 5> coordinates(int handle) {
        // getSensorProps reports a 91 px radius at (540, 2154).
        if (handle == kFingerprint) return {540, 2154, 0, 182, 182};
        return {-1, -1, 0, 0, 0};
    }

  private:
    std::array<bool, 2> armed{};
};
}  // namespace malmo
