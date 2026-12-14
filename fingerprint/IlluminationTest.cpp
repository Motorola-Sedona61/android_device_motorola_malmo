// SPDX-License-Identifier: Apache-2.0
#include "Illumination.h"

#include <atomic>
#include <cassert>

using namespace std::chrono_literals;
static std::atomic<int> requests{};
static bool record(bool enable) {
    assert(enable == (requests.load() % 2 == 0));
    ++requests;
    return true;
}

int main() {
    {
        malmo::Illumination light(record, 100ms);
        light.up();
        light.down();
        light.down();
        assert(requests == 1);
        light.up();
        light.up();
        assert(requests == 2);
        light.down();
        for (int i = 0; i < 100 && requests < 4; ++i) std::this_thread::sleep_for(10ms);
        assert(requests == 4);
        light.up();
        light.down();
    }
    assert(requests == 6);
}
