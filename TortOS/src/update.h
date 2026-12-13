/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TORTOS_UPDATE_H
#define TORTOS_UPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* TortOSXX updating itself over Wi-Fi: is there a newer release, and exactly
 * which file is it.
 *
 * The answer comes from GitHub's API for the latest release of
 * mindspotgb/TortOSXX. A release is tagged v<version>, where the version is
 * numbers joined by dots and the suffix -h700 ("2.5.1-h700"), and carries one
 * file, the card's zip, TortOSXX-<version>.zip. Its SHA-256 is taken from two
 * places that must agree: the digest GitHub keeps for the file, and the line
 * "**SHA-256:** `<64 hex>`" in the release notes.
 *
 * The device downloads the zip into .update/ on the card, unpacks it into
 * .update/stage/ (src/zipx.h) and leaves .update/request; launch.sh's
 * update-apply.sh puts it in place at the next start, and puts the old one
 * back if the new one never reaches its first frame.
 *
 * Nothing here draws or knows which device it runs on, so all of it builds
 * and is checked on a PC (build/test). */

/* Where the answer comes from. A test build can point it elsewhere
 * (-DUPDATE_FEED=...), to try an update against a release served locally, and
 * may then download over plain http. Nothing on the card can change it. */
#ifdef UPDATE_FEED
#define UPDATE_FEED_IS_DEV 1
#else
#define UPDATE_FEED "https://api.github.com/repos/mindspotgb/TortOSXX/releases/latest"
#define UPDATE_FEED_IS_DEV 0
#endif

/* The releases' page, for anything that names where updates come from. */
#ifndef UPDATE_FILES
#define UPDATE_FILES "https://github.com/mindspotgb/TortOSXX/releases"
#endif

/* The one suffix a release for these handhelds carries. A release with any
 * other, or none, is never offered. */
#define UPDATE_SUFFIX "-h700"

/* At most one check a day: a menu opened between checks shows the answer
 * kept on the card. */
#define UPDATE_CHECK_EVERY_S (24 * 60 * 60)

typedef struct {
	char      version[24];    /* "2.5.1-h700": the release's tag, less its v */
	char      file[96];       /* TortOSXX-2.5.1-h700.zip */
	char      url[512];       /* where to download it */
	long long size;           /* its size in bytes */
	char      sha256[65];     /* its SHA-256: GitHub's digest, as the notes give it */
} update_release;

typedef enum {
	UPDATE_UNKNOWN = -1,   /* no answer: offline, refused, or a reply that won't read */
	UPDATE_CURRENT = 0,    /* the latest release is this version, or older */
	UPDATE_WAITING = 1,    /* a newer release, described in update_release */
} update_state;

/* Read a reply from UPDATE_FEED. True, with *out filled, when it is a release
 * (not a draft or a prerelease) tagged v<numbers>-h700, which carries
 * TortOSXX-<version>.zip with a size, a download address and GitHub's
 * SHA-256, and whose notes give that same SHA-256 on a "**SHA-256:**" line
 * (every such line, and at least one). False otherwise, with the reason in
 * why. Says nothing about whether the release is newer. device is checked
 * for form only: one zip serves every H700 model. */
bool update_parse(const char *json, size_t len, const char *device,
                  update_release *out, char *why, size_t whyn);

/* Whether candidate is a later version than installed. A version is one to
 * four numbers joined by dots, then a suffix ("2.5.1-h700"). Only the numbers
 * are compared, number by number, so 2.10.0 is later than 2.9.0 and 2.1 is
 * the same as 2.1.0. The candidate's suffix must be exactly UPDATE_SUFFIX;
 * the installed one's may be anything. False when either isn't a version, so
 * a development build calling itself "local" is never offered anything. */
bool update_is_newer(const char *candidate, const char *installed);

/* The answer kept on the card: when it was asked, for which installed
 * version, and what came back. key=value lines, replaced whole. */
bool update_cache_write(const char *path, time_t when, const char *installed,
                        update_state state, const update_release *r);

/* That answer, if it still stands: asked within the last day, by this same
 * installed version (after an update it no longer does), and readable whole.
 * A clock that has gone backwards past it makes it stale too. False when there
 * is no answer to show, and the check should be made. */
bool update_cache_read(const char *path, time_t now, const char *installed,
                       update_state *state, update_release *r);

