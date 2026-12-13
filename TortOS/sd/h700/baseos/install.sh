#!/bin/sh
# TortOS: the BaseOS changes this frontend needs on the Anbernic H700 handhelds.
#
#   sh install.sh status   what is applied, changes nothing
#   sh install.sh apply    apply every change (safe to run again)
#   sh install.sh undo     put BaseOS back as it was
#   sh install.sh boot     what launch.sh runs at each start: apply once per
#                          version, or undo when the card asks for it
#
# The changes:
#   usb-id     /usr/sbin/usb-gadget-adb: USB product id 4e42 -> 4e4f, so Windows
#              mounts the card in USB-storage mode
#   usb-power  /usr/sbin/frontend-session + /usr/sbin/usb-storage-power: a short
#              POWER press switches the device off in USB-storage mode
#   power-tap  /etc/init.d/dev + /usr/sbin/power-on-tap: a short POWER tap
#              switches the device on (PMIC AXP717 REG 0x26 ONLEVEL = 128 ms)
#   bootlogo   bootlogo.bmp on the boot partition (/dev/mmcblk0p2), in the
#              size of this model's screen (bootlogo-<width>x<height>.bmp)
#
# BaseOS files are patched only when they are byte for byte the 1.5.5 ones;
# anything else is left alone and reported. Originals go to $BACKUP first.
# Card files: create TortOS/baseos/UNDO to undo at the next start, or
# TortOS/baseos/APPLY to apply again after an undo.

PATCH_VERSION=1
umask 022
HERE=$(cd "$(dirname "$0")" && pwd)
STATE=/data/tortos
BACKUP=$STATE/baseos-backup
STAMP=$STATE/baseos-patch
LOGFILE=$STATE/baseos-install.log
SBIN=/usr/sbin
INITDEV=/etc/init.d/dev
BOOTDEV=/dev/mmcblk0p2

# Which H700 handheld this is, as BaseOS names it (devices.json in BaseOS).
TARGET=${TORTOS_BASEOS_TARGET:-$(. /etc/baseos-release 2>/dev/null; echo "$BASEOS_TARGET")}
# The boot logo is drawn in the panel's own size. The RG28XX's panel is
# mounted in portrait, and its logo is left as BaseOS ships it.
case "$TARGET" in
rg34xx|rg34xxsp|rgsp) LOGO_W=720 LOGO_H=480 ;;
rgcubexx) LOGO_W=720 LOGO_H=720 ;;
rg28xx|"") LOGO_W= LOGO_H= ;;
*) LOGO_W=640 LOGO_H=480 ;;
esac
LOGO=${LOGO_W:+$HERE/bootlogo-${LOGO_W}x$LOGO_H.bmp}
BOOTMNT=/tmp/tortos-bootpart
LOCK=/tmp/tortos-baseos.lock

# sha256 of the BaseOS 1.5.5 originals and of the patched results.
GADGET_ORIG=47f827e2475fea03298876e4690d6a16a89151e2e3545a33f7c1c5d8d64b8b35
GADGET_NEW=124710e9d4a65be3c756854cce55450b452503957cd54d1dd43416690087031b
SESSION_ORIG=a73657d85bd4205b6108b2426511a41f35382498078807c3ed82dda7f54b5256
SESSION_NEW=86ccda7bab033852a4859a48bf4d31ace783b22ea78226847b3021b9572909cc
INITDEV_ORIG=12c2800684b448e632a1321680830b01011b5ab437a5ef3893e567b70edf560d
INITDEV_NEW=1f081ebcc6d898e38373dd4f234917c063ece5eaf8d2540f2822f4aefd565466

TAB=$(printf '\t')
SESSION_HOOK="$TAB[ ! -x /usr/sbin/usb-storage-power ] || /usr/sbin/usb-storage-power"
SESSION_TEXT_ORIG='USB STORAGE: EJECT BEFORE RESTART'
SESSION_TEXT_NEW='USB STORAGE: EJECT, THEN PRESS POWER'
INITDEV_MARK='# POWER: a short tap (128 ms) switches the device on. 2 = the original 1 s.'
INITDEV_CMD='[ -x /usr/sbin/power-on-tap ] && /usr/sbin/power-on-tap 0 >/run/power-on-tap.log 2>&1'

