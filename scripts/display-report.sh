#!/bin/sh
# Run on the Pi as root while PICO-8 is running:
#   sh /boot/display-report.sh > /boot/display-report.txt 2>&1
# Captures display state without stopping PICO-8 or changing panel settings.
set -u

show() {
	printf '\n[display-report] %s\n' "$1"
	if [ -r "$1" ]; then cat "$1"; else echo '(unavailable)'; fi
}

printf '[display-report] uptime='
cat /proc/uptime
show /proc/cmdline

# Device-tree cells are big endian, regardless of the CPU's byte order.
cells() {
	printf '\n[display-report] %s (u32 cells)\n' "$1"
	od -An -v -tu1 "$1" | awk '
		{ for (i=1; i<=NF; i++) {
			value=value*256+$i; bytes++;
			if (bytes==4) { printf "%.0f ", value; value=0; bytes=0 }
		} }
		END { print "" }'
}

DT=/proc/device-tree
for node in "$DT/panel" "$DT"/soc/dpi@*; do
	[ -d "$node" ] || continue
	for prop in compatible status; do
		[ -r "$node/$prop" ] || continue
		printf '\n[display-report] %s\n' "$node/$prop"
		tr '\000' '\n' < "$node/$prop"
	done
	for prop in rotation bus-format pinctrl-0; do
		[ ! -r "$node/$prop" ] || cells "$node/$prop"
	done
done
for prop in "$DT"/panel/panel-timing/*; do
	[ ! -f "$prop" ] || cells "$prop"
done

for node in /sys/class/drm/card*-*; do
	[ -d "$node" ] || continue
	for prop in status enabled modes; do show "$node/$prop"; done
done
for prop in /sys/class/graphics/fb0/name /sys/class/graphics/fb0/virtual_size \
	/sys/class/graphics/fb0/bits_per_pixel /sys/class/graphics/fb0/blank; do
	show "$prop"
done

# debugfs exposes actual scanout and pin ownership, which connector status
# alone cannot establish. A failed mount is recorded; the rest still runs.
if ! grep -qs ' /sys/kernel/debug debugfs ' /proc/mounts; then
	mount -t debugfs debugfs /sys/kernel/debug || echo '[display-report] debugfs mount failed'
fi
for prop in /sys/kernel/debug/dri/0/state /sys/kernel/debug/dri/0/dpi_regs \
	/sys/kernel/debug/pinctrl/*/pinmux-pins /sys/kernel/debug/pinctrl/*/pinconf-pins; do
	[ ! -f "$prop" ] || show "$prop"
done
printf '\n[display-report] display clocks\n'
if [ -r /sys/kernel/debug/clk/clk_summary ]; then
	awk 'NR <= 3 || /dpi|pixel|plld|hvs/' /sys/kernel/debug/clk/clk_summary
else
	echo '(unavailable)'
fi
printf '\n[display-report] display-related kernel messages\n'
dmesg | awk '/drm|dpi|panel|pinctrl|gpio|framebuffer/'
printf '\n[display-report] complete\n'
