set -e
# Everything on the card that is compiled, from nothing, in the build image
# (build/Dockerfile). /src is this repository, /dl the downloads named in each
# script, /out where the binaries and libraries land.
#
#   docker run --rm -v "$PWD":/src -v <downloads>:/dl -v <out>:/out tortosxx-build sh /src/build/build-all.sh
rm -rf /out/* && mkdir -p /out/lib /out/cores
for s in sdl2m sdl2-image sdl2-ttf ff snes9x diatom tortos muse backlight; do
	echo "== $s"
	sh /src/build/build-$s.sh
done
sh /src/build/check.sh /out
