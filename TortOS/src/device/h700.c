/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The Anbernic H700 handhelds on BaseOS: the RG35XX H first, and with it
 * every other model BaseOS runs on (h700.h says which this is and what it
 * has). The RG35XX H (Allwinner H700), from the Brick's file:
 * same sunxi BSP kernel, /dev/disp brightness and axp2202 battery. Its own:
 * buttons by number with the d-pad as a hat, "lineout volume" (BaseOS locks
 * "digital volume"), and the screen drawn by SDL's software renderer into
 * a 1024x768 surface that is scaled onto fb0 (no GPU path in SDL here).
 *
 * Brick notes follow. The TrimUI Brick (TG3040): the display, the buttons that arrive on three
 * different devices, the LEDs, the codec, the panel backlight, the battery,
 * and where things live on its card. Everything here is what makes a Brick a
 * Brick; the rest of TortOS reaches it through platform.h and device.h. */
#include "atomic.h"
#include "audioout.h"
#include "db.h"
#include "device.h"
#include "h700.h"
#ifdef __linux__
#include "h700_hdmi.h"
#endif
#ifndef HDMI_W
#define HDMI_W 1280
#define HDMI_H 720
#endif
#include "platform.h"

#include <dirent.h>
#include <fcntl.h>
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#endif
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static SDL_Window *win;
static SDL_Renderer *ren;

#define BITS_PER_LONG   (8 * (int)sizeof(long))
#define NLONGS(max)     (((max) + BITS_PER_LONG) / BITS_PER_LONG)
#define BIT_IS_SET(a,b) (((a)[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1UL)

/* Every input node, as NextUI H700 reads them: event0 to event11, whatever
 * each is called and in whatever order they came up, buttons and axes from
 * any of them into the one state. Looked at again every two seconds, so a
 * node that appears later is opened and one that went is closed. POWER and
 * the jack switch keep nodes of their own, as before. */
#define EV_NODES 12
static int ev_fd[EV_NODES] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static bool ev_stick[EV_NODES];   /* its ABS_Z..ABS_RZ are a +-4096 stick */
static int fd_power = -1;   /* "axp2202-pek" */
static int jack_fd = -1;    /* "audiocodec sunxi Audio Jack": the jack switch, for the settings */

/* TORTOS_INPUT_DEBUG=1 logs raw evdev codes, so one press tells you exactly
 * which device a control arrives on. */
static int dbg_input;
static bool menu_held, menu_chord, bright_up, bright_dn;

#ifdef __linux__
/* Every button by its key code, as the Pixel 2 reads its own. brick-pad sends
 * the Pixel's codes: A, B, X and Y as SOUTH, EAST, NORTH and WEST, named for
 * their labels, and the d-pad as BTN_DPAD_*. Then the Brick's own: MENU, and
 * the two front keys, which are brightness. L2 and R2 exist and TortOS has no
 * use for them. */
static const struct { int code; in_button b; } keymap[] = {
	{ 304, IN_ACCEPT },  { 305, IN_BACK },   /* A, B */
	{ 307, IN_X },       { 306, IN_Y },      /* X, Y (measured 2026-12-12) */
	{ 308, IN_L1 },      { 309, IN_R1 },
	{ 310, IN_SELECT },  { 311, IN_START },
	{ 312, IN_MENU },
	{ KEY_VOLUMEDOWN, IN_VOLDN }, { KEY_VOLUMEUP, IN_VOLUP },
	{ KEY_POWER, IN_POWER },
};
#endif

const char *P_ROOT = "/mnt/SDCARD/TortOS";
const char *P_CARD = "/mnt/SDCARD";
const char *P_ROMS = "/mnt/SDCARD/Roms";
const char *P_USERDATA = "/mnt/SDCARD/.userdata/h700";
const char *P_SHARED = "/mnt/SDCARD/.userdata/shared";
/* Over The Hare's page. On the card rather than in the binary so it can be
 * restyled with a text editor and a reload, which is the whole argument for
 * a file-transfer feature existing at all. */
const char *P_WEB = "/mnt/SDCARD/TortOS/res/web";

const char *P_FONT = "/mnt/SDCARD/TortOS/menu.ttf";

SDL_Renderer *plat_renderer(void) { return ren; }

/* The boot animation is plastron's splash, drawing into the framebuffer's
 * last page until TortOS draws. EGL's setup moves the screen to an empty page
 * before TortOS has drawn anything, which the splash puts back; so it is told
 * when the next move is TortOS's first frame, with a SIGUSR1, as on the
 * Pixel 2. By name, as nothing here knows its pid; none running (TrimUI's
 * firmware, or the splash already gone) is nothing to tell. */
static void signal_splash(int sig)
{
	DIR *proc = opendir("/proc");
	struct dirent *e;

	while (proc && (e = readdir(proc))) {
		char path[64], comm[32] = { 0 };
		int fd;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		if (read(fd, comm, sizeof comm - 1) > 0 && !strcmp(comm, "splash\n"))
			kill(atoi(e->d_name), sig);
		close(fd);
	}
	if (proc) closedir(proc);
}

/* ---- the screen: software renderer -> fb0 ------------------------------ */
#ifdef __linux__
#include <linux/fb.h>
#include <sys/mman.h>
#endif
static SDL_Surface *surf;            /* TORTOS_SCREEN_W x H, what TortOS draws on */
static int fb_fd = -1;
static uint8_t *fb_mem;
static size_t fb_len;
static int fb_w, fb_h, fb_stride;
static uint16_t *xmap;               /* picture column -> source column */
static uint16_t *ymap;

static int fb_pages = 1, fb_page;     /* pages in fb0, and the one last shown */
static uint16_t *xw, *yw;            /* bilinear weights, 0..256 */
static uint32_t *soft_row;           /* one row of the picture, before it is turned */

/* Where TortOS's 4:3 picture goes on the screen as the device is held: the
 * whole of a 640x480 screen, and in the middle of a 720x480 or 720x720 one
 * with black either side, so nothing is stretched. scr_rot turns the held
 * screen onto the panel (the RG28XX's is mounted a quarter turn round). */
static int scr_w = 640, scr_h = 480, scr_rot;
static SDL_Rect pic;

/* Whether the picture is on a TV, from the display engine, once: launch.sh
 * moves it only while TortOS is not running. */
static bool screen_tv(void)
{
	static int tv = -1;

#ifdef __linux__
	if (tv < 0) tv = hdmi_output() ? 1 : 0;
#else
	tv = 0;
#endif
	return tv == 1;
}

static void picture_place(int w, int h)
{
	scr_w = w;
	scr_h = h;
	if ((long)w * TORTOS_SCREEN_H > (long)h * TORTOS_SCREEN_W) {
		pic.h = h;
		pic.w = (int)((long)h * TORTOS_SCREEN_W / TORTOS_SCREEN_H);
	} else {
		pic.w = w;
		pic.h = (int)((long)w * TORTOS_SCREEN_H / TORTOS_SCREEN_W);
	}
	/* Within a pixel of the whole output is the whole output: 1365x768 on
	 * the TV's 1280x720 comes to 1279.7 wide, and a column of black down one
	 * side is worse than 0.02% of stretch nobody can see. */
	if (w - pic.w <= 1) pic.w = w;
	if (h - pic.h <= 1) pic.h = h;
	pic.x = (w - pic.w) / 2;
	pic.y = (h - pic.h) / 2;
}

static inline uint32_t lerp32(uint32_t a, uint32_t b, uint32_t w)
{
	uint32_t iw = 256 - w;
	uint32_t rb = (((a & 0xff00ff) * iw + (b & 0xff00ff) * w) >> 8) & 0xff00ff;
	uint32_t g  = (((a & 0x00ff00) * iw + (b & 0x00ff00) * w) >> 8) & 0x00ff00;
	return rb | g;
}

static void soft_present(void)
{
	static bool shown;
	static unsigned frames, spent;
	const bool whole = !scr_rot && pic.w == fb_w && pic.h == fb_h;
	int x, y, page;
	unsigned t0;
	uint8_t *base;

	if (!shown) {
		signal_splash(SIGUSR1);
		shown = true;
	}
	if (!fb_mem) return;
	t0 = SDL_GetTicks();
	/* Draw into a page that is not on glass, then flip to it: no tearing,
	 * and the flip waits for vblank, which paces the shelf at the panel. */
	if (fb_pages >= 3)      page = fb_page == 1 ? 2 : 1;
	else if (fb_pages == 2) page = fb_page ^ 1;
	else                    page = 0;
	base = fb_mem + (size_t)page * fb_h * fb_stride;
	/* The bars beside a picture that does not fill the screen: black, every
	 * frame, as this is only the fallback path. */
	if (!whole)
		for (y = 0; y < fb_h; y++) {
			uint32_t *d = (uint32_t *)(base + (size_t)y * fb_stride);
			for (x = 0; x < fb_w; x++) d[x] = 0xff000000u;
		}
	/* Bilinear, 1024x768 -> the picture. Nearest dropped every 8th column in
	 * a repeating 5:8 pattern, which drew stripes through the box art. */
	for (y = 0; y < pic.h; y++) {
		const uint8_t *r0 = (const uint8_t *)surf->pixels + (size_t)ymap[y] * surf->pitch;
		const uint32_t *s0 = (const uint32_t *)r0;
		const uint32_t *s1 = (const uint32_t *)(ymap[y] + 1 < TORTOS_SCREEN_H ? r0 + surf->pitch : r0);
		uint32_t wy = yw[y];
		uint32_t *dst = whole ? (uint32_t *)(base + (size_t)y * fb_stride) : soft_row;
		for (x = 0; x < pic.w; x++) {
			int sx = xmap[x], sx1 = sx + 1 < TORTOS_SCREEN_W ? sx + 1 : sx;
			uint32_t top = lerp32(s0[sx], s0[sx1], xw[x]);
			uint32_t bot = lerp32(s1[sx], s1[sx1], xw[x]);
			dst[x] = lerp32(top, bot, wy) | 0xff000000u;
		}
		if (whole) continue;
		for (x = 0; x < pic.w; x++) {
			int px, py;
			h700_rotate_point(scr_rot, scr_w, scr_h, pic.x + x, pic.y + y, &px, &py);
			if (px < 0 || py < 0 || px >= fb_w || py >= fb_h) continue;
			((uint32_t *)(base + (size_t)py * fb_stride))[px] = soft_row[x];
		}
	}
#ifdef __linux__
	{
		struct fb_var_screeninfo v;
		if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) == 0) {
			v.yoffset = (unsigned)(page * fb_h);
			ioctl(fb_fd, FBIOPAN_DISPLAY, &v);
		}
	}
