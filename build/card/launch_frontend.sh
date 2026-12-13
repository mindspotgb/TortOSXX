#!/bin/sh
# BaseOS starts this. A TortOSXX update waiting, or one on trial, is put in
# place or taken back first (TortOS/update-apply.sh, copied to .update/).
if [ -f /mnt/SDCARD/.update/apply.sh ]; then
	/bin/sh /mnt/SDCARD/.update/apply.sh
	export TORTOS_APPLIED=1
fi
exec /bin/sh /mnt/SDCARD/TortOS/launch.sh
