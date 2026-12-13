#!/bin/sh
# TortOS on the Anbernic H700 handhelds, as BaseOS's frontend
# (System/launch_frontend.sh execs this). BaseOS owns the boot, radios and
# sleep; this starts Diatom and the launcher, and powers off when the launcher
# asks.
TORTOS_DIR=/mnt/SDCARD/TortOS
SDCARD=/mnt/SDCARD
# An update waiting (System Update leaves it in .update/), or one on trial:
# put in place, or taken back, before anything of TortOS runs. Normally
# System/launch_frontend.sh has done this already; a card whose
# launch_frontend.sh predates it gets it here, and the new launch.sh then.
UPD=$SDCARD/.update
if [ -z "$TORTOS_APPLIED" ] && [ -f "$UPD/apply.sh" ]; then
	export TORTOS_APPLIED=1
	sh "$UPD/apply.sh"
	exec sh "$TORTOS_DIR/launch.sh"
fi
# Card check: /data is ext4 and survives a reset. The marker is removed only by
# an orderly power-off, so finding it means the last shutdown was not clean.
MARK=/data/tortos/card-open
if [ -e "$MARK" ] && [ ! -e /tmp/tortos-fsck-done ] && [ -f "$TORTOS_DIR/card-check.sh" ]; then
	cp "$TORTOS_DIR/card-check.sh" /tmp/card-check.sh
	cd /
	exec sh /tmp/card-check.sh "$SDCARD/System/launch_frontend.sh"
fi
mkdir -p /data/tortos; : > "$MARK"; touch /tmp/tortos-fsck-done   # a respawn mid-session must not check
export BIOS_PATH=$SDCARD/Bios ROMS_PATH=$SDCARD/Roms SAVES_PATH=$SDCARD/Saves
export CORES_PATH=$TORTOS_DIR/cores
# Settings and logs were kept under .userdata/rg35xxh before 2.5.0: moved
# once, the first time a card starts with the new name.
[ -d "$SDCARD/.userdata/rg35xxh" ] && [ ! -e "$SDCARD/.userdata/h700" ] &&
	mv "$SDCARD/.userdata/rg35xxh" "$SDCARD/.userdata/h700"
export USERDATA_PATH=$SDCARD/.userdata/h700
export SHARED_USERDATA_PATH=$SDCARD/.userdata/shared
# Top-level ALSA config so a resident diatom re-reads .asoundrc after BT pairing
mkdir -p "$USERDATA_PATH"; [ -f "$USERDATA_PATH/.asoundrc" ] || : > "$USERDATA_PATH/.asoundrc"
# The last file is the default PCM while a TV has the picture (empty
# otherwise); tortosxx.elf --hdmi-sync writes it.
[ -f /tmp/tortos-hdmi.asoundrc ] || : > /tmp/tortos-hdmi.asoundrc
export ALSA_CONFIG_PATH=/usr/share/alsa/alsa.conf:$USERDATA_PATH/.asoundrc:/tmp/tortos-hdmi.asoundrc
export LOGS_PATH=$USERDATA_PATH/logs HOME=$USERDATA_PATH
export TORTOS_DIATOM_SOCKET=/tmp/diatom.sock
export LD_LIBRARY_PATH=$TORTOS_DIR/lib
export SDL_VIDEODRIVER=vivante
# Which handheld this is. BaseOS passes it in the environment; the release
# file stands in when it does not, and an RG35XX H when neither says.
if [ -z "$BASEOS_TARGET" ] && [ -f /etc/baseos-release ]; then
	BASEOS_TARGET=$(. /etc/baseos-release 2> /dev/null; echo "$BASEOS_TARGET")
	BASEOS_PANEL_ROTATION_CCW=${BASEOS_PANEL_ROTATION_CCW:-$(. /etc/baseos-release 2> /dev/null; echo "$BASEOS_PANEL_ROTATION_CCW")}
	BASEOS_WIFI=${BASEOS_WIFI:-$(. /etc/baseos-release 2> /dev/null; echo "$BASEOS_WIFI")}
	BASEOS_BLUETOOTH=${BASEOS_BLUETOOTH:-$(. /etc/baseos-release 2> /dev/null; echo "$BASEOS_BLUETOOTH")}
