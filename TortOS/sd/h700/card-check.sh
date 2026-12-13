#!/bin/sh
# Runs from /tmp, never from the card. After an unclean shutdown (no clean
# marker), unmount the card, repair it with fsck.fat -a, mount it again and
# restart the frontend. Never loops: /tmp/tortos-fsck-done is set first.
# $1 = the script to exec afterwards (System/launch_frontend.sh).
NEXT="$1"
OUT=/tmp/tortos-fsck.log
touch /tmp/tortos-fsck-done
cd /
MNT=/mnt/sdcard
DEV=$(awk -v m="$MNT" '$2==m {print $1; exit}' /proc/mounts)
[ -n "$DEV" ] || { MNT=/mnt/SDCARD; DEV=$(awk -v m="$MNT" '$2==m {print $1; exit}' /proc/mounts); }
{
	echo "card-check: $(date) unclean shutdown seen, dev=$DEV mnt=$MNT"
	[ -n "$DEV" ] || { echo "card-check: card not found"; exit 0; }
	sync
	i=0
	while ! umount "$MNT" 2>/tmp/tortos-umount.err; do
		[ $i -eq 0 ] && { echo "card-check: busy:"; cat /tmp/tortos-umount.err; }
		i=$((i + 1)); [ $i -ge 25 ] && break; sleep 0.2
	done
	if ! grep -q " $MNT " /proc/mounts; then
		fsck.fat -a "$DEV" 2>&1; echo "card-check: fsck exit $?"
		mount -t vfat -o rw,utf8,noatime,shortname=mixed "$DEV" "$MNT" 2>&1 ||
			{ sleep 1; mount -t vfat -o rw,utf8,noatime,shortname=mixed "$DEV" "$MNT" 2>&1; }
	else
		echo "card-check: umount failed, skipping repair"
		touch /tmp/tortos-fsck-skipped
	fi
} > "$OUT" 2>&1
exec sh "$NEXT"
