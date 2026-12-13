#!/bin/sh
# Host test: TortOS/sd/h700/update-apply.sh and launch_frontend.sh's part in
# it, on a fake card in a temporary folder.
#
#   sh test_apply.sh <repo>
REPO=$1
APPLY=$REPO/TortOS/sd/h700/update-apply.sh
W=$(mktemp -d)
CARD=$W/card
fails=0
ok() { echo "ok   $1"; }
no() { echo "FAIL $1"; fails=$((fails + 1)); }
check() { if eval "$1"; then ok "$2"; else no "$2"; fi; }

# A card with 2.5.0 on it, as the zip leaves it, and an owner's things
make_card() {
	rm -rf "$W/card" "$W/tmp"
	mkdir -p "$W/tmp" "$CARD/TortOS/bezels" "$CARD/TortOS/baseos" "$CARD/TortOS/cards/classic" \
		"$CARD/System" "$CARD/Licenses" "$CARD/Roms/SNES" "$CARD/Saves/SNES" "$CARD/Bios" \
		"$CARD/Music" "$CARD/Audiobooks" "$CARD/.userdata/h700" "$CARD/.update"
	echo 2.5.0-h700 > "$CARD/TortOS/VERSION"
	echo old > "$CARD/TortOS/tortosxx.elf"
	echo old > "$CARD/TortOS/launch.sh"
	echo old > "$CARD/TortOS/systems.cfg"
	for b in GB GBA GBC LEIA-ME.txt; do echo old > "$CARD/TortOS/bezels/$b"; done
	printf 'GB\nGBA\nGBC\nLEIA-ME.txt\n' > "$CARD/TortOS/bezels/.shipped"
	echo old > "$CARD/TortOS/cards/classic/nes.png"
	echo old > "$CARD/System/launch_frontend.sh"
	echo old > "$CARD/Licenses/GPL-3.0.txt"
	echo old > "$CARD/README - How to install.txt"
	echo old > "$CARD/LEIA-ME - Como instalar.txt"
	echo rom > "$CARD/Roms/SNES/game.sfc"
	echo save > "$CARD/Saves/SNES/game.srm"
	echo bios > "$CARD/Bios/gba_bios.bin"
	echo song > "$CARD/Music/a.mp3"
	echo cfg > "$CARD/.userdata/h700/settings.db"
	# The owner's doing
	rm "$CARD/TortOS/bezels/GBC"                          # deleted a bezel
	echo mine > "$CARD/TortOS/bezels/SNES-1280x720.png"   # added one
	mkdir -p "$CARD/TortOS/cards/mine"
	echo mine > "$CARD/TortOS/cards/mine/x.png"
	echo "SNES 3" > "$CARD/TortOS/.last"
	echo playing > "$CARD/TortOS/.playing"
	: > "$CARD/TortOS/baseos/UNDO"
	cp "$APPLY" "$CARD/.update/apply.sh"
}

# 2.5.1 unpacked into .update/stage, and the request
stage() {
	S=$CARD/.update/stage
	mkdir -p "$S/TortOS/bezels" "$S/TortOS/cards/classic" "$S/System" "$S/Licenses" "$S/Roms/SNES" "$S/Bios"
	echo "${1:-2.5.1-h700}" > "$S/TortOS/VERSION"
	echo new > "$S/TortOS/tortosxx.elf"
	echo new > "$S/TortOS/launch.sh"
	echo new > "$S/TortOS/systems.cfg"
	for b in GB GBA GBC LEIA-ME.txt NGP; do echo new > "$S/TortOS/bezels/$b"; done
	printf 'GB\nGBA\nGBC\nLEIA-ME.txt\nNGP\n' > "$S/TortOS/bezels/.shipped"
	echo new > "$S/TortOS/cards/classic/nes.png"
	echo new > "$S/System/launch_frontend.sh"
	echo new > "$S/Licenses/GPL-3.0.txt"
	echo new > "$S/README - How to install.txt"
	echo new > "$S/LEIA-ME - Como instalar.txt"
	echo new > "$S/Bios/LEIA-ME.txt"
	printf 'file=TortOSXX-2.5.1-h700.zip\nversion=2.5.1-h700\n' > "$CARD/.update/request"
}

apply() { TORTOS_CARD=$CARD TORTOS_TMP=$W/tmp sh "$CARD/.update/apply.sh"; }
# What launch.sh does around a start of tortosxx.elf
start_tortos() { rm -f "$W/tmp/tortos-update-counted"; [ "$1" = draws ] && echo x > "$CARD/.update/first-frame"; }
v() { cat "$CARD/TortOS/VERSION"; }

