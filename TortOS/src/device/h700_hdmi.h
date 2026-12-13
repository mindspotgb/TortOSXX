/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The HDMI port of the H700 handhelds, on BaseOS's 4.9 sunxi kernel.
 *
 * Whether a model has the port is not assumed: a model without one has no
 * /sys/class/extcon/hdmi, and then nothing here does anything.
 *
 * Moving the picture between the panel and a TV, in this order:
 *   1. put fb0 out (blank) and clear it, so neither screen shows a torn frame;
 *   2. ask the display engine to switch disp0 over, through its debugfs
 *      interface (dispdbg): "4 10 0 0 0x4 0x101 0 0 0 8" is the HDMI output
 *      at 1080p60, "1 0" the panel;
 *   3. wait until /sys/class/disp/disp/attr/sys reports the new output;
 *   4. give fb0 the size of what it now feeds: 1280x720 with two pages for
 *      the TV, which the display engine scales up to 1080p, or the panel's
 *      own size coming back (480x640 on the RG28XX, whose panel stands up);
 *   5. set fb0's layer to match, since the fbdev driver here does not, and
 *      check that it stayed set;
 *   6. light fb0 again, and the backlight when it is the panel.
 * This follows the sequence NextUI's H700 port uses (and the RG35XX Plus
 * hdmimon.sh before it), written here from that description.
 *
 * Nothing may be drawing while it happens: the Mali driver takes fb0's size
 * when its window is made, and Diatom maps fb0 at its size. So it is done by
 * `tortosxx.elf --hdmi-sync`, from launch.sh, with TortOS and Diatom both
 * stopped, and both started again afterwards. */
#ifndef TORTOS_H700_HDMI_H
#define TORTOS_H700_HDMI_H

#include "h700.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <time.h>
#include <unistd.h>

#define HDMI_EXTCON      "/sys/class/extcon/hdmi"
#define HDMI_DISP_SYS    "/sys/class/disp/disp/attr/sys"
#define HDMI_DISPDBG     "/sys/kernel/debug/dispdbg"
#define HDMI_FB_BLANK    "/sys/class/graphics/fb0/blank"
#define HDMI_W           1280
#define HDMI_H           720
#define HDMI_SIGNAL_W    1920
#define HDMI_SIGNAL_H    1080
#define HDMI_TO_TV       "4 10 0 0 0x4 0x101 0 0 0 8"
#define HDMI_TO_PANEL    "1 0"
/* The cable state a switch could not follow, so the launcher does not try
 * again and again for a cable that is not going to work. */
#define HDMI_FAILED      "/tmp/tortos-hdmi-failed"
/* What fb0 was on the panel before the first switch to the TV. */
#define HDMI_PANEL_FB    "/tmp/tortos-hdmi-panel"
/* ALSA's default PCM while the TV has the picture. launch.sh puts this file
 * last on ALSA_CONFIG_PATH and leaves it empty; alsa-lib reads it again
 * when it changes. */
#define HDMI_ASOUNDRC    "/tmp/tortos-hdmi.asoundrc"

static void hdmi_sleep_ms(int ms)
{
	struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
	nanosleep(&t, NULL);
}

static bool hdmi_read(const char *path, char *buf, size_t cap)
{
	FILE *f = fopen(path, "r");
	size_t n;

	if (!f) return false;
	n = fread(buf, 1, cap - 1, f);
	fclose(f);
	buf[n] = '\0';
	return true;
}

static bool hdmi_write(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	bool ok;

	if (!f) return false;
	ok = fputs(s, f) >= 0;
	return fclose(f) == 0 && ok;
}

/* "1", or "HDMI=1" from an extcon with named cables. */
static int hdmi_state_file(const char *path)
{
	char buf[64], *eq;

	if (!hdmi_read(path, buf, sizeof buf)) return 0;
	eq = strchr(buf, '=');
	return atoi(eq ? eq + 1 : buf) > 0;
}

/* -1 with no HDMI port, else whether a cable is in. */
static int hdmi_cable(void)
{
	if (access(HDMI_EXTCON, F_OK) != 0) return -1;
	return hdmi_state_file(HDMI_EXTCON "/state") ||
	       hdmi_state_file(HDMI_EXTCON "/cable.0/state") ||
	       hdmi_state_file(HDMI_EXTCON "/cable.1/state");
}

