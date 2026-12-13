/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TORTOS_ZIPX_H
#define TORTOS_ZIPX_H

#include <stdbool.h>
#include <stddef.h>

/* Unpacking a release zip onto the card, with zlib and nothing else: the
 * system's unzip is not on every BaseOS, and this one is held to rules the
 * release's own zip always meets.
 *
 * Every name in the archive is checked before anything is written: a name
 * that starts with '/', has a '..' or '.' part, an empty part, a backslash, a
 * ':' or a control character refuses the whole zip, and so does a symbolic
 * link, an encrypted entry, Zip64, or a method other than stored or deflate.
 * Each file's size and CRC-32 are checked as it is written.
 *
 * zipx_step does a slice of the work and returns, so a screen can keep
 * drawing and answering buttons while a large file is unpacked. */

typedef struct zipx zipx;

/* Open the zip and read its central directory. NULL, with the reason in why,
 * when it can't be read or any entry breaks the rules above. */
zipx *zipx_open(const char *path, char *why, size_t whyn);

/* What it unpacks to, in bytes, and how many entries it has. */
long long zipx_total(const zipx *z);
int       zipx_count(const zipx *z);

/* Unpack about `budget` bytes more into dest, which must exist. 1: more to
 * do; 0: everything is written; -1: it failed, with the reason in why. Bytes
 * written so far in *done, if done is given. */
int zipx_step(zipx *z, const char *dest, long long budget, long long *done,
              char *why, size_t whyn);

void zipx_close(zipx *z);

/* Whether an entry's name is one zipx would write. */
bool zipx_name_ok(const char *name);

/* Remove a directory and everything under it, without following links.
 * True when nothing of it is left. */
bool zipx_rmtree(const char *path);

#endif
