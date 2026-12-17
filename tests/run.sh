#!/bin/sh
# Runs shade against a fake sysfs tree: device discovery, percent maths,
# dim/restore and hooks. DDC needs real hardware and is only listed here.
#
#   sh tests/run.sh build/bin/shade

bin=$(realpath "${1:-build/bin/shade}")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

fake=$tmp/sys
conn=$fake/devices/pci0/drm/card1/card1-eDP-1
mkdir -p "$conn/intel_backlight" "$fake/devices/acpi_video0" "$fake/class/backlight" \
	"$fake/class/drm/card0-HDMI-A-1" "$fake/class/drm/card0-DP-2" \
	"$fake/class/leds/vendor::kbd_backlight" "$fake/class/leds/input4::capslock" \
	"$tmp/run" "$tmp/cfg/shade"
echo 19200 >"$conn/intel_backlight/max_brightness"
echo 9600 >"$conn/intel_backlight/brightness"
echo connected >"$conn/status"
ln -s ../../devices/pci0/drm/card1/card1-eDP-1/intel_backlight "$fake/class/backlight/intel_backlight"
ln -s ../../devices/pci0/drm/card1/card1-eDP-1 "$fake/class/drm/card1-eDP-1"
echo 10 >"$fake/devices/acpi_video0/max_brightness"
echo 5 >"$fake/devices/acpi_video0/brightness"
ln -s ../../devices/acpi_video0 "$fake/class/backlight/acpi_video0"
echo connected >"$fake/class/drm/card0-HDMI-A-1/status"
echo disconnected >"$fake/class/drm/card0-DP-2/status"
echo 3 >"$fake/class/leds/vendor::kbd_backlight/max_brightness"
echo 2 >"$fake/class/leds/vendor::kbd_backlight/brightness"
echo 1 >"$fake/class/leds/input4::capslock/max_brightness"
echo 0 >"$fake/class/leds/input4::capslock/brightness"
cat >"$tmp/cfg/shade/config.ini" <<'CONF'
[kbd]
on_change = echo "$SHADE_DEVICE $SHADE_PERCENT" >>"$HOOKLOG"
[eDP-1]
curve = 2
CONF

export SHADE_SYSFS=$fake XDG_RUNTIME_DIR=$tmp/run XDG_CONFIG_HOME=$tmp/cfg HOOKLOG=$tmp/hook
fail=0

check() {
	desc=$1 want=$2
	shift 2
	got=$("$bin" "$@" 2>&1)
	if [ "$got" = "$want" ]; then
		echo "ok    $desc"
	else
		echo "FAIL  $desc"; echo "  want: $want" | head -5; echo "  got:  $got" | head -5
		fail=1
	fi
}

bl() { cat "$conn/intel_backlight/brightness"; }
kb() { cat "$fake/class/leds/vendor::kbd_backlight/brightness"; }

check "list finds panel, monitor, keyboard; skips acpi_video0, capslock, DP-2" \
"eDP-1        backlight  71%  9600/19200
HDMI-A-1     ddc         ?   (cannot read)
kbd          leds       67%  2/3" list
check "get defaults to the panel" 71 get
check "named get" "eDP-1 71
kbd 67" get kbd eDP-1
check "a small step still moves a 4-level LED" 100 up 5 kbd
check "and back down" 67 down 5 kbd
check "set honours the backlight minimum" 1 set 0 eDP-1
check "set with curve 2" 70 set 70% eDP-1
[ "$(bl)" = 9408 ] && echo "ok    raw value for 70% at curve 2" || { echo "FAIL  raw $(bl)"; fail=1; }
check "dim lowers and saves" "eDP-1 10
kbd 0" dim 10 eDP-1 kbd
check "a second dim keeps the first save" 5 dim 5 eDP-1
check "dim never raises (kbd is at 0 now)" 0 dim 90 kbd
check "restore goes back to before the first dim" "eDP-1 70
kbd 67" restore
[ "$(bl)" = 9408 ] && [ "$(kb)" = 2 ] && echo "ok    restored raw values" || { echo "FAIL  restored $(bl) $(kb)"; fail=1; }
check "restore with nothing saved is quiet" "" restore
if [ "$(cat "$HOOKLOG")" = "$(printf 'kbd 100\nkbd 67\nkbd 0\nkbd 67')" ]; then
	echo "ok    hook ran once per keyboard change"
else
	echo "FAIL  hook log:"; cat "$HOOKLOG"; fail=1
fi
# Fades: the backlight steps over fade ms, the 4-level LED still jumps.
printf '[backlight]\nfade = 300\n' >>"$tmp/cfg/shade/config.ini"
ms() { date +%s%3N; }
"$bin" -q set 70 eDP-1
( while :; do bl; sleep 0.02; done ) >"$tmp/steps" &
watch=$!
t0=$(ms); out=$("$bin" dim 10 eDP-1 kbd); t1=$(ms)
kill $watch; wait $watch 2>/dev/null
[ "$out" = "$(printf 'eDP-1 10\nkbd 0')" ] && [ $((t1 - t0)) -ge 250 ] && [ "$(kb)" = 0 ] \
	&& echo "ok    dim fades the backlight ($((t1 - t0)) ms)" || { echo "FAIL  fade dim: $out, $((t1 - t0)) ms"; fail=1; }
mid=$(sort -un "$tmp/steps" | awk '$1 > 192 && $1 < 9408' | wc -l)
[ "$mid" -ge 3 ] && echo "ok    fade passed through $mid in-between values" \
	|| { echo "FAIL  fade steps: $(sort -un "$tmp/steps" | tr '\n' ' ')"; fail=1; }
t0=$(ms); out=$("$bin" -t 0 restore); t1=$(ms)
[ "$out" = "$(printf 'eDP-1 70\nkbd 67')" ] && [ $((t1 - t0)) -lt 250 ] \
	&& echo "ok    -t 0 restores at once" || { echo "FAIL  -t 0: $out, $((t1 - t0)) ms"; fail=1; }
t0=$(ms); out=$("$bin" set 40 eDP-1); t1=$(ms)
[ "$out" = 40 ] && [ $((t1 - t0)) -lt 100 ] && echo "ok    set does not fade" || { echo "FAIL  set: $out, $((t1 - t0)) ms"; fail=1; }

check "unknown target" "shade: no device nope (see shade list)" get nope
check "bad percent" "shade: bad percent: 120" set 120 kbd

exit $fail
