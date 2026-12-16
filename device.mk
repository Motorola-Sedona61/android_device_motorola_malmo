#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

# Soong namespaces: keep board modules ahead of inherited common modules.
PRODUCT_SOONG_NAMESPACES += $(LOCAL_PATH)

BOARD_SHIPPING_API_LEVEL := 34

# Feature flags for sm6375-common
SM6375_AUDIO_LEGACY_APR := false
SM6375_CAMERA_LEGACY_HIDL := false
SM6375_USES_SEC_NFC := false
SM6375_LEGACY_VENDOR_STACK := false
SM6375_FSTAB_FILE := $(LOCAL_PATH)/init/etc/fstab.qcom
SM6375_RECOVERY_INIT := $(LOCAL_PATH)/recovery/init.recovery.qcom.rc

# Select the board power profile before the inherited common default.
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/configs/power/powerhint-blairpro.json:$(TARGET_COPY_OUT_VENDOR)/etc/powerhint.json

$(call inherit-product, device/motorola/sm6375-common/common.mk)

# Wi-Fi board data
PRODUCT_PACKAGES += \
    firmware_bdwlan_malmo_symlink

# Setup dalvik vm configs.
$(call inherit-product, frameworks/native/build/phone-xhdpi-6144-dalvik-heap.mk)

# API levels
PRODUCT_SHIPPING_API_LEVEL := 34

# Audio (AudioReach)
$(call soong_config_set_bool, android_hardware_audio, skip_speaker_layout_channel_mask_field, true)

PRODUCT_PACKAGES += \
    android.hardware.soundtrigger@2.3-impl \
    lib_bt_aptx \
    lib_bt_ble \
    lib_bt_bundle \
    libagm_compress_plugin \
    libagm_mixer_plugin \
    libagm_pcm_plugin \
    libagmclient \
    libfmpal \
    libhfp_pal \
    libqcompostprocbundle \
    libqcomvisualizer \
    libsndcardparser \
    libvolumelistener

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/audio/audio_effects.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_blair/audio_effects.xml \
    $(LOCAL_PATH)/audio/audio_policy_configuration.xml:$(TARGET_COPY_OUT_VENDOR)/etc/audio/sku_blair/audio_policy_configuration.xml

# Camera
PRODUCT_PACKAGES += \
    libcamera2ndk_vendor

# Display
TARGET_SCREEN_DENSITY := 400
$(call soong_config_set,qtidisplay,allocator_aidl_only,true)

PRODUCT_PACKAGES += \
    displaypanel.default \
    paneldc

# eUICC
PRODUCT_PACKAGES += \
    MotoEuicc

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/permissions/euicc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.telephony.euicc.xml \
    frameworks/native/data/etc/android.hardware.telephony.euicc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/sku/android.hardware.telephony.euicc.xml

# HIDL
PRODUCT_PACKAGES += \
    hwservicemanager \
    android.hidl.allocator@1.0-service

# Init
PRODUCT_PACKAGES += \
    init.mmi.overlay.rc

# Kernel modules (version follows the matching Malmo kernel prebuilt)
GKI_RELEASE_FILE := device/motorola/malmo-kernel/6.1/kernel.release
ifeq ($(wildcard $(GKI_RELEASE_FILE)),)
$(error Missing matching kernel release file: $(GKI_RELEASE_FILE))
endif
GKI_VERSION := $(strip $(shell cat $(GKI_RELEASE_FILE)))
PRODUCT_COPY_FILES += \
    $(call find-copy-subdir-files,*,device/motorola/malmo-kernel/6.1/system_dlkm/$(GKI_VERSION)/,$(TARGET_COPY_OUT_SYSTEM_DLKM)/lib/modules/$(GKI_VERSION)/)

# Keystore
PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.keystore.app_attest_key.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.keystore.app_attest_key.xml

