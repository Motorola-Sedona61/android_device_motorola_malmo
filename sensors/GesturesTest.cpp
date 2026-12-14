// SPDX-License-Identifier: Apache-2.0
#include <cassert>

#include "Gestures.h"

int main() {
    using namespace malmo;
    Gestures gestures;
    input_event event{};
    event.type = EV_KEY;
    event.code = BTN_TRIGGER_HAPPY6;
    event.value = 1;
    assert(!gestures.consume(event));
    gestures.enable(kDoubleTap, true);
    gestures.enable(kFingerprint, true);
    assert(gestures.consume(event) == kDoubleTap);
    assert(!gestures.consume(event));
    assert(gestures.listening());
    event.code = BTN_TRIGGER_HAPPY5;
    assert(!gestures.consume(event));
    event.code = BTN_TRIGGER_HAPPY4;
    event.value = 0;
    assert(!gestures.consume(event));
    event.value = 1;
    assert(gestures.consume(event) == kFingerprint);
    assert(!gestures.listening());
    gestures.enable(kFingerprint, true);
    gestures.enable(kFingerprint, false);
    assert(!gestures.consume(event));
    gestures.enable(kFingerprint, true);
    assert(gestures.consume(event) == kFingerprint);
    constexpr auto data = Gestures::coordinates(kFingerprint);
    static_assert(data[0] == 540 && data[1] == 2154 && data[3] == 182 && data[4] == 182);
}
