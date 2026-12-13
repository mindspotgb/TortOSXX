#!/bin/sh
# wpa_supplicant for TortOS on BaseOS, which loads the radio but leaves
# association to the frontend. The config (it holds passwords) lives on /data,
# BaseOS's ext4 state partition, not on the vfat card.
CONF_DIR=/data/tortos
CONF=$CONF_DIR/wpa_supplicant.conf
SOCK=/var/run/wpa_supplicant
DHCP_PID=/var/run/udhcpc.wlan0.pid
case "$1" in
start)
	[ -d "$CONF_DIR" ] || mkdir -p "$CONF_DIR"
	[ -f "$CONF" ] || { umask 077; printf 'ctrl_interface=%s\nupdate_config=1\n' "$SOCK" > "$CONF"; }
	/sbin/wpa_cli -p $SOCK -i wlan0 ping 2>/dev/null | grep -q PONG && exit 0
	rfkill unblock wifi 2>/dev/null
	ip link set wlan0 up 2>/dev/null
	/sbin/wpa_supplicant -B -i wlan0 -D nl80211,wext -c "$CONF" >/dev/null 2>&1
	;;
stop)
	p=$(cat $DHCP_PID 2>/dev/null); [ -n "$p" ] && kill "$p" 2>/dev/null; rm -f $DHCP_PID
	/sbin/wpa_cli -p $SOCK -i wlan0 terminate >/dev/null 2>&1
	;;
esac
exit 0
