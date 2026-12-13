set -e
# SDL_image 2.8.2: https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.2/SDL2_image-2.8.2.tar.gz
# (sha256 8f486bbfbcf8464dd58c9e5d93394ab0255ce68b51c5a966a918244820a76ddc).
# PNG, JPEG and the rest through its own stb_image: no other library needed.
SR=/sysroot
rm -rf /w/SDL2_image-2.8.2 && mkdir -p /w && cd /w && tar xzf /dl/SDL2_image-2.8.2.tar.gz && cd SDL2_image-2.8.2
CC=aarch64-linux-gnu-gcc CFLAGS="-O2 -mcpu=cortex-a53" PKG_CONFIG_PATH=/opt/h700/lib/pkgconfig PKG_CONFIG_LIBDIR=/opt/h700/lib/pkgconfig \
SDL2_CONFIG=/opt/h700/bin/sdl2-config \
./configure --host=aarch64-linux-gnu --prefix=/opt/h700 --with-sdl-prefix=/opt/h700 --disable-static \
 --enable-stb-image --disable-avif --disable-jxl --disable-tif --disable-webp --disable-sixel --disable-png-shared --disable-jpg-shared >/tmp/cfg-img.log 2>&1 || { tail -30 /tmp/cfg-img.log; exit 1; }
make -j"$(nproc)" >/tmp/mk-img.log 2>&1 || { grep -m10 -B2 error /tmp/mk-img.log; exit 1; }
make install >/dev/null
cp -L /opt/h700/lib/libSDL2_image-2.0.so.0 /out/lib/libSDL2_image-2.0.so.0