fi
export BASEOS_TARGET=${BASEOS_TARGET:-rg35xxh}
[ -n "$BASEOS_PANEL_ROTATION_CCW" ] && export BASEOS_PANEL_ROTATION_CCW
[ -n "$BASEOS_WIFI" ] && export BASEOS_WIFI
[ -n "$BASEOS_BLUETOOTH" ] && export BASEOS_BLUETOOTH
# The RG28XX's panel is mounted a quarter turn round: TortOS and Diatom draw
# at 640x480 and turn the picture onto it, as NextUI does.
[ "$BASEOS_TARGET" = rg28xx ] && export SDL_ROTATION=1
# No radios on the RG28XX: nothing to start, whatever boot.env remembers.
case "$BASEOS_TARGET" in rg28xx) NO_RADIO=1 ;; *) NO_RADIO= ;; esac
[ "$BASEOS_WIFI" = 0 ] && NO_RADIO=1
for d in "$BIOS_PATH" "$ROMS_PATH" "$SAVES_PATH" "$USERDATA_PATH" "$LOGS_PATH" "$SHARED_USERDATA_PATH"; do
	[ -d "$d" ] || mkdir -p "$d"
done
LOG=$LOGS_PATH/tortos.log
[ -f "$LOG.1" ] && mv -f "$LOG.1" "$LOG.2"
[ -f "$LOG" ] && mv -f "$LOG" "$LOG.1"
: > "$LOG"
[ -f /tmp/tortos-fsck.log ] && { mkdir -p "$LOGS_PATH"; cat /tmp/tortos-fsck.log >> "$LOG"; rm -f /tmp/tortos-fsck.log; }
# The BaseOS changes TortOS needs (USB id, POWER key, boot logo): applied once,
# undone when TortOS/baseos/UNDO exists. See TortOS/baseos/README.txt.
[ -f "$TORTOS_DIR/baseos/install.sh" ] && sh "$TORTOS_DIR/baseos/install.sh" boot >> "$LOG" 2>&1
[ -f "$TORTOS_DIR/.input_debug" ] && export TORTOS_INPUT_DEBUG=1
# The launcher was tortos.elf until 2.5.0: a card unzipped over an older one
# still has it.
[ -f "$TORTOS_DIR/tortosxx.elf" ] && rm -f "$TORTOS_DIR/tortos.elf"
# The installed release's update-apply.sh, where launch_frontend.sh runs it.
# Not while an update is on trial: then the copy there is the previous
# release's, the one that can take it back.
if [ -f "$TORTOS_DIR/update-apply.sh" ] && [ ! -f "$UPD/verify" ]; then
	mkdir -p "$UPD"
	cmp -s "$TORTOS_DIR/update-apply.sh" "$UPD/apply.sh" ||
		{ cp "$TORTOS_DIR/update-apply.sh" "$UPD/apply.sh.tmp" && mv -f "$UPD/apply.sh.tmp" "$UPD/apply.sh"; }
fi
[ -f "$UPD/update.log" ] && tail -n 20 "$UPD/update.log" | sed 's/^/update: /' >> "$LOG"
diatom_running() {
	[ -f /tmp/diatom.pid ] && read pid < /tmp/diatom.pid || return 1
	[ -r "/proc/$pid/comm" ] && read comm < "/proc/$pid/comm" || return 1
	[ "$comm" = diatom ]
}
# BaseOS has no hcitool. Emulate "hcitool con": each connected bond with the
# kernel's link handle (from /sys/class/bluetooth/hci0:<handle>).
bt_con() {
	h=$(ls -d /sys/class/bluetooth/hci0:* 2> /dev/null | sed 's/.*://' | tr '\n' ' ')
	[ -n "$h" ] || return 0
	for m in $({ bluetoothctl devices Paired; bluetoothctl paired-devices; } 2> /dev/null | awk '$1=="Device"{print $2}' | sort -u); do
		bluetoothctl info "$m" 2> /dev/null | grep -q 'Connected: yes' &&
			echo "ACL $m handle $h"
	done
}

# HDMI: the picture goes where the cable says, only while neither TortOS nor
# Diatom is drawing. Diatom is stopped first (it holds fb0 at its old size)
# and started again by the caller. Nothing at all on a model with no port.
stop_resident() {
	diatom_running || return 0
	kill "$pid" 2> /dev/null
	i=0; while diatom_running && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
	diatom_running && kill -9 "$pid" 2> /dev/null
	rm -f /tmp/diatom.pid
}

hdmi_follow() {
	[ -e /sys/class/extcon/hdmi ] || return 0
	"$TORTOS_DIR/tortosxx.elf" --hdmi-pending 2> /dev/null || return 0
	stop_resident
	"$TORTOS_DIR/tortosxx.elf" --hdmi-sync >> "$LOG" 2>&1
}

