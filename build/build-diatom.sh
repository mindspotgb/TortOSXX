set -e
SR=/sysroot
export PKG_CONFIG_PATH=/opt/h700/lib/pkgconfig PKG_CONFIG_LIBDIR=/opt/h700/lib/pkgconfig PKG_CONFIG_SYSROOT_DIR=
rm -rf /w/diatom && cp -a /src/diatom /w/diatom && cd /w/diatom
make clean >/dev/null 2>&1 || true
CFLAGS="-mcpu=cortex-a53 -I$SR/usr/include -I$SR/usr/include/aarch64-linux-gnu" LDFLAGS="-L$SR/usr/lib/aarch64-linux-gnu -L/opt/h700/lib -Wl,-rpath-link,$SR/usr/lib/aarch64-linux-gnu -Wl,-rpath,\$ORIGIN/lib" make PORT=h700 CC=aarch64-linux-gnu-gcc -j"$(nproc)" >/tmp/mk-diatom.log 2>&1 || { grep -E 'error|Error' /tmp/mk-diatom.log | head -30; exit 1; }
grep -E 'warning' /tmp/mk-diatom.log | head -20 || true
cp build/h700/diatom /out/diatom
