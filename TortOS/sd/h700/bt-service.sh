#!/bin/sh
# Bluetooth for TortOS on BaseOS. The radio is a Realtek on a UART: unblock
# it, attach it with rtk_hciattach (which must keep running), then BaseOS's
# systemctl shim starts D-Bus and bluetoothd; bluealsa carries the audio.
case "$1" in
start)
	if [ ! -e /sys/class/bluetooth/hci0 ]; then
		# A stale attach or a radio never blocked can't come back: reset both.
		pidof rtk_hciattach >/dev/null 2>&1 && kill $(pidof rtk_hciattach) 2>/dev/null
		rfkill block bluetooth 2>/dev/null
		sleep 1
		rfkill unblock bluetooth 2>/dev/null
		sleep 1
		setsid rtk_hciattach -n -s 115200 /dev/ttyS1 rtk_h5 >/dev/null 2>&1 < /dev/null &
		i=0; while [ $i -lt 50 ] && [ ! -e /sys/class/bluetooth/hci0 ]; do sleep 0.1; i=$((i+1)); done
		sleep 1
	fi
	systemctl start bluetooth >/dev/null 2>&1
	sleep 2
	bluetoothctl power on >/dev/null 2>&1
	pidof bluealsa >/dev/null 2>&1 ||
		setsid bluealsa -p a2dp-source >/dev/null 2>&1 < /dev/null &
	[ -e /sys/class/bluetooth/hci0 ]
	;;
stop)
	bluetoothctl power off >/dev/null 2>&1
	systemctl stop bluetooth >/dev/null 2>&1
	for p in bluealsa rtk_hciattach; do pidof $p >/dev/null 2>&1 && kill $(pidof $p) 2>/dev/null; done
	rfkill block bluetooth 2>/dev/null
	;;
esac
exit 0