#endif
	fb_page = page;
	spent += SDL_GetTicks() - t0;
	if (++frames == 300) {
		fprintf(stderr, "present: %u frames, avg %.1f ms (scale+flip), %d page(s)\n",
		        frames, spent / (double)frames, fb_pages);
		frames = spent = 0;
	}
}
/* ---- the GPU path: Mali through EGL on fbdev, via SDL's vivante driver
 * patched for Mali (no fb* API: EGL_DEFAULT_DISPLAY and a fbdev_window).
 * TortOS draws at 1024x768 into a target texture, scaled to the panel on
 * present, as on the Pixel 2. */
static SDL_Window  *gwin;
static SDL_Texture *screen_tex;
static bool         gpu;

static int te_kick;

static void gpu_present(void)
{
	static unsigned frames, spent, last;
	unsigned now = SDL_GetTicks();

	SDL_SetRenderTarget(ren, NULL);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	if (!scr_rot) {
		SDL_RenderCopy(ren, screen_tex, NULL, &pic);
	} else {
		/* The picture as held, turned about the middle of the panel: the
		 * rectangle is the upright one, centred where the turned one goes. */
		int ow = scr_rot == 180 ? scr_w : scr_h, oh = scr_rot == 180 ? scr_h : scr_w;
		SDL_Rect d = { ow / 2 - scr_w / 2 + pic.x, oh / 2 - scr_h / 2 + pic.y, pic.w, pic.h };
		SDL_RenderCopyEx(ren, screen_tex, NULL, &d, -(double)scr_rot, NULL, SDL_FLIP_NONE);
	}
	/* Mali transaction elimination skips tiles whose CRC matches what the GPU
	 * last wrote to that buffer, but diatom wrote game frames into the same fb0
	 * pages behind its back. After a handoff, tint every page faintly light
	 * and then faintly dark so every tile differs once and is rewritten. */
	if (te_kick > 0) {
		Uint8 c = te_kick > 3 ? 255 : 0;
		SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(ren, c, c, c, 3);
		SDL_RenderFillRect(ren, NULL);
		te_kick--;
	}
	SDL_RenderPresent(ren);
	SDL_SetRenderTarget(ren, screen_tex);
	if (last) spent += now - last;
	last = now;
	if (++frames == 300) {
		fprintf(stderr, "present: gpu, 300 frames, avg %.1f ms per frame\n", spent / 300.0);
		frames = spent = 0;
	}
}

/* An update being tried (launch.sh's update-apply.sh counts its starts in
 * .update/verify): the first picture shown is what says it works, and
 * launch.sh keeps it rather than putting the old one back. */
static void first_frame(void)
{
	static bool said;
	char path[96];
	FILE *f;

	if (said) return;
	said = true;
	snprintf(path, sizeof path, "%s/.update/verify", P_CARD);
	if (access(path, F_OK) != 0) return;
	snprintf(path, sizeof path, "%s/.update/first-frame", P_CARD);
	if ((f = fopen(path, "w"))) {
		fprintf(f, "%s\n", TORTOS_VERSION);
		fclose(f);
		sync();
	}
}

void plat_present(void)
{
	Uint8 r, g, b, a;

	first_frame();
	if (!gpu) { soft_present(); return; }
	SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
	gpu_present();
	SDL_SetRenderDrawColor(ren, r, g, b, a);
}

void plat_draw_to_screen(void) { SDL_SetRenderTarget(ren, gpu ? screen_tex : NULL); }

#ifndef SDL_HINT_VIDEODRIVER
#define SDL_HINT_VIDEODRIVER "SDL_VIDEODRIVER"
#endif

static bool gpu_init(void)
{
	SDL_RendererInfo info;

	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	SDL_SetHint(SDL_HINT_VIDEODRIVER, "vivante");
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "video: gpu init: %s\n", SDL_GetError());
		return false;
	}
	{
		/* The model's screen, turned the way its panel is; the Mali window
		 * takes the framebuffer's size in any case, which is what is drawn
		 * to below. */
		const h700_model *m = h700_model_get();
		bool side = !screen_tv() && (m->rot == 90 || m->rot == 270);
		int sw, sh;

		plat_screen_size(&sw, &sh);
		gwin = SDL_CreateWindow("TortOS", 0, 0, side ? sh : sw, side ? sw : sh,
		                        SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_SHOWN);
	}
	if (!gwin) { fprintf(stderr, "video: gpu window: %s\n", SDL_GetError()); goto fail; }
	SDL_ShowCursor(SDL_DISABLE);
	ren = SDL_CreateRenderer(gwin, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (!ren) { fprintf(stderr, "video: gpu renderer: %s\n", SDL_GetError()); goto fail; }
	{
		int ow = 0, oh = 0;
		if (SDL_GetRendererOutputSize(ren, &ow, &oh) != 0 || ow <= 0 || oh <= 0)
			SDL_GetWindowSize(gwin, &ow, &oh);
		scr_rot = h700_rotation(ow, oh);
		if (scr_rot == 90 || scr_rot == 270) picture_place(oh, ow);
		else                                 picture_place(ow, oh);
		fprintf(stderr, "video: %s, panel %dx%d, picture %dx%d at %d,%d, turned %d\n",
		        h700_model_get()->target, ow, oh, pic.w, pic.h, pic.x, pic.y, scr_rot);
	}
	screen_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
	                               TORTOS_SCREEN_W, TORTOS_SCREEN_H);
	if (!screen_tex) { fprintf(stderr, "video: gpu target: %s\n", SDL_GetError()); goto fail; }
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
	SDL_SetRenderTarget(ren, screen_tex);
	if (SDL_GetRendererInfo(ren, &info) == 0)
		fprintf(stderr, "renderer: %s on %s, vsync %s\n", info.name, SDL_GetCurrentVideoDriver(),
		        (info.flags & SDL_RENDERER_PRESENTVSYNC) ? "granted" : "DECLINED");
	gpu = true;
	return true;
fail:
	if (ren) { SDL_DestroyRenderer(ren); ren = NULL; }
	if (gwin) { SDL_DestroyWindow(gwin); gwin = NULL; }
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	return false;
}

/* TortOS's own screen for this model, 768 high on the 480-line panels:
 * 1024x768 on 640x480 and 1152x768 on 720x480, the panel's own shape, so the
 * picture fills it with nothing stretched; 1024x1024 on the 720x720 one.
 * TORTOS_SCREEN=WxH sets it by hand, to look at another model's layout. */
static void screen_choose(void)
{
	const h700_model *m = h700_model_get();
	const char *e = getenv("TORTOS_SCREEN");
	int w = 0, h = 0;

	if (e && sscanf(e, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240 && w <= 4096 && h <= 4096) {
		/* as asked */
	} else if (screen_tv()) {
		/* The TV's 1280x720, 768 high like the panels: 1365x768. */
		h = 768;
		w = HDMI_W * 768 / HDMI_H;
	} else if (m->w == m->h) {
		w = h = 1024;
	} else {
		h = 768;
		w = m->w * 768 / m->h;
	}
	tortos_screen_w = w;
	tortos_screen_h = h;
	{
		int pw, ph;
		plat_screen_size(&pw, &ph);
		fprintf(stderr, "video: TortOS draws at %dx%d for the %s (%s %dx%d)\n", w, h, m->name,
		        screen_tv() ? "TV" : "panel", pw, ph);
	}
}

bool plat_video_init(void)
{
	int i;
	const bool headless = getenv("TORTOS_HEADLESS") != NULL;
#ifdef __linux__
	struct fb_var_screeninfo v;
	struct fb_fix_screeninfo f;
#endif

	screen_choose();
	if (!getenv("TORTOS_SOFT") && !headless && gpu_init()) return true;
	fprintf(stderr, "video: falling back to the software renderer\n");
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
	surf = SDL_CreateRGBSurfaceWithFormat(0, TORTOS_SCREEN_W, TORTOS_SCREEN_H, 32,
	                                      SDL_PIXELFORMAT_ARGB8888);
	if (!surf) { fprintf(stderr, "surface: %s\n", SDL_GetError()); return false; }
	ren = SDL_CreateSoftwareRenderer(surf);
	if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); return false; }
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
	/* No panel at all, for drawing frames on a computer (--shot): the
	 * picture is drawn and nothing is shown. */
	if (headless) plat_screen_size(&fb_w, &fb_h);
#ifdef __linux__
	if (!headless) {
	fb_fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
	if (fb_fd < 0 || ioctl(fb_fd, FBIOGET_VSCREENINFO, &v) != 0 ||
	    ioctl(fb_fd, FBIOGET_FSCREENINFO, &f) != 0 || v.bits_per_pixel != 32) {
		fprintf(stderr, "video: no usable /dev/fb0\n");
		return false;
	}
	fb_w = (int)v.xres; fb_h = (int)v.yres; fb_stride = (int)f.line_length;
	fb_pages = (int)(f.smem_len / ((size_t)fb_stride * fb_h));
	if (fb_pages > 3) fb_pages = 3;
	if ((int)(v.yres_virtual / v.yres) < fb_pages) fb_pages = (int)(v.yres_virtual / v.yres);
	if (fb_pages < 1) fb_pages = 1;
	fb_len = (size_t)fb_stride * fb_h * fb_pages;
	fb_mem = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
	if (fb_mem == MAP_FAILED) { fb_mem = NULL; fprintf(stderr, "video: mmap fb0 failed\n"); return false; }
	}
