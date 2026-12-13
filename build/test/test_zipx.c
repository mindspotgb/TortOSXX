/* Host test: the zip extractor (src/zipx.c), on the zips mkfixtures.py
 * makes. A zip that breaks a rule must write nothing at all. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "zipx.h"

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("ok   %s\n", what); \
	else { printf("FAIL %s\n", what); fails++; } \
} while (0)

static int count_entries(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int n = 0;

	if (!d) return -1;
	while ((e = readdir(d)))
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
	closedir(d);
	return n;
}

static long long file_size(const char *p)
{
	struct stat st;
	return stat(p, &st) == 0 ? (long long)st.st_size : -1;
}

/* Unpack zip into a fresh dest; the zipx_step result at the end. */
static int unpack(const char *zip, const char *dest, char *why, size_t n)
{
	zipx *z;
	int r;
	long long done = 0;

	zipx_rmtree(dest);
	mkdir(dest, 0755);
	if (!(z = zipx_open(zip, why, n))) return -2;
	while ((r = zipx_step(z, dest, 100 * 1024, &done, why, n)) == 1)
		;
	zipx_close(z);
	return r;
}

int main(int argc, char **argv)
{
	const char *dir = argv[1];
	char zip[1024], dest[1024], p[1200], why[160];
	static const char *evil[] = {
		"evil-dotdot.zip", "evil-abs.zip", "evil-backslash.zip", "evil-dot.zip",
		"evil-empty-part.zip", "evil-colon.zip", "evil-dotdot-end.zip", "evil-control.zip",
		"evil-symlink.zip", "not-a-zip.zip",
	};

	if (argc < 2) return 2;
	snprintf(dest, sizeof dest, "%s/card/.update/stage", dir);
	snprintf(p, sizeof p, "%s/card", dir);
	zipx_rmtree(p);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/card/.update", dir);
	mkdir(p, 0755);

	/* A good one, in small slices */
	snprintf(zip, sizeof zip, "%s/good.zip", dir);
	{
		zipx *z = zipx_open(zip, why, sizeof why);
		if (!z) printf("     (%s)\n", why);
		CHECK(z && zipx_count(z) == 7, "good.zip: seven entries");
		CHECK(z && zipx_total(z) == 11 + 4 + 3 * 1024 * 1024 + 3 + 10 + 8, "good.zip: its unpacked size");
		zipx_close(z);
	}
	CHECK(unpack(zip, dest, why, sizeof why) == 0, "good.zip unpacks");
	snprintf(p, sizeof p, "%s/TortOS/tortosxx.elf", dest);
	CHECK(file_size(p) == 4 + 3 * 1024 * 1024, "the large file is whole");
	CHECK(access(p, X_OK) == 0, "its exec bit is kept");
	snprintf(p, sizeof p, "%s/README - How to install.txt", dest);
	CHECK(file_size(p) == 8, "a name with spaces");
	snprintf(p, sizeof p, "%s/empty.txt", dest);
	CHECK(file_size(p) == 0, "an empty file");
	snprintf(p, sizeof p, "%s/TortOS/bezels/GB.png", dest);
	CHECK(file_size(p) == 3, "a file two folders down");

	snprintf(zip, sizeof zip, "%s/stored.zip", dir);
	CHECK(unpack(zip, dest, why, sizeof why) == 0, "a stored (uncompressed) zip unpacks");
	snprintf(p, sizeof p, "%s/a/b/c.txt", dest);
	CHECK(file_size(p) == 12, "its folders are made");

	/* Each bad one: refused before a byte is written */
	for (size_t i = 0; i < sizeof evil / sizeof evil[0]; i++) {
		char what[400];
		int r;

		snprintf(zip, sizeof zip, "%s/%s", dir, evil[i]);
		r = unpack(zip, dest, why, sizeof why);
		snprintf(what, sizeof what, "%s refused, nothing written (%s)", evil[i], why);
		CHECK(r == -2 && count_entries(dest) == 0, what);
	}
	snprintf(p, sizeof p, "%s/card/etc", dir);
	CHECK(access(p, F_OK) != 0, "nothing escaped the stage folder");
	snprintf(p, sizeof p, "%s/card/.update/x", dir);
	CHECK(access(p, F_OK) != 0, "nothing beside it either");

	snprintf(zip, sizeof zip, "%s/bad-crc.zip", dir);
	CHECK(unpack(zip, dest, why, sizeof why) == -1, "a damaged file stops the unpacking");
	printf("     (%s)\n", why);

	/* The names on their own */
	CHECK(zipx_name_ok("TortOS/lib/libSDL2-2.0.so.0"), "name: a library");
	CHECK(zipx_name_ok("LEIA-ME - Como instalar.txt"), "name: spaces");
	CHECK(zipx_name_ok("TortOS/.shipped"), "name: a dot file");
	CHECK(!zipx_name_ok(""), "name: empty");
	CHECK(!zipx_name_ok("a/../b"), "name: .. in the middle");
	CHECK(!zipx_name_ok(".."), "name: ..");
	CHECK(!zipx_name_ok("/a"), "name: absolute");

	printf("%s: %d failed\n", fails ? "FAILED" : "passed", fails);
	return fails != 0;
}
