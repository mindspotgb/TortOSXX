set -e
SR=/sysroot
rm -rf /w/muse && mkdir -p /w/muse && cd /src/TortOS
aarch64-linux-gnu-gcc -O2 -mcpu=cortex-a53 -Wall -Wno-unused-parameter -std=gnu11 -D_GNU_SOURCE \
 -I/ff/out/include -I$SR/usr/include -I$SR/usr/include/aarch64-linux-gnu -Isrc \
 -o /w/muse/muse src/muse/*.c src/epub.c -L/ff/out/lib -L$SR/usr/lib/aarch64-linux-gnu \
 -Wl,-rpath-link,$SR/usr/lib/aarch64-linux-gnu -Wl,-rpath-link,/ff/out/lib \
 -lavformat -lavcodec -lavfilter -lswresample -lavutil -lasound -lpthread -lz -lm >/tmp/cc-muse.log 2>&1 || { grep -E "error|undefined" /tmp/cc-muse.log | head; exit 1; }
cp /w/muse/muse /out/muse