start_resident() {
	diatom_running && return
	rm -f "$TORTOS_DIATOM_SOCKET"
	"$TORTOS_DIR/diatom" --socket "$TORTOS_DIATOM_SOCKET" --cores "$CORES_PATH" \
		--save "$SAVES_PATH" --system "$BIOS_PATH" >> "$LOG" 2>&1 &
	echo $! > /tmp/diatom.pid
}
WIFI=0
BLUETOOTH=0
[ -f "$USERDATA_PATH/boot.env" ] && . "$USERDATA_PATH/boot.env"
[ -n "$NO_RADIO" ] && { WIFI=0; BLUETOOTH=0; }
[ "$BASEOS_BLUETOOTH" = 0 ] && BLUETOOTH=0
# Bluetooth, as on the Brick: the stack through BaseOS's systemctl shim, then
# a loop that keeps the last headset connected and names its PCM for ALSA.
bt_on() {
	sh "$TORTOS_DIR/bt-service.sh" start > /dev/null 2>&1 || {
		echo "bt: Bluetooth did not come up" >> "$LOG"
		return 1
	}
	# The headsets' PCMs again, now that their bonds can be read: they live on
	# plastron's state partition, which Bluetooth's start mounts, so the write
	# before start_resident found none. The emulator and Muse see the new
	# file at their next open (ALSA_CONFIG_PATH, above)
	command -v bt_write_asoundrc > /dev/null && bt_write_asoundrc
	sleep 3          # let both profiles register with BlueZ before any connect
}

# Whether bluealsa has an A2DP stream for this address yet. The link comes up
# first and the stream a moment after, and a headset published in between
# is one that nothing can open: Muse got `No such device` and fell back to
# the speaker, and stayed there until something happened to re-send the
# route (seen 2026-09-26, switching to the OpenFit). -l lists each device's
# PCMs under its own line, so the A2DP line has to be under THIS one's.
bt_a2dp_ready() {
	bluealsa-aplay -l 2> /dev/null |
		awk -v m="$1" '/^hci/ { on = index($0, m) > 0 } on && /A2DP/ { f = 1 } END { exit !f }'
}