#endif
	scr_rot = h700_rotation(fb_w, fb_h);
	if (scr_rot == 90 || scr_rot == 270) picture_place(fb_h, fb_w);
	else                                 picture_place(fb_w, fb_h);
	xmap = malloc(sizeof *xmap * (size_t)pic.w);
	ymap = malloc(sizeof *ymap * (size_t)pic.h);
	xw = malloc(sizeof *xw * (size_t)pic.w);
	yw = malloc(sizeof *yw * (size_t)pic.h);
	soft_row = malloc(sizeof *soft_row * (size_t)pic.w);
	if (!xmap || !ymap || !xw || !yw || !soft_row) return false;
	for (i = 0; i < pic.w; i++) {
		/* pixel-centre mapping, in 1/256ths */
		long c = ((2L * i + 1) * TORTOS_SCREEN_W * 128) / pic.w - 128;
		if (c < 0) c = 0;
		xmap[i] = (uint16_t)(c >> 8); xw[i] = (uint16_t)(c & 255);
	}
	for (i = 0; i < pic.h; i++) {
		long c = ((2L * i + 1) * TORTOS_SCREEN_H * 128) / pic.h - 128;
		if (c < 0) c = 0;
		ymap[i] = (uint16_t)(c >> 8); yw[i] = (uint16_t)(c & 255);
	}
	fprintf(stderr, "renderer: software %dx%d -> fb0 %dx%d stride %d, %d page(s), picture %dx%d at %d,%d, turned %d\n",
	        TORTOS_SCREEN_W, TORTOS_SCREEN_H, fb_w, fb_h, fb_stride, fb_pages,
	        pic.w, pic.h, pic.x, pic.y, scr_rot);
	return true;
}

void plat_video_quit(void)
{
	if (ren) { SDL_DestroyRenderer(ren); ren = NULL; }
	if (gwin) { SDL_DestroyWindow(gwin); gwin = NULL; SDL_QuitSubSystem(SDL_INIT_VIDEO); }
	if (surf) { SDL_FreeSurface(surf); surf = NULL; }
#ifdef __linux__
	if (fb_mem) { munmap(fb_mem, fb_len); fb_mem = NULL; }
	if (fb_fd >= 0) { close(fb_fd); fb_fd = -1; }
#endif
}

#ifdef __linux__
/* Open what is new among event0..event11 and close what has gone. A node is
 * the power key's (axp2202-pek: POWER and nothing a pad has), the jack's
 * (SW_HEADPHONE_INSERT), or one of the rest, all of which are read alike.
 * Nodes stay open: closing one waits out an RCU grace period in the kernel,
 * so only a node that has gone is closed. */
static void input_scan(void)
{
	unsigned long keys[NLONGS(KEY_MAX)], sw[NLONGS(SW_MAX)];
	char path[32], name[64];
	int i, fd;

	for (i = 0; i < EV_NODES; i++) {
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if (ev_fd[i] >= 0) {
			if (access(path, F_OK) == 0) continue;
			if (ev_fd[i] == fd_power) fd_power = -1;
			if (ev_fd[i] == jack_fd)  jack_fd = -1;
			close(ev_fd[i]);
			ev_fd[i] = -1;
			if (dbg_input) fprintf(stderr, "[in] event%d gone\n", i);
			continue;
		}
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		memset(keys, 0, sizeof keys);
		memset(sw, 0, sizeof sw);
		name[0] = '\0';
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw);
		ioctl(fd, EVIOCGNAME(sizeof name), name);
		name[sizeof name - 1] = '\0';
		ev_fd[i] = fd;
		ev_stick[i] = false;
		if (jack_fd < 0 && BIT_IS_SET(sw, SW_HEADPHONE_INSERT)) {
			jack_fd = fd;
		} else if (fd_power < 0 && BIT_IS_SET(keys, KEY_POWER) &&
		           !BIT_IS_SET(keys, BTN_SOUTH) && !BIT_IS_SET(keys, KEY_VOLUMEUP)) {
			fd_power = fd;
		} else {
			/* The sticks are ABS_Z, ABS_RX (left) and ABS_RY, ABS_RZ (right)
			 * over +-4096 on the built-in pad. A Bluetooth pad may put a
			 * trigger on the same code, 0 and up: not a stick. */
			struct input_absinfo ax;
			ev_stick[i] = ioctl(fd, EVIOCGABS(ABS_Z), &ax) == 0 && ax.minimum < 0;
		}
		fprintf(stderr, "input: event%d \"%s\"%s%s\n", i, name,
		        fd == fd_power ? " (power)" : fd == jack_fd ? " (jack)" : "",
		        ev_stick[i] ? " (sticks)" : "");
	}
}

/* Every two seconds, from the input poll. */
static void input_rescan(void)
{
	static unsigned next;
	unsigned t = SDL_GetTicks();

	if (next && (int)(t - next) < 0) return;
	next = t + 2000;
	input_scan();
}
#endif

bool plat_input_init(void)
{
	char marker[512];
	snprintf(marker, sizeof marker, "%s/.input_debug", P_ROOT);
	dbg_input = getenv("TORTOS_INPUT_DEBUG") != NULL || access(marker, F_OK) == 0;
#ifdef __linux__
	input_scan();
	if (fd_power < 0) fprintf(stderr, "input: no power key found\n");
#endif
	return true;
}

/* Throw away everything that queued up while a game owned the screen. */
void plat_input_flush(void)
{
	SDL_Event e;
	SDL_PumpEvents();
	while (SDL_PollEvent(&e)) { }
#ifdef __linux__
	{
		struct input_event ev;
		int i;
		for (i = 0; i < EV_NODES; i++)
			while (ev_fd[i] >= 0 && ev_fd[i] != jack_fd &&
			       read(ev_fd[i], &ev, sizeof ev) == (ssize_t)sizeof ev) { }
	}
#endif
}

/* No wait, as on the Pixel 2: the keys are read straight from the kernel, and
 * a boot on plastron makes no input noise (three recorded 2026-10-12: a plain
 * one, power held, buttons pressed, had nothing but the presses themselves),
 * so emptying the queues is enough. The 350 ms this replaces waited out
 * TrimUI's input daemon. */
void plat_input_settle(in_state *st)
{
	plat_input_flush();
	memset(st, 0, sizeof *st);
}

/* The descriptors stay open: they are display-independent. */
void plat_input_quit(void) { }

/* The lid of a clamshell (RG35XX SP, RG34XX SP, RG SP): the power chip's hall
 * sensor, 1 open and 0 shut, as NextUI reads it. Shutting it is a press of
 * POWER: the game is saved and the device switches off. Only the moment it
 * shuts counts, once, whoever asks first: the shelf's poll or the watch kept
 * on POWER while a game runs. */
#define LID_PATH "/sys/class/power_supply/axp2202-battery/hallkey"

static bool lid_shut_now(void)
{
	static int was = -1;                 /* -1 not read yet, -2 no lid */
	static unsigned next;
	unsigned t;
	char c = 0;
	int fd, now;

	if (was == -2) return false;
	if (was == -1 && (!h700_model_get()->lid || access(LID_PATH, F_OK) != 0)) {
		was = -2;
		return false;
	}
	t = SDL_GetTicks();
	if (was >= 0 && (int)(t - next) < 0) return false;   /* ten looks a second */
	next = t + 100;
	if ((fd = open(LID_PATH, O_RDONLY | O_CLOEXEC)) < 0) return false;
	if (read(fd, &c, 1) != 1) c = 0;
	close(fd);
	if (c != '0' && c != '1') return false;
	now = c == '1';
	if (was < 0 || now == was) { was = now; return false; }
	was = now;
	if (!now) fprintf(stderr, "lid: shut, as POWER\n");
	return !now;
}

static int hat_v[2], stick_v[2];

static void dpad_apply(in_state *st)
{
	int x = hat_v[0] ? hat_v[0] : stick_v[0];
	int y = hat_v[1] ? hat_v[1] : stick_v[1];
	plat_set_btn(st, IN_LEFT,  x < 0);
	plat_set_btn(st, IN_RIGHT, x > 0);
	plat_set_btn(st, IN_UP,    y < 0);
	plat_set_btn(st, IN_DOWN,  y > 0);
}