/* Whether the display engine is driving the TV right now, from the driver
 * itself rather than from anything remembered. */
static bool hdmi_output(void)
{
	char buf[4096];

	return hdmi_read(HDMI_DISP_SYS, buf, sizeof buf) && strstr(buf, "hdmi output") != NULL;
}

/* The cable state a switch last failed to follow, or -1. */
static int hdmi_failed(void)
{
	char buf[8];

	return hdmi_read(HDMI_FAILED, buf, sizeof buf) ? atoi(buf) : -1;
}

/* fb0's scanout layer, as /dev/disp's DISP_LAYER_GET_CONFIG and
 * DISP_LAYER_SET_CONFIG take it: struct disp_layer_config from the 4.9 BSP's
 * include/video/sunxi_display2.h, field for field (enums are ints). fb0 is
 * channel 1, layer 0. Held inside a larger zeroed buffer, so a kernel that
 * writes back more than this has room to. */
struct hdmi_rect     { int x, y; unsigned int w, h; };
struct hdmi_rectsz   { unsigned int w, h; };
struct hdmi_rect64   { long long x, y, w, h; };
struct hdmi_fb_info {
	unsigned long long addr[3];
	struct hdmi_rectsz size[3];
	unsigned int       align[3];
	int                format, color_space;
	unsigned int       trd_right_addr[3];
	bool               pre_multiply;
	struct hdmi_rect64 crop;
	int                flags, scan;
};
struct hdmi_layer_info {
	int              mode;
	unsigned char    zorder, alpha_mode, alpha_value;
	struct hdmi_rect screen_win;
	bool             b_trd_out;
	int              out_trd_mode;
	union { unsigned int color; struct hdmi_fb_info fb; };
	unsigned int     id;
};
struct hdmi_layer_config {
	struct hdmi_layer_info info;
	bool                   enable;
	unsigned int           channel, layer_id;
};
#define HDMI_LAYER_SET_CONFIG 0x47
#define HDMI_LAYER_GET_CONFIG 0x48
#define HDMI_LCD_BACKLIGHT_ON  0x104
#define HDMI_LCD_BACKLIGHT_OFF 0x105

static bool hdmi_layer_get(int fd, struct hdmi_layer_config *c)
{
	unsigned long a[4] = { 0, (unsigned long)c, 1, 0 };

	memset(c, 0, sizeof *c);
	c->channel = 1;
	c->layer_id = 0;
	return ioctl(fd, HDMI_LAYER_GET_CONFIG, a) == 0;
}

/* The layer reads the whole of fb0 from its first page and shows it on the
 * whole output. The switch itself puts back the old output's layer when the
 * new one attaches, sometimes after this has run, so it is read back and set
 * again until it holds, for up to two seconds. */
static void hdmi_layer_set(int fb_w, int fb_h, int pages, int out_w, int out_h)
{
	union { struct hdmi_layer_config c; unsigned char room[1024]; } u;
	unsigned long a[4] = { 0, (unsigned long)&u.c, 1, 0 };
	int fd = open("/dev/disp", O_RDWR | O_CLOEXEC), tries, i;
	bool held = false;

	if (fd < 0) { fprintf(stderr, "hdmi: no /dev/disp\n"); return; }
	for (tries = 0; tries < 20 && !held; tries++) {
		memset(&u, 0, sizeof u);
		if (!hdmi_layer_get(fd, &u.c)) {
			fprintf(stderr, "hdmi: reading the layer: %s\n", strerror(errno));
			break;
		}
		u.c.enable = true;
		for (i = 0; i < 3; i++) {
			u.c.info.fb.size[i].w = (unsigned)fb_w;
			u.c.info.fb.size[i].h = (unsigned)(fb_h * pages);
		}
		u.c.info.fb.crop.x = 0;
		u.c.info.fb.crop.y = 0;
		u.c.info.fb.crop.w = (long long)fb_w << 32;     /* 32.32 fixed point */
		u.c.info.fb.crop.h = (long long)fb_h << 32;
		u.c.info.screen_win.x = 0;
		u.c.info.screen_win.y = 0;
		u.c.info.screen_win.w = (unsigned)out_w;
		u.c.info.screen_win.h = (unsigned)out_h;
		if (ioctl(fd, HDMI_LAYER_SET_CONFIG, a) != 0) {
			fprintf(stderr, "hdmi: setting the layer: %s\n", strerror(errno));
			break;
		}
		hdmi_sleep_ms(100);
		memset(&u, 0, sizeof u);
		if (!hdmi_layer_get(fd, &u.c)) break;
		held = u.c.info.fb.size[0].w == (unsigned)fb_w &&
		       u.c.info.screen_win.w == (unsigned)out_w && u.c.info.fb.crop.y == 0;
	}
	if (!held)
		fprintf(stderr, "hdmi: the layer did not keep %dx%d on %dx%d\n", fb_w, fb_h, out_w, out_h);
	close(fd);
}