echo "== the swap"
make_card
stage
apply
check '[ "$(v)" = 2.5.1-h700 ]' "TortOS/ is the new release"
check '[ "$(cat "$CARD/TortOS/tortosxx.elf")" = new ]' "the new tortosxx.elf"
check '[ "$(cat "$CARD/System/launch_frontend.sh")" = new ]' "System/launch_frontend.sh updated"
check '[ "$(cat "$CARD/Licenses/GPL-3.0.txt")" = new ]' "Licenses/ updated"
check '[ "$(cat "$CARD/README - How to install.txt")" = new ] && [ "$(cat "$CARD/LEIA-ME - Como instalar.txt")" = new ]' "both install texts updated"
check '[ "$(cat "$CARD/Roms/SNES/game.sfc")" = rom ] && [ "$(ls "$CARD/Roms/SNES")" = game.sfc ]' "Roms untouched"
check '[ "$(cat "$CARD/Saves/SNES/game.srm")" = save ]' "Saves untouched"
check '[ "$(ls "$CARD/Bios")" = gba_bios.bin ]' "Bios untouched (the zip's Bios note not added)"
check '[ "$(cat "$CARD/Music/a.mp3")" = song ]' "Music untouched"
check '[ "$(cat "$CARD/.userdata/h700/settings.db")" = cfg ]' ".userdata untouched"
check '[ ! -e "$CARD/TortOS/bezels/GBC" ]' "a bezel the owner deleted stays deleted"
check '[ "$(cat "$CARD/TortOS/bezels/GB")" = new ]' "a bezel the owner kept is updated"
check '[ "$(cat "$CARD/TortOS/bezels/NGP")" = new ]' "a new bezel arrives"
check '[ "$(cat "$CARD/TortOS/bezels/SNES-1280x720.png")" = mine ]' "the owner's own bezel is kept"
check 'grep -qx NGP "$CARD/.userdata/shared/bezels-delivered" && grep -qx GBC "$CARD/.userdata/shared/bezels-delivered"' "the delivered list grows"
check '[ "$(cat "$CARD/TortOS/cards/mine/x.png")" = mine ] && [ "$(cat "$CARD/TortOS/cards/classic/nes.png")" = new ]' "the owner's card set kept, the release's updated"
check '[ "$(cat "$CARD/TortOS/.last")" = "SNES 3" ] && [ -f "$CARD/TortOS/.playing" ] && [ -f "$CARD/TortOS/baseos/UNDO" ]' ".last, .playing and baseos/UNDO kept"
check '[ "$(cat "$CARD/TortOS/systems.cfg")" = new ]' "systems.cfg comes from the release"
check '[ "$(cat "$CARD/.update/prev/TortOS/VERSION")" = 2.5.0-h700 ]' "the old release is in .update/prev"
check '[ ! -e "$CARD/.update/stage" ] && [ ! -e "$CARD/.update/request" ]' "stage and request gone"
check 'grep -q "^updated to TortOSXX 2.5.1-h700" "$CARD/.update/result"' "result says updated"
check '[ "$(cat "$CARD/.update/verify")" = 1 ]' "the first start is counted"

echo "== a good start"
start_tortos draws
apply
check '[ ! -e "$CARD/.update/prev" ] && [ ! -e "$CARD/.update/verify" ]' "prev/ removed once it drew"
check '[ "$(v)" = 2.5.1-h700 ]' "the new release stays"

echo "== two starts that never draw"
make_card
stage
apply                                   # swap; start 1 counted
start_tortos crashes
apply                                   # from launch_frontend.sh again: start 2
check '[ "$(v)" = 2.5.1-h700 ] && [ "$(cat "$CARD/.update/verify")" = 2 ]' "after one failed start: still trying"
apply                                   # card-check's second pass, TortOS not run: no count
check '[ "$(cat "$CARD/.update/verify")" = 2 ]' "a pass with no start in between is not counted"
start_tortos crashes
apply                                   # third: back to the old one
check '[ "$(v)" = 2.5.0-h700 ] && [ "$(cat "$CARD/TortOS/tortosxx.elf")" = old ]' "rolled back to 2.5.0-h700"
check '[ "$(cat "$CARD/System/launch_frontend.sh")" = old ] && [ "$(cat "$CARD/Licenses/GPL-3.0.txt")" = old ]' "launch_frontend.sh and Licenses back too"
check '[ "$(cat "$CARD/README - How to install.txt")" = old ]' "the install text back too"
check '[ "$(cat "$CARD/.update/rolled-back")" = 2.5.1-h700 ]' "the failed version is named"
check 'grep -q "^rolled back to 2.5.0-h700" "$CARD/.update/result"' "result says rolled back"
check '[ ! -e "$CARD/.update/verify" ] && [ ! -e "$CARD/.update/prev" ]' "nothing left on trial"
check '[ "$(cat "$CARD/Saves/SNES/game.srm")" = save ] && [ -f "$CARD/TortOS/bezels/SNES-1280x720.png" ]' "saves and the owner's bezel survive both moves"

echo "== power cut in the middle of the swap"
make_card
stage
# What swap() does up to the first mv, by hand, then stop
mkdir -p "$CARD/.update/prev"; echo 1 > "$CARD/.update/verify"; : > "$CARD/.update/swapping"
mv "$CARD/TortOS" "$CARD/.update/prev/TortOS"
apply
check '[ "$(v)" = 2.5.1-h700 ] && [ "$(cat "$CARD/System/launch_frontend.sh")" = new ]' "the cut swap is finished at the next start"
check '[ ! -e "$CARD/.update/swapping" ]' "and marked done"

echo "== an incomplete stage"
make_card
stage
rm "$CARD/.update/stage/TortOS/tortosxx.elf"
apply
check '[ "$(v)" = 2.5.0-h700 ] && [ ! -e "$CARD/.update/stage" ]' "nothing moved, stage removed"
check 'grep -q "^not updated, nothing written" "$CARD/.update/result"' "result says not updated"

echo "== a request for another version than the one unpacked"
make_card
stage 2.6.0-h700
apply
check '[ "$(v)" = 2.5.0-h700 ]' "nothing moved"

echo "== nothing to do"
make_card
apply
check '[ "$(v)" = 2.5.0-h700 ] && [ ! -e "$CARD/.update/result" ]' "a plain start changes nothing"

echo "== launch_frontend.sh"
check 'sh -n "$REPO/build/card/launch_frontend.sh" && sh -n "$REPO/TortOS/sd/h700/launch.sh" && sh -n "$APPLY"' "the scripts parse"

rm -rf "$W"
[ $fails = 0 ] && echo "passed: 0 failed" || echo "FAILED: $fails failed"
exit $fails