static void poll_fd(int fd, bool stick, in_state *st)
{
#ifdef __linux__
	struct input_event ev;
	size_t i;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
		if (ev.type == EV_ABS && (ev.code == ABS_HAT0X || ev.code == ABS_HAT0Y)) {
			bool x = ev.code == ABS_HAT0X;
			if (dbg_input) fprintf(stderr, "[in] fd=%d hat%c=%d\n", fd, x ? 'x' : 'y', ev.value);
			hat_v[x ? 0 : 1] = ev.value;
			dpad_apply(st);
			continue;
		}
		/* Left stick = d-pad: X ABS_Z, Y ABS_RX (up negative), +-4096, on at
		 * 50%, off below 35%. Only on a model with a left stick, and from a
		 * node whose axes are a stick. The right one, ABS_RY and ABS_RZ, has
		 * nothing to do on the shelf. */
		if (ev.type == EV_ABS && (ev.code == ABS_RY || ev.code == ABS_RZ)) continue;
		if (ev.type == EV_ABS && (ev.code == ABS_Z || ev.code == ABS_RX)) {
			if (!stick || !h700_model_get()->lstick) continue;
			int k = ev.code == ABS_Z ? 0 : 1;
			if (ev.value <= -2048) stick_v[k] = -1;
			else if (ev.value >= 2048) stick_v[k] = 1;
			else if (ev.value > -1430 && ev.value < 1430) stick_v[k] = 0;
			dpad_apply(st);
			continue;
		}
		if (ev.type != EV_KEY || ev.value == 2) continue;
		if (dbg_input) fprintf(stderr, "[in] fd=%d code=%d val=%d\n", fd, ev.code, ev.value);
		/* No FN key here: MENU held turns the volume keys into brightness. */
		/* MENU acts on release, and not at all after a brightness chord. */
		if (ev.code == 312) {
			if (ev.value == 1) { menu_held = true; menu_chord = false; }
			else {
				menu_held = false;
				if (!menu_chord) plat_set_btn(st, IN_MENU, true);
				plat_set_btn(st, IN_MENU, false);
			}
			continue;
		}
		if (ev.code == KEY_VOLUMEUP || ev.code == KEY_VOLUMEDOWN) {
			bool up = ev.code == KEY_VOLUMEUP;
			bool *br = up ? &bright_up : &bright_dn;
			if (ev.value == 1) { *br = menu_held; if (menu_held) menu_chord = true; }
			plat_set_btn(st, *br ? (up ? IN_BRIGHTUP : IN_BRIGHTDN)
			                     : (up ? IN_VOLUP : IN_VOLDN), ev.value == 1);
			continue;
		}
		for (i = 0; i < sizeof keymap / sizeof keymap[0]; i++)
			if (keymap[i].code == ev.code) {
				plat_set_btn(st, keymap[i].b, ev.value == 1);
				break;
			}
	}
#else
	(void)fd; (void)stick; (void)st;
#endif
}

/* keyboard fallback so the native dev build is drivable */
static in_button map_key(SDL_Keycode k)
{
	switch (k) {
	case SDLK_LEFT: return IN_LEFT;
	case SDLK_RIGHT: return IN_RIGHT;
	case SDLK_UP: return IN_UP;
	case SDLK_DOWN: return IN_DOWN;
	case SDLK_RETURN: return IN_ACCEPT;
	case SDLK_ESCAPE: return IN_BACK;
	case SDLK_BACKSPACE: return IN_BACK;
	case SDLK_MINUS: return IN_VOLDN;
	case SDLK_EQUALS: return IN_VOLUP;
	default: return IN_NONE;
	}
}

void plat_input_poll(in_state *st)
{
	memset(st->pressed, 0, sizeof st->pressed);
	if (plat_terminating()) st->quit_requested = true;
	/* The jack, checked here because this is the one thing every screen does
	 * once a frame - and, more to the point, the one thing the launcher stops
	 * doing while a game runs, since it is blocked in plat_resident_wait. That
	 * is exactly the ownership boundary the level needs: whoever is pumping
	 * input owns the volume, so the launcher must not re-apply a level over
	 * Diatom's while Diatom holds it. Diatom polls the same switch on its own
	 * side for the same reason. */
	plat_audio_jack_poll();
	/* And the mute switch, for the same reason and on the same frame. */
	plat_mute_poll(true);
	SDL_Event e;
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_QUIT:
			st->quit_requested = true;
			break;
		case SDL_KEYDOWN:
		case SDL_KEYUP:
			if (e.key.repeat) break;
			plat_set_btn(st, map_key(e.key.keysym.sym), e.type == SDL_KEYDOWN);
			if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_q)
				st->quit_requested = true;
			break;
		}
	}
#ifdef __linux__
	{
		int i;
		input_rescan();
		for (i = 0; i < EV_NODES; i++)
			if (ev_fd[i] >= 0 && ev_fd[i] != jack_fd) poll_fd(ev_fd[i], ev_stick[i], st);
	}
#endif
	if (lid_shut_now()) {
		plat_set_btn(st, IN_POWER, true);
		plat_set_btn(st, IN_POWER, false);
	}
}

/* The launcher and Diatom take turns on one framebuffer here, so there is
 * nothing to hand over. */
void device_display_release(void) { }
void device_display_take(void) { te_kick = 6; }

/* The power key's queue, drained: true if a press was in it. The launcher
 * watches power this way while a child or a game owns the screen, which is
 * the one control that always has to work. */
bool device_power_pressed(void)
{
	bool pressed = false;
#ifdef __linux__
	struct input_event ev;

	while (fd_power >= 0 && read(fd_power, &ev, sizeof ev) == (ssize_t)sizeof ev)
		if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1)
			pressed = true;
#endif
	if (lid_shut_now()) pressed = true;
	return pressed;
}

/* ---- volume and brightness, straight at the hardware ----------------------
 *
 * TortOS's own code, against the same two device interfaces the emulator uses.
 * It replaced a third-party settings library, which bought three things beyond
 * independence:
 *
 *   - The scales MATCH. Diatom drives volume as 21 positions and brightness
 *     as a 12-rung ladder; libmsettings used 0-20 and 0-10. Every level
 *     crossing the socket had to be rescaled, and a rescale is where an
 *     off-by-one hides. Both sides now speak the same ladder and the
 *     conversion is the identity.
 *   - Settings persist in TortOS's own file rather than the stock firmware's
 *     /mnt/UDISK/system.json, which is TrimUI's state and not ours to own.
 *   - One fewer binary on the card.
 *
 * The device facts here were measured, not guessed, and two of them are traps:
 *
 *   `digital volume` (0-63) is the speaker level and is INVERTED - 0 is
 *   loudest, 63 is quietest - while the driver's own metadata advertises the
 *   opposite. It also declares mute=0, so its minimum is maximum attenuation
 *   (about -74 dB) rather than silence; the speaker switch carries the last
 *   step.
 *
 *   `Headphone Volume` is NOT a speaker level. Raising it routes audio to the
 *   jack and mutes the speakers. It stays at zero.
 *
 * The backlight has no /sys/class/backlight on this device; it is the
 * Allwinner disp2 engine, addressed with plain command numbers (not _IOWR) and
 * an unsigned long[4] argument block - the same call tools/setbright.c makes
 * before the launcher exists. */

#ifdef __linux__
#include <sys/ioctl.h>

/* From the kernel UAPI (sound/asound.h), vendored rather than depended on.
 * Only the integer case is needed; the union is declared at full size because
 * its size is what _IOWR bakes into the request number, and a wrong layout
 * produces a wrong request number rather than a failed call. */
struct pl_ctl_elem_id {
	unsigned int  numid;
	int           iface;
	unsigned int  device;
	unsigned int  subdevice;
	unsigned char name[44];
	unsigned int  index;
};
struct pl_aes_iec958 {
	unsigned char status[24], subcode[147], pad, dig_subframe[4];
};
struct pl_ctl_elem_value {
	struct pl_ctl_elem_id id;
	unsigned int indirect: 1;
	union {
		union { long value[128]; long *value_ptr; } integer;
		union { long long value[64]; long long *value_ptr; } integer64;
		union { unsigned int item[128]; unsigned int *item_ptr; } enumerated;
		union { unsigned char data[512]; unsigned char *data_ptr; } bytes;
		struct pl_aes_iec958 iec958;
	} value;
	unsigned char reserved[128];
};
#define PL_CTL_ELEM_READ   _IOWR('U', 0x12, struct pl_ctl_elem_value)
#define PL_CTL_ELEM_WRITE  _IOWR('U', 0x13, struct pl_ctl_elem_value)

/* And for making a control, as the Pixel 2's side does: the integer case of
 * the info struct, its union at full size for the same reason, and the TLV
 * header alone, since the request number holds the header's size and not the
 * data's. */
struct pl_ctl_elem_info {
	struct pl_ctl_elem_id id;
	int           type;
	unsigned int  access;
	unsigned int  count;
	int           owner;
	union {
		struct { long min, max, step; } integer;
		unsigned char reserved[128];
	} value;
	unsigned char reserved[64];
};
struct pl_ctl_tlv {
	unsigned int numid;
	unsigned int length;
	unsigned int tlv[];
};
#define PL_CTL_ELEM_INFO   _IOWR('U', 0x11, struct pl_ctl_elem_info)
#define PL_CTL_ELEM_ADD    _IOWR('U', 0x17, struct pl_ctl_elem_info)
#define PL_CTL_TLV_WRITE   _IOWR('U', 0x1b, struct pl_ctl_tlv)
#define PL_CTL_ELEM_UNLOCK _IOW('U', 0x15, struct pl_ctl_elem_id)

#define GAIN_CTL     "lineout volume"   /* "digital volume" is locked by BaseOS */
#define GAIN_RAW_MAX 31          /* 31 loudest, 0 mute: NOT inverted */

