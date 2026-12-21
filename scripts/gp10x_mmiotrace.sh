#!/bin/sh
# Capture the BAR0 register writes nouveau issues while booting a GP10x GPU (run as root on the Linux reference host).
set -eu

PCI_ID="${PCI_ID:-10de:1c03}"
OUT="${OUT:-./gp10x-mmiotrace}"
SECS="${SECS:-30}"
TR=/sys/kernel/debug/tracing

[ "$(id -u)" = 0 ] || { echo 'run as root' >&2; exit 1; }
mkdir -p "$OUT"

lspci -nnk -d "$PCI_ID" > "$OUT/lspci.txt"
lspci -vvv -d "$PCI_ID" >> "$OUT/lspci.txt" 2>&1 || true
uname -a > "$OUT/system.txt"
ls /lib/firmware/nvidia/gp106 /lib/firmware/nvidia/gp102 >> "$OUT/system.txt" 2>&1 || true
grep -rn nouveau /etc/modprobe.d/ > "$OUT/blacklist.txt" 2>&1 || true

systemctl isolate multi-user.target 2>/dev/null || true
for m in nvidia_drm nvidia_modeset nvidia_uvm nvidia nouveau; do
    rmmod "$m" 2>/dev/null || true
done
if lsmod | grep -Eq '^(nvidia|nouveau)'; then
    echo 'GPU driver still loaded, see lsmod' >&2
    lsmod | grep -E '^(nvidia|nouveau)' >&2
    exit 1
fi

mountpoint -q /sys/kernel/debug || mount -t debugfs none /sys/kernel/debug
echo nop > "$TR/current_tracer"
echo 0 > "$TR/trace"
echo 65536 > "$TR/buffer_size_kb"
echo mmiotrace > "$TR/current_tracer"
cat "$TR/trace_pipe" > "$OUT/trace.txt" &
CAT=$!
dmesg -C
modprobe -c | grep -i nouveau > "$OUT/modprobe-config.txt" || true
KO="$(find "/lib/modules/$(uname -r)" -name 'nouveau.ko*' | head -n 1)"
modprobe -v "$KO" modeset=1 debug=trace > "$OUT/modprobe.txt" 2>&1 || cat "$OUT/modprobe.txt" >&2
sleep "$SECS"
kill "$CAT" 2>/dev/null || true
echo nop > "$TR/current_tracer"

dmesg > "$OUT/dmesg.txt"
grep -E '^W ' "$OUT/trace.txt" > "$OUT/trace-w.txt" || true
lspci -nnk -d "$PCI_ID" >> "$OUT/lspci.txt"
wc -l "$OUT/trace.txt" "$OUT/trace-w.txt"
grep -iE 'acr|sec2|firmware|fail|error' "$OUT/dmesg.txt" | tail -30
tar czf "$OUT.tgz" -C "$(dirname "$OUT")" "$(basename "$OUT")"
echo "result: $OUT.tgz"