FAILED=0
SKIPPED=0
say() { echo "baseos: $*"; echo "$(date '+%F %T') $*" >> "$LOGFILE" 2>/dev/null; }
fail() { say "ERROR: $*"; FAILED=1; }
skip() { say "$*"; SKIPPED=1; }
sha() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }

# Replace $1 by $2 without ever leaving a half-written file: the new copy is
# written beside it and renamed over it. A running shell (init respawns
# frontend-session, the USB listener runs usb-gadget-adb) keeps reading the old
# inode, so this is safe while they run.
replace() {
	cp "$2" "$1.tortos-new" && chmod 755 "$1.tortos-new" && sync &&
		mv -f "$1.tortos-new" "$1" && sync
}

# Keep the first backup of a file only: a later run must never save a patched
# copy over the original.
backup() {
	[ -e "$BACKUP/$2" ] && return 0
	cp -p "$1" "$BACKUP/$2.tmp" && sync && mv "$BACKUP/$2.tmp" "$BACKUP/$2" && sync
}

preflight() {
	if [ "$(id -u)" != 0 ]; then echo "baseos: run as root"; exit 1; fi
	. /etc/os-release 2>/dev/null
	if [ "$ID" != baseos ]; then echo "baseos: this is not BaseOS"; exit 1; fi
	[ "$VERSION_ID" = 1.5.5 ] || say "BaseOS $VERSION_ID (checked on 1.5.5): unknown files are left alone"
	if ! grep -q '^/dev/mmcblk0p6 /data ext4 ' /proc/mounts; then
		echo "baseos: /data is not the userdata partition; backups would not survive"; exit 1
	fi
	if ! touch $SBIN/.tortos-w 2>/dev/null; then
		echo "baseos: the root filesystem is read-only"; exit 1
	fi
	rm -f $SBIN/.tortos-w
	mkdir -p "$BACKUP" && chmod 700 "$BACKUP" || exit 1
	if ! mkdir "$LOCK" 2>/dev/null; then echo "baseos: already running"; exit 1; fi
	trap 'rmdir "$LOCK" 2>/dev/null; umount "$BOOTMNT" 2>/dev/null' EXIT
	trap 'exit 1' INT TERM
	# Backups made by hand before this installer existed.
	[ -e "$BACKUP/bootlogo.bmp" ] || [ ! -f /data/BOOTLOGO.BMP.orig ] ||
		backup /data/BOOTLOGO.BMP.orig bootlogo.bmp
}

# ---- usb-id -----------------------------------------------------------------
gadget_patch() { sed 's/^\(\techo 0x\)4e42\( > "\$GADGET\/idProduct"\)/\14e4f\2/' "$1"; }
gadget_unpatch() { sed 's/^\(\techo 0x\)4e4f\( > "\$GADGET\/idProduct"\)/\14e42\2/' "$1"; }

usbid_status() {
	case $(sha $SBIN/usb-gadget-adb) in
	"$GADGET_NEW") echo applied ;; "$GADGET_ORIG") echo original ;;
	"") echo missing ;; *) echo unknown ;; esac
}
usbid_apply() {
	f=$SBIN/usb-gadget-adb t=/tmp/tortos-gadget
	case $(usbid_status) in
	applied) say "usb-id: already applied"; return ;;
	missing) say "usb-id: $f not found, skipped"; return ;;
	unknown) skip "usb-id: $f is not the 1.5.5 file, left alone"; return ;;
	esac
	gadget_patch $f > $t
	[ "$(sha $t)" = "$GADGET_NEW" ] || { fail "usb-id: patch did not give the expected file"; return; }
	backup $f usb-gadget-adb && replace $f $t && say "usb-id: applied (takes effect at the next start)" ||
		fail "usb-id: could not write $f"
	rm -f $t
}
usbid_undo() {
	f=$SBIN/usb-gadget-adb t=/tmp/tortos-gadget
	case $(usbid_status) in
	original|missing) say "usb-id: nothing to undo"; return ;;
	unknown) fail "usb-id: $f was changed by someone else, left alone"; return ;;
	esac
	if [ "$(sha "$BACKUP/usb-gadget-adb")" = "$GADGET_ORIG" ]; then cp "$BACKUP/usb-gadget-adb" $t
	else gadget_unpatch $f > $t; fi
	[ "$(sha $t)" = "$GADGET_ORIG" ] || { fail "usb-id: could not rebuild the original"; return; }
	replace $f $t && say "usb-id: undone" || fail "usb-id: could not write $f"
	rm -f $t
}