/* Only the top of that register is worth spending on the volume keys. The
 * control is 1.16 dB per step, so using all 63 puts 73 dB across 21 positions -
 * 3.65 dB a press, which made 60% of the scale -29 dB and the bottom two thirds
 * inaudible. That is not a curve shape problem: dB is already the perceptually
 * even axis, the same reason the brightness ladder below is geometric. It is a
 * RANGE problem, and 73 dB is simply more than a handheld speaker has.
 *
 * Measured on the device 2026-08-28 with a 440 Hz tone at -1.4 dBFS captured on
 * its own microphone. Coarse sweep, room baseline ~40 rms:
 *
 *   raw 0   10034 rms   201x room      raw 31    114 rms   2.3x room
 *   raw 16   1485 rms    30x room      raw 47     34 rms   inaudible
 *
 * The floor was first set at 34 by reading that table, and Eric reported the
 * bottom of the scale as dead. A finer sweep says why - room baseline 33:
 *
 *   raw 18  1091 rms  32.7x      raw 30    85 rms   2.5x
 *   raw 22   404 rms  12.1x      raw 34    55 rms   1.6x
 *   raw 26   173 rms   5.2x
 *
 * 34 is 1.6x room noise, so the last few positions were all sitting in the
 * noise and were indistinguishable from each other. 26 is 5.2x: quiet, and
 * unmistakably present. That is the floor, ~1.5 dB a press across the 21
 * positions.
 *
 * Those rms numbers were captured with HP_CTL already at 0 - the sweep script
 * sets it before measuring - so they describe the chain as it behaves now, and
 * the 18 dB that mixer_defaults() restored was never inside them. A note here
 * briefly claimed the opposite. That was inferred rather than read off the
 * script which produced the table, and the script was on disk the whole time.
 * The 18 dB gap was between the SWEEP and gameplay, not inside the sweep, which
 * is exactly why the table looked sane while the device sounded quiet.
 *
 * What is weak here is the instrument, not the conditions. Those readings came
 * from a microphone across the room, where raw 26 is 5.2x the room and raw 34
 * is indistinguishable from it. A handheld at arm's length is a different
 * question: what reads as silence over there is plainly audible in your hands.
 * That is why the bottom of the scale was still reported as too loud once the
 * chain was fixed, and why the floor below is now set by ear rather than by
 * that table.
 *
 * That session had ONE WORKING SPEAKER, which nobody knew at the time. The
 * quiet channel turned out on 2026-09-02 to be a loose connection on the PCB;
 * it was resoldered and both now play evenly. So 39 was originally judged
 * against roughly half this device's output.
 *
 * It stood anyway. Re-heard on the repaired hardware the same day - the quiet
 * end, the balance and the general sound - and called right, so the constant
 * now has two independent confirmations rather than one lucky derivation. Do
 * not weaken it back to a guess on the strength of the history above.
 *
 * 39, chosen on the device on 2026-08-31 with a game playing, stepping the
 * register down until Eric called it: raw 37 is barely audible and is where he
 * wanted position 1. 39 is the constant that puts position 1 on 37 in this
 * ladder AND in Diatom's, which round differently; 26 put it on 25. Position 20
 * still lands on raw 0, so nothing about maximum changes.
 *
 * It costs resolution. Twenty positions across 39 is about 2.3 dB a press
 * rather than 1.5, bought with a range of 45 dB rather than 30. That is the
 * trade worth making: 30 dB down is not quiet in a room that is quiet, which
 * a microphone across the room could not tell us and an ear could. */
#define GAIN_RAW_USABLE 26

/* Headphones need a different window, not the same one moved.
 *
 * Set by ear on 2026-09-02 with a game playing and a plug in the jack, the same
 * method that produced 39. The ceiling first: above raw 8 it is uncomfortable,
 * so 8 is where position 20 belongs. Then the floor, stepping down - 37, 45,
 * 49, 53 and 57 were each still too loud to be a minimum, and 61 was called
 * right.
 *
 * So the jack spends 53 register steps where the speaker spends 39, and an
 * offset cannot express that. An offset from the measured ceiling would have
 * put position 1 on 47, which was rejected on the way past. That is physically
 * unsurprising: headphones are far more efficient than this speaker, so the
 * same twenty presses have to cover more ground.
 *
 * The cost is resolution. 53 steps across 20 positions is about 3.1 dB a press
 * against the speaker's 2.3. Giving the jack its own number of positions would
 * fix that and is not worth it - 21 positions are shared verbatim with Diatom
 * and launch.sh so a level crossing the socket needs no conversion, and that
 * property is worth more than 0.8 dB of granularity.
 *
 * Both pairs are tied to one game's mix, exactly as 39 was. A quieter game sits
 * under this floor. Consistent with what was already here, not worse. */
#define SPK_RAW_TOP     0
#define SPK_RAW_BOTTOM  GAIN_RAW_USABLE
#define HP_RAW_TOP      0
#define HP_RAW_BOTTOM   26

#define SPEAKER_CTL  "SPK Switch"   /* the speaker's only true mute */
#define HP_CTL       "Headphone Volume"   /* 0-7, 6 dB a step, INVERTED */
#define HP_CTL_QUIET 7                    /* its quiet end, for the cut */
#define SWAP_CTL     "DAC Swap"           /* 1 crosses left and right */
#define HPSW_CTL     "Headphone Switch"   /* the headphone stage, which the speaker runs off */
#define VOL_MAX      PLAT_VOL_MAX         /* 21 positions, 0..20 - Diatom's scale */

#define DISP_LCD_SET_BRIGHTNESS 0x102
#define DISP_LCD_GET_BRIGHTNESS 0x103

/* Perceived brightness is proportional, not linear, so the rungs are
 * geometric. The first is the panel's measured floor: 0 and 1 are black on
 * this display and the driver clamps neither. Identical to Diatom's ladder,
 * which is what makes the level handoff exact. */
static const unsigned char bright_ladder[] = {
	2, 4, 8, 16, 32, 48, 72, 96, 128, 160, 192, 255
};
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)
/* The table is the definition; the header only publishes its extent. If they
 * ever disagree this stops the build rather than shipping a rescale that is
 * quietly off by a rung, which is the bug that put the maximum in a header. */
_Static_assert(BRIGHT_MAX == PLAT_BRIGHT_MAX, "bright_ladder vs PLAT_BRIGHT_MAX");

static int clampi(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static int mixer_fd = -1, disp_fd = -1;
static int cur_vol = -1, cur_bright = -1;

static int ctl_io(const char *name, long *val, int write)
{
	struct pl_ctl_elem_value v;

	if (mixer_fd < 0) return -1;
	memset(&v, 0, sizeof v);
	v.id.iface = 2;                                 /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)v.id.name, sizeof v.id.name, "%s", name);
	if (write) {
		v.value.integer.value[0] = *val;
		return ioctl(mixer_fd, PL_CTL_ELEM_WRITE, &v);
	}
	if (ioctl(mixer_fd, PL_CTL_ELEM_READ, &v) < 0) return -1;
	*val = v.value.integer.value[0];
	return 0;
}

/* A USB-C DAC's volume, as on the Pixel 2: a software one, "USB Playback
 * Volume" on this card, which plastron's ALSA config puts in front of the DAC
 * (its pcm.usb), with the DAC's own control set to full by the system when it
 * appears. The DAC's own comes and goes with it; this one is always here, so
 * it is written with every level, the codec's too, and plugging a DAC in needs
 * nothing re-applied.
 *
 * The Pixel's numbers, so a level is as loud through the same DAC on either:
 * 0-255 over -95.625 to 0 dB, 0.375 dB a step, 0 silence, and its window, set
 * by ear there with Apple's adapter. Not inverted, unlike this codec's own
 * controls. Diatom's Brick port writes the same control with the same numbers.
 * Change one, change the other, and asound.conf's min_dB with them. */
#define USB_CTL        "USB Playback Volume"
#define USB_RAW_MAX    255
#define USB_DB_MIN     (-9562)   /* hundredths of a dB, as alsa-lib rounds -95.625 */
#define USB_DB_STEP    37        /* and 0.375 */
#define USB_ATT_TOP    11
#define USB_ATT_BOTTOM 188

/* Both channels: one written alone reads as a balance problem. */
static void usb_write(long raw)
{
	struct pl_ctl_elem_value v;

	if (mixer_fd < 0) return;
	memset(&v, 0, sizeof v);
	v.id.iface = 2;                                 /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)v.id.name, sizeof v.id.name, "%s", USB_CTL);
	v.value.integer.value[0] = raw;
	v.value.integer.value[1] = raw;
	if (ioctl(mixer_fd, PL_CTL_ELEM_WRITE, &v) < 0)
		fprintf(stderr, "settings: mixer rejected '%s' = %ld\n", USB_CTL, raw);
}

/* Silence at level 0 and with the mute switch down, as for the codec. */
static long usb_raw(int v, bool cut)
{
	return cut ? 0
	     : USB_RAW_MAX - aout_level_to_raw(v, VOL_MAX, USB_ATT_TOP, USB_ATT_BOTTOM);
}

/* alsa-lib makes the USB control itself the first time something plays
 * through a DAC, at 0 dB, the loudest there is, and whoever made it is the
 * only one who may write it while they have it open (seen on the Brick
 * 2026-11-30: a second handle was refused). Made here first, before Muse or a
 * game can play, it is kept as it is, at the player's level. It has to be the
 * shape alsa-lib checks for, or it is replaced: two channels, 0-255, and a dB
 * scale. A control added by hand stays until the next boot, so a restart finds
 * it there. Unlocked, as this holds the card open for good and Diatom writes
 * the level during a game. */
static void usb_volume_create(void)
{
	struct pl_ctl_elem_info info;
	unsigned int tlv[6];

	if (mixer_fd < 0) return;
	memset(&info, 0, sizeof info);
	info.id.iface = 2;                              /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)info.id.name, sizeof info.id.name, "%s", USB_CTL);
	if (ioctl(mixer_fd, PL_CTL_ELEM_INFO, &info) == 0) return;
	info.type   = 2;                                /* SNDRV_CTL_ELEM_TYPE_INTEGER */
	/* The dB scale readable as well as writable: this kernel doesn't mark
	 * it readable once written, as newer ones do, and alsa-lib's softvol
	 * removes a control whose scale it can't read and adds its own, at
	 * full level and locked to whichever player has the DAC open. */
	info.access = 0x3 | 0x30;                       /* READWRITE, TLV_READWRITE */
	info.count  = 2;
	info.owner  = 1;                                /* one element, on adding */
	info.value.integer.max = USB_RAW_MAX;
	if (ioctl(mixer_fd, PL_CTL_ELEM_ADD, &info) < 0) {
		fprintf(stderr, "settings: could not add '%s'\n", USB_CTL);
		return;
	}
	tlv[0] = info.id.numid;
	tlv[1] = 4 * sizeof tlv[0];
	tlv[2] = 1;                                     /* SNDRV_CTL_TLVT_DB_SCALE */
	tlv[3] = 2 * sizeof tlv[0];
	tlv[4] = (unsigned int)USB_DB_MIN;
	tlv[5] = USB_DB_STEP;
	if (ioctl(mixer_fd, PL_CTL_TLV_WRITE, tlv) < 0)
		fprintf(stderr, "settings: no dB scale for '%s'\n", USB_CTL);
	if (ioctl(mixer_fd, PL_CTL_ELEM_UNLOCK, &info.id) < 0)
		fprintf(stderr, "settings: could not unlock '%s'\n", USB_CTL);
	/* Added at 0, silence: the middle until a level is known. */
	usb_write(usb_raw(VOL_MAX / 2, false));
}

