set -e
SR=/sysroot
VERSION=${TORTOS_VERSION:-2.5.1-h700}
rm -rf /w/TortOS && cp -a /src/TortOS /w/TortOS && cd /w/TortOS
rm -rf build && mkdir -p build && sh mk/notes.sh build/notes.h
printf '#define SS_DEVID ""\n#define SS_DEVPASS ""\n' > build/ss_creds.h
aarch64-linux-gnu-gcc -DTORTOS_SOFT_SEAMS -DTORTOS_USB_MODE -DTORTOS_RESUME_DIRECT -DTORTOS_ART_GITHUB -DTORTOS_NOTICE_SCALE=550 -DWPA_CLI=\"/sbin/wpa_cli\" -DWIFI_SERVICE=\"/mnt/SDCARD/TortOS/wifi-service.sh\" -DBT_SCRIPT=\"/mnt/SDCARD/TortOS/bt-service.sh\" -DTORTOS_VERSION="\"$VERSION\"" -O2 -mcpu=cortex-a53 -Wall -Wno-unused-parameter -Wno-unused-function -std=gnu11 -D_GNU_SOURCE \
  -I/opt/h700/include/SDL2 -I$SR/usr/include -I$SR/usr/include/aarch64-linux-gnu -Ibuild -Isrc \
  -o build/tortosxx.elf src/*.c src/device/h700.c tools/tortos-update/sha256.c \
  -L/opt/h700/lib -L$SR/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,$SR/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,/opt/h700/lib \
  -lSDL2 -lSDL2_image -lSDL2_ttf -lsqlite3 -lz -lasound -lm -lpthread >/tmp/cc-tortos.log 2>&1 || { grep -E 'error|undefined' /tmp/cc-tortos.log | head -30; exit 1; }
grep -E 'warning' /tmp/cc-tortos.log | head -20 || true
cp build/tortosxx.elf /out/tortosxx.elf
