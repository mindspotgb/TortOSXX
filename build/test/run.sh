#!/bin/sh
# The updater's host tests: the release feed's parser and version rules
# against GitHub's real answer, the zip extractor against bad zips, and the
# card swap and rollback on a fake card. Needs gcc, zlib and python3.
#
#   sh build/test/run.sh
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
T=$REPO/build/test
W=$(mktemp -d)
S=$REPO/TortOS/src
CC=${CC:-gcc}
CFLAGS="-std=gnu11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -O1 -I$S -DTORTOS_VERSION=\"test\""
fail=0

python3 -I "$T/mkfixtures.py" "$T/fixtures" "$W/gen"

echo "== update.c"
$CC $CFLAGS -o "$W/test_update" "$T/test_update.c" "$S/update.c" "$S/rajson.c" "$S/atomic.c" "$S/net.c"
"$W/test_update" "$T/fixtures" "$W/gen" || fail=1

echo "== zipx.c"
$CC $CFLAGS -o "$W/test_zipx" "$T/test_zipx.c" "$S/zipx.c" -lz
"$W/test_zipx" "$W/gen" || fail=1

echo "== update-apply.sh"
sh "$T/test_apply.sh" "$REPO" || fail=1

rm -rf "$W"
[ $fail = 0 ] && echo "ALL PASSED" || echo "SOME FAILED"
exit $fail