/* Every nudge of the rocker lands here, including while a game is running, so
 * what this costs is a frame-budget question rather than a tidiness one.
 * Measured on the card 2026-09-05: the atomic_open/atomic_commit this replaces
 * was 3.03 ms median with a 9.27 ms tail, against a 16.7 ms frame. The two
 * writes below are 0.48 ms each with a 0.59 ms tail. */
static void levels_save(void)
{
	db_set_int(db_dev(), "volume", cur_vol);
	db_set_int(db_dev(), "brightness", cur_bright);
}

/* Write a control and complain if it does not land. Discarding this return is
 * what cost the project 18 dB for its whole life; see mixer_defaults(). */
static void ctl_set(const char *name, long val)
{
	if (ctl_io(name, &val, 1) < 0)
		fprintf(stderr, "settings: mixer rejected '%s' = %ld\n", name, val);
}

/* Codec-wide state that the volume keys do not own, set once at init.
 *
 * HP_CTL is 0-7 at 6 dB a step and is INVERTED, exactly like GAIN_CTL above:
 * 0 is loudest, 7 is near silence. The driver's TLV claims the opposite
 * (dBscale-min=-42 dB, step +6 dB) and is wrong in the same way it is wrong
 * about GAIN_CTL, so the metadata cannot be trusted on this codec at all.
 *
 * Despite its name it is not the jack. SPEAKER_CTL drives the speaker off the
 * headphone stage, so this control gates everything the device plays. Diatom's
 * port carried a comment insisting that raising it rerouted output to the jack
 * and muted the speakers - what actually happens is that raising it attenuates
 * the speaker, which sounds identical and is not the same thing. Settled by
 * ear on 2026-08-31: at 7 the speaker is barely audible, at 0 it is loud.
 *
 * This write already existed, in apply_volume, spelled "Headphone" - a control
 * this codec does not have. PL_CTL_ELEM_WRITE matches names exactly, the
 * return was thrown away, and so every sound the device ever made came out
 * 18 dB down while the source read as though it were setting this to zero.
 *
 * SWAP_CTL at 1 crosses the channels. The stock hook clears it
 * (runtrimui-original.sh: `tinymix set 1 0`) and so does NextUI; we never did,
 * so left and right have been backwards the entire time. It is an enumerated
 * control rather than an integer, but the value union overlaps and we only
 * ever write item 0, so the integer path reaches it.
 *
 * HP_CTL stays at 0 for both outputs. The jack was calibrated on 2026-09-02 and
 * the answer was not this control: 9.3 dB was wanted at the ceiling and this
 * steps in sixes, and it attenuates the speaker as well, so it cannot be moved
 * for the jack alone. The headphone case is handled by its own window on
 * GAIN_CTL instead - see HP_RAW_TOP. The one exception is the cut, in
 * apply_volume.
 *
 * HPSW_CTL on, always. With it and SPEAKER_CTL both off the codec stops taking
 * samples (see apply_volume), so the cut, which turns SPEAKER_CTL off, is only
 * safe while this one is on. TrimUI's system left it on; plastron's comes up
 * with it off, and there every mute and every level 0 stopped the sound
 * device instead of silencing it: Muse's clock stood still until the cut came
 * off (found 2026-10-16). The speaker runs off this stage too, and with it
 * off after being on the speaker was weak. */
static void mixer_defaults(void)
{
	if (mixer_fd < 0) return;
	ctl_set("OutputL Mixer DACL Switch", 1);
	ctl_set("OutputR Mixer DACR Switch", 1);
	ctl_set("LINEOUT Switch", 1);
}

/* Is there a plug in the headphone jack?
 *
 * SW_HEADPHONE_INSERT on the codec's own input node. This device exposes the
 * state nowhere else: there is no ALSA jack kcontrol among its seventeen
 * controls and nothing under /sys for it, so the only way to ask is EVIOCGSW,
 * which is why this opens an input device rather than reading a file.
 *
 * Found by capability rather than by number, by input_scan with the rest: the
 * cost of the wrong node is a volume ladder silently calibrated for the wrong
 * output. */
/* No SW_HEADPHONE_INSERT node on the H700: the codec reports the jack through
 * the extcon switch class, as "HEADPHONE=0|1". */
static int jack_present(void)
{
	char buf[64] = "";
	int fd = open("/sys/class/switch/extcon0/state", O_RDONLY | O_CLOEXEC);

	if (fd < 0) return 0;
	if (read(fd, buf, sizeof buf - 1) < 0) buf[0] = '\0';
	close(fd);
	return strstr(buf, "HEADPHONE=1") ? 1 : 0;
}

static int jack_was = -1;         /* last state acted on; -1 = never asked */

/* THE MUTE SWITCH, and why it is read here rather than as an input event.
 *
 * Measured 2026-09-16 by watching every input device and every exported GPIO
 * while the switch was flipped. It reports two ways: as EV_SW code 1 on
 * /dev/input/event3, and as this pin. The pin is the one worth reading,
 * because an event only arrives on a CHANGE - it says nothing about which way
 * the switch is pointing at boot, after a resume, or after the launcher
 * restarts, which is exactly when a physical control and the software can
 * disagree. A file that always holds the truth cannot drift.
 *
 * DOWN, which reads 1, is muted. Eric's call: "off" is what the position says,
 * and on a mute switch that labels the sound.
 *
 * Opened once and pread, not opened per poll: this runs from plat_input_poll,
 * which every screen calls once a frame. */
#define MUTE_GPIO "/sys/class/gpio/gpio243/value"
static int mute_fd = -1;
/* Tri-state: -1 means "not known", which is not the same as "not muted".
 *
 * The switch can be flipped DURING a game, when Diatom owns the codec and this
 * side is blocked in plat_resident_wait seeing nothing. Coming back with a
 * remembered position, the poll below compares the hardware against it, finds
 * them equal and returns without re-applying - so the launcher would play at
 * full volume with the switch down. Exactly the fault jack_forget exists to
 * prevent, and found by reading its comment. */
static int muted = -1;

static bool mute_switch_down(void)
{
	char c = 0;

	if (mute_fd < 0) mute_fd = open(MUTE_GPIO, O_RDONLY | O_CLOEXEC);
	if (mute_fd < 0) return false;
	if (pread(mute_fd, &c, 1, 0) != 1) return false;
	return c == '1';
}

static void apply_volume(int v)
{
	int hp = jack_present();
	bool cut = v == 0 || muted == 1;
	long raw = cut ? 0
	         : GAIN_RAW_MAX - aout_level_to_raw(v, VOL_MAX,
	                             hp ? HP_RAW_TOP : SPK_RAW_TOP,
	                             hp ? HP_RAW_BOTTOM : SPK_RAW_BOTTOM);
	long quiet = cut ? HP_CTL_QUIET : 0;
	long on = !cut && !hp;   /* the speaker stays off while headphones are in */

	jack_was = hp;
	cur_vol = v;
	/* Zero has to cut the path, not merely attenuate it - and so does the
	 * switch, which is why it lands here rather than beside the callers: every
	 * route that re-applies a level (a nudge, a jack coming out) passes
	 * through this line and honors the switch for free.
	 *
	 * SPEAKER_CTL cuts the speaker only, so with headphones in the switch and
	 * level 0 both left them playing until 2026-09-30. They are cut by level
	 * instead: GAIN_CTL and HP_CTL both at their quiet ends, about -116 dB and
	 * silent by ear that day. Not "Headphone Switch", tried the same day: with
	 * it and SPEAKER_CTL both off the codec stops taking samples (hw_ptr stood
	 * still), and whatever waits on its stream waits until one comes back on -
	 * a game froze switching to a headset until the mute came off. */
	ctl_io(GAIN_CTL, &raw, 1);
	(void)quiet;
	ctl_io(SPEAKER_CTL, &on, 1);
	/* And a USB-C DAC, which the switch mutes with the rest */
}

/* Re-apply if the plug went in or came out since the last time.
 *
 * Without this a level only moves to the right ladder at the next volume press,
 * so plugging in mid-game leaves the old register in place - which is precisely
 * the moment the difference is 9 dB and being worn on your head. Cheap enough
 * to call from a periodic path: one ioctl on an already-open fd, and it writes
 * nothing unless the state actually changed. */
bool plat_headphones_present(void) { return jack_present() != 0; }

/* The codec is card 0, so a card 1 that has a USB id is a USB-C DAC, as on the
 * Pixel 2: plastron's usbrole makes the port a host when the power chip says
 * something that wants power is plugged in, and its kernel keeps the port's
 * 5 V from anything else, a charger above all, which is what held this back
 * until 2026-11-30. */
bool plat_usb_audio_present(void)
{
	return access("/proc/asound/card1/usbid", F_OK) == 0;
}

/* Files over the USB cable while a computer has the Brick on it, Down To The
 * Wire as on the Pixel 2, and over Wi-Fi by Over The Hare otherwise. A
 * computer is one that has brought up the cable's network link (its carrier):
 * a charger powers the cable but never does. The controller's own state is no
 * use here, as it says "configured" from the first computer on, through
 * unplugs and chargers; plastron's usbgadget drops the link whenever the
 * cable loses power. plastron gives usb0 this address. Two small reads,
 * asked as menus are built. */