/* The same answer whatever its age, for showing: "2.2.0 available" stays
 * true until a newer check says otherwise. Still only for this installed
 * version, and held to the same rules. */
bool update_cache_peek(const char *path, const char *installed,
                       update_state *state, update_release *r);

/* The whole check: ask UPDATE_FEED, read the reply, decide, and keep the
 * answer in cache_path. Blocks for up to timeout_s, so it's for a worker or a
 * screen that says it is checking, never a frame loop. An UPDATE_UNKNOWN
 * isn't kept, so a failed check is tried again next time rather than
 * tomorrow. */
update_state update_check(const char *device, const char *installed,
                          const char *cache_path, time_t now, int timeout_s,
                          update_release *out, char *why, size_t whyn);

/* Read a reply that has already arrived (the System Update screen fetches
 * it without blocking), decide, and keep the answer, as update_check does
 * after its fetch. */
update_state update_answer(const char *json, size_t len, const char *device,
                           const char *installed, const char *cache_path, time_t now,
                           update_release *out, char *why, size_t whyn);

/* Whether the release notes give sha256: at least one line
 * "**SHA-256:** `<64 hex>`", and every such line with this one. The second
 * source for a download, beside GitHub's digest. */
bool update_notes_sha256(const char *notes, const char *sha256);

/* An update the Down To The Wire page offers. Not used on the H700 (the page
 * takes no updates there; see xfer_screen_over), kept to the same rules: file
 * must be TortOSXX-<version>.zip for a version later than installed. */
bool update_offer(const char *file, const char *version, const char *size,
                  const char *sha256, const char *device, const char *installed,
                  update_release *out, char *why, size_t whyn);

/* .update/request for update-apply.sh: file, version, device, size and sha256
 * as key=value lines, replaced whole. Written only once the zip is unpacked
 * whole into .update/stage/. */
bool update_request_write(const char *path, const char *device, const update_release *r);

/* The one line update-apply.sh leaves in .update/result. */
typedef enum {
	UPDATE_RESULT_NONE,        /* no line, or not one of the updater's */
	UPDATE_RESULT_DONE,        /* "updated to TortOSXX <version>" */
	UPDATE_RESULT_UNTOUCHED,   /* "not updated, nothing written: <why>" */
	UPDATE_RESULT_FAILED,      /* "FAILED after writing: ..." */
	UPDATE_RESULT_ROLLED_BACK, /* "rolled back to <version>: <why>" */
} update_result;

/* Which outcome a line says, with its detail (the version, or why) in
 * detail. */
update_result update_result_parse(const char *line, char *detail, size_t n);

/* Whether the battery will see an update through: on the charger, or above
 * the point the low-battery dot shows at. A device whose battery can't be
 * read is let through: there is none to run out. */
#define UPDATE_BATTERY_MIN_PCT 10
bool update_battery_ok(bool readable, bool charging, int pct);

/* Free space the card needs before a download starts: the zip, what it
 * unpacks to (judged by the zip's size until it is here: the release's files
 * unpack to about four times it) and room to spare. zipx_total gives the
 * exact figure once it is. */
long long update_room_needed(long long zip_size);

/* ---- The shelf's own check, and its toast ----
 *
 * The shelf asks UPDATE_FEED by itself, so an update shows up without anyone
 * opening System Update. Never more than once a day: what it checks against
 * is the answer kept on the card, which update_cache_read calls stale after a
 * day. These are the rules, apart from the shelf so build/test can step
 * through them. */
typedef struct {
	bool wifi;    /* Wi-Fi was connected at the last pass */
	bool armed;   /* a check may start; true from the launcher's start */
} update_bg;

/* One pass of the shelf. wifi: connected now. slot_free: nothing else holds
 * the one network request (src/net.h). Armed at the start and again whenever
 * Wi-Fi joins; the shelf also arms it after a game. True means look at the
 * kept answer and ask if it is stale, and either way it disarms, so a check
 * that fails or is given up waits for the next arming rather than asking
 * again every pass. */
bool update_bg_due(update_bg *bg, bool wifi, bool slot_free);

/* Whether the shelf shows "Update available": one waiting, Wi-Fi connected,
 * and not shown already since this boot. */
bool update_toast_due(update_state state, bool wifi, bool shown);

#endif
