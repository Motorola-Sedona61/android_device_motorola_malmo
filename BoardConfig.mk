#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

DEVICE_PATH := device/motorola/malmo

# Common tree feature flags
SM6375_AUDIO_LEGACY_APR := false
SM6375_LEGACY_VENDOR_STACK := false

# Kernel (prebuilt shared GKI 6.1 with Malmo board modules)
KERNEL_PREBUILT_PATH := device/motorola/malmo-kernel/6.1
BOARD_KERNEL_CMDLINE := \
    video=vfb:640x400,bpp=32,memsize=3072000 \
    msm_rtb.filter=0x237 \
    iptable_raw.raw_before_defrag=1 \
    ip6table_raw.raw_before_defrag=1 \
    firmware_class.path=/vendor/firmware_mnt/image \
    pstore.compress=none \
    loglevel=4 \
    log_buf_len=256K \
    mem.enable_mglru=1 \
    nosoftlockup \
    bootconfig
BOARD_BOOTCONFIG := \
    androidboot.hardware=qcom \
    androidboot.memcg=1 \
    androidboot.usbcontroller=4e00000.dwc3 \
    androidboot.load_modules_parallel=true
BOARD_VENDOR_RAMDISK_KERNEL_MODULES := $(wildcard $(KERNEL_PREBUILT_PATH)/modules/*.ko)
BOARD_VENDOR_RAMDISK_KERNEL_MODULES_LOAD := $(strip $(shell cat $(KERNEL_PREBUILT_PATH)/modules.load.vendor_boot))
BOARD_VENDOR_RAMDISK_RECOVERY_KERNEL_MODULES_LOAD := $(strip $(shell cat $(KERNEL_PREBUILT_PATH)/modules.load.recovery))
BOARD_VENDOR_RAMDISK_KERNEL_MODULES_BLOCKLIST_FILE := $(KERNEL_PREBUILT_PATH)/modules.blocklist.recovery
BOARD_DO_NOT_STRIP_VENDOR_RAMDISK_MODULES := true
BOARD_VENDOR_KERNEL_MODULES := $(wildcard $(KERNEL_PREBUILT_PATH)/vendor_modules/*.ko)
BOARD_VENDOR_KERNEL_MODULES_LOAD := $(strip $(shell cat $(KERNEL_PREBUILT_PATH)/modules.load.vendor))

# Partitions (RETIN stock dynamic partition layout)
BOARD_MOT_DP_GROUP_PARTITION_LIST := product system system_dlkm system_ext vendor vendor_dlkm
BOARD_SYSTEM_DLKMIMAGE_FILE_SYSTEM_TYPE := ext4
BOARD_VENDOR_DLKMIMAGE_FILE_SYSTEM_TYPE := ext4
TARGET_COPY_OUT_SYSTEM_DLKM := system_dlkm

# Recovery (separate init_boot/recovery images without kernel in recovery)
BOARD_INCLUDE_RECOVERY_RAMDISK_IN_VENDOR_BOOT := false
BOARD_MOVE_RECOVERY_RESOURCES_TO_VENDOR_BOOT := false
BOARD_EXCLUDE_KERNEL_FROM_RECOVERY_IMAGE := true
TARGET_RECOVERY_FSTAB := $(DEVICE_PATH)/init/etc/fstab.qcom

include device/motorola/sm6375-common/BoardConfigCommon.mk
TARGET_KERNEL_CONFIG := malmo_prebuilt_defconfig

# A/B
AB_OTA_PARTITIONS += \
    init_boot \
    recovery \
    system_dlkm

# Audio (AudioReach)
AUDIO_FEATURE_ENABLED_DLKM := true
AUDIO_FEATURE_ENABLED_DTS_EAGLE := false
AUDIO_FEATURE_ENABLED_GEF_SUPPORT := true
AUDIO_FEATURE_ENABLED_HW_ACCELERATED_EFFECTS := false
AUDIO_FEATURE_ENABLED_INSTANCE_ID := true
AUDIO_FEATURE_ENABLED_AGM_HIDL := true
AUDIO_FEATURE_ENABLED_PAL_HIDL := true
AUDIO_FEATURE_ENABLED_PROXY_DEVICE := true

TARGET_USES_QCOM_MM_AUDIO := true

TARGET_PROVIDES_AUDIO_HAL := true
TARGET_PROVIDES_LIBAGM := true
TARGET_PROVIDES_LIBAR_PAL := true

# Bootloader & Boot Image
TARGET_BOOTLOADER_BOARD_NAME := malmo
BOARD_INIT_BOOT_HEADER_VERSION := 4
BOARD_MKBOOTIMG_INIT_ARGS += --header_version $(BOARD_INIT_BOOT_HEADER_VERSION)

# Display
TARGET_SCREEN_DENSITY := 400

# Partitions
BOARD_INIT_BOOT_IMAGE_PARTITION_SIZE := 8388608
BOARD_RECOVERYIMAGE_PARTITION_SIZE := 134217728
BOARD_SUPER_PARTITION_SIZE := 9462349824
BOARD_MOT_DP_GROUP_SIZE := 9458155520 # (BOARD_SUPER_PARTITION_SIZE - 4 MiB)

# Properties
TARGET_PRODUCT_PROP += $(DEVICE_PATH)/properties/product.prop
TARGET_SYSTEM_EXT_PROP += $(DEVICE_PATH)/properties/system_ext.prop
TARGET_VENDOR_PROP += $(DEVICE_PATH)/properties/vendor.prop

# Security patch level & AVB
VENDOR_SECURITY_PATCH := 2026-09-01
BOARD_AVB_ROLLBACK_INDEX := 24
BOARD_AVB_VBMETA_SYSTEM_ROLLBACK_INDEX := 24

# VINTF
DEVICE_MANIFEST_SKUS := blair
DEVICE_MANIFEST_BLAIR_FILES := \
    $(DEVICE_PATH)/vintf/manifest_blair.xml \
    $(COMMON_PATH)/manifest_c2_video.xml \
    hardware/qcom-caf/sm6375-6.1/audio/primary-hal/configs/common/manifest_non_qmaa.xml \
    hardware/qcom-caf/sm6375-6.1/audio/primary-hal/configs/common/manifest_non_qmaa_extn.xml

# Keep the default vendor manifest complete when no vendor SKU is provided.
DEVICE_MANIFEST_FILE += $(filter-out $(COMMON_PATH)/manifest_c2_video.xml,$(DEVICE_MANIFEST_BLAIR_FILES))

DEVICE_FRAMEWORK_COMPATIBILITY_MATRIX_FILE += \
    $(DEVICE_PATH)/vintf/compatibility_matrix.xml \
    hardware/motorola/vintf/device_framework_matrix.xml

ODM_MANIFEST_SKUS := b d de dn n
$(foreach sku,$(ODM_MANIFEST_SKUS), \
    $(eval ODM_MANIFEST_$(call to-upper,$(sku))_FILES := \
        $(DEVICE_PATH)/vintf/sku/manifest_$(sku).xml))

# Vendor
include vendor/motorola/malmo/BoardConfigVendor.mk
