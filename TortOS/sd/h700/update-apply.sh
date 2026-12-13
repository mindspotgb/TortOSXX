#!/bin/sh
# Puts a TortOSXX update in place, and takes it back if it never starts.
#
# Run before TortOS starts: by System/launch_frontend.sh, and by launch.sh
# when that did not. launch.sh keeps a copy of the installed release's script
# in .update/apply.sh and runs that one, so the update is put in place, and
# if need be taken back, by the release that is known to work.
#
# What System Update leaves (src/main.c, update_screen):
#   .update/stage/    the new release's zip, unpacked whole
#   .update/request   version=..., written once stage/ is complete
#
# What this does with it:
#   - TortOS/ goes to .update/prev/TortOS and stage/TortOS takes its place,
#     each with one mv. So do System/launch_frontend.sh, Licenses/ and the
#     two install texts. Roms, Saves, Bios, Music, Audiobooks and .userdata
#     are never touched.
#   - Bezels the owner deleted stay deleted: .userdata/shared/bezels-delivered
#     lists every bezel a release has put on the card, and one listed there
#     and missing from TortOS/bezels is left out of the new release. The
#     owner's own bezels, and their card sets, are carried over. So are
#     TortOS/.last, .playing and .input_debug, and baseos/UNDO and APPLY.
#   - .update/verify counts the starts of the new release. TortOS leaves
#     .update/first-frame once it has drawn; without it after two starts,
#     the previous release is put back and .update/rolled-back names the one
#     that failed, which System Update then doesn't offer again.
#   - One line in .update/result for TortOS to show, and the steps in
#     .update/update.log.
#
# A cut in the power in the middle is picked up at the next start: every step
# is a rename, and .update/swapping says the swap began.
SD=${TORTOS_CARD:-/mnt/SDCARD}
TMPDIR=${TORTOS_TMP:-/tmp}
U=$SD/.update
T=$SD/TortOS
LIST=$SD/.userdata/shared/bezels-delivered
COUNTED=$TMPDIR/tortos-update-counted

[ -d "$U" ] || exit 0

log() { echo "$(date '+%Y-%m-%d %H:%M:%S' 2> /dev/null) $*" >> "$U/update.log"; }
result() {
	printf '%s\n' "$1" > "$U/result.tmp" && mv -f "$U/result.tmp" "$U/result"
	log "$1"
}
key() { sed -n "s/^$1=//p" "$2" 2> /dev/null | head -n 1; }
version_of() { head -n 1 "$1/VERSION" 2> /dev/null; }

# Everything outside TortOS/ that comes with a release.
extras() {
	printf '%s\n' "System/launch_frontend.sh" "Licenses" \
		"LEIA-ME - Como instalar.txt" "README - How to install.txt"
}

# The new release's bezels, as the owner left the old ones.
bezels() {
	N=$U/stage/TortOS/bezels
	O=$T/bezels
	[ -d "$N" ] || return 0
	mkdir -p "${LIST%/*}"
	# A card from before the list: what the installed release delivered.
	[ -f "$LIST" ] || { [ -f "$O/.shipped" ] && cp "$O/.shipped" "$LIST"; }
	[ -f "$LIST" ] || : > "$LIST"
	for f in "$N"/*; do
		[ -f "$f" ] || continue
		b=${f##*/}
		if grep -qxF "$b" "$LIST" && [ ! -e "$O/$b" ]; then
			rm -f "$f"
			log "bezel $b: deleted by the owner, left out"
		fi
	done
	for f in "$O"/*; do
		[ -f "$f" ] || continue
		b=${f##*/}
		[ -e "$N/$b" ] || grep -qxF "$b" "$LIST" || { cp -p "$f" "$N/$b" && log "bezel $b: the owner's, kept"; }
	done
	{ cat "$LIST"; [ -f "$N/.shipped" ] && cat "$N/.shipped"; } | sort -u > "$LIST.tmp" &&
		mv -f "$LIST.tmp" "$LIST"
}

# The owner's files that live in TortOS/.
keep_user() {
	N=$U/stage/TortOS
	for f in .last .playing .input_debug baseos/UNDO baseos/APPLY baseos/UNDO.done baseos/APPLY.done; do
		[ -f "$T/$f" ] && [ ! -e "$N/$f" ] && mkdir -p "$(dirname "$N/$f")" && cp -p "$T/$f" "$N/$f"
	done
	# Card sets the owner added: anything under cards/ the release doesn't have.
	[ -d "$T/cards" ] || return 0
	(cd "$T/cards" && find . -type f) | while IFS= read -r f; do
		[ -e "$N/cards/$f" ] && continue
		mkdir -p "$N/cards/${f%/*}" && cp -p "$T/cards/$f" "$N/cards/$f"
	done
}

