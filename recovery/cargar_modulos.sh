#!/system/bin/sh
# Lineage recovery (malmo): load vendor_dlkm charger/USB/touch modules in background.
# Under fw_devlink.strict=1, qpnp-smb5 and dwc3-msm (4e00000.ssusb) defer without
# sc8541_mmi_iio. Load USB/charger suppliers first so PC adb/sideload comes up ASAP.

DIR=/vendor/lib/modules-recovery

cargar() {
    insmod "$DIR/$1.ko" || echo "cargar_modulos: insmod $1 failed" > /dev/kmsg
}

# 1. Unblock qpnp-smb5 / 4e00000.ssusb (dwc3-msm) immediately
for m in sc8541_mmi_iio mmi_annotate mmi_info mmi_charger mmi-smbcharger-iio; do
    cargar "$m"
done

# 2. Put dwc3-msm (4e00000.ssusb on blair) into peripheral mode without blocking init
DWC3_MSM=$(getprop ro.boot.usb.dwc3_msm)
[ -n "$DWC3_MSM" ] || DWC3_MSM=4e00000.ssusb
i=0
while [ ! -e "/sys/bus/platform/devices/$DWC3_MSM/mode" ] && [ $i -lt 50 ]; do
    sleep 0.1
    i=$((i + 1))
done
SWITCHED_PERIPHERAL=0
if [ -e "/sys/bus/platform/devices/$DWC3_MSM/mode" ]; then
    CUR_MODE=$(cat "/sys/bus/platform/devices/$DWC3_MSM/mode" 2>/dev/null)
    if [ "$CUR_MODE" != "peripheral" ]; then
        echo peripheral > "/sys/bus/platform/devices/$DWC3_MSM/mode"
        SWITCHED_PERIPHERAL=1
    fi
fi

# 3. Ensure UDC is bound after init configures the USB gadget function.
#    Waiting only for /sys/class/udc/$C can race ahead of ffs.ready=1 or
#    before init finishes creating configs/b.1/f1; wait for both UDC and
#    a configured gadget before binding or rebinding after peripheral switch.
C=$(getprop sys.usb.controller)
[ -n "$C" ] || C=4e00000.dwc3
i=0
while [ ! -e "/sys/class/udc/$C" ] && [ $i -lt 50 ]; do
    sleep 0.1
    i=$((i + 1))
done

if [ -e "/sys/class/udc/$C" ]; then
    i=0
    while [ $i -lt 50 ]; do
        USB_CFG=$(getprop sys.usb.config)
        FFS_READY=$(getprop sys.usb.ffs.ready)
        GADGET_CFG=$(cat /config/usb_gadget/g1/configs/b.1/strings/0x409/configuration 2>/dev/null)
        case "$USB_CFG:$FFS_READY:$GADGET_CFG" in
            adb:1:adb|sideload:1:adb|fastboot:1:fastboot)
                CUR_UDC=$(cat /config/usb_gadget/g1/UDC 2>/dev/null)
                if [ -z "$CUR_UDC" ]; then
                    echo "$C" > /config/usb_gadget/g1/UDC
                elif [ "$SWITCHED_PERIPHERAL" = 1 ]; then
                    # Init bound UDC before dwc3-msm entered peripheral mode; rebind to enumerate.
                    echo none > /config/usb_gadget/g1/UDC
                    echo "$C" > /config/usb_gadget/g1/UDC
                fi
                break
                ;;
        esac
        sleep 0.1
        i=$((i + 1))
    done
fi

# 4. Load touch and parallel-charger modules (parallel charger waits for smb5 battery)
for m in sensors_class mmi_relay touchscreen_mmi goodix_brl_mmi; do
    cargar "$m"
done
i=0
while [ ! -e /sys/class/power_supply/battery ] && [ $i -lt 50 ]; do
    sleep 0.2
    i=$((i + 1))
done
cargar mmi_parallel_charger_iio

echo "cargar_modulos: done, udc=$(ls /sys/class/udc 2>/dev/null)" > /dev/kmsg
