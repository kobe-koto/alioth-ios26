#!/bin/bash
# One RAM cycle: GPT check, RAM-boot loader, stage PAYLOAD, oem run CP, poll, save log, back to Android.
# usage: alioth-cycle.sh PAYLOAD CP TAG [SECS]   (no flashing; fastboot boot only)
# LOADER= the RAM-boot loader image (default: the one with the APSS watchdog, tools/alioth_loader_wdt.py):
# once this script stops talking to it, the phone restarts into Android by itself within ~2 minutes
set -u
PAY=$1 CP=$2 TAG=$3 SECS=${4:-40}
R=/home/koto/Projects/tmp/hakios-alioth
OUT=/tmp/alioth-cyc/$TAG; mkdir -p "$OUT"
python3 $R/tools/alioth_gpt.py --check $R/alioth-phase0-verified/gpt-baseline.txt || { echo GPT-MISMATCH; exit 9; }
adb reboot bootloader >/dev/null 2>&1
for i in $(seq 1 30); do fastboot devices | grep -q . && break; sleep 1; done
fastboot boot "${LOADER:-/tmp/alioth-wdt-probe.img}" >/dev/null 2>&1 || { echo boot-fail; exit 2; }
sleep 2; ok=0
for i in $(seq 1 15); do fastboot oem identity >/dev/null 2>&1 && { ok=1; break; }; sleep 1; done
[ $ok = 1 ] || { echo identity-fail; exit 3; }
fastboot stage "$PAY" >/dev/null 2>&1 || { echo stage-fail; exit 4; }
if [ -n "${RD0:-}" ]; then
	fastboot oem ramdisk 2>&1 | grep -q OKAY || { echo oem-ramdisk-fail; exit 5; }
	fastboot stage "$RD0" >/dev/null 2>&1 || { echo rd0-stage-fail; exit 6; }
	echo "resident md0: $(timeout 5 fastboot getvar ramdisk-state 2>&1 | grep -o 'ramdisk-state: .*')"
fi
fastboot oem run $CP >/dev/null 2>&1
t0=$(date +%s); last=
while :; do
	r=$(timeout 6 fastboot getvar result 2>&1 | grep -o 'result: .*') || { echo "$TAG cp=$CP: USB gone after $(( $(date +%s)-t0 ))s (last: $last)"; break; }
	last=$r
	case "$r" in *running*) ;; *) echo "$TAG cp=$CP: $r after $(( $(date +%s)-t0 ))s"; break;; esac
	timeout 4 fastboot oem log >/dev/null 2>&1 && timeout 4 fastboot get_staged "$OUT/live.bin" >/dev/null 2>&1
	el=$(( $(date +%s)-t0 ))
	if [ -n "${SHOTS:-}" ]; then for s in $SHOTS; do if [ $el -ge $s ] && [ ! -f "$OUT/shot$s.raw" ]; then
		timeout 5 fastboot oem screenshot >/dev/null 2>&1 && timeout 20 fastboot get_staged "$OUT/shot$s.raw" >/dev/null 2>&1
		echo "  shot@$el: $(timeout 4 fastboot getvar screen 2>&1 | grep -o 'screen: .*') $(stat -c %s "$OUT/shot$s.raw" 2>/dev/null)"; fi; done; fi
	[ $el -ge $SECS ] && { echo "$TAG cp=$CP: still running after ${SECS}s ($r)"; break; }
	sleep 2
done
if fastboot devices | grep -q .; then
	timeout 5 fastboot oem log >/dev/null 2>&1 && timeout 5 fastboot get_staged "$OUT/final.bin" >/dev/null 2>&1
	timeout 5 fastboot reboot >/dev/null 2>&1
fi
for i in $(seq 1 100); do adb devices | grep -q $'\tdevice$' && break; sleep 3; done
adb devices | grep -q $'\tdevice$' && echo android-back || echo NOT-BACK
f=$OUT/final.bin; [ -s "$f" ] || f=$OUT/live.bin
[ -s "$f" ] && python3 - "$f" <<'PY'
import sys
b=open(sys.argv[1],'rb').read()
s=''.join(chr(x) if 32<=x<127 or x==10 else '\n' for x in b.replace(b'\0',b'\n'))
L=[l for l in s.splitlines() if l.strip()]
k=next((i for i,l in enumerate(L) if 'KERNEL LOG' in l),None)
ks=L[k+1:] if k is not None else []
print(f'log {len(b)} bytes, {len(ks)} kernel lines')
for l in ks[-25:]: print('  ',l[:200])
PY
