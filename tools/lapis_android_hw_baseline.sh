#!/usr/bin/env bash
# Capture driver bindings and hardware metadata from stock Android on Lapis.
set -euo pipefail

if (( $# > 1 )); then
    echo "Usage: $0 [adb-serial]" >&2
    exit 2
fi
adb_args=()
if (( $# )); then adb_args=(-s "$1"); fi

device_script=$(cat <<'ANDROID'
set -e
[ "$(id -u)" = 0 ] || { echo "ADB shell needs root for sysfs metadata" >&2; exit 1; }
[ "$(getprop ro.product.device)" = lapis ] || { echo "Expected Lapis Android" >&2; exit 1; }

section() { printf '\n[%s]\n' "$1"; }

attributes() {
    directory=$1
    shift
    [ -d "$directory" ] || return 0
    printf '%s' "${directory##*/}"
    for attribute in "$@"; do
        if [ -r "$directory/$attribute" ] &&
           IFS= read -r value < "$directory/$attribute"; then
            printf ' %s=%s' "$attribute" "$value"
        fi
    done
    printf '\n'
}

binding() {
    directory=$1
    [ -d "$directory" ] || return 0
    driver=$(readlink "$directory/driver" || true)
    printf '%s driver=%s' "${directory##*/}" "${driver##*/}"
    if [ -r "$directory/of_node/compatible" ]; then
        printf ' compatible='
        tr '\000' ',' < "$directory/of_node/compatible" | sed 's/,$//'
    fi
    printf '\n'
}

dt_resources() {
    directory=$1/of_node
    [ -d "$directory" ] || return 0
    # Preserve the DT cell bytes in big-endian order. References are phandles.
    for property in reg interrupts clocks phys power-domains memory-region iommus \
        remap-idx emi-addr emi-size emi-alignment emi-max-addr \
        mediatek,sram-size mediatek,dpmaif-ver mediatek,dpmaif-cap \
        mediatek,ccif-hw-reset-ver mediatek,ccif-hw-reset-bit \
        ccci,modem_info_v2 md-vmodem-supply md-vsram-supply md-vdigrf-supply; do
        [ -r "$directory/$property" ] || continue
        printf '  %s=' "$property"
        od -An -v -tx1 "$directory/$property" | tr -d ' \n'
        printf '\n'
    done
    for property in clock-names phy-names dr_mode maximum-speed status; do
        [ -r "$directory/$property" ] || continue
        printf '  %s=' "$property"
        tr '\000' ',' < "$directory/$property" | sed 's/,$//'
        printf '\n'
    done
}

printf 'product=%s android=%s\n' "$(getprop ro.product.device)" "$(getprop ro.build.version.release)"

section USB
for node in /sys/bus/platform/devices/11200000.* /sys/bus/platform/devices/11201000.* \
    /sys/bus/platform/devices/11f40000.* /sys/bus/platform/devices/extcon-usb; do
    binding "$node"
    dt_resources "$node"
done
for node in /sys/class/udc/*; do attributes "$node" state current_speed maximum_speed; done
for node in /sys/class/usb_role/*; do attributes "$node" role; done

section 'Wi-Fi, Bluetooth and GNSS'
for node in /sys/bus/platform/devices/18400000.* /sys/bus/platform/devices/18800000.* \
    /sys/bus/platform/devices/18c00000.* /sys/bus/platform/devices/connscp \
    /sys/bus/platform/devices/connfem /sys/bus/platform/devices/mt6685-gps; do
    binding "$node"
done
for node in /sys/class/rfkill/*; do attributes "$node" name type soft hard; done
for node in /sys/class/net/wlan* /sys/class/bluetooth/hci*; do
    [ ! -d "$node" ] || printf '%s\n' "${node##*/}"
done

section 'Wi-Fi firmware bring-up'
dt_resources /sys/bus/platform/devices/18400000.wifi
for node in /sys/firmware/devicetree/base/reserved-memory/*wifi*; do
    [ -d "$node" ] || continue
    printf '%s\n' "${node##*/}"
    for property in phandle reg; do
        [ -r "$node/$property" ] || continue
        printf '  %s=' "$property"
        od -An -v -tx1 "$node/$property" | tr -d ' \n'
        printf '\n'
    done
done
for node in /dev/block/by-name/connsys_wifi*; do
    [ ! -e "$node" ] || printf 'partition=%s\n' "${node##*/}"
done
for module in conninfra connfem; do
    [ ! -d "/sys/module/$module/holders/wlan_drv_gen4m_6878" ] ||
        printf 'wlan_drv_gen4m_6878 depends on %s\n' "$module"
done
# Keep only startup milestones, excluding scan, association and traffic logs.
dmesg | awk '
    /wf_pwr_on_consys_mcu:.*wmmcu power-on (start|done)[.]/ ||
    /wlanCheckWifiFunc:.*Ready bit asserted/ ||
    /asicGetChipID:.*ChipID = \[0x[0-9a-fA-F]+\]/ ||
    /kalRequestFirmware:.* (wifi|txpowerctrl)[.]cfg OK/ ||
    /^MCU patch is not downloaded by wlan driver, read patch info$/ { print }
'

section Modem
for node in /sys/bus/platform/devices/*ccif* /sys/bus/platform/devices/*ccci* \
    /sys/bus/platform/devices/*dpmaif* /sys/bus/platform/devices/*mddriver*; do
    binding "$node"
    dt_resources "$node"
done
for node in /sys/firmware/devicetree/base/reserved-memory/*; do
    [ -d "$node" ] || continue
    case "$node" in
        *md_mem_usage*|*ap_md_c_smem*|*ap_md_nc_smem*|*ccci_tag_mem*|*dpmaif*memory*) ;;
        *) continue ;;
    esac
    printf '%s\n' "reserved=${node##*/}"
    for property in reg size alignment alloc-ranges no-map; do
        [ -r "$node/$property" ] || continue
        printf '  %s=' "$property"
        if [ "$property" = no-map ]; then printf 'present\n'; else od -An -v -tx1 "$node/$property" | tr -d ' \n'; printf '\n'; fi
    done
done
for node in /sys/class/net/ccmni*; do
    [ -d "$node" ] || continue
    printf '%s' "${node##*/}"
    for attribute in operstate carrier mtu statistics/rx_bytes statistics/tx_bytes; do
        if [ -r "$node/$attribute" ] &&
           IFS= read -r value < "$node/$attribute" 2>/dev/null; then
            printf ' %s=%s' "$attribute" "$value"
        fi
    done
    printf '\n'
done

section Camera
for node in /sys/bus/platform/devices/1a000000.* /sys/bus/platform/devices/1a00e000.* \
    /sys/bus/platform/devices/*cam-raw* /sys/bus/platform/devices/*cam-yuv*; do
    binding "$node"
done
for node in /sys/bus/i2c/devices/[0-9]*-*; do
    [ -r "$node/name" ] && IFS= read -r name < "$node/name" || continue
    case "$name" in imgsensor|camera_eeprom|*_vcm) attributes "$node" name ;; esac
done
for node in /sys/bus/rpmsg/devices/*camsys* /sys/bus/rpmsg/devices/*ccd_msgdev*; do
    [ ! -d "$node" ] || printf '%s\n' "${node##*/}"
done

section Sensors
binding /sys/bus/platform/devices/1c400000.scp
for node in /sys/bus/rpmsg/devices/*scp..*; do
    [ ! -d "$node" ] || printf '%s\n' "${node##*/}"
done
for node in /sys/bus/iio/devices/iio:*; do attributes "$node" name; done
# Select static sensor definitions, omitting event values and clients.
dumpsys sensorservice | awk '
    /^Sensor List:$/ { table = 1; next }
    table && /^[^[:space:]0]/ { table = 0 }
    table && /^0x[0-9a-fA-F]+[)]/ && /type:/ { print }
'

section 'Remote processors and Android hardware services'
for node in /sys/class/remoteproc/*; do attributes "$node" name state; done
service list | awk '$2 ~ /^android[.]hardware[.](bluetooth[.]IBluetoothHci|camera[.]provider[.]ICameraProvider|gnss[.]IGnss|radio[.]config[.]IRadioConfig|sensors[.]ISensors|wifi[.]IWifi)\// { sub(/:$/, "", $2); print $2 }'
ANDROID
)

# Pass one quoted command to Android's shell without depending on a remote file.
quoted=${device_script//\'/\'\\\'\'}
adb "${adb_args[@]}" shell -T "su -c '$quoted'"
