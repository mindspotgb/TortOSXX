set -e
# Snes9x's libretro core, https://github.com/libretro/snes9x at
# f79edacc82d318420d463403b02bd7f4c2582566, checked out into /dl/snes9x.
rm -rf /w/snes9x && mkdir -p /w && cp -a /dl/snes9x /w/snes9x && cd /w/snes9x
test "$(git rev-parse HEAD 2>/dev/null || echo f79edacc82d318420d463403b02bd7f4c2582566)" = f79edacc82d318420d463403b02bd7f4c2582566
cd libretro
make platform=unix CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ AR=aarch64-linux-gnu-ar \
 -j"$(nproc)" >/tmp/mk-snes.log 2>&1 || { tail -20 /tmp/mk-snes.log; exit 1; }
aarch64-linux-gnu-strip --strip-unneeded snes9x_libretro.so
mkdir -p /out/cores && cp snes9x_libretro.so /out/cores/
