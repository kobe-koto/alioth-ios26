#!/usr/bin/env bash

set -euo pipefail
umask 077
tools_dir=$(cd -- "$(dirname -- "$0")" && pwd)

usage() {
  printf 'Usage: %s [serial] [output-directory]\n' "$0" >&2
  printf 'Collects read-only Android board facts for the Alioth iOS 26 Phase 0 gate.\n' >&2
}

if [[ ${1:-} == -h || ${1:-} == --help ]]; then
  usage
  exit 0
fi

if (( $# > 2 )); then
  usage
  exit 2
fi

for program in adb python3 dtc sha256sum; do
  if ! command -v "$program" >/dev/null 2>&1; then
    printf '%s is required but was not found in PATH.\n' "$program" >&2
    exit 1
  fi
done

serial=${1:-${ANDROID_SERIAL:-}}
if [[ -z $serial ]]; then
  mapfile -t devices < <(adb devices | awk 'NR > 1 && $2 == "device" { print $1 }')
  if (( ${#devices[@]} != 1 )); then
    printf 'Expected exactly one authorized ADB device; found %d. Pass a serial explicitly if needed.\n' "${#devices[@]}" >&2
    adb devices -l >&2
    exit 1
  fi
  serial=${devices[0]}
fi

output_dir=${2:-"alioth-phase0-$(date +%Y%m%d-%H%M%S)"}
if [[ -e $output_dir ]]; then
  printf 'Output path already exists: %s\n' "$output_dir" >&2
  exit 1
fi

if [[ $(adb -s "$serial" get-state 2>/dev/null || true) != device ]]; then
  printf 'ADB device %s is not online and authorized.\n' "$serial" >&2
  exit 1
fi

if [[ $(adb -s "$serial" shell getprop ro.product.device | tr -d '\r') != alioth ]]; then
  printf 'Expected ro.product.device=alioth; refusing to collect from another device.\n' >&2
  exit 1
fi

if [[ $(adb -s "$serial" shell "su -c 'id -u'" 2>/dev/null | tr -d '\r') != 0 ]]; then
  printf 'Root access through su is required for the FDT and vendor firmware listing.\n' >&2
  exit 1
fi

mkdir -p -- "$(dirname -- "$output_dir")"
mkdir -- "$output_dir"
cd -- "$output_dir"
python3 "$tools_dir/alioth_gpt.py" --serial "$serial" --save gpt-baseline.txt

adb -s "$serial" shell getprop \
  | grep -E '^\[(ro\.product\.(model|device|name|board)|ro\.build\.(display\.id|fingerprint|version\.release)|ro\.soc\.model|ro\.vendor\.(display\.paneltype|build\.fingerprint))\]' \
  > device-properties.txt
adb -s "$serial" shell 'cat /proc/meminfo; echo; echo === reserved-memory ===; ls -lR /proc/device-tree/reserved-memory' \
  > memory-and-reserved-memory.txt
adb -s "$serial" exec-out "su -c 'cat /sys/firmware/fdt'" > alioth-fdt.dtb
remote_hash=$(adb -s "$serial" shell "su -c 'sha256sum /sys/firmware/fdt'" | awk '{print $1}')
if [[ ! -s alioth-fdt.dtb || $remote_hash != "$(sha256sum alioth-fdt.dtb | awk '{print $1}')" ]]; then
  printf 'FDT is empty or does not match the device.\n' >&2
  exit 1
fi
dtc -I dtb -O dts -o alioth-fdt.dts alioth-fdt.dtb 2>dtc.log || { tail -n 5 dtc.log >&2; exit 1; }
wifi_dir=/vendor/firmware_mnt/image/qca6390
adb -s "$serial" shell "su -c 'ls -la /vendor/firmware && echo && ls -la $wifi_dir'" > vendor-firmware.txt
adb -s "$serial" shell "su -c 'sha256sum /vendor/firmware/a650_gmu.bin /vendor/firmware/a650_sqe.fw /vendor/firmware/a650_zap.* $wifi_dir/amss20.bin $wifi_dir/m3.bin $wifi_dir/bd_k11a*.elf $wifi_dir/regdb*.bin'" \
  | tr -d '\r' > vendor-firmware.sha256
adb -s "$serial" shell -T sh > runtime-sysfs.txt <<'ANDROID'
  for f in /sys/devices/system/cpu/cpufreq/policy*/related_cpus \
           /sys/devices/system/cpu/cpufreq/policy*/scaling_available_frequencies \
           /sys/devices/system/cpu/cpufreq/policy*/cpuinfo_max_freq \
           /sys/class/drm/card0-DSI-1/panel_info \
           /sys/class/drm/card0-DSI-1/modes \
           /sys/class/drm/card0-DSI-1/dynamic_fps; do
    [ -r "$f" ] || continue
    printf "=== %s ===\n" "$f"
    cat "$f"
  done
  for p in /sys/class/input/input*; do
    [ -r "$p/name" ] || continue
    printf "=== input %s ===\n" "$p"
    cat "$p/name"
    cat "$p/device/uevent" 2>/dev/null || true
  done
  for p in /sys/bus/pci/devices/*; do
    [ -d "$p" ] || continue
    printf "=== PCI %s ===\n" "$p"
    for f in vendor device class; do
      [ -r "$p/$f" ] && printf "%s=%s\n" "$f" "$(cat "$p/$f")"
    done
    readlink "$p/driver" 2>/dev/null || true
  done
  cnss=/sys/devices/platform/soc/b0000000.qcom,cnss-qca6390
  for p in "$cnss"/subsys*; do
    [ -r "$p/name" ] || continue
    printf "=== CNSS %s ===\n" "$p"
    for f in name firmware_name state crash_count; do
      [ -r "$p/$f" ] || continue
      printf "%s=" "$f"
      cat "$p/$f"
    done
  done
ANDROID
adb -s "$serial" shell 'dumpsys wifi 2>/dev/null' \
  | awk '/^(FW Version is:|Driver Version is:)/' > qca-runtime-version.txt
adb -s "$serial" shell "su -c 'dmesg'" \
  | tr -d '\r' \
  | awk 'tolower($0) ~ /dsi_display_set_mode|mdp_transfer_time|hactive=|fts_ts.*(device id|tp ready)|cnss.*(firmware|probe|power|enumerat|ready)|qca6390.*(firmware|probe|ready)|bd_k11|bdwlan|amss20[.]bin|m3[.]bin|board.?file/' \
  > relevant-dmesg.txt

python3 "$tools_dir/alioth_gpt.py" --serial "$serial" --check gpt-baseline.txt

cat > README.txt <<EOF
Alioth Phase 0 read-only probe
Captured at: $(date --iso-8601=seconds)

GPT metadata was read twice. No flash, partition changes, or boot commands were run.
Review the DTB/DTS and dmesg, then transcribe verified values into the board note.
Do not use the prebuilt DTB as authority over this live-device capture.
EOF
sha256sum ./*.txt alioth-fdt.dtb alioth-fdt.dts vendor-firmware.sha256 dtc.log > SHA256SUMS

printf 'Probe output written to %s\n' "$output_dir"
printf 'Review the capture and complete docs/alioth-phase0-probe.md before Phase 1.\n'
