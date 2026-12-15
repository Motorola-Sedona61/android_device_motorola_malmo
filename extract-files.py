#!/usr/bin/env -S PYTHONPATH=../../../tools/extract-utils python3
#
# SPDX-FileCopyrightText: The LineageOS Project
# SPDX-License-Identifier: Apache-2.0
#

import os

from extract_utils.fixups_blob import (
    blob_fixup,
    blob_fixups_user_type,
)
from extract_utils.fixups_lib import (
    lib_fixups,
    lib_fixups_user_type,
)
from extract_utils.main import (
    ExtractUtils,
    ExtractUtilsModule,
)

namespace_imports = [
    'device/motorola/malmo',
    'device/motorola/sm6375-common',
    'vendor/motorola/sm6375-common',
    'hardware/qcom-caf/sm6375-6.1',
    'hardware/qcom-caf/wlan',
    'hardware/motorola',
    'vendor/qcom/opensource/commonsys/display',
    'vendor/qcom/opensource/commonsys-intf/display',
    'vendor/qcom/opensource/dataservices',
]


def lib_fixup_vendor_suffix(lib: str, partition: str, *args, **kwargs):
    return f'{lib}_{partition}' if partition == 'vendor' else None


lib_fixups: lib_fixups_user_type = {
    **lib_fixups,
    (
        'vendor.qti.ImsRtpService-V1-ndk',
        'vendor.qti.imsrtpservice@3.0',
        'vendor.qti.imsrtpservice@3.1',
    ): lib_fixup_vendor_suffix,
}


def share_gesture_input(ctx, file, file_path, **kwargs):
    # DoubleTapSensor grabs the double-tap input device at construction, even
    # when nobody subscribes to dt-gesture. Take the existing path around
    # EVIOCGRAB so sensors.malmo can also receive double and zero taps.
    before = bytes.fromhex('8b 04 00 54 01 b2 88 52 22 00 80 52 81 00 a8 72 b8 1a 00 94')
    after = bytes.fromhex('24 00 00 14') + before[4:]  # b.lt +0x90 -> b +0x90
    with open(file_path, 'r+b') as stream:
        data = stream.read()
        if data.count(before) + data.count(after) != 1:
            raise ValueError('Unrecognized Motorola DoubleTapSensor input grab')
        if before in data:
            stream.seek(data.index(before))
            stream.write(after[:4])


def fix_fingerprint_touch(ctx, file, file_path, **kwargs):
    # Both stock AIDL services pack navigation, detectInteraction,
    # halHandlesDisplayTouches and halControlsIllumination into one word.
    # Clear only halHandlesDisplayTouches so Android forwards pointer events.
    before = bytes.fromhex('2a 00 a0 52 e9 23 41 39 82 62 01 91 e1 e3 01 91')
    after = bytes.fromhex('0a 00 a0 52') + before[4:]
    with open(file_path, 'r+b') as stream:
        data = stream.read()
        if data.count(before) + data.count(after) != 1:
            raise ValueError('Unrecognized fingerprint getSensorProps, check the touch flags')
        if before in data:
            stream.seek(data.index(before))
            stream.write(after[:4])


def fix_jiiov_touch(ctx, file, file_path, **kwargs):
    with open(file_path, 'r+b') as stream:
        data = stream.read()
        # Redirect only the service import. The shim calls the unmodified
        # anc.hal entry point, so ELF dependency order does not matter.
        symbol = b'AncExcuteCommand\x00'
        wrapper = b'JiiExcuteCommand\x00'
        if data.count(symbol) + data.count(wrapper) != 1:
            raise ValueError('Unrecognized JIIOV command import')
        fix_fingerprint_touch(ctx, file, file_path, **kwargs)
        if symbol in data:
            stream.seek(data.index(symbol))
            stream.write(wrapper)


blob_fixups: blob_fixups_user_type = {
    'vendor/lib64/sensors.moto.so': blob_fixup()
        .call(share_gesture_input, need_tmp_dir=False),
    'vendor/bin/hw/android.hardware.biometrics.fingerprint@2.1-goodixservice': blob_fixup()
        .call(fix_fingerprint_touch, need_tmp_dir=False),
    'vendor/bin/hw/android.hardware.biometrics.fingerprint@2.1-service-jv': blob_fixup()
        .call(fix_jiiov_touch, need_tmp_dir=False)
        .add_needed('libmalmo_jiiov.so'),
    (
        'vendor/bin/hw/vendor.qti.camera.provider-service_64',
        'vendor/lib64/camx.provider-impl.so',
    ): blob_fixup()
        .replace_needed('libtinyxml2.so', 'libtinyxml2-v34.so'),
    (
        'vendor/bin/qcc-vendor',
        'vendor/bin/qms',
        'vendor/bin/xtra-daemon',
        'vendor/lib64/libcne.so',
        'vendor/lib64/libqcc_sdk.so',
        'vendor/lib64/libqms_client.so',
    ): blob_fixup()
        .add_needed('libbinder_shim.so'),
    'vendor/lib64/vendor.libdpmframework.so': blob_fixup()
        .add_needed('libbinder_shim.so')
        .add_needed('libhidlbase_shim.so'),
    'vendor/etc/seccomp_policy/c2audio.vendor.ext-arm64.policy': blob_fixup()
        .add_line_if_missing('setsockopt: 1'),
    'system_ext/priv-app/ims/ims.apk': blob_fixup()
        .apktool_patch('ims-patches'),
    (
        'vendor/lib64/camera/components/com.mot.node.c2d.so',
        'vendor/lib64/camera/components/com.qti.node.dewarp.so',
        'vendor/lib64/camera/components/com.vidhance.node.ica.so',
        'vendor/lib64/camera/components/com.vidhance.node.processing.so'
    ): blob_fixup()
        .replace_needed('libui.so', 'libui-v34.so'),
    'vendor/lib64/libmot_chi_desktop_helper.so': blob_fixup()
        .add_needed('libgui_buffer_shim_vendor.so'),
    'vendor/lib64/hw/anc.hal.so': blob_fixup()
        .add_needed('libion.so'),
}  # fmt: skip


module = ExtractUtilsModule(
    'malmo',
    'motorola',
    blob_fixups=blob_fixups,
    lib_fixups=lib_fixups,
    namespace_imports=namespace_imports,
)

if __name__ == '__main__':
    os.environ['SM6375_MALMO_DEVICE'] = '1'
    ExtractUtils.device_with_common(module, 'sm6375-common').run()