# Keep a remembered headset connected, so powering it on reconnects it wherever
# you are rather than only at a screen that happens to be watching. And tell
# TortOS where the sound can go, in /tmp/tortos_btsink.
#
# Trusted devices with a key only, from bluetoothd's own /var/lib/bluetooth/
# <adapter>/. Judge success by `info`, never by the return of `connect`:
# bluetoothctl reports Failed for a2dp even when the link came up.
#
# It returns when there is no adapter: Bluetooth off at boot, or turned off
# from the menu since. bt_loop waits there for it to be turned on.
bt_reconnect() {
	[ -e /sys/class/bluetooth/hci0 ] || return 0
	adapter=$(hciconfig hci0 2> /dev/null | sed -n 's/.*BD Address: \([0-9A-F:]*\).*/\1/p')
	[ -n "$adapter" ] || return 0
	latest=
	prev_links=
	soon=0
	while :; do
		# Turned off from the menu: nowhere for the sound to go, and nothing
		# to do until it is turned on again.
		[ -e /sys/class/bluetooth/hci0 ] || { rm -f /tmp/tortos_btsink; return 0; }
		connected=
		bonds=
		for d in /var/lib/bluetooth/"$adapter"/*:*; do
			[ -d "$d" ] || continue
			grep -q '^Trusted=true' "$d/info" 2> /dev/null || continue
			# And a key, or it is not a bond: a memory-only pairing leaves
			# Trusted behind with no key after a restart, and dialing that
			# every pass connected it for four seconds at a time and published
			# a sink each time. See bond_name in src/bt.c.
			grep -q '^\[LinkKey\]' "$d/info" 2> /dev/null || continue
			bonds="$bonds $(basename "$d")"
		done
		# Whoever is already connected first, and nobody dialed while one is:
		# `connect` takes about five seconds to give up on a headset that is
		# off, and walking in address order made a live headset wait on a dead
		# one (measured 2026-09-25).
		#
		# And with two connected, the one connected LAST, as a phone does. The
		# order is kept here, pass to pass: a bond connected now and not last
		# pass, or on a different link handle (a reconnect), is the latest. Not
		# the handle's value itself, which is reused. A connect from the
		# Bluetooth screen asks for a pass at once, so the headset chosen there
		# takes the sound within a second.
		cons=$(bt_con)
		links=
		for mac in $bonds; do
			bluetoothctl info "$mac" 2> /dev/null | grep -q 'Connected: yes' || continue
			h=$(echo "$cons" | sed -n "s/.*ACL $mac handle \([0-9]*\).*/\1/p" | head -1)
			links="$links $mac/$h"
			case " $prev_links " in *" $mac/$h "*) ;; *) latest=$mac ;; esac
		done
		prev_links=$links
		# The latest while it stays connected; when it goes, one that has not.
		case "$links " in
		*" $latest/"*) connected=$latest ;;
		*) set -- $links; connected=${1%%/*} ;;
		esac
		# Nothing connected: say so NOW, before dialing. Dialing a headset that
		# is off takes about five seconds each, and a song that had failed over
		# to the speaker stayed there when its headset came back meanwhile
		# (seen 2026-09-25).
		[ -n "$connected" ] || rm -f /tmp/tortos_btsink
		for mac in $bonds; do
			[ -z "$connected" ] || break
			bluetoothctl connect "$mac" > /dev/null 2>&1
			# Judge by info, NEVER by the return. Trusting the return published
			# "no sink" while a headset was connected, and every flip reopens
			# Diatom's audio device: nine route changes and 407236 dropped
			# audio frames in one game (2026-09-05).
			sleep 1
			bluetoothctl info "$mac" 2> /dev/null | grep -q 'Connected: yes' &&
				connected=$mac
		done
		# A file rather than TortOS asking, because asking means forking
		# bluetoothctl out of a large process. This loop already knows.
		if [ -n "$connected" ] && ! bt_a2dp_ready "$connected"; then
			# Connected, its stream not there yet: leave what is published
			# (during a switch that is the old headset, still playing) and look
			# again in a second rather than twenty. Fifteen times at most, for
			# a bond that never gets an audio stream at all.
			soon=$((soon + 1))
		elif [ -n "$connected" ]; then
			soon=0
			# The PCM's name from .asoundrc, not a bluealsa device string,
			# which SDL opens and then never drains (measured 2026-09-05). And
			# the link's ACL handle on a second line, new on every connection:
			# a headset that dropped and came back between two looks keeps its
			# name, and without the handle whoever had fallen back to the
			# speaker meanwhile was never sent back to it.
			link=$(bt_con |
				sed -n "s/.*ACL $connected handle \([0-9]*\).*/\1/p" | head -1)
			printf '%s\n%s\n' "$(bt_pcm_name "$connected")" "$link" \
				> /tmp/tortos_btsink.tmp && mv /tmp/tortos_btsink.tmp /tmp/tortos_btsink
		else
			soon=0
			rm -f /tmp/tortos_btsink
		fi
		# Twenty seconds, or less when the Bluetooth screen asks: it touches
		# /tmp/tortos_btpass after a connect, a disconnect or a forget, so the
		# sink moves with the screen rather than up to a pass later. A file
		# and not a signal: TortOS has no pid for this loop, and a signal to
		# the wrong shell would be launch.sh itself.
		#
		# And at once when a link comes or goes: the links are looked at every
		# two seconds (hcitool's list, which dials nothing), so a headset
		# switched off is withdrawn, and one switched back on, which connects
		# by itself, is published on its new link, within about two seconds.
		# A headset turned off and on inside one pass was never seen to go,
		# so the song that had fallen back to the speaker was never sent back
		# to it (2026-10-22).
		cons=$(bt_con)
		n=0
		wait=20
		[ $soon -gt 0 ] && [ $soon -le 15 ] && wait=1
		while [ $n -lt $wait ] && [ ! -e /tmp/tortos_btpass ]; do
			sleep 1
			n=$((n + 1))
			[ -e /sys/class/bluetooth/hci0 ] || break     # turned off
			[ $((n % 2)) -eq 0 ] &&
				[ "$(bt_con)" != "$cons" ] && break
		done
		rm -f /tmp/tortos_btpass
	done
}

# Wait, asleep, until the menu turns Bluetooth on. A named pipe, and this
# blocks opening it until TortOS opens the other end (bt_loop_wake, bt.c),
# which it does once its switch has brought the stack up. Nothing is polled:
# a Brick with Bluetooth off pays for this with one sleeping shell.
bt_park() {
	[ -p /tmp/tortos_bton ] || { rm -f /tmp/tortos_bton; mkfifo /tmp/tortos_bton; }
	# Without the pipe the read below would fail at once, and bt_loop spin.
	[ -p /tmp/tortos_bton ] || return 1
	read _ < /tmp/tortos_bton
	return 0
}

