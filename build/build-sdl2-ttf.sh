set -e
# SDL_ttf 2.22.0: https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.22.0/SDL2_ttf-2.22.0.tar.gz
# (sha256 d48cbd1ce475b9e178206bf3b72d56b66d84d44f64ac05803328396234d67723),
# with the FreeType and HarfBuzz it bundles built in.
rm -rf /w/SDL2_ttf-2.22.0 && mkdir -p /w && cd /w && tar xzf /dl/SDL2_ttf-2.22.0.tar.gz && cd SDL2_ttf-2.22.0
CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ CFLAGS="-O2 -mcpu=cortex-a53" CXXFLAGS="-O2 -mcpu=cortex-a53" \
PKG_CONFIG_PATH=/opt/h700/lib/pkgconfig PKG_CONFIG_LIBDIR=/opt/h700/lib/pkgconfig SDL2_CONFIG=/opt/h700/bin/sdl2-config \
./configure --host=aarch64-linux-gnu --prefix=/opt/h700 --with-sdl-prefix=/opt/h700 --disable-static \
 --enable-freetype-builtin --enable-harfbuzz --enable-harfbuzz-builtin >/tmp/cfg-ttf.log 2>&1 || { tail -30 /tmp/cfg-ttf.log; exit 1; }
make -j"$(nproc)" >/tmp/mk-ttf.log 2>&1 || { grep -m10 -B2 error /tmp/mk-ttf.log; exit 1; }
make install >/dev/null
cp -L /opt/h700/lib/libSDL2_ttf-2.0.so.0 /out/lib/libSDL2_ttf-2.0.so.0
