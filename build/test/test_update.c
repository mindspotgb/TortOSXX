/* Host test: the release feed's parser and the version rules (src/update.c),
 * against GitHub's real answer for the latest release and copies of it
 * changed by mkfixtures.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "update.h"

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("ok   %s\n", what); \
	else { printf("FAIL %s\n", what); fails++; } \
} while (0)

static char *slurp(const char *dir, const char *name, size_t *len)
{
	char path[1024];
	FILE *f;
	char *buf;
	long n;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "rb"))) { printf("FAIL can't read %s\n", path); exit(1); }
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (fread(buf, 1, (size_t)n, f) != (size_t)n) exit(1);
	buf[n] = '\0';
	fclose(f);
	*len = (size_t)n;
	return buf;
}

/* Parse one fixture; true when it reads as a release. */
static bool parse(const char *dir, const char *name, update_release *r, char *why, size_t n)
{
	size_t len;
	char *json = slurp(dir, name, &len);
	bool ok = update_parse(json, len, "rg35xxh", r, why, n);

	free(json);
	return ok;
}

int main(int argc, char **argv)
{
	const char *real = argv[1], *gen = argv[2];
	update_release r;
	char why[200];
	char cache[1024];
	update_state st;

	if (argc < 3) return 2;

	/* GitHub's real answer, as it is */
	CHECK(parse(real, "releases-latest-2.4.0-h700.json", &r, why, sizeof why), "real reply parses");
	CHECK(!strcmp(r.version, "2.4.0-h700"), "real reply: version 2.4.0-h700");
	CHECK(!strcmp(r.file, "TortOSXX-2.4.0-h700.zip"), "real reply: the zip's name");
	CHECK(r.size == 11263688, "real reply: the zip's size");
	CHECK(!strcmp(r.sha256, "9b4006117642a92b2f00e1ce707d2ca871c0c62551d96bf761009e10e2d42596"),
	      "real reply: digest and notes agree");
	CHECK(!strcmp(r.url, "https://github.com/mindspotgb/TortOSXX/releases/download/"
	                     "v2.4.0-h700/TortOSXX-2.4.0-h700.zip"), "real reply: download address");
	CHECK(!update_is_newer(r.version, "2.5.0-h700"), "2.4.0-h700 not offered to 2.5.0-h700");
	CHECK(update_is_newer(r.version, "2.3.0-h700"), "2.4.0-h700 offered to 2.3.0-h700");

	/* What a 2.5.1-h700 release would look like */
	CHECK(parse(gen, "newer.json", &r, why, sizeof why), "2.5.1-h700 parses");
	CHECK(update_is_newer(r.version, "2.5.0-h700"), "2.5.1-h700 offered to 2.5.0-h700");

	/* Refused */
	CHECK(!parse(gen, "notes-mismatch.json", &r, why, sizeof why), "refused: notes give another SHA-256");
	printf("     (%s)\n", why);
	CHECK(!parse(gen, "notes-missing.json", &r, why, sizeof why), "refused: notes give no SHA-256");
	CHECK(!parse(gen, "notes-two-differ.json", &r, why, sizeof why), "refused: two notes lines disagree");
	CHECK(!parse(gen, "no-digest.json", &r, why, sizeof why), "refused: no digest");
	CHECK(!parse(gen, "prerelease.json", &r, why, sizeof why), "refused: prerelease");
	CHECK(!parse(gen, "draft.json", &r, why, sizeof why), "refused: draft");
	CHECK(!parse(gen, "other-suffix.json", &r, why, sizeof why), "refused: tag with another suffix");
	printf("     (%s)\n", why);
	CHECK(!parse(gen, "no-suffix.json", &r, why, sizeof why), "refused: tag with no suffix");
	CHECK(!parse(gen, "wrong-asset.json", &r, why, sizeof why), "refused: no TortOSXX-<version>.zip");
	CHECK(!parse(gen, "http-url.json", &r, why, sizeof why), "refused: plain http download");
	CHECK(parse(gen, "upper-notes.json", &r, why, sizeof why), "notes in upper case still agree");

	/* Versions */
	CHECK(update_is_newer("2.5.1-h700", "2.5.0-h700"), "2.5.1-h700 > 2.5.0-h700");
	CHECK(update_is_newer("2.10.0-h700", "2.9.0-h700"), "2.10.0 > 2.9.0");
	CHECK(update_is_newer("3.0-h700", "2.99.99-h700"), "3.0 > 2.99.99");
	CHECK(!update_is_newer("2.5.0-h700", "2.5.0-h700"), "same version: not newer");
	CHECK(!update_is_newer("2.5-h700", "2.5.0-h700"), "2.5 is 2.5.0");
	CHECK(!update_is_newer("2.4.9-h700", "2.5.0-h700"), "older: not newer");
	CHECK(!update_is_newer("2.6.0", "2.5.0-h700"), "no suffix: never offered");
	CHECK(!update_is_newer("2.6.0-brick", "2.5.0-h700"), "another suffix: never offered");
	CHECK(!update_is_newer("2.6.0-h700x", "2.5.0-h700"), "a longer suffix: never offered");
	CHECK(!update_is_newer("2.6.0-h700", "local"), "a build called local: nothing");
	CHECK(update_is_newer("2.6.0-h700", "2.5.0"), "installed without suffix: compared by numbers");
	CHECK(!update_is_newer("v2.6.0-h700", "2.5.0-h700"), "a v is not a version");

	/* The answer kept on the card */
	snprintf(cache, sizeof cache, "%s/update-check", gen);
	parse(gen, "newer.json", &r, why, sizeof why);
	CHECK(update_cache_write(cache, 1000, "2.5.0-h700", UPDATE_WAITING, &r), "cache written");
	{
		update_release c;
		CHECK(update_cache_read(cache, 1000 + 60, "2.5.0-h700", &st, &c) && st == UPDATE_WAITING &&
		      !strcmp(c.sha256, r.sha256) && !strcmp(c.file, r.file), "cache read back");
		CHECK(!update_cache_read(cache, 1000 + 86400, "2.5.0-h700", &st, &c), "cache stale after a day");
		CHECK(!update_cache_read(cache, 1000 + 60, "2.5.1-h700", &st, &c), "cache is for one installed version");
	}

	/* The result line */
	{
		char d[100];
		CHECK(update_result_parse("updated to TortOSXX 2.5.1-h700\n", d, sizeof d) == UPDATE_RESULT_DONE &&
		      !strcmp(d, "2.5.1-h700"), "result: updated");
		CHECK(update_result_parse("rolled back to 2.5.0-h700: x", d, sizeof d) == UPDATE_RESULT_ROLLED_BACK,
		      "result: rolled back");
		CHECK(update_result_parse("not updated, nothing written: y", d, sizeof d) == UPDATE_RESULT_UNTOUCHED,
		      "result: untouched");
	}

	printf("%s: %d failed\n", fails ? "FAILED" : "passed", fails);
	return fails != 0;
}
