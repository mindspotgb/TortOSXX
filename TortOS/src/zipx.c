/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Unpacking a release zip onto the card (src/zipx.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "zipx.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define NAME_MAX_LEN 400
#define ENTRIES_MAX  20000
#define CHUNK        (64 * 1024)

typedef struct {
	char     *name;
	uint32_t  crc, csize, usize, local;
	uint16_t  method;
	bool      dir, exec;
} entry;

struct zipx {
	int       fd;
	long long file_size, total, done;
	entry    *e;
	int       n;
	/* The entry being written */
	int       cur;
	bool      open;
	int       out;
	long long in_left, out_left;
	uint32_t  crc;
	z_stream  zs;
	bool      zs_on;
	unsigned char in[CHUNK], buf[CHUNK];
};

static void say(char *why, size_t whyn, const char *fmt, const char *arg)
{
	if (why && whyn) snprintf(why, whyn, fmt, arg ? arg : "");
}

static uint16_t le16(const unsigned char *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const unsigned char *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static bool read_at(int fd, long long off, void *buf, size_t n)
{
	size_t got = 0;

	while (got < n) {
		ssize_t r = pread(fd, (char *)buf + got, n - got, (off_t)(off + (long long)got));
		if (r <= 0) return false;
		got += (size_t)r;
	}
	return true;
}

bool zipx_name_ok(const char *name)
{
	const char *p = name, *part;
	size_t len;

	if (!name || !*name || (len = strlen(name)) > NAME_MAX_LEN || name[0] == '/') return false;
	for (const char *c = name; *c; c++)
		if ((unsigned char)*c < 0x20 || *c == 0x7f || *c == '\\' || *c == ':') return false;
	/* Part by part: none empty (bar the one after a directory's last '/'),
	 * none "." or "..". */
	while (*p) {
		size_t k;

		part = p;
		while (*p && *p != '/') p++;
		k = (size_t)(p - part);
		if (k == 0) return false;
		if ((k == 1 && part[0] == '.') || (k == 2 && part[0] == '.' && part[1] == '.'))
			return false;
		if (*p == '/') p++;
	}
	return true;
}

void zipx_close(zipx *z)
{
	if (!z) return;
	if (z->zs_on) inflateEnd(&z->zs);
	if (z->out >= 0) close(z->out);
	if (z->fd >= 0) close(z->fd);
	for (int i = 0; i < z->n; i++) free(z->e[i].name);
	free(z->e);
	free(z);
}

zipx *zipx_open(const char *path, char *why, size_t whyn)
{
	unsigned char tail[22 + 65535], *eocd = NULL, h[46];
	long long size, start, cd_off, cd_end;
	size_t tn;
	struct stat st;
	zipx *z = calloc(1, sizeof *z);
	int entries;

	if (!z) { say(why, whyn, "out of memory", NULL); return NULL; }
	z->out = -1;
	z->cur = 0;
	if ((z->fd = open(path, O_RDONLY | O_CLOEXEC)) < 0 || fstat(z->fd, &st) != 0) {
		say(why, whyn, "can't open the zip", NULL);
		goto bad;
	}
	size = z->file_size = (long long)st.st_size;
	if (size < 22) { say(why, whyn, "not a zip", NULL); goto bad; }
	/* The end record: the last one, within the comment's reach of the end. */
	tn = size < (long long)sizeof tail ? (size_t)size : sizeof tail;
	start = size - (long long)tn;
	if (!read_at(z->fd, start, tail, tn)) { say(why, whyn, "can't read the zip", NULL); goto bad; }
	for (long i = (long)tn - 22; i >= 0; i--)
		if (le32(tail + i) == 0x06054b50 && (size_t)i + 22 + le16(tail + i + 20) == tn) {
			eocd = tail + i;
			break;
		}
	if (!eocd) { say(why, whyn, "not a zip (no end record)", NULL); goto bad; }
	if (le16(eocd + 4) || le16(eocd + 6) || le16(eocd + 8) != le16(eocd + 10)) {
		say(why, whyn, "a zip split over several files", NULL);
		goto bad;
	}
	entries = le16(eocd + 10);
	cd_off = le32(eocd + 16);
	cd_end = cd_off + (long long)le32(eocd + 12);
	if (entries == 0xffff || le32(eocd + 16) == 0xffffffffu) {
		say(why, whyn, "a Zip64 archive", NULL);
		goto bad;
	}
	if (entries <= 0 || entries > ENTRIES_MAX || cd_end > start + (long long)(eocd - tail)) {
		say(why, whyn, "a zip with a broken directory", NULL);
		goto bad;
	}
	if (!(z->e = calloc((size_t)entries, sizeof *z->e))) { say(why, whyn, "out of memory", NULL); goto bad; }

	for (long long off = cd_off; z->n < entries; ) {
		entry *e = &z->e[z->n];
		uint16_t flags, nlen, xlen, clen, made_by;
		uint32_t ext, mode;

		if (off + 46 > cd_end || !read_at(z->fd, off, h, 46) || le32(h) != 0x02014b50) {
			say(why, whyn, "a zip with a broken directory", NULL);
			goto bad;
		}
		made_by = le16(h + 4) >> 8;
		flags  = le16(h + 8);
		e->method = le16(h + 10);
		e->crc   = le32(h + 16);
		e->csize = le32(h + 20);
		e->usize = le32(h + 24);
		nlen = le16(h + 28);
		xlen = le16(h + 30);
		clen = le16(h + 32);
		ext  = le32(h + 38);
		e->local = le32(h + 42);
		if (!nlen || nlen > NAME_MAX_LEN || off + 46 + nlen > cd_end ||
		    !(e->name = calloc(1, (size_t)nlen + 1)) ||
		    !read_at(z->fd, off + 46, e->name, nlen)) {
			say(why, whyn, "a zip with a broken directory", NULL);
			goto bad;
		}
		z->n++;
		if (memchr(e->name, '\0', nlen)) { say(why, whyn, "a name with a NUL in it", NULL); goto bad; }
		if (flags & 1) { say(why, whyn, "an encrypted file: %s", e->name); goto bad; }
		if (e->csize == 0xffffffffu || e->usize == 0xffffffffu || e->local == 0xffffffffu) {
			say(why, whyn, "a Zip64 entry: %s", e->name);
			goto bad;
		}
		if (e->method != 0 && e->method != 8) {
			say(why, whyn, "a file packed in a way this can't read: %s", e->name);
			goto bad;
		}
		mode = made_by == 3 ? ext >> 16 : 0;
		if ((mode & S_IFMT) && (mode & S_IFMT) != S_IFREG && (mode & S_IFMT) != S_IFDIR) {
			say(why, whyn, "a link or a device: %s", e->name);
			goto bad;
		}
		e->dir = nlen && e->name[nlen - 1] == '/';
		if (e->dir) e->name[nlen - 1] = '\0';
		if (!zipx_name_ok(e->name)) { say(why, whyn, "an unsafe name: %s", e->name); goto bad; }
		/* A folder holds nothing (some tools deflate its nothing into 2 bytes) */
		if (e->dir && e->usize) { say(why, whyn, "a folder with data: %s", e->name); goto bad; }
		if (e->method == 0 && e->csize != e->usize) {
			say(why, whyn, "a stored file whose sizes differ: %s", e->name);
			goto bad;
		}
		if ((long long)e->local + 30 + e->csize > cd_off) {
			say(why, whyn, "a file outside the archive: %s", e->name);
			goto bad;
		}
		e->exec = (mode & 0111) != 0;
		z->total += e->usize;
		off += 46 + nlen + xlen + clen;
	}
	return z;
bad:
	zipx_close(z);
	return NULL;
}

long long zipx_total(const zipx *z) { return z->total; }
int       zipx_count(const zipx *z) { return z->n; }

/* dest/name's parents, made as needed. */
static bool make_parents(char *path, size_t base)
{
	for (char *p = path + base + 1; *p; p++) {
		if (*p != '/') continue;
		*p = '\0';
		if (mkdir(path, 0755) != 0 && errno != EEXIST) { *p = '/'; return false; }
		*p = '/';
	}
	return true;
}

static bool entry_begin(zipx *z, const char *dest, char *why, size_t whyn)
{
	entry *e = &z->e[z->cur];
	unsigned char lh[30];
	char path[4096];
	size_t base = strlen(dest);
	long long data;

	if (snprintf(path, sizeof path, "%s/%s", dest, e->name) >= (int)sizeof path) {
		say(why, whyn, "a name too long: %s", e->name);
		return false;
	}
	if (!make_parents(path, base)) { say(why, whyn, "can't make the folder for %s", e->name); return false; }
	if (e->dir) {
		if (mkdir(path, 0755) != 0 && errno != EEXIST) {
			say(why, whyn, "can't make %s", e->name);
			return false;
		}
		return true;
	}
	if (!read_at(z->fd, e->local, lh, 30) || le32(lh) != 0x04034b50) {
		say(why, whyn, "a broken file header: %s", e->name);
		return false;
	}
	data = (long long)e->local + 30 + le16(lh + 26) + le16(lh + 28);
	if (data + e->csize > z->file_size) {
		say(why, whyn, "a file outside the archive: %s", e->name);
		return false;
	}
	z->out = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC,
	              e->exec ? 0755 : 0644);
	if (z->out < 0) { say(why, whyn, "can't write %s", e->name); return false; }
	z->in_left  = e->csize;
	z->out_left = e->usize;
	z->crc = (uint32_t)crc32(0L, Z_NULL, 0);
	z->zs_on = false;
	if (e->method == 8) {
		memset(&z->zs, 0, sizeof z->zs);
		if (inflateInit2(&z->zs, -MAX_WBITS) != Z_OK) {
			say(why, whyn, "zlib wouldn't start", NULL);
			return false;
		}
		z->zs_on = true;
	}
	z->open = true;
	lseek(z->fd, (off_t)data, SEEK_SET);
	return true;
}

static bool put(zipx *z, const unsigned char *p, size_t n, char *why, size_t whyn)
{
	entry *e = &z->e[z->cur];

	if ((long long)n > z->out_left) { say(why, whyn, "a file larger than it says: %s", e->name); return false; }
	z->crc = (uint32_t)crc32(z->crc, p, (uInt)n);
	z->out_left -= (long long)n;
	z->done += (long long)n;
	while (n) {
		ssize_t w = write(z->out, p, n);
		if (w <= 0) { say(why, whyn, "the card is full, or won't take %s", e->name); return false; }
		p += w;
		n -= (size_t)w;
	}
	return true;
}

static bool entry_end(zipx *z, char *why, size_t whyn)
{
	entry *e = &z->e[z->cur];
	bool ok = true;

	if (z->zs_on) { inflateEnd(&z->zs); z->zs_on = false; }
	if (z->out_left != 0) { say(why, whyn, "a file shorter than it says: %s", e->name); ok = false; }
	else if (z->crc != e->crc) { say(why, whyn, "a file that doesn't match its CRC: %s", e->name); ok = false; }
	if (z->out >= 0 && close(z->out) != 0 && ok) { say(why, whyn, "can't finish writing %s", e->name); ok = false; }
	z->out = -1;
	z->open = false;
	return ok;
}

int zipx_step(zipx *z, const char *dest, long long budget, long long *done,
              char *why, size_t whyn)
{
	long long spent = 0;

	while (z->cur < z->n && spent < budget) {
		entry *e = &z->e[z->cur];

		if (!z->open) {
			if (!entry_begin(z, dest, why, whyn)) return -1;
			if (e->dir) { z->cur++; continue; }
		}
		if (z->in_left > 0) {
			size_t want = z->in_left < CHUNK ? (size_t)z->in_left : CHUNK;
			ssize_t r = read(z->fd, z->in, want);

			if (r <= 0) { say(why, whyn, "can't read %s from the zip", e->name); return -1; }
			z->in_left -= r;
			spent += r;
			if (e->method == 0) {
				if (!put(z, z->in, (size_t)r, why, whyn)) return -1;
			} else {
				int ret;

				z->zs.next_in = z->in;
				z->zs.avail_in = (uInt)r;
				do {
					z->zs.next_out = z->buf;
					z->zs.avail_out = CHUNK;
					ret = inflate(&z->zs, Z_NO_FLUSH);
					if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) {
						say(why, whyn, "a damaged file in the zip: %s", e->name);
						return -1;
					}
					if (!put(z, z->buf, CHUNK - z->zs.avail_out, why, whyn)) return -1;
					if (ret == Z_STREAM_END || ret == Z_BUF_ERROR) break;
				} while (z->zs.avail_out == 0 || z->zs.avail_in > 0);
				if (ret == Z_STREAM_END && (z->zs.avail_in > 0 || z->in_left > 0)) {
					say(why, whyn, "a file with data past its end: %s", e->name);
					return -1;
				}
			}
		}
		if (z->in_left == 0) {
			if (!entry_end(z, why, whyn)) return -1;
			z->cur++;
		}
	}
	if (done) *done = z->done;
	return z->cur < z->n ? 1 : 0;
}

static int rm_one(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)st; (void)ftw;
	return (type == FTW_DP ? rmdir(path) : unlink(path)) == 0 || errno == ENOENT ? 0 : -1;
}

bool zipx_rmtree(const char *path)
{
	struct stat st;

	if (lstat(path, &st) != 0) return errno == ENOENT;
	if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;
	nftw(path, rm_one, 16, FTW_DEPTH | FTW_PHYS);
	return lstat(path, &st) != 0;
}