# ---- usb-power --------------------------------------------------------------
session_patch() {
	awk -v hook="$SESSION_HOOK" -v a="$SESSION_TEXT_ORIG" -v b="$SESSION_TEXT_NEW" '
		{ i = index($0, a); if (i) $0 = substr($0, 1, i - 1) b substr($0, i + length(a)) }
		!done && $0 == "\twhile :; do sleep 3600; done" { print hook; done = 1 }
		{ print }' "$1"
}
session_unpatch() {
	awk -v hook="$SESSION_HOOK" -v a="$SESSION_TEXT_NEW" -v b="$SESSION_TEXT_ORIG" '
		$0 == hook { next }
		{ i = index($0, a); if (i) $0 = substr($0, 1, i - 1) b substr($0, i + length(a)) }
		{ print }' "$1"
}

usbpower_status() {
	s=$(sha $SBIN/frontend-session)
	if [ "$s" = "$SESSION_NEW" ] && cmp -s "$HERE/usb-storage-power" $SBIN/usb-storage-power; then echo applied
	elif [ "$s" = "$SESSION_ORIG" ] && [ ! -e $SBIN/usb-storage-power ]; then echo original
	elif [ "$s" = "$SESSION_NEW" ] || [ "$s" = "$SESSION_ORIG" ]; then echo partial
	elif [ -z "$s" ]; then echo missing
	else echo unknown; fi
}
usbpower_apply() {
	f=$SBIN/frontend-session t=/tmp/tortos-session
	case $(usbpower_status) in
	applied) say "usb-power: already applied"; return ;;
	missing) say "usb-power: $f not found, skipped"; return ;;
	unknown) skip "usb-power: $f is not the 1.5.5 file, left alone"; return ;;
	esac
	# The helper first, so the patched session never names a missing file.
	cmp -s "$HERE/usb-storage-power" $SBIN/usb-storage-power ||
		replace $SBIN/usb-storage-power "$HERE/usb-storage-power" ||
		{ fail "usb-power: could not install usb-storage-power"; return; }
	if [ "$(sha $f)" = "$SESSION_ORIG" ]; then
		session_patch $f > $t
		[ "$(sha $t)" = "$SESSION_NEW" ] || { fail "usb-power: patch did not give the expected file"; return; }
		backup $f frontend-session && replace $f $t || { fail "usb-power: could not write $f"; return; }
		rm -f $t
	fi
	say "usb-power: applied (takes effect at the next start)"
}
usbpower_undo() {
	f=$SBIN/frontend-session t=/tmp/tortos-session
	case $(usbpower_status) in
	original|missing) say "usb-power: nothing to undo"; return ;;
	unknown) fail "usb-power: $f was changed by someone else, left alone"; return ;;
	esac
	if [ "$(sha $f)" = "$SESSION_NEW" ]; then
		if [ "$(sha "$BACKUP/frontend-session")" = "$SESSION_ORIG" ]; then cp "$BACKUP/frontend-session" $t
		else session_unpatch $f > $t; fi
		[ "$(sha $t)" = "$SESSION_ORIG" ] || { fail "usb-power: could not rebuild the original"; return; }
		replace $f $t || { fail "usb-power: could not write $f"; return; }
		rm -f $t
	fi
	rm -f $SBIN/usb-storage-power
	say "usb-power: undone"
}