# The one reconnect loop, for as long as the Brick is up, whether Bluetooth
# was on at boot or is turned on from the menu later. It was started only at
# boot and only when Bluetooth had been left on, so a headset paired after
# turning Bluetooth on from the menu said Connected and played nothing: no
# loop, no /tmp/tortos_btsink, the sound on the speaker until a restart
# (reported by SkyWalker541, seen on the Brick 2026-11-28).
bt_loop() {
	[ "$BLUETOOTH" = 1 ] && bt_on
	while :; do
		bt_reconnect
		bt_park || return
		sleep 3      # as bt_on waits: both profiles registered before a connect
	done
}

# The headsets' ALSA config, bt_pcm_name and bt_write_asoundrc, in a file of
# its own so TortOS runs the same code after a pair or a forget. Tested first:
# `.` on a missing file ends a non-interactive shell, and this one ending
# would leave no TortOS. Without it the boot goes on, with game sound on the
# speaker.
[ -f "$TORTOS_DIR/bt-alsa.sh" ] && . "$TORTOS_DIR/bt-alsa.sh"
command -v bt_write_asoundrc > /dev/null && bt_write_asoundrc
if [ -z "$NO_RADIO" ]; then
	bt_loop &
	BT_LOOP=$!
fi

if [ "$WIFI" = 1 ]; then
	( sh "$TORTOS_DIR/wifi-service.sh" start
	  i=0; while [ $i -lt 25 ]; do
		/sbin/wpa_cli -i wlan0 status 2>/dev/null | grep -q '^wpa_state=COMPLETED' &&
			{ kill $(cat /var/run/udhcpc.wlan0.pid 2>/dev/null) 2>/dev/null; udhcpc -i wlan0 -S -t 5 -T 7 -b -p /var/run/udhcpc.wlan0.pid >/dev/null 2>&1; break; }
		sleep 1; i=$((i + 1)); done ) &
fi
hdmi_follow
start_resident
rm -f /tmp/tortos_poweroff /tmp/tortos_usbmode /tmp/tortos_hdmi /tmp/tortos_update
cd "$TORTOS_DIR"
FAILS=0
while : ; do
	START=$(cut -d. -f1 /proc/uptime)
	rm -f /tmp/tortos-update-counted     # a start of an update on trial counts
	./tortosxx.elf >> "$LOG" 2>&1
	# Before the power-off: the USB menu row leaves by the same door.
	if [ -f /tmp/tortos_usbmode ] && [ -f "$TORTOS_DIR/usb-mode.sh" ]; then
		kill "$BT_LOOP" 2>/dev/null
		cp "$TORTOS_DIR/usb-mode.sh" /tmp/usb-mode.sh
		cd /
		unset LD_LIBRARY_PATH
		exec sh /tmp/usb-mode.sh "$SDCARD/System/launch_frontend.sh"
	fi
	[ -f /tmp/tortos_poweroff ] && break
	# An update to put in place, or one on trial that ended before it drew:
	# everything stops and this starts again from launch_frontend.sh, whose
	# update-apply.sh moves the files in (or back).
	if [ -f /tmp/tortos_update ] || { [ -f "$UPD/verify" ] && [ ! -f "$UPD/first-frame" ]; }; then
		[ -f /tmp/tortos_update ] && echo "update: restarting to put the update in place" >> "$LOG"
		rm -f /tmp/tortos_update
		kill "$BT_LOOP" 2> /dev/null
		stop_resident
		sync
		cd /
		unset TORTOS_APPLIED LD_LIBRARY_PATH
		exec sh "$SDCARD/System/launch_frontend.sh"
	fi
	# A cable in or out: not a failure, and no wait.
	if [ -f /tmp/tortos_hdmi ]; then
		rm -f /tmp/tortos_hdmi
		hdmi_follow
		start_resident
		continue
	fi
	END=$(cut -d. -f1 /proc/uptime)
	if [ $((END - START)) -lt 5 ]; then
		FAILS=$((FAILS + 1)); [ $FAILS -ge 5 ] && break
	else FAILS=0; fi
	sleep 1
	start_resident
done
# Orderly power-off: let diatom save and exit, then mark the card closed.
if [ -f /tmp/tortos_poweroff ]; then
	pidof diatom >/dev/null 2>&1 && kill $(pidof diatom) 2>/dev/null
	i=0; while pidof diatom >/dev/null 2>&1 && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
	sync
	[ -e /tmp/tortos-fsck-skipped ] || rm -f "$MARK"   # a skipped repair is retried next boot
	sync
	poweroff
fi
sync