#define CABLE_ADDR "10.55.0.2"
#define UDC_DIR    "/sys/class/udc"

static bool file_starts(const char *path, const char *word)
{
	char buf[32] = "";
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return false;
	if (read(fd, buf, sizeof buf - 1) < 0) buf[0] = '\0';
	close(fd);
	return strncmp(buf, word, strlen(word)) == 0;
}

/* A computer on the cable, as NextUI H700's PLAT_isUSBConnected() asks it:
 * any USB device controller under /sys/class/udc saying "configured",
 * whatever the controller is called on this model. */
static bool usb_configured(void)
{
	DIR *d = opendir(UDC_DIR);
	struct dirent *e;
	bool on = false;

	while (d && !on && (e = readdir(d))) {
		char path[320];

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, UDC_DIR "/%s/state", e->d_name);
		on = file_starts(path, "configured");
	}
	if (d) closedir(d);
	return on;
}

/* Files go over the cable's network link, so that has to be up as well. */
bool plat_cable_link(char *addr, size_t n)
{
	if (!usb_configured() || !file_starts("/sys/class/net/usb0/carrier", "1"))
		return false;
	if (addr && n) snprintf(addr, n, "%s", CABLE_ADDR);
	return true;
}

/* The controller lets go of the cable and takes it again, so the computer
 * sees the Brick plugged in afresh: the Pixel 2's computer once dropped it
 * while the controller went on saying "configured" (2026-10-08). A third of a
 * second apart, long enough for the computer to notice it went. */
static void udc_soft_connect(const char *what)
{
	DIR *d = opendir(UDC_DIR);
	struct dirent *e;

	while (d && (e = readdir(d))) {
		char path[320];
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, UDC_DIR "/%s/soft_connect", e->d_name);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) continue;
		if (write(fd, what, strlen(what)) < 0) { /* left as it was */ }
		close(fd);
	}
	if (d) closedir(d);
}

void plat_cable_reconnect(void)
{
	static const struct timespec gap = { 0, 300 * 1000000L };

	udc_soft_connect("disconnect");
	nanosleep(&gap, NULL);
	udc_soft_connect("connect");
	fprintf(stderr, "wire: the cable connection made fresh\n");
}

/* The charger's input held at 1 A at most while files move over the cable:
 * the Brick's data over it breaks while it charges hard. On a Mac's Type-C
 * port, which offers 3 A, 50 MiB from the Brick came damaged and four to five
 * times slower at a limit of 1.5 A and up, or the link stopped; at 1 A it came
 * clean (2026-11-06). What was there goes back after, but only while the limit
 * still reads 1 A: a replug in between has the PMIC and the USB driver set it
 * afresh, and that stands. plastron's kernel takes a write in uA from here
 * whatever the source offers (its patch 0045); an older one ignores it, which
 * the read back catches. */
#define CABLE_LIMIT   "/sys/class/power_supply/axp2202-usb/input_current_limit"
#define CABLE_SLOW_UA 1000000

static int cable_limit_ua(void)
{
	char buf[16] = "";
	int fd = open(CABLE_LIMIT, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return -1;
	if (read(fd, buf, sizeof buf - 1) < 0) buf[0] = '\0';
	close(fd);
	return buf[0] ? atoi(buf) : -1;
}

static bool cable_set_limit_ua(int ua)
{
	char buf[16];
	int  n  = snprintf(buf, sizeof buf, "%d", ua);
	int  fd = open(CABLE_LIMIT, O_WRONLY | O_CLOEXEC);
	bool ok;

	if (fd < 0) return false;
	ok = write(fd, buf, (size_t)n) == n;
	close(fd);
	return ok;
}

void plat_cable_slow_charge(bool on)
{
	static int put_back;   /* the limit to restore, 0 when nothing was lowered */

	if (on && !put_back) {
		int ua = cable_limit_ua();

		if (ua > CABLE_SLOW_UA && cable_set_limit_ua(CABLE_SLOW_UA) &&
		    cable_limit_ua() == CABLE_SLOW_UA) {
			put_back = ua;
			fprintf(stderr, "wire: charging held at 1 A (was %d mA)\n", ua / 1000);
		}
	} else if (!on && put_back) {
		if (cable_limit_ua() == CABLE_SLOW_UA)
			cable_set_limit_ua(put_back);
		put_back = 0;
	}
}

/* The request is on the card and the new files unpacked beside it: leave
 * the flag, and TortOS ends. launch.sh stops Diatom and starts itself again,
 * and its update-apply.sh moves the new files in before TortOS starts. */
bool plat_update_handoff(void)
{
	FILE *f;
	char path[96];

	/* Only where launch.sh knows what to do with it */
	snprintf(path, sizeof path, "%s/update-apply.sh", P_ROOT);
	if (access(path, R_OK) != 0 || !(f = fopen(TORTOS_UPDATE_FLAG, "w"))) return false;
	fclose(f);
	sync();
	return true;
}

/* The switch, checked wherever the jack is and for the same reason: this is
 * the one thing every screen does once a frame.
 *
 * It mutes the LAUNCHER's audio only. While a game runs the launcher is
 * blocked in plat_resident_wait and Diatom owns the codec - it must, or the
 * two would fight over one control - so the switch reaches a game by being
 * told to it, not by both of them reading the same pin. Deciding what a
 * physical control MEANS is the launcher's job; being quiet when asked is the
 * emulator's. */
bool plat_mute_poll(bool own_volume)
{
	int now = mute_switch_down() ? 1 : 0;

	if (now == muted) return false;
	muted = now;
	/* Out of a game this side is the only writer. Diatom used to be told here
	 * too, and it answered by applying its own level - which out of a game is
	 * -1, unknown - so every unmute switched the speaker back off a moment
	 * after this side turned it on, and with headphones in wrote a gain past
	 * the register's end that wrapped around to full volume. Found
	 * 2026-09-30. It needs no telling here: every RUN sends the switch's
	 * state before the game starts. */
	if (own_volume) {
		if (cur_vol >= 0) apply_volume(cur_vol);
		return true;
	}
	/* DURING A GAME, ONLY THE CUT - never this side's level.
	 *
	 * apply_volume would write GAIN_CTL from cur_vol, which is this side's
	 * idea of the volume and is stale the moment Diatom takes over: the
	 * player can change it in-game and only Diatom knows where it ended up.
	 * Re-applying it here is the exact fault the comment above plat_input_poll
	 * warns about, arriving by a new road.
	 *
	 * Turning the speaker back ON is safe even if Diatom sits at level 0,
	 * because it attenuates as well as switching - its own comment puts the
	 * control's minimum near -74 dB - so the worst case is a path opened onto
	 * something already inaudible, and Diatom's own next write settles it.
	 *
	 * This side cuts because it is immediate: 100 ms, the resident loop's
	 * period. The SETMUTE is what makes the cut STICK, since Diatom writes
	 * the same controls whenever it applies a level. Neither alone is
	 * enough - one is fast and one is durable. */
	plat_resident_tell("SETMUTE\ton=%d", muted == 1 ? 1 : 0);
	{
		long on = (muted != 1);

		ctl_io(SPEAKER_CTL, &on, 1);
		/* And the headphones, by level as in apply_volume - the cut only.
		 * Coming back, the level is Diatom's, and the SETMUTE above has it
		 * put its own back. */
		if (!on) {
			long raw = 0;

			ctl_io(GAIN_CTL, &raw, 1);
		}
	}
	return true;
}

bool plat_muted(void) { return muted == 1; }

/* Whatever this side remembers about the switch was formed while it was
 * driving; a game just was. Called where jack_forget is, and for its reason. */
static void mute_forget(void) { muted = -1; }

void plat_audio_jack_poll(void)
{
	if (!aout_should_reapply(jack_was, jack_present() != 0, cur_vol >= 0))
		return;
	apply_volume(cur_vol);
}

/* Forget which way the jack was, so the next poll re-applies whatever the
 * hardware says now instead of trusting a memory formed before a handover. */
static void jack_forget(void) { jack_was = -1; }

static void apply_brightness(int b)
{
	unsigned long a[4] = { 0, 0, 0, 0 };

	cur_bright = b;
	/* On a TV the panel is off and the TV has its own brightness: the level
	 * is kept for when the picture comes back to the panel. */
	if (disp_fd < 0 || screen_tv()) return;
	a[1] = bright_ladder[b];
	ioctl(disp_fd, DISP_LCD_SET_BRIGHTNESS, a);
}

void plat_settings_init(void)
{
	int v = -1, b = -1;

	mixer_fd = open("/dev/snd/controlC0", O_RDWR);
	disp_fd  = open("/dev/disp", O_RDWR);
	if (mixer_fd < 0) fprintf(stderr, "settings: no /dev/snd/controlC0\n");
	if (disp_fd  < 0) fprintf(stderr, "settings: no /dev/disp\n");
	mixer_defaults();
	/* no USB volume control created on BaseOS */
	fprintf(stderr, "settings: headphones %s (extcon)\n", jack_present() ? "in" : "out");

	/* The player's last choice, and it wins. The two-tier lookup this
	 * replaces - a saved level, then a shipped default - is one key each,
	 * because seeding writes the default once and a nudge overwrites it. Same
	 * outcome, and it can no longer get the precedence wrong: the config used
	 * to be reapplied over the saved level at every boot, which put it ahead
	 * of the player. */
	v = db_get_int(db_dev(), "volume", -1);
	b = db_get_int(db_dev(), "brightness", -1);

	/* Both are stored in the units this code uses - a rung each - so there is
	 * no conversion here and no way for one key to mean two things. */

	/* Last, whatever the panel is already at, so the launcher's first OSD
	 * tells the truth even with nothing configured anywhere - launch.sh set a
	 * brightness before this process existed. Nearest rung, because the panel
	 * reports raw values and only the ladder has rungs. */
	if (b < 0 && disp_fd >= 0) {
		int raw = ioctl(disp_fd, DISP_LCD_GET_BRIGHTNESS, (unsigned long[4]){ 0, 0, 0, 0 });
		int i;
		if (raw >= 0) {
			b = 0;
			for (i = 1; i <= BRIGHT_MAX; i++)
				if (abs(bright_ladder[i] - raw) < abs(bright_ladder[b] - raw)) b = i;
		}
	}
	cur_vol    = v >= 0 ? clampi(v, 0, VOL_MAX)    : -1;
	cur_bright = b >= 0 ? clampi(b, 0, BRIGHT_MAX) : BRIGHT_MAX / 2;
	if (cur_vol >= 0) apply_volume(cur_vol);
	apply_brightness(cur_bright);
}

/* The disp2 engine's LCD commands, beside SET/GET_BRIGHTNESS in the vendor's
 * sunxi_display2.h: 0x104 lights the backlight, 0x105 puts it out. Screen 0
 * in the first word, as for brightness. Watched on the device both ways. */
#define DISP_LCD_BACKLIGHT_ENABLE  0x104
#define DISP_LCD_BACKLIGHT_DISABLE 0x105

void plat_backlight(bool on)
{
	unsigned long a[4] = { 0, 0, 0, 0 };

	if (disp_fd < 0) return;
	ioctl(disp_fd, on ? DISP_LCD_BACKLIGHT_ENABLE : DISP_LCD_BACKLIGHT_DISABLE, a);
}

#else   /* not __linux__ */

/* The host build exists to look at the shelf while changing how it looks
 * (mk/native.mk). There is no codec and no display engine here, so the
 * settings are state and nothing more - enough that the OSD draws and the
 * levels the launcher reports are consistent. */
#define VOL_MAX    PLAT_VOL_MAX
#define BRIGHT_MAX PLAT_BRIGHT_MAX
static int cur_vol = 8, cur_bright = 7;
static int mixer_fd = 0, disp_fd = 0;    /* "present", so the nudges run */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static void levels_save(void) { }
static void apply_volume(int v) { cur_vol = v; }
static void apply_brightness(int b) { cur_bright = b; }
/* No jack on the host, so nothing can be plugged into it. */
void plat_audio_jack_poll(void) { }
/* And no switch to flip. */
bool plat_mute_poll(bool own_volume) { (void)own_volume; return false; }
bool plat_muted(void) { return false; }
bool plat_headphones_present(void) { return false; }
bool plat_usb_audio_present(void) { return false; }
bool plat_cable_link(char *addr, size_t n)
{
	(void)addr; (void)n;
	return false;
}
void plat_cable_reconnect(void) { }
void plat_cable_slow_charge(bool on) { (void)on; }
bool plat_update_handoff(void) { return false; }
static void jack_forget(void) { }
static void mute_forget(void) { }
void plat_backlight(bool on) { (void)on; }

/* No settings database on the host, so the config defaults are all there is.
 * Taken anyway rather than ignored: a shelf rendered by --shot should show the
 * OSD at the levels the card is configured for. */
void plat_settings_init(void)
{
	/* The host has no codec and no display engine, so the levels above are
	 * all there is and nothing needs applying to hardware. */
}

#endif  /* __linux__ */

/* Called by the transport the moment a game hands input back: whatever this
 * side remembers about the jack and the switch was formed while something
 * else was driving. */
void device_levels_forget(void)
{
	jack_forget();
	mute_forget();
}

int plat_volume_get(void)     { return cur_vol; }
int plat_brightness_get(void) { return cur_bright; }

void plat_volume_nudge(int delta)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((cur_vol < 0 ? 0 : cur_vol) + delta, 0, VOL_MAX));
	levels_save();
	plat_osd_show(2, cur_vol, VOL_MAX);
}