/* fb0 to w x h with this many pages, starting on the first. Taken to nothing
 * first so the driver lets the old buffer go before making the new one. */
static void hdmi_fb_size(int w, int h, int pages)
{
	struct fb_var_screeninfo v;
	int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);

	if (fd < 0) { fprintf(stderr, "hdmi: no /dev/fb0\n"); return; }
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
		v.xres = v.yres = v.xres_virtual = v.yres_virtual = 0;
		v.bits_per_pixel = 32;
		ioctl(fd, FBIOPUT_VSCREENINFO, &v);
		hdmi_sleep_ms(250);
		v.xres = (unsigned)w;
		v.yres = (unsigned)h;
		v.xres_virtual = (unsigned)w;
		v.yres_virtual = (unsigned)(h * pages);
		v.xoffset = v.yoffset = 0;
		v.bits_per_pixel = 32;
		v.activate = FB_ACTIVATE_NOW | FB_ACTIVATE_FORCE;
		if (ioctl(fd, FBIOPUT_VSCREENINFO, &v) != 0)
			fprintf(stderr, "hdmi: fb0 to %dx%d: %s\n", w, h, strerror(errno));
	}
	close(fd);
}

static void hdmi_fb_clear(void)
{
	struct fb_fix_screeninfo f;
	int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	void *p;

	if (fd < 0) return;
	if (ioctl(fd, FBIOGET_FSCREENINFO, &f) == 0 && f.smem_len > 0) {
		p = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (p != MAP_FAILED) {
			memset(p, 0, f.smem_len);
			munmap(p, f.smem_len);
		}
	}
	close(fd);
}

/* The panel's fb0 as BaseOS made it, kept at the first switch away from it,
 * else the panel's size, upright as it is mounted, with two pages. */
static void hdmi_panel_fb(int *w, int *h, int *pages)
{
	const h700_model *m = h700_model_get();
	char buf[64];
	int a, b, c;

	if (hdmi_read(HDMI_PANEL_FB, buf, sizeof buf) && sscanf(buf, "%d %d %d", &a, &b, &c) == 3 &&
	    a > 0 && b > 0 && c > 0 && c <= 4) {
		*w = a; *h = b; *pages = c;
		return;
	}
	*w = m->rot == 90 || m->rot == 270 ? m->h : m->w;
	*h = m->rot == 90 || m->rot == 270 ? m->w : m->h;
	*pages = 2;
}

static void hdmi_panel_fb_keep(void)
{
	struct fb_var_screeninfo v;
	char buf[64];
	int fd;

	if (access(HDMI_PANEL_FB, F_OK) == 0) return;
	if ((fd = open("/dev/fb0", O_RDONLY | O_CLOEXEC)) < 0) return;
	if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0 && v.xres > 0 && v.yres > 0) {
		snprintf(buf, sizeof buf, "%u %u %u\n", v.xres, v.yres,
		         v.yres_virtual >= v.yres ? v.yres_virtual / v.yres : 1);
		hdmi_write(HDMI_PANEL_FB, buf);
	}
	close(fd);
}

/* The default ALSA PCM: the TV's HDMI sound card while it has the picture,
 * and back to the system's own (the codec) when it does not. A Bluetooth
 * headset or a USB card is a named PCM and still wins. */
