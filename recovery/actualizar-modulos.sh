#!/usr/bin/env bash
# Regenerates recovery/modules/*.ko from device/motorola/malmo-kernel/6.1/vendor_modules.
# Run whenever prebuilt kernel modules change.
set -euo pipefail

AQUI="$(cd "$(dirname "$0")" && pwd)"
TOP="$(cd "$AQUI/../../../.." && pwd)"
SRC="$TOP/device/motorola/malmo-kernel/6.1/vendor_modules"
DST="$AQUI/modules"
STRIP=$(ls -d "$TOP"/prebuilts/clang/host/linux-x86/clang-r*/bin/llvm-strip | sort | tail -1)

MODS=(
    sc8541_mmi_iio mmi_annotate mmi_info mmi_charger mmi-smbcharger-iio
    mmi_parallel_charger_iio sensors_class mmi_relay touchscreen_mmi goodix_brl_mmi
)

mkdir -p "$DST"
for m in "${MODS[@]}"; do
    "$STRIP" --strip-debug -o "$DST/$m.ko" "$SRC/$m.ko"
done
ls -lh "$DST"