void plat_brightness_nudge(int delta)
{
	if (disp_fd < 0) return;
	apply_brightness(clampi(cur_bright + delta, 0, BRIGHT_MAX));
	levels_save();
	plat_osd_show(1, cur_bright, BRIGHT_MAX);
}

void plat_volume_set_pct(int pct)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((pct * VOL_MAX + 50) / 100, 0, VOL_MAX));
	levels_save();
}

void plat_brightness_set(int level)
{
	if (disp_fd < 0) return;
	apply_brightness(clampi(level, 0, BRIGHT_MAX));
	levels_save();
}

/* The radios, as BaseOS reports them (BASEOS_WIFI, BASEOS_BLUETOOTH): the
 * RG28XX has neither, and then everything that needs one is hidden - Wi-Fi,
 * Bluetooth, Box Art and Achievements. Bluetooth goes with Wi-Fi, as the
 * two share one chip on every model that has them. */
bool plat_has_wifi(void)
{
	return h700_model_get()->wifi && access("/sys/class/net/wlan0", F_OK) == 0;
}
bool plat_has_bluetooth(void)
{
	const h700_model *m = h700_model_get();
	return m->wifi && m->bt && access("/usr/libexec/bluetooth/bluetoothd", X_OK) == 0;
}

/* BaseOS's name for the model (BASEOS_TARGET), and the one on its box. */
const char *plat_device_name(void)  { return h700_model_get()->target; }
const char *plat_device_label(void) { return h700_model_get()->name; }

/* The screen as the device is held, which the bezels are drawn for. */
void plat_screen_size(int *w, int *h)
{
	const h700_model *m = h700_model_get();
	if (w) *w = screen_tv() ? HDMI_W : m->w;
	if (h) *h = screen_tv() ? HDMI_H : m->h;
}

#ifdef __linux__
/* A cable put in or taken out since the picture was placed, that the
 * launcher could follow: TortOS then ends, and launch.sh moves the picture
 * (hdmi_sync) and starts it again. Asked at most once a second, and once
 * true it stays true, as the process is on its way out. */
bool plat_hdmi_pending(void)
{
	static bool pending;
	static unsigned next;
	unsigned t = SDL_GetTicks();
	int cable;

	if (pending) return true;
	if (next && (int)(t - next) < 0) return false;
	next = t + 1000;
	cable = hdmi_cable();
	if (cable < 0 || cable == (screen_tv() ? 1 : 0) || cable == hdmi_failed()) return false;
	fprintf(stderr, "hdmi: cable %s\n", cable ? "in" : "out");
	pending = true;
	return true;
}

/* tortosxx.elf --hdmi-pending: exits 0 when the picture is not where the
 * cable says. --hdmi-sync: moves it, exits 0, or 1 when it would not go. */
int plat_hdmi_cli(const char *what)
{
	if (!strcmp(what, "--hdmi-pending")) {
		int cable = hdmi_cable();
		return cable >= 0 && cable != (hdmi_output() ? 1 : 0) && cable != hdmi_failed() ? 0 : 1;
	}
	return hdmi_sync() == 2 ? 1 : 0;
}
#else
bool plat_hdmi_pending(void) { return false; }
int plat_hdmi_cli(const char *what) { (void)what; return 1; }
#endif

/* F1 and F2, the front function keys. */
bool plat_brightness_on_volume(void) { return true; }

/* No lights of its own for the battery. */
bool plat_battery_lights(void) { return false; }

/* ---- battery ---- */

/* A level written to /tmp/tortos_fake_batt stands in for the gauge, off the
 * charger, for testing the low and empty battery: written from a shell, so it
 * can change while a game runs, and gone at power-off. */
bool plat_battery(int *pct, bool *charging)
{
	FILE *fake = fopen("/tmp/tortos_fake_batt", "r");
	if (fake) {
		int v = -1;
		if (fscanf(fake, "%d", &v) != 1) v = -1;
		fclose(fake);
		if (v >= 0) {
			if (pct) *pct = v;
			if (charging) *charging = false;
			return true;
		}
	}
#ifdef __linux__
	FILE *f = fopen("/sys/class/power_supply/axp2202-battery/capacity", "r");
	if (!f) return false;
	int v = -1;
	if (fscanf(f, "%d", &v) != 1) v = -1;
	fclose(f);
	if (v < 0) return false;
	if (pct) *pct = v;
	if (charging) {
		*charging = false;
		FILE *s = fopen("/sys/class/power_supply/axp2202-battery/status", "r");
		if (s) {
			char st[32] = { 0 };
			if (fgets(st, sizeof st, s) &&
			    (strncmp(st, "Charging", 8) == 0 || strncmp(st, "Full", 4) == 0))
				*charging = true;
			fclose(s);
		}
	}
	return true;
#else
	(void)pct;
	(void)charging;
	return false;
#endif
}

bool plat_battery_mv(int *mv)
{
	FILE *f = fopen("/tmp/tortos_fake_batt_mv", "r");
	int v = -1;

	if (f) {
		if (fscanf(f, "%d", &v) != 1) v = -1;
		fclose(f);
		if (v > 0) {
			if (mv) *mv = v;
			return true;
		}
	}
#ifdef __linux__
	f = fopen("/sys/class/power_supply/axp2202-battery/voltage_now", "r");
	if (!f) return false;
	v = -1;
	if (fscanf(f, "%d", &v) != 1) v = -1;
	fclose(f);
	if (v <= 0) return false;
	if (mv) *mv = v / 1000;
	return true;
#else
	(void)mv;
	return false;
#endif
}

/* By voltage, as the gauge reads 0% for the last 45 minutes or more before
 * the power cut, falling from 25% in about 20. From two drains to the cut, Kirby
 * at full brightness and music with the screen off: 3.31 V came 24 and 26
 * minutes before it, 3.27 V 16 and 20. A heavier game sags more and leaves
 * less; Kirby to music, a much bigger change in load, moved it only 3 to 5
 * minutes. */
int plat_battery_critical_mv(void) { return 3310; }
int plat_battery_empty_mv(void)    { return 3270; }