# NFC (NXP + eSE on de SKU)
PRODUCT_PACKAGES += \
    android.hardware.nfc-service.nxp \
    com.android.nfc_extras \
    Tag

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/init/etc/init.nfc.nxp.rc:$(TARGET_COPY_OUT_ODM)/etc/init/init.nfc.nxp.rc \
    frameworks/native/data/etc/android.hardware.nfc.hce.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.hce.xml \
    frameworks/native/data/etc/android.hardware.nfc.hcef.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.hcef.xml \
    frameworks/native/data/etc/android.hardware.nfc.uicc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.uicc.xml \
    frameworks/native/data/etc/android.hardware.nfc.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.nfc.xml \
    frameworks/native/data/etc/com.nxp.mifare.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/com.nxp.mifare.xml \
    frameworks/native/data/etc/android.hardware.nfc.ese.xml:$(TARGET_COPY_OUT_ODM)/etc/permissions/sku_de/android.hardware.nfc.ese.xml \
    frameworks/native/data/etc/android.hardware.se.omapi.ese.xml:$(TARGET_COPY_OUT_ODM)/etc/permissions/sku_de/android.hardware.se.omapi.ese.xml

# NFC: the b and d SKUs have no NFC controller.
$(foreach sku,b d, \
    $(foreach f,$(notdir $(wildcard $(LOCAL_PATH)/permissions/unavail.*.xml)), \
        $(eval PRODUCT_COPY_FILES += $(LOCAL_PATH)/permissions/$(f):$(TARGET_COPY_OUT_ODM)/etc/permissions/sku_$(sku)/$(f))))

# Overlays
PRODUCT_PACKAGES += \
    FrameworkResOverlayMalmo \
    SettingsOverlayMalmo \
    SystemUIOverlayMalmo \
    WifiOverlayMalmo

# Recovery: vendor_dlkm charger/USB/touch modules needed under fw_devlink.strict=1
MALMO_RECOVERY_KERNEL_MODULES := \
    sc8541_mmi_iio mmi_annotate mmi_info mmi_charger mmi-smbcharger-iio \
    mmi_parallel_charger_iio sensors_class mmi_relay touchscreen_mmi goodix_brl_mmi

MALMO_RECOVERY_TOUCH_FIRMWARE := \
    goodix-tm-gt9916S-24062808-667BD9A9-malmo.bin \
    tm_goodix_firmware.bin \
    tm_goodix_cfg_group.bin \
    goodix-csot-gt9916S-24062007-6673C366-malmo.bin \
    csot_goodix_firmware.bin \
    csot_goodix_cfg_group.bin

PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/recovery/cargar_modulos.sh:$(TARGET_COPY_OUT_RECOVERY)/root/system/bin/cargar_modulos.sh \
    $(foreach m,$(MALMO_RECOVERY_KERNEL_MODULES),device/motorola/malmo-kernel/6.1/vendor_modules/$(m).ko:$(TARGET_COPY_OUT_RECOVERY)/root/vendor/lib/modules-recovery/$(m).ko) \
    $(foreach f,$(MALMO_RECOVERY_TOUCH_FIRMWARE),vendor/motorola/malmo/proprietary/vendor/firmware/$(f):$(TARGET_COPY_OUT_RECOVERY)/root/vendor/firmware/$(f))

# Sensors
PRODUCT_PACKAGES += sensors.malmo

# The multi-HAL loads both the stock vendor list and this additional ODM list.
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/sensors/hals.conf:$(TARGET_COPY_OUT_ODM)/etc/sensors/hals.conf

PRODUCT_COPY_FILES += \
    frameworks/native/data/etc/android.hardware.sensor.barometer.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.sensor.barometer.xml \
    frameworks/native/data/etc/android.hardware.sensor.hifi_sensors.xml:$(TARGET_COPY_OUT_VENDOR)/etc/permissions/android.hardware.sensor.hifi_sensors.xml

# Telephony
PRODUCT_PACKAGES += \
    qcrilNrDb_malmo

# Wi-Fi
PRODUCT_PACKAGES += \
    libkeystore-engine-wifi-hidl \
    libwifi-hal

# Vendor
$(call inherit-product, vendor/motorola/malmo/malmo-vendor.mk)
