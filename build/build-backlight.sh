set -e
# The panel light switch the scripts use: no libc, a few syscalls.
aarch64-linux-gnu-gcc -Os -nostdlib -static -fno-stack-protector -o /out/backlight /src/build/backlight.c
