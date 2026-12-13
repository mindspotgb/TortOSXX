TortOS on BaseOS (Anbernic H700 handhelds) - system changes
============================================================

At its first start TortOS changes four things in BaseOS 1.5.5. launch.sh runs
install.sh, which saves the originals to /data/tortos/baseos-backup first.
Running it more than once is safe. Its log is /data/tortos/baseos-install.log.

  usb-id     USB-storage mode uses product id 4e4f, so Windows mounts the card
             (/usr/sbin/usb-gadget-adb). Takes effect at the next start.
  usb-power  In USB-storage mode a short POWER press switches the device off,
             once the computer has ejected the card (/usr/sbin/frontend-session,
             /usr/sbin/usb-storage-power). Takes effect at the next start.
  power-tap  A short POWER tap (128 ms instead of 1 s) switches the device on
             (/usr/sbin/power-on-tap, run by /etc/init.d/dev at each start).
  bootlogo   The TortOS logo on the boot screen (bootlogo.bmp on the boot
             partition, /dev/mmcblk0p2), in the size of the model's screen:
             640x480, 720x480 (RG34XX, RG34XX SP, RG SP) or 720x720
             (RG CubeXX). The RG28XX keeps its own logo.

The model comes from BaseOS (/etc/baseos-release). A BaseOS file is patched
only when it is the exact 1.5.5 file. Any other file
is left alone and the log says so. If a BaseOS update puts its own files back,
the next start applies the changes again.

Install
  1. Flash BaseOS 1.5.5 and start it once.
  2. Copy TortOS to the card (TortOS/ and System/launch_frontend.sh).
  3. Start the device. The changes are applied while TortOS starts.

Undo
  Create an empty file named UNDO in TortOS/baseos/ and restart. BaseOS gets
  its original files, logo and POWER timing back, and the file becomes
  UNDO.done. TortOS keeps working without the changes. To apply them again,
  create a file named APPLY in the same folder and restart.

From a shell (adb or ssh, as root):
  sh /mnt/SDCARD/TortOS/baseos/install.sh status|apply|undo

Files
  install.sh          the installer
  usb-storage-power   POWER handler for USB-storage mode (shell script)
  power-on-tap        sets PMIC AXP717 REG 0x26 ONLEVEL (static aarch64 binary;
                      source: power-on-tap.c). It refuses to write unless the
                      register holds the value it was checked on.
  bootlogo-*.bmp      the boot logo in each screen size, 24-bit BMP