# The second half of the swap: whatever of stage/ has not moved yet. Safe to
# run again after a cut.
swap_finish() {
	[ -d "$T" ] || {
		if [ -d "$U/stage/TortOS" ]; then mv "$U/stage/TortOS" "$T"
		elif [ -d "$U/prev/TortOS" ]; then mv "$U/prev/TortOS" "$T"; fi
	}
	extras | while IFS= read -r f; do
		[ -e "$U/stage/$f" ] || continue
		if [ -e "$SD/$f" ]; then
			if [ -e "$U/prev/$f" ]; then rm -rf "$SD/$f"
			else mkdir -p "$(dirname "$U/prev/$f")" && mv "$SD/$f" "$U/prev/$f"; fi
		fi
		mkdir -p "$(dirname "$SD/$f")" && mv "$U/stage/$f" "$SD/$f"
	done
	rm -rf "$U/stage"
	rm -f "$U/request" "$U/swapping"
	sync
}

swap() {
	ver=$(key version "$U/request")
	new=$(version_of "$U/stage/TortOS")
	old=$(version_of "$T")
	rm -f "$U/request"
	if [ -z "$ver" ] || [ "$ver" != "$new" ] || [ ! -f "$U/stage/TortOS/tortosxx.elf" ] ||
		[ ! -f "$U/stage/TortOS/launch.sh" ] || [ ! -d "$T" ]; then
		rm -rf "$U/stage"
		result "not updated, nothing written: the unpacked release is incomplete"
		return
	fi
	log "updating from $old to $ver"
	bezels
	keep_user
	rm -rf "$U/prev"
	mkdir -p "$U/prev"
	rm -f "$U/first-frame"
	echo 1 > "$U/verify"
	: > "$COUNTED"
	: > "$U/swapping"
	sync
	if ! mv "$T" "$U/prev/TortOS"; then
		rm -f "$U/swapping" "$U/verify"
		rm -rf "$U/stage"
		result "not updated, nothing written: TortOS/ could not be moved"
		return
	fi
	swap_finish
	result "updated to TortOSXX $ver"
}

rollback() {
	bad=$(version_of "$T")
	if [ ! -d "$U/prev/TortOS" ]; then
		log "TortOSXX $bad has not started, and there is no previous release to go back to"
		rm -f "$U/verify"
		return
	fi
	old=$(version_of "$U/prev/TortOS")
	rm -rf "$U/failed"
	mkdir -p "$U/failed"
	mv "$T" "$U/failed/TortOS" && mv "$U/prev/TortOS" "$T" || {
		[ -d "$T" ] || mv "$U/failed/TortOS" "$T"
		log "could not put $old back"
		return
	}
	extras | while IFS= read -r f; do
		[ -e "$U/prev/$f" ] || continue
		rm -rf "$SD/$f"
		mv "$U/prev/$f" "$SD/$f"
	done
	echo "$bad" > "$U/rolled-back"
	rm -rf "$U/failed" "$U/prev"
	rm -f "$U/verify" "$U/first-frame"
	sync
	result "rolled back to $old: TortOSXX $bad did not start twice"
}

# The new release on trial: kept once it has drawn, taken back after two
# starts that never did.
check() {
	[ -f "$U/verify" ] || return 0
	if [ -f "$U/first-frame" ]; then
		log "TortOSXX $(version_of "$T") started; the previous release is removed"
		rm -rf "$U/prev"
		rm -f "$U/verify" "$U/first-frame" "$U/rolled-back"
		sync
		return
	fi
	[ -f "$COUNTED" ] && return 0      # counted, and TortOS has not run since
	n=$(cat "$U/verify" 2> /dev/null)
	case $n in '' | *[!0-9]*) n=2 ;; esac
	if [ "$n" -ge 2 ]; then
		rollback
		return
	fi
	echo $((n + 1)) > "$U/verify"
	: > "$COUNTED"
	sync
	log "TortOSXX $(version_of "$T") has not drawn yet: start $((n + 1))"
}

if [ -f "$U/swapping" ]; then
	log "an update was cut short; finishing it"
	swap_finish
fi
if [ -f "$U/request" ] && [ -d "$U/stage" ]; then
	swap
else
	rm -f "$U/request"
	check
fi
exit 0
