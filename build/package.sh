#!/bin/sh
# The card, as a zip: what build-all.sh made, the files from this repository,
# and from the previous release's zip the things this repository does not
# keep (the cores TortOS takes as they are, the bezels, the license texts, the
# BIOS note).
#
#   sh build/package.sh <out> <previous zip unpacked> <new zip>
set -e
OUT=$1
PREV=$2
ZIP=$3
REPO=$(cd "$(dirname "$0")/.." && pwd)
VERSION=2.5.0-h700
STAGE=$(mktemp -d)
C=$STAGE/card
T=$C/TortOS

mkdir -p "$T/lib" "$T/cores" "$T/baseos" "$T/res" "$C/System" "$C/Licenses" "$C/Bios"
for d in "Game Boy" "Game Boy Advance" "Game Boy Color" "Game Gear" Genesis \
         "Master System" NES "Neo Geo Pocket" "Neo Geo Pocket Color" SNES TurboGrafx-16; do
	mkdir -p "$C/Roms/$d"
done
mkdir -p "$C/Saves" "$C/Music" "$C/Audiobooks"

# Built here
cp "$OUT/tortosxx.elf" "$OUT/diatom" "$OUT/muse" "$OUT/backlight" "$T/"
cp "$OUT"/lib/* "$T/lib/"
cp "$OUT/cores/snes9x_libretro.so" "$T/cores/"

# The other cores, as TortOS ships them (hash-pinned upstream, unchanged)
for c in fceumm genesis_plus_gx mednafen_ngp mednafen_pce_fast mgba snes9x2010; do
	cp "$PREV/TortOS/cores/${c}_libretro.so" "$T/cores/"
done

# From this repository
R=$REPO/TortOS
cp "$R/sd/h700/launch.sh" "$R/sd/h700/card-check.sh" "$R/sd/h700/usb-mode.sh" \
   "$R/sd/h700/wifi-service.sh" "$R/sd/h700/bt-service.sh" "$R/sd/h700/update-apply.sh" \
   "$R/sd/tortos/bt-alsa.sh" "$T/"
cp "$R/sd/h700/baseos/"* "$T/baseos/"
cp "$R/config/systems.cfg" "$T/systems.cfg"
cp "$R/res/fonts/menu.ttf" "$T/menu.ttf"
cp "$R/res/singles.png" "$T/singles.png"
cp "$R/res/ssl/cacert.pem" "$T/cacert.pem"
cp -r "$R/res/cards" "$T/cards"
cp -r "$R/res/web" "$T/res/web"
cp "$R/res/fonts/menu.ttf" "$T/res/web/menu.ttf"
printf '%s\n' "$VERSION" > "$T/VERSION"
cp "$REPO/build/card/LEIA-ME - Como instalar.txt" "$REPO/build/card/README - How to install.txt" "$C/"

cp "$R/THIRD-PARTY-LICENSES.md" "$C/Licenses/TortOS.md"
cp "$R/THIRD-PARTY-H700.md" "$C/Licenses/TortOS-h700.md"
cp "$REPO/diatom/THIRD-PARTY.md" "$C/Licenses/Diatom.md"
cp "$REPO/LICENSE" "$C/Licenses/GPL-3.0.txt"
cp "$REPO/diatom/LICENSE" "$C/Licenses/MPL-2.0.txt"
cp "$REPO/diatom/vendor/rcheevos/LICENSE" "$C/Licenses/rcheevos-LICENSE.txt"
cp "$R/res/fonts/OFL.txt" "$C/Licenses/OFL.txt"

# From the previous release
for f in SDL2-zlib.txt HarfBuzz-MIT.txt FreeType-FTL.txt snes9x2010-LICENSE.txt LGPL-2.1.txt \
         GPL-2.0.txt genesis_plus_gx-LICENSE.txt snes9x-LICENSE.txt; do
	cp "$PREV/Licenses/$f" "$C/Licenses/"
done
cp -r "$PREV/TortOS/bezels" "$T/bezels"
cp "$REPO/build/card/bezels-LEIA-ME.txt" "$T/bezels/LEIA-ME.txt"
cp "$REPO"/build/card/bezels-720x720/*.png "$T/bezels/"
cp "$PREV/Bios/LEIA-ME.txt" "$C/Bios/"
cp "$REPO/build/card/launch_frontend.sh" "$C/System/"

# Nothing that is only a build's leftover
find "$C" \( -name '.stage*' -o -name '*.last' -o -name '.last' -o -name '.DS_Store' \) -exec rm -rf {} +
# The bezels this release delivers, so an update leaves out the ones the owner
# deleted (update-apply.sh)
(cd "$T/bezels" && ls | LC_ALL=C sort > .shipped)

chmod 755 "$T/tortosxx.elf" "$T/diatom" "$T/muse" "$T/backlight" "$T"/*.sh "$T/baseos/install.sh" \
          "$T/baseos/power-on-tap" "$T/baseos/usb-storage-power" "$C/System/launch_frontend.sh"
rm -f "$ZIP"
(cd "$C" && find . -exec touch -h -d '2026-12-13 12:00:00' {} + && zip -qrX "$ZIP" .)
rm -rf "$STAGE"
echo "$ZIP"
