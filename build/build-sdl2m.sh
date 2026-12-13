set -e
# SDL 2.30.9: https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz
# (sha256 24b574f71c87a763f50704bbb630cbe38298d544a1f890f099a4696b1d6beba4),
# saved in /dl, patched by sdlpatch/mali.patch for the Mali framebuffer.
export CC=aarch64-linux-gnu-gcc
SR=/sysroot
P=/src/build/sdlpatch
rm -rf /w/SDL2-2.30.9 && mkdir -p /w && cd /w && tar xzf /dl/SDL2-2.30.9.tar.gz && cd SDL2-2.30.9
patch -p1 --no-backup-if-mismatch < $P/mali.patch
CFLAGS="-O2 -mcpu=cortex-a53 -I$P -I$SR/usr/include -I$SR/usr/include/aarch64-linux-gnu -DEGL_NO_X11 -DMESA_EGL_NO_X11_HEADERS" LDFLAGS="-L$SR/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,$SR/usr/lib/aarch64-linux-gnu" \
./configure --host=aarch64-linux-gnu --prefix=/opt/h700 --enable-video --enable-video-vivante --enable-video-opengles --enable-video-opengles2 --disable-video-opengl --disable-video-x11 --disable-video-wayland --disable-video-kmsdrm --disable-video-vulkan --disable-video-rpi \
 --disable-pulseaudio --disable-pipewire --disable-jack --disable-sndio --disable-oss --disable-esd --disable-arts --disable-nas --enable-alsa --disable-alsa-shared --disable-libudev --disable-dbus --disable-ime --disable-ibus --disable-fcitx --disable-hidapi --disable-static >/tmp/cfg.log 2>&1 || { tail -30 /tmp/cfg.log; exit 1; }
grep -E 'Video drivers' /tmp/cfg.log
make -j"$(nproc)" >/tmp/mk.log 2>&1 || { grep -m10 -B2 error /tmp/mk.log; exit 1; }
make install >/dev/null
mkdir -p /out/lib
cp -L /opt/h700/lib/libSDL2-2.0.so.0 /out/lib/libSDL2-2.0.so.0