# ---- power-tap --------------------------------------------------------------
# ONLEVEL bits of AXP717 REG 0x26 (0=128ms 1=512ms 2=1s 3=2s), or nothing.
onlevel() {
	t=$SBIN/power-on-tap; [ -x $t ] || t=$HERE/power-on-tap
	v=$($t 2>/dev/null | tail -n 1)
	case $v in [0-9a-f][0-9a-f]) echo $((0x$v & 3)) ;; esac
}
powertap_status() {
	tool=0 hook=0
	[ -e $SBIN/power-on-tap ] && tool=1
	cmp -s "$HERE/power-on-tap" $SBIN/power-on-tap && tool=2
	[ -e $INITDEV ] && grep -qF "$INITDEV_CMD" $INITDEV && hook=1
	case $tool$hook in 21) echo applied ;; 00) echo original ;; *) echo partial ;; esac
}
powertap_apply() {
	t=/tmp/tortos-initdev
	[ -e /dev/i2c-5 ] || { fail "power-tap: no /dev/i2c-5, skipped"; return; }
	before=$(powertap_status)
	cmp -s "$HERE/power-on-tap" $SBIN/power-on-tap ||
		replace $SBIN/power-on-tap "$HERE/power-on-tap" ||
		{ fail "power-tap: could not install power-on-tap"; return; }
	# The PMIC setting this device had before, for the undo. Once changed (by
	# hand, before this installer), only the stock 1 s (2) is known.
	if [ ! -e "$BACKUP/onlevel" ]; then
		lv=2; [ "$before" != original ] || lv=$(onlevel)
		[ -n "$lv" ] || { fail "power-tap: could not read the PMIC"; return; }
		echo "$lv" > "$BACKUP/onlevel"; sync
	fi
	if [ ! -e $INITDEV ]; then
		# A release image has no dev script; rcS still runs one if present.
		{ echo '#!/bin/sh'; echo "# Created by TortOS (TortOS/baseos/install.sh)."; echo
		  echo "$INITDEV_MARK"; echo "$INITDEV_CMD"; echo ':'; } > $t
		: > "$BACKUP/init-dev.absent"; sync
		replace $INITDEV $t || { fail "power-tap: could not write $INITDEV"; return; }
	elif ! grep -qF "$INITDEV_CMD" $INITDEV; then
		{ cat $INITDEV; echo; echo "$INITDEV_MARK"; echo "$INITDEV_CMD"; echo ':'; } > $t
		[ "$(sha $INITDEV)" != "$INITDEV_ORIG" ] || [ "$(sha $t)" = "$INITDEV_NEW" ] ||
			{ fail "power-tap: patch did not give the expected file"; return; }
		backup $INITDEV init-dev && replace $INITDEV $t || { fail "power-tap: could not write $INITDEV"; return; }
	fi
	rm -f $t
	if $SBIN/power-on-tap 0 > /dev/null 2>&1; then say "power-tap: applied (a short tap now switches the device on)"
	else fail "power-tap: the PMIC refused the change (power-on-tap exit $?)"; fi
}
powertap_undo() {
	t=/tmp/tortos-initdev
	if [ "$(powertap_status)" = original ]; then say "power-tap: nothing to undo"; return; fi
	lv=2; [ -s "$BACKUP/onlevel" ] && read -r lv < "$BACKUP/onlevel"
	if [ -x $SBIN/power-on-tap ] && [ -e /dev/i2c-5 ]; then
		$SBIN/power-on-tap "$lv" > /dev/null 2>&1 || fail "power-tap: the PMIC refused ONLEVEL $lv"
	fi
	if [ -e "$BACKUP/init-dev.absent" ]; then
		rm -f $INITDEV "$BACKUP/init-dev.absent"
	elif [ -e $INITDEV ] && grep -qF "$INITDEV_CMD" $INITDEV; then
		if [ -e "$BACKUP/init-dev" ]; then cp "$BACKUP/init-dev" $t
		else
			# Drop the block and the blank line before it.
			awk -v m="$INITDEV_MARK" '$0 == m { stop = 1 } !stop { l[++n] = $0 }
				END { if (n && l[n] == "") n--; for (i = 1; i <= n; i++) print l[i] }' $INITDEV > $t
		fi
		grep -qF "$INITDEV_CMD" $t && { fail "power-tap: could not rebuild $INITDEV"; return; }
		replace $INITDEV $t || { fail "power-tap: could not write $INITDEV"; return; }
		rm -f $t
	fi
	rm -f $SBIN/power-on-tap
	say "power-tap: undone (POWER held for the old time switches the device on)"
}

