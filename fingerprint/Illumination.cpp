// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "MalmoFod"
#include <log/log.h>

#include "../fodbridge/Panel.h"
#include "Illumination.h"

extern "C" int AncExcuteCommand(void*, int, void*, int, void**, int*);

static bool setIllumination(bool enable) {
    if (!g_class) {
        g_class = AIBinder_Class_define(PANEL_DESCRIPTOR, cls_create, cls_destroy, cls_transact);
        if (!g_class) return false;
    }
    // Motorola IDisplayPanel.setMode maps 4 to HBM_FOD_ON_STATE and 0 to normal.
    const bool ok = panel_call_int(TX_SET_MODE, enable ? 4 : 0);
    ALOGI("Local HBM %s: %s", enable ? "on" : "off", ok ? "requested" : "failed");
    return ok;
}

extern "C" __attribute__((visibility("default"))) int JiiExcuteCommand(
        void* device, int command, void* input, int length, void** output, int* outputLength) {
    static malmo::Illumination light(setIllumination);
    if (command == malmo::kDown) light.down();
    int rc = AncExcuteCommand(device, command, input, length, output, outputLength);
    if (command == malmo::kUp || (command == malmo::kDown && rc != 0)) light.up();
    return rc;
}
