# Proof that every binary in $1 is new and fits BaseOS 1.5.5: its hash, what
# `file` says, what it needs, and the newest glibc symbol it asks for (no more
# than 2.35).
set -e
D=${1:-/out}
fail=0
cd "$D"
for f in tortosxx.elf diatom muse backlight cores/*.so lib/*; do
	[ -f "$f" ] || { echo "MISSING $f"; fail=1; continue; }
	g=$(aarch64-linux-gnu-readelf -V "$f" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)
	echo "$(sha256sum "$f")"
	echo "    $(file -b "$f" | cut -c1-110)"
	echo "    needs: $(aarch64-linux-gnu-readelf -d "$f" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ')"
	echo "    runpath: $(aarch64-linux-gnu-readelf -d "$f" | sed -n 's/.*(R.*PATH).*\[\(.*\)\]/\1/p')"
	echo "    newest glibc: ${g:-none}"
	if [ -n "$g" ] && [ "$(printf '%s\nGLIBC_2.35\n' "$g" | sort -V | tail -1)" != GLIBC_2.35 ]; then
		echo "    ** needs a glibc newer than 2.35"; fail=1
	fi
done
echo "== version in tortosxx.elf: $(aarch64-linux-gnu-strings tortosxx.elf | grep 'TortOSXX/[0-9]' | head -1)"
aarch64-linux-gnu-strings tortosxx.elf | grep -q 'TortOSXX/2.5.1-h700' || { echo "** tortosxx.elf is not 2.5.1-h700"; fail=1; }
exit $fail
