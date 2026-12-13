/* SPDX-License-Identifier: MPL-2.0 */
/* The Anbernic H700 handhelds BaseOS runs on, and which one this is.
 *
 * BaseOS names the model to its frontend in the environment (BASEOS_TARGET,
 * BASEOS_PANEL_ROTATION_CCW, BASEOS_WIFI, BASEOS_BLUETOOTH) and in
 * /etc/baseos-release; the table is BaseOS's devices.json and NextUI's
 * detect_device(). Anything unknown is taken for an RG35XX H, the model this
 * port was first made on.
 *
 * The same file is in TortOS's tree (src/device/h700.h): change one, change
 * both. */
#ifndef DIATOM_H700_H
#define DIATOM_H700_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char *target;    /* BASEOS_TARGET */
	const char *name;      /* as printed on the box */
	int w, h;              /* the screen as the device is held */
	int rot;               /* the panel's quarter turn, counter-clockwise */
	bool lstick, rstick;   /* analog sticks */
	bool lid;              /* a clamshell, with a lid switch */
	bool rgb;              /* RGB lights */
	bool wifi, bt;
} h700_model;

static const h700_model h700_models[] = {
	{ "rg35xxh",    "RG35XX H",           640, 480,  0, true,  true,  false, false, true,  true  },
	{ "rg35xxplus", "RG35XX Plus / 2024", 640, 480,  0, false, false, false, false, true,  true  },
	{ "rg35xxpro",  "RG35XX Pro",         640, 480,  0, true,  true,  false, false, true,  true  },
	{ "rg35xxsp",   "RG35XX SP",          640, 480,  0, false, false, true,  false, true,  true  },
	{ "rg40xxh",    "RG40XX H",           640, 480,  0, true,  true,  false, true,  true,  true  },
	{ "rg40xxv",    "RG40XX V",           640, 480,  0, true,  false, false, true,  true,  true  },
	{ "rg34xx",     "RG34XX",             720, 480,  0, false, false, false, false, true,  true  },
	{ "rg34xxsp",   "RG34XX SP",          720, 480,  0, true,  true,  true,  false, true,  true  },
	{ "rgsp",       "RG SP",              720, 480,  0, false, false, true,  false, true,  true  },
	{ "rgcubexx",   "RG CubeXX",          720, 720,  0, true,  true,  false, true,  true,  true  },
	{ "rg28xx",     "RG28XX",             640, 480, 90, false, false, false, false, false, false },
};

/* KEY=value from /etc/baseos-release, quotes taken off. */
static inline bool h700_release_value(const char *key, char *out, size_t n)
{
	FILE *f = fopen("/etc/baseos-release", "r");
	char line[160];
	size_t k = strlen(key);
	bool found = false;

	if (!f) return false;
	while (!found && fgets(line, sizeof line, f)) {
		char *v = line + k + 1, *e;

		if (strncmp(line, key, k) || line[k] != '=') continue;
		if (*v == '"' || *v == '\'') v++;
		e = v + strcspn(v, "\"'\r\n");
		*e = '\0';
		snprintf(out, n, "%s", v);
		found = true;
	}
	fclose(f);
	return found;
}

/* The environment first, then the release file. */
static inline const char *h700_value(const char *key, char *buf, size_t n)
{
	const char *e = getenv(key);

	if (e && *e) return e;
	return h700_release_value(key, buf, n) && buf[0] ? buf : NULL;
}

/* Which model this is, worked out once. A model's own answer for rotation,
 * Wi-Fi and Bluetooth, when BaseOS gives one, wins over the table. */
static inline const h700_model *h700_model_get(void)
{
	static h700_model m;
	static bool known;
	char buf[160];
	const char *t, *v;
	size_t i;

	if (known) return &m;
	m = h700_models[0];
	t = h700_value("BASEOS_TARGET", buf, sizeof buf);
	for (i = 0; t && i < sizeof h700_models / sizeof h700_models[0]; i++)
		if (!strcmp(t, h700_models[i].target)) { m = h700_models[i]; break; }
	if ((v = h700_value("BASEOS_PANEL_ROTATION_CCW", buf, sizeof buf))) {
		int r = atoi(v) % 360;
		m.rot = r == 90 || r == 180 || r == 270 ? r : 0;
	}
	if ((v = h700_value("BASEOS_WIFI", buf, sizeof buf)))      m.wifi = atoi(v) != 0;
	if ((v = h700_value("BASEOS_BLUETOOTH", buf, sizeof buf))) m.bt = atoi(v) != 0;
	known = true;
	return &m;
}

/* The turn to draw with, on a framebuffer fb_w x fb_h. TortOS's launch.sh
 * exports SDL_ROTATION=1 on the RG28XX, as NextUI does; this SDL has no rotation of
 * its own, so TortOS and Diatom turn the picture themselves. Only onto a
 * panel that really is the other way round: SDL_ROTATION=0, or a landscape
 * framebuffer (HDMI), means the picture goes on as it is. */
static inline int h700_rotation(int fb_w, int fb_h)
{
	const char *s = getenv("SDL_ROTATION");
	int rot = h700_model_get()->rot;

	if (s && *s == '0') return 0;
	if ((rot == 90 || rot == 270) && fb_h <= fb_w) return 0;
	return rot;
}

/* Where a pixel of the upright picture (lw x lh) lands on a panel turned rot
 * degrees counter-clockwise: BaseOS's fbsplash convention. */
static inline void h700_rotate_point(int rot, int lw, int lh, int lx, int ly, int *px, int *py)
{
	switch (rot) {
	case 90:  *px = ly;          *py = lw - 1 - lx; break;
	case 180: *px = lw - 1 - lx; *py = lh - 1 - ly; break;
	case 270: *px = lh - 1 - ly; *py = lx;          break;
	default:  *px = lx;          *py = ly;          break;
	}
}

#endif