# ---- bootlogo ---------------------------------------------------------------
mount_boot() {
	mkdir -p $BOOTMNT
	mountpoint -q $BOOTMNT || mount -t vfat -o rw,noatime $BOOTDEV $BOOTMNT 2>/dev/null
}
bootlogo_status() {
	[ -n "$LOGO" ] || { echo "skipped (${TARGET:-unknown model})"; return; }
	mount_boot || { echo missing; return; }
	if cmp -s "$LOGO" $BOOTMNT/bootlogo.bmp; then echo applied
	elif [ -e $BOOTMNT/bootlogo.bmp ]; then echo original
	else echo missing; fi
	umount $BOOTMNT
}
bootlogo_apply() {
	new=$LOGO f=$BOOTMNT/bootlogo.bmp
	[ -n "$new" ] || { say "bootlogo: kept as it is on the ${TARGET:-unknown model}"; return; }
	# 24 bits, rows a multiple of 4 bytes: 54-byte header + w*h*3 of pixels.
	[ "$(head -c 2 "$new" 2>/dev/null)" = BM ] &&
		[ "$(wc -c < "$new")" -eq $((54 + LOGO_W * LOGO_H * 3)) ] ||
		{ fail "bootlogo: $new is not a ${LOGO_W}x$LOGO_H 24-bit BMP"; return; }
	mount_boot || { fail "bootlogo: could not mount $BOOTDEV"; return; }
	if cmp -s "$new" $f; then say "bootlogo: already applied"
	elif [ ! -e $f ]; then fail "bootlogo: no bootlogo.bmp on $BOOTDEV, left alone"
	elif backup $f bootlogo.bmp && cp "$new" $f.new && sync && mv -f $f.new $f && sync && cmp -s "$new" $f; then
		say "bootlogo: applied"
	else
		rm -f $f.new; fail "bootlogo: could not write $f"
	fi
	umount $BOOTMNT
}
bootlogo_undo() {
	f=$BOOTMNT/bootlogo.bmp
	[ -n "$LOGO" ] || { say "bootlogo: nothing to undo"; return; }
	mount_boot || { fail "bootlogo: could not mount $BOOTDEV"; return; }
	if ! cmp -s "$LOGO" $f; then say "bootlogo: nothing to undo"
	elif [ ! -s "$BACKUP/bootlogo.bmp" ]; then fail "bootlogo: no backup of the original logo"
	elif cp "$BACKUP/bootlogo.bmp" $f.new && sync && mv -f $f.new $f && sync; then say "bootlogo: undone"
	else rm -f $f.new; fail "bootlogo: could not write $f"; fi
	umount $BOOTMNT
}

# ---- modes ------------------------------------------------------------------
status() {
	echo "usb-id:    $(usbid_status)"
	echo "usb-power: $(usbpower_status)"
	echo "power-tap: $(powertap_status) (ONLEVEL $(onlevel))"
	echo "bootlogo:  $(bootlogo_status)"
	echo "model:     ${TARGET:-unknown}"
	echo "stamp:     $(cat $STAMP 2>/dev/null || echo none) (this package: $PATCH_VERSION)"
}
in_place() {
	for c in usbid usbpower powertap; do
		case $(${c}_status) in applied|unknown|missing) ;; *) return 1 ;; esac
	done
}
apply() {
	say "apply $PATCH_VERSION"
	usbid_apply; usbpower_apply; powertap_apply; bootlogo_apply
	if [ "$FAILED" = 0 ]; then echo $PATCH_VERSION > $STAMP; sync; say "apply done"
	else say "apply finished with errors; it runs again at the next start"; fi
	[ "$SKIPPED" = 0 ] || say "some changes were skipped: see above"
}
undo() {
	say "undo"
	usbpower_undo; usbid_undo; powertap_undo; bootlogo_undo
	echo undone > $STAMP; sync
	[ "$FAILED" = 0 ] && say "undo done" || say "undo finished with errors"
}

case "$1" in
status) preflight; status ;;
apply) preflight; apply ;;
undo) preflight; undo ;;
boot)
	if [ -f "$HERE/UNDO" ]; then
		preflight; undo; mv -f "$HERE/UNDO" "$HERE/UNDO.done"
	elif [ -f "$HERE/APPLY" ]; then
		preflight; apply; mv -f "$HERE/APPLY" "$HERE/APPLY.done"
	else
		s=$(cat $STAMP 2>/dev/null)
		# Apply when this package is new, or when a BaseOS update put back
		# files this patches (cheap: three small files, no mount).
		[ "$s" = undone ] || { [ "$s" = $PATCH_VERSION ] && in_place; } || { preflight; apply; }
	fi ;;
*) sed -n '2,9s/^# \{0,1\}//p' "$0"; exit 2 ;;
esac
exit $FAILED
