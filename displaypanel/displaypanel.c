/*
 * SPDX-FileCopyrightText: The LineageOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "displaypanel.malmo"

#include <drm/drm.h>
#include <errno.h>
#include <fcntl.h>
#include <hardware/hardware.h>
#include <log/log.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DISPLAYPANEL_HARDWARE_MODULE_ID "displaypanel"
#define DISPLAYPANEL_DEVICE_PRIMARY "primary_panel"

/* Matches Motorola msm_drm (sde_drm.h) panel feature ioctl ABI */
enum {
    PARAM_HBM = 0,
    PARAM_CABC = 1,
    PARAM_ACL = 2,
    PARAM_DC = 3,
    PARAM_COLOR = 4,
};

enum {
    HBM_OFF_STATE = 0,
    HBM_ON_STATE = 1,
    HBM_FOD_ON_STATE = 2,
};

/* PanelMode AIDL values sent by Motorola HALs (e.g. FOD/fingerprint HAL) */
enum {
    PANEL_MODE_NORMAL = 0,
    PANEL_MODE_HBM = 1,
    PANEL_MODE_HIGH_BRIGHT_FOD = 4,
};

struct panel_param_info {
    uint32_t param_idx;
    uint32_t value;
};

#define DRM_SET_PANEL_FEATURE (DRM_COMMAND_END - 1)
#define DRM_IOCTL_SET_PANEL_FEATURE DRM_IOWR(DRM_SET_PANEL_FEATURE, struct panel_param_info)

_Static_assert(DRM_IOCTL_SET_PANEL_FEATURE == 0xc008649f,
               "DRM_IOCTL_SET_PANEL_FEATURE must match msm_drm ABI");

typedef struct displaypanel_device {
    struct hw_device_t common;
    int32_t (*setColor)(struct displaypanel_device* dev, int32_t color);
    int32_t (*setDcMode)(struct displaypanel_device* dev, int32_t dcMode);
    int32_t (*setMode)(struct displaypanel_device* dev, int32_t mode);
    void (*registerVideoCallback)(void (*cb)(int32_t));
    int32_t (*setValue)(struct displaypanel_device* dev, int32_t state, int32_t value);
} displaypanel_device_t;

_Static_assert(offsetof(displaypanel_device_t, common.close) == 0x70,
               "hw_device_t::close offset mismatch");
_Static_assert(offsetof(displaypanel_device_t, setColor) == 0x78,
               "setColor offset mismatch");
_Static_assert(offsetof(displaypanel_device_t, setDcMode) == 0x80,
               "setDcMode offset mismatch");
_Static_assert(offsetof(displaypanel_device_t, setMode) == 0x88,
               "setMode offset mismatch");
_Static_assert(offsetof(displaypanel_device_t, registerVideoCallback) == 0x90,
               "registerVideoCallback offset mismatch");
_Static_assert(offsetof(displaypanel_device_t, setValue) == 0x98,
               "setValue offset mismatch");

static int set_panel_feature(uint32_t param_idx, uint32_t value) {
    struct panel_param_info info = {
        .param_idx = param_idx,
        .value = value,
    };
    int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        int err = -errno;
        ALOGE("Failed to open /dev/dri/card0: %s", strerror(errno));
        return err;
    }

    int rc = ioctl(fd, DRM_IOCTL_SET_PANEL_FEATURE, &info);
    if (rc < 0) {
        rc = -errno;
        ALOGE("DRM_IOCTL_SET_PANEL_FEATURE(idx=%u, val=%u) failed: %s",
              param_idx, value, strerror(errno));
    }
    close(fd);
    return rc;
}

static int32_t panel_set_color(displaypanel_device_t* dev, int32_t color) {
    (void)dev;
    return set_panel_feature(PARAM_COLOR, (uint32_t)color);
}

static int32_t panel_set_dc_mode(displaypanel_device_t* dev, int32_t dc_mode) {
    (void)dev;
    return set_panel_feature(PARAM_DC, (uint32_t)dc_mode);
}

static int32_t panel_set_mode(displaypanel_device_t* dev, int32_t mode) {
    (void)dev;
    if (mode == PANEL_MODE_HIGH_BRIGHT_FOD) {
        int rc = set_panel_feature(PARAM_HBM, HBM_FOD_ON_STATE);
        if (rc == 0) {
            return 0;
        }
        return set_panel_feature(PARAM_HBM, HBM_ON_STATE);
    }
    if (mode == PANEL_MODE_HBM) {
        return set_panel_feature(PARAM_HBM, HBM_ON_STATE);
    }
    if (mode == PANEL_MODE_NORMAL) {
        return set_panel_feature(PARAM_HBM, HBM_OFF_STATE);
    }
    return 0;
}

static void panel_register_video_callback(void (*cb)(int32_t)) {
    (void)cb;
}

static int32_t panel_set_value(displaypanel_device_t* dev,
                               int32_t state,
                               int32_t value) {
    (void)dev;
    (void)state;
    (void)value;
    return 0;
}

static int panel_close(struct hw_device_t* device) {
    free(device);
    return 0;
}

static int panel_open(const struct hw_module_t* module,
                      const char* name,
                      struct hw_device_t** device) {
    if (name == NULL || strcmp(name, DISPLAYPANEL_DEVICE_PRIMARY) != 0) {
        return -EINVAL;
    }

    displaypanel_device_t* dev = calloc(1, sizeof(*dev));
    if (dev == NULL) {
        return -ENOMEM;
    }

    dev->common.tag = HARDWARE_DEVICE_TAG;
    dev->common.version = 0;
    dev->common.module = (struct hw_module_t*)module;
    dev->common.close = panel_close;
    dev->setColor = panel_set_color;
    dev->setDcMode = panel_set_dc_mode;
    dev->setMode = panel_set_mode;
    dev->registerVideoCallback = panel_register_video_callback;
    dev->setValue = panel_set_value;

    *device = &dev->common;
    return 0;
}

static struct hw_module_methods_t panel_module_methods = {
    .open = panel_open,
};

struct hw_module_t HAL_MODULE_INFO_SYM = {
    .tag = HARDWARE_MODULE_TAG,
    .module_api_version = 1,
    .hal_api_version = HARDWARE_HAL_API_VERSION,
    .id = DISPLAYPANEL_HARDWARE_MODULE_ID,
    .name = "Motorola Display Panel HAL",
    .author = "The LineageOS Project",
    .methods = &panel_module_methods,
};
