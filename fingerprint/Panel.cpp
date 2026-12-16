// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "MalmoFingerprint"

#include "Panel.h"

#include <drm.h>
#include <errno.h>
#include <fcntl.h>
#include <log/log.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace malmo {
namespace {
// Motorola 6.1 sde_drm.h ABI, also used by displaypanel.default.
struct PanelParam {
    uint32_t index;
    uint32_t value;
};
constexpr unsigned long kSetPanelFeature = DRM_IOWR(DRM_COMMAND_END - 1, PanelParam);
static_assert(kSetPanelFeature == 0xc008649f);
}  // namespace

bool setFodHbm(bool enabled) {
    const int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        ALOGE("Cannot open primary DRM device: %s", strerror(errno));
        return false;
    }
    // PARAM_HBM=0, HBM_FOD_ON_STATE=2, HBM_OFF_STATE=0.
    PanelParam param{0, enabled ? 2u : 0u};
    const int rc = ioctl(fd, kSetPanelFeature, &param);
    const int error = errno;
    close(fd);
    if (rc < 0) ALOGE("FOD HBM %s failed: %s", enabled ? "on" : "off", strerror(error));
    return rc == 0;
}
}  // namespace malmo