static void hdmi_audio(bool tv)
{
	hdmi_write(HDMI_ASOUNDRC, tv
		? "pcm.!default {\n"
		  "    type plug\n"
		  "    slave.pcm \"hw:CARD=ahubhdmi,DEV=0\"\n"
		  "}\n"
		: "");
}

static bool hdmi_dispdbg(const char *param)
{
	if (access(HDMI_DISPDBG "/command", W_OK) != 0 &&
	    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL) != 0 && errno != EBUSY)
		fprintf(stderr, "hdmi: mounting debugfs: %s\n", strerror(errno));
	return hdmi_write(HDMI_DISPDBG "/name", "disp0") &&
	       hdmi_write(HDMI_DISPDBG "/command", "switch") &&
	       hdmi_write(HDMI_DISPDBG "/param", param) &&
	       hdmi_write(HDMI_DISPDBG "/start", "1");
}

static bool hdmi_wait_output(bool tv)
{
	int i;

	for (i = 0; i < 60; i++) {                   /* three seconds */
		if (hdmi_output() == tv) { hdmi_sleep_ms(150); return true; }
		hdmi_sleep_ms(50);
	}
	return false;
}

/* Put the picture where the cable says. 0: nothing to do, 1: moved, 2: it
 * would not move (the cable's state is then left in HDMI_FAILED, so the
 * launcher does not keep asking). */
static int hdmi_sync(void)
{
	int cable = hdmi_cable(), w, h, pages, fd;
	bool tv, now;

	if (cable < 0) return 0;
	tv = cable == 1;
	if (hdmi_output() == tv) {
		hdmi_audio(tv);
		unlink(HDMI_FAILED);
		return 0;
	}
	fprintf(stderr, "hdmi: cable %s, moving the picture to the %s\n",
	        tv ? "in" : "out", tv ? "TV" : "panel");
	if (tv) {
		hdmi_panel_fb_keep();
		/* The panel goes dark while the TV has the picture: the display
		 * engine turns the LCD off when its output becomes HDMI, and the
		 * backlight is put out first so it never shows a lit blank. */
		if ((fd = open("/dev/disp", O_RDWR | O_CLOEXEC)) >= 0) {
			unsigned long a[4] = { 0, 0, 0, 0 };
			ioctl(fd, HDMI_LCD_BACKLIGHT_OFF, a);
			close(fd);
		}
	}

	hdmi_write(HDMI_FB_BLANK, "4");
	hdmi_fb_clear();
	if (!hdmi_dispdbg(tv ? HDMI_TO_TV : HDMI_TO_PANEL))
		fprintf(stderr, "hdmi: the display engine's switch is not there\n");
	if (!hdmi_wait_output(tv) && tv) {
		/* The TV did not take it. Back to the panel, which is at least a
		 * screen, and no further tries for this cable. */
		fprintf(stderr, "hdmi: the TV output did not come up; staying on the panel\n");
		hdmi_dispdbg(HDMI_TO_PANEL);
		hdmi_wait_output(false);
	}
	now = hdmi_output();
	if (now) { w = HDMI_W; h = HDMI_H; pages = 2; }
	else     hdmi_panel_fb(&w, &h, &pages);
	hdmi_fb_size(w, h, pages);
	hdmi_layer_set(w, h, pages, now ? HDMI_SIGNAL_W : w, now ? HDMI_SIGNAL_H : h);
	hdmi_sleep_ms(250);
	hdmi_write(HDMI_FB_BLANK, "0");
	hdmi_layer_set(w, h, pages, now ? HDMI_SIGNAL_W : w, now ? HDMI_SIGNAL_H : h);
	if (!now && (fd = open("/dev/disp", O_RDWR | O_CLOEXEC)) >= 0) {
		unsigned long a[4] = { 0, 0, 0, 0 };
		ioctl(fd, HDMI_LCD_BACKLIGHT_ON, a);   /* TortOS sets the level when it starts */
		close(fd);
	}
	hdmi_audio(now);
	fprintf(stderr, "hdmi: picture on the %s, fb0 %dx%d\n", now ? "TV" : "panel", w, h);
	if (now != tv) {
		char buf[16];
		snprintf(buf, sizeof buf, "%d\n", cable);
		hdmi_write(HDMI_FAILED, buf);
		return 2;
	}
	unlink(HDMI_FAILED);
	return 1;
}

#endif
