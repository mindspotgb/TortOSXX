#!/bin/sh
# USB drive mode without a restart. launch.sh copies this to /tmp and execs it
# when the launcher leaves /tmp/tortos_usbmode: the card is unmounted, handed
# to the computer, and taken back when the computer ejects it (or on a POWER
# press with no computer using it). Then it is checked, mounted, and TortOS
# starts again. $1 = the script to exec afterwards.
NEXT="$1"
OUT=/tmp/tortos-fsck.log
G=/sys/kernel/config/usb_gadget/g1
M=$G/functions/mass_storage.usb0
L=$G/configs/c.1/mass_storage.usb0
KEY=/tmp/tortos-usb-key
rm -f /tmp/tortos_usbmode /tmp/tortos_poweroff /data/tortos/usb-mode-next $KEY
cd /
say() { /usr/bin/baseos-splash --important -1 "$1" 2>/dev/null; }
log() { echo "usb-mode: $*" >> $OUT; }
UDC=$(ls /sys/class/udc 2>/dev/null | head -1)
state() { cat "/sys/class/udc/$UDC/state" 2>/dev/null; }
lun() { cat "$M/lun.0/file" 2>/dev/null; }
bind() {
	i=0
	while [ $i -lt 20 ]; do
		echo "$UDC" > $G/UDC 2>/dev/null
		[ -n "$(cat $G/UDC 2>/dev/null)" ] && return 0
		i=$((i + 1)); sleep 0.25
	done
	return 1
}
# Everything still using the card, this shell excepted.
holders() {
	for p in /proc/[0-9]*; do
		n=${p#/proc/}
		[ "$n" = $$ ] && continue
		if ls -l "$p/cwd" "$p/exe" "$p/fd" 2>/dev/null | grep -qi -- "-> $MNT" ||
			grep -qi " $MNT/" "$p/maps" 2>/dev/null; then echo "$n"; fi
	done
}
: > $OUT
MNT=/mnt/sdcard
DEV=$(awk -v m="$MNT" '$2==m {print $1; exit}' /proc/mounts)
log "$(date) dev=$DEV udc=$UDC"
if [ -z "$DEV" ] || [ -z "$UDC" ] || [ ! -d $G ]; then log "not available"; exec sh "$NEXT"; fi
# The launcher's way out leaves the panel dark.
[ -x /mnt/SDCARD/TortOS/backlight ] && /mnt/SDCARD/TortOS/backlight 1
say "STARTING USB STORAGE"

# The emulator saves and leaves on TERM; give it time before anything harder.
kill $(pidof diatom) $(pidof muse) 2>/dev/null
i=0; while pidof diatom muse >/dev/null 2>&1 && [ $i -lt 40 ]; do sleep 0.1; i=$((i + 1)); done
kill $(holders) 2>/dev/null
sync
i=0
while ! umount "$MNT" 2>/tmp/tortos-umount.err; do
	i=$((i + 1))
	[ $i -eq 10 ] && kill -9 $(holders) 2>/dev/null
	[ $i -ge 25 ] && break
	sleep 0.2
done
if grep -q "^$DEV " /proc/mounts; then
	log "still mounted: $(cat /tmp/tortos-umount.err)"
	say "USB STORAGE: CARD IS BUSY"; sleep 3
	exec sh "$NEXT"
fi

echo "" > $G/UDC 2>/dev/null; sleep 0.5
echo 0x4e4f > $G/idProduct     # 4e42 belongs to Google's Windows adb driver
mkdir -p $M
echo 0 > $M/stall 2>/dev/null
echo 1 > $M/lun.0/removable 2>/dev/null
echo 0 > $M/lun.0/ro 2>/dev/null
echo "$DEV" > $M/lun.0/file 2>/dev/null
[ -e $L ] || ln -s $M $L
bind
log "bound=$(cat $G/UDC 2>/dev/null) lun=$(lun)"

if [ -n "$(lun)" ]; then
	say "USB STORAGE: EJECT WHEN DONE"
	ev=
	for n in /sys/class/input/event*; do
		[ "$(cat "$n/device/name" 2>/dev/null)" = axp2202-pek ] && ev=${n##*/}
	done
	# POWER, as press then release, leaves $KEY behind.
	( pressed=0; exec 3< "/dev/input/$ev" || exit
	  while e=$(dd bs=24 count=1 <&3 2>/dev/null | od -An -v -tu2 -w24); do
		set -- $e; [ $# -eq 12 ] || exit
		[ "$9" = 1 ] && [ "${10}" = 116 ] || continue
		[ "${11}" = 1 ] && pressed=1
		[ "${11}" = 0 ] && [ $pressed = 1 ] && { pressed=0; : > $KEY; }
	  done ) &
	READER=$!
	while [ -n "$(lun)" ]; do
		sleep 1
		# The controller drops the binding when the cable is pulled.
		[ -n "$(cat $G/UDC 2>/dev/null)" ] || echo "$UDC" > $G/UDC 2>/dev/null
		[ -e $KEY ] || continue
		rm -f $KEY
		if [ "$(state)" = configured ]; then
			say "EJECT ON THE COMPUTER FIRST"; sleep 3
			say "USB STORAGE: EJECT WHEN DONE"
		else
			log "POWER with no computer"; break
		fi
	done
	for p in /proc/[0-9]*; do   # the reader's dd
		[ "$(awk '/^PPid/{print $2}' $p/status 2>/dev/null)" = "$READER" ] && kill "${p#/proc/}" 2>/dev/null
	done
	kill $READER 2>/dev/null
	log "leaving: lun=[$(lun)] usb=$(state)"
fi

say "STARTING TORTOS"
sleep 1
echo "" > $G/UDC 2>/dev/null; sleep 0.5
echo "" > $M/lun.0/file 2>/dev/null
rm -f $L; rmdir $M 2>/dev/null
bind
fsck.fat -a "$DEV" >> $OUT 2>&1; log "fsck exit $?"
mount -t vfat -o rw,utf8,noatime,shortname=mixed "$DEV" "$MNT" 2>>$OUT ||
	{ sleep 1; mount -t vfat -o rw,utf8,noatime,shortname=mixed "$DEV" "$MNT" 2>>$OUT; }
touch /tmp/tortos-fsck-done
[ -f "$NEXT" ] && exec sh "$NEXT"
# No card: let init start BaseOS's own session, which retries the mount.
log "card did not come back"
