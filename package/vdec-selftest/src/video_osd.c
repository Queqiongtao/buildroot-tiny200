/*
 * Floating glass OSD for the F1C100s video player.
 *
 * The video decoder owns an opaque NV12 primary plane; this module owns one
 * ARGB8888 overlay plane at the bottom of the screen. It deliberately does
 * not use LVGL: the UI process has exited, and the player must stay small.
 *
 * The card is drawn procedurally (no full-screen bitmap assets). Only the
 * small icons and the digit subset come from osd_assets.c.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <drm_fourcc.h>
#include <drm_mode.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "osd_assets.h"
#include "video_osd.h"

#define OSD_H 132
#define OSD_BUFS 2
#define OSD_TIMEOUT_US 3000000
#define OSD_HIT_PAD 10

#define CARD_X 32
#define CARD_Y 16
#define CARD_W 960
#define CARD_H 100
#define CARD_R 28

#define BTN_BACK_X 96
#define BTN_PLAY_X 168
#define BTN_FWD_X 240
#define BTN_CY (CARD_Y + CARD_H / 2)
#define BTN_BACK_R 28
#define BTN_PLAY_R 32
#define BTN_FWD_R 28

#define EXIT_X 928
#define EXIT_R 28

#define VOL_PANEL_X 8
#define VOL_PANEL_Y 6
#define VOL_PANEL_W 96
#define VOL_PANEL_H 120
#define VOL_PANEL_R 18
#define VOL_TRACK_X 24
#define VOL_TRACK_Y (VOL_PANEL_Y + 20)
#define VOL_TRACK_W 6
#define VOL_TRACK_H 80
#define VOLUME_INDICATOR_US 1500000
#define VOLUME_EDGE_W 60
#define VOLUME_SWIPE_PCT 70

#define PROGRESS_X 300
#define PROGRESS_Y (CARD_Y + 58)
#define PROGRESS_W 460
#define TIME_X 300
#define TIME_Y (CARD_Y + 8)

#if BTN_PLAY_X + BTN_PLAY_R >= PROGRESS_X
#error "OSD play button overlaps the progress area"
#endif
#if EXIT_X + EXIT_R >= CARD_X + CARD_W
#error "OSD close button falls outside the card"
#endif
#if BTN_CY + BTN_PLAY_R >= CARD_Y + CARD_H
#error "OSD play button falls outside the card"
#endif
#if VOL_PANEL_Y + VOL_PANEL_H > OSD_H
#error "OSD volume panel falls outside the overlay"
#endif
#if VOL_TRACK_Y + VOL_TRACK_H > VOL_PANEL_Y + VOL_PANEL_H
#error "OSD volume track falls outside the panel"
#endif
#if CARD_Y + CARD_H + 8 > OSD_H
#error "OSD card shadow falls outside the overlay"
#endif

#define CARD_TOP   0xe61b202b
#define CARD_BOTTOM 0xe610131a
#define CARD_BORDER 0x30ffffff
#define SHADOW      0x50000000
#define ACCENT      0xff3d8bff
#define ACCENT_HI   0xff5aa0ff
#define TEXT        0xffffffff
#define TEXT_DIM    0xb3ffffff
#define TEXT_MUTED  0x80ffffff
#define TRACK       0x35ffffff
#define BTN         0x34ffffff
#define BTN_PRESS   0x66ffffff
#define BADGE_BG    0xe610131a

struct video_osd {
	int fd;
	uint32_t crtc_id;
	uint32_t plane_id;
	uint32_t fb_id[OSD_BUFS];
	uint32_t handle[OSD_BUFS];
	uint32_t pitch;
	unsigned int stride;
	uint64_t size;
	uint32_t *pixels;
	uint32_t *background;
	void *map[OSD_BUFS];
	int front;
	unsigned int screen_w;
	unsigned int screen_h;
	int input_fd;
	int x_min;
	int x_max;
	int y_min;
	int y_max;

	bool visible;
	bool dirty;
	bool background_valid;
	bool paused;
	bool seeking;
	int down;
	int down_in_osd;
	int down_x;
	int down_y;
	int pressed_button;
	int last_x;
	int last_y;
	int volume;
	bool volume_gesture;
	bool volume_only;
	bool volume_restore_osd;
	bool gesture_moved;
	int gesture_start_y;
	int gesture_start_volume;
	int64_t volume_us;
	int64_t duration_us;
	int64_t position_us;
	int64_t preview_us;
	int64_t last_activity_us;
	int64_t last_draw_us;
};

static int64_t osd_now_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int osd_scale_axis(int value, int min, int max, int pixels)
{
	if (max <= min || pixels <= 1)
		return value;
	if (value < min)
		value = min;
	if (value > max)
		value = max;
	return (value - min) * (pixels - 1) / (max - min);
}

static uint32_t blend_argb(uint32_t dst, uint32_t src)
{
	unsigned int sa = src >> 24;
	unsigned int da;
	unsigned int oa;
	unsigned int r, g, b;

	if (!sa)
		return dst;
	if (sa == 255)
		return src;

	da = dst >> 24;
	oa = sa + da * (255 - sa) / 255;
	if (!oa)
		return 0;

	r = (((src >> 16) & 255) * sa +
	     ((dst >> 16) & 255) * da * (255 - sa) / 255) / oa;
	g = (((src >> 8) & 255) * sa +
	     ((dst >> 8) & 255) * da * (255 - sa) / 255) / oa;
	b = ((src & 255) * sa +
	     (dst & 255) * da * (255 - sa) / 255) / oa;

	return (oa << 24) | (r << 16) | (g << 8) | b;
}

static void osd_pixel(struct video_osd *osd, int x, int y, uint32_t color)
{
	uint32_t *p;

	if (x < 0 || y < 0 || x >= (int)osd->screen_w || y >= OSD_H)
		return;
	p = &osd->pixels[y * osd->stride + x];
	*p = blend_argb(*p, color);
}

static uint32_t lerp_color(uint32_t a, uint32_t b, int num, int den)
{
	unsigned int aa = a >> 24, ar = (a >> 16) & 255;
	unsigned int ag = (a >> 8) & 255, ab = a & 255;
	unsigned int ba = b >> 24, br = (b >> 16) & 255;
	unsigned int bg = (b >> 8) & 255, bb = b & 255;
	unsigned int oa, or_, og, ob;

	if (den <= 0)
		return a;
	oa = aa + (int)(ba - aa) * num / den;
	or_ = ar + (int)(br - ar) * num / den;
	og = ag + (int)(bg - ag) * num / den;
	ob = ab + (int)(bb - ab) * num / den;
	return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static double round_inset(int row, int h, int r)
{
	double dy;

	if (r <= 0)
		return 0;
	if (row < r)
		dy = r - row - 0.5;
	else if (row >= h - r)
		dy = row - (h - r) + 0.5;
	else
		return 0;
	if (dy < 0)
		dy = 0;
	return r - sqrt((double)r * r - dy * dy);
}

static uint32_t fade_color(uint32_t color, double coverage)
{
	unsigned int alpha = color >> 24;

	if (coverage <= 0.0)
		return 0;
	if (coverage > 1.0)
		coverage = 1.0;
	alpha = (unsigned int)(alpha * coverage + 0.5);
	return (alpha << 24) | (color & 0xffffff);
}

static void round_rect_gradient(struct video_osd *osd, int x, int y,
				int w, int h, int r, uint32_t top,
				uint32_t bottom)
{
	int row;

	for (row = 0; row < h; row++) {
		double inset_f = round_inset(row, h, r);
		int inset;
		int right;
		uint32_t color = lerp_color(top, bottom, row, h - 1);
		int col;

		if (inset_f < 0)
			inset_f = 0;
		inset = (int)ceil(inset_f);
		if (inset * 2 > w)
			inset = w / 2;
		right = w - inset;

		for (col = inset; col < right; col++)
			osd_pixel(osd, x + col, y + row, color);

		/* Cover the fractional edge pixel so corners are not stepped. */
		if (inset > 0) {
			uint32_t edge = fade_color(color, inset - inset_f);

			if (edge) {
				osd_pixel(osd, x + inset - 1, y + row, edge);
				osd_pixel(osd, x + right, y + row, edge);
			}
		}
	}
}

static void fill_circle(struct video_osd *osd, int cx, int cy, int r,
			uint32_t color)
{
	int dy;

	if (r <= 0)
		return;

	for (dy = -r; dy <= r; dy++) {
		double outer_f = sqrt((double)(r * r + r) + 0.25 -
				      (double)dy * dy);
		int outer = (int)outer_f;
		int dx;

		if (outer > r)
			outer = r;
		for (dx = -outer; dx <= outer; dx++) {
			int d2 = dx * dx + dy * dy;
			unsigned int alpha = color >> 24;
			double coverage;

			/* Full-coverage interior: avoid sqrt in the common case. */
			if (4 * d2 > (2 * r - 1) * (2 * r - 1)) {
				coverage = r + 0.5 - sqrt((double)d2);
				if (coverage <= 0.0)
					continue;
				if (coverage > 1.0)
					coverage = 1.0;
				alpha = (unsigned int)(alpha * coverage + 0.5);
				if (!alpha)
					continue;
			}
			osd_pixel(osd, cx + dx, cy + dy,
				  (alpha << 24) | (color & 0xffffff));
		}
	}
}

static void circle_button(struct video_osd *osd, int cx, int cy, int r,
			  uint32_t fill, bool pressed)
{
	int rr = r + (pressed ? 1 : 0);

	fill_circle(osd, cx, cy + 2, rr + 1, 0x38000000);
	fill_circle(osd, cx, cy, rr, pressed ? ACCENT_HI : fill);
}

static void blit_icon(struct video_osd *osd, const uint32_t *icon, int cx,
		      int cy, int size)
{
	int dy, dx;

	if (size <= 0)
		return;

	/*
	 * Bilinear scale the 48x48 white/alpha sprite.  The icons are stored
	 * as straight white with an alpha mask, so only alpha needs filtering.
	 */
	for (dy = 0; dy < size; dy++) {
		int sy_fp = ((2 * dy + 1) * OSD_ICON_SIZE * 128) / size -
			    128;
		int y0, y1, fy;

		if (sy_fp < 0)
			sy_fp = 0;
		y0 = sy_fp >> 8;
		if (y0 >= OSD_ICON_SIZE)
			y0 = OSD_ICON_SIZE - 1;
		y1 = y0 + 1 < OSD_ICON_SIZE ? y0 + 1 : y0;
		fy = sy_fp & 255;

		for (dx = 0; dx < size; dx++) {
			int sx_fp = ((2 * dx + 1) * OSD_ICON_SIZE * 128) /
				    size - 128;
			int x0, x1, fx;
			unsigned int a00, a10, a01, a11, alpha;

			if (sx_fp < 0)
				sx_fp = 0;
			x0 = sx_fp >> 8;
			if (x0 >= OSD_ICON_SIZE)
				x0 = OSD_ICON_SIZE - 1;
			x1 = x0 + 1 < OSD_ICON_SIZE ? x0 + 1 : x0;
			fx = sx_fp & 255;

			a00 = icon[y0 * OSD_ICON_SIZE + x0] >> 24;
			a10 = icon[y0 * OSD_ICON_SIZE + x1] >> 24;
			a01 = icon[y1 * OSD_ICON_SIZE + x0] >> 24;
			a11 = icon[y1 * OSD_ICON_SIZE + x1] >> 24;
			alpha = (a00 * (256 - fx) * (256 - fy) +
				 a10 * fx * (256 - fy) +
				 a01 * (256 - fx) * fy +
				 a11 * fx * fy) >> 16;
			if (alpha)
				osd_pixel(osd, cx - size / 2 + dx,
					  cy - size / 2 + dy,
					  (alpha << 24) | 0x00ffffff);
		}
	}
}

static int glyph_index(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c == ':')
		return 10;
	if (c == '/')
		return 11;
	if (c == ' ')
		return 12;
	if (c == '-')
		return 13;
	return -1;
}

static void draw_text(struct video_osd *osd, const char *text, int x, int y,
		      uint32_t color)
{
	unsigned int color_alpha = color >> 24;
	int n;

	for (n = 0; text[n]; n++) {
		int gi = glyph_index(text[n]);
		int gy, gx;

		if (gi < 0) {
			x += OSD_GLYPH_W;
			continue;
		}
		for (gy = 0; gy < OSD_GLYPH_H; gy++) {
			for (gx = 0; gx < OSD_GLYPH_W; gx++) {
				unsigned int mask =
					osd_glyphs[gi][gy * OSD_GLYPH_W + gx];
				unsigned int alpha;

				if (!mask)
					continue;
				alpha = mask * color_alpha / 255;
				osd_pixel(osd, x + gx, y + gy,
					  (alpha << 24) | (color & 0xffffff));
			}
		}
		x += OSD_GLYPH_W;
	}
}

static void format_time(int64_t us, char *buf, size_t len)
{
	int64_t seconds = us / 1000000;
	int64_t h = seconds / 3600;
	int64_t m = (seconds / 60) % 60;
	int64_t s = seconds % 60;

	if (h > 0)
		snprintf(buf, len, "%lld:%02lld:%02lld", (long long)h,
			 (long long)m, (long long)s);
	else
		snprintf(buf, len, "%02lld:%02lld", (long long)m,
			 (long long)s);
}

static void draw_time(struct video_osd *osd, int64_t shown,
		      int64_t duration, int x, int y)
{
	char cur[32], total[32];
	int cur_w;

	format_time(shown, cur, sizeof(cur));
	format_time(duration, total, sizeof(total));
	cur_w = (int)strlen(cur) * OSD_GLYPH_W;

	draw_text(osd, cur, x, y, TEXT);
	draw_text(osd, " / ", x + cur_w, y, TEXT_MUTED);
	draw_text(osd, total, x + cur_w + 3 * OSD_GLYPH_W, y, TEXT_DIM);
}

static void draw_progress(struct video_osd *osd, int64_t shown,
			  int64_t duration)
{
	int fill;
	int knob;

	if (duration <= 0)
		duration = 1;
	fill = (int)((uint64_t)PROGRESS_W * shown / duration);
	if (fill < 0)
		fill = 0;
	if (fill > PROGRESS_W)
		fill = PROGRESS_W;

	round_rect_gradient(osd, PROGRESS_X, PROGRESS_Y, PROGRESS_W, 6,
			    3, TRACK, TRACK);
	if (fill > 0)
		round_rect_gradient(osd, PROGRESS_X, PROGRESS_Y, fill, 6,
				    3, ACCENT, ACCENT);
	knob = PROGRESS_X + fill;
	fill_circle(osd, knob, PROGRESS_Y + 3, 8, TEXT);
	fill_circle(osd, knob, PROGRESS_Y + 3, 3, ACCENT);
}

static void osd_render_card(struct video_osd *osd)
{
	/* Soft shadow, then a 1px translucent border and the glass card. */
	round_rect_gradient(osd, CARD_X + 2, CARD_Y + 8, CARD_W, CARD_H,
			    CARD_R, SHADOW, SHADOW);
	round_rect_gradient(osd, CARD_X - 1, CARD_Y - 1, CARD_W + 2,
			    CARD_H + 2, CARD_R + 1, CARD_BORDER,
			    CARD_BORDER);
	round_rect_gradient(osd, CARD_X, CARD_Y, CARD_W, CARD_H, CARD_R,
			    CARD_TOP, CARD_BOTTOM);
}

static void draw_volume_panel(struct video_osd *osd)
{
	char value[8];
	int width;
	int x;
	int fill;
	int knob_y;
	int volume = osd->volume < 0 ? 0 : osd->volume;

	round_rect_gradient(osd, VOL_PANEL_X + 2, VOL_PANEL_Y + 4,
			    VOL_PANEL_W, VOL_PANEL_H, VOL_PANEL_R,
			    SHADOW, SHADOW);
	round_rect_gradient(osd, VOL_PANEL_X - 1, VOL_PANEL_Y - 1,
			    VOL_PANEL_W + 2, VOL_PANEL_H + 2,
			    VOL_PANEL_R + 1, CARD_BORDER, CARD_BORDER);
	round_rect_gradient(osd, VOL_PANEL_X, VOL_PANEL_Y, VOL_PANEL_W,
			    VOL_PANEL_H, VOL_PANEL_R, CARD_TOP, CARD_BOTTOM);

	round_rect_gradient(osd, VOL_TRACK_X, VOL_TRACK_Y, VOL_TRACK_W,
			    VOL_TRACK_H, 3, TRACK, TRACK);
	fill = VOL_TRACK_H * volume / 100;
	if (fill > 0)
		round_rect_gradient(osd, VOL_TRACK_X,
				    VOL_TRACK_Y + VOL_TRACK_H - fill,
				    VOL_TRACK_W, fill, 3, ACCENT, ACCENT);
	knob_y = VOL_TRACK_Y + VOL_TRACK_H - fill;
	fill_circle(osd, VOL_TRACK_X + VOL_TRACK_W / 2, knob_y, 6, TEXT);
	fill_circle(osd, VOL_TRACK_X + VOL_TRACK_W / 2, knob_y, 3, ACCENT);

	snprintf(value, sizeof(value), "%d", volume);
	width = (int)strlen(value) * OSD_GLYPH_W;
	x = VOL_PANEL_X + 34 + (42 - width) / 2;
	draw_text(osd, value, x, VOL_PANEL_Y + 48, TEXT);
}

static void osd_render_foreground(struct video_osd *osd, int64_t shown,
				  int64_t duration)
{
	int card_y = CARD_Y;
	int cy = card_y + CARD_H / 2;

	draw_time(osd, shown, duration, TIME_X, card_y + 8);

	/* Secondary and primary buttons. */
	circle_button(osd, BTN_BACK_X, cy, BTN_BACK_R,
		      osd->pressed_button == 1 ? BTN_PRESS : BTN,
		      osd->pressed_button == 1);
	blit_icon(osd, osd_icon_replay10, BTN_BACK_X, cy, 36);

	circle_button(osd, BTN_PLAY_X, cy, BTN_PLAY_R,
		      osd->pressed_button == 2 ? ACCENT_HI : ACCENT, false);
	blit_icon(osd, osd->paused ? osd_icon_play : osd_icon_pause,
		  BTN_PLAY_X, cy, 44);

	circle_button(osd, BTN_FWD_X, cy, BTN_FWD_R,
		      osd->pressed_button == 3 ? BTN_PRESS : BTN,
		      osd->pressed_button == 3);
	blit_icon(osd, osd_icon_forward10, BTN_FWD_X, cy, 36);

	circle_button(osd, EXIT_X, cy, EXIT_R,
		      osd->pressed_button == 4 ? BTN_PRESS : BTN,
		      osd->pressed_button == 4);
	blit_icon(osd, osd_icon_close, EXIT_X, cy, 30);

	draw_progress(osd, shown, duration);
}

static int osd_present(struct video_osd *osd, int index)
{
	int ret;

	ret = drmModeSetPlane(osd->fd, osd->plane_id, osd->crtc_id,
			      osd->fb_id[index], 0, 0,
			      osd->screen_h - OSD_H, osd->screen_w, OSD_H,
			      0, 0, osd->screen_w << 16, OSD_H << 16);
	if (ret < 0) {
		fprintf(stderr, "osd: SetPlane(fb %d): %s\n", index,
			strerror(errno));
		return -1;
	}
	osd->visible = true;
	return 0;
}

static void osd_draw(struct video_osd *osd)
{
	int64_t shown = osd->seeking ? osd->preview_us : osd->position_us;
	int64_t duration = osd->duration_us > 0 ? osd->duration_us : 1;
	int back = 1 - osd->front;

	/*
	 * Render into the buffer that is not being scanned out.  The old
	 * front buffer is never touched, so partial frames cannot reach the
	 * panel.  The plane is flipped after the back buffer is complete.
	 */
	osd->pixels = osd->map[back];

	if (osd->volume_only) {
		memset(osd->pixels, 0, osd->size);
		draw_volume_panel(osd);
	} else if (osd->background) {
		if (!osd->background_valid) {
			uint32_t *saved = osd->pixels;

			osd->pixels = osd->background;
			memset(osd->background, 0, osd->size);
			osd_render_card(osd);
			osd->pixels = saved;
			osd->background_valid = true;
		}
		memcpy(osd->pixels, osd->background, osd->size);
	} else {
		memset(osd->pixels, 0, osd->size);
		osd_render_card(osd);
	}

	if (!osd->volume_only)
		osd_render_foreground(osd, shown, duration);

	if (osd->visible) {
		if (osd_present(osd, back) < 0)
			return;	/* keep dirty set; retry on the next poll */
		osd->front = back;
	}
	osd->dirty = false;
}

static int osd_hide_plane(struct video_osd *osd)
{
	int ret;

	ret = drmModeSetPlane(osd->fd, osd->plane_id, osd->crtc_id, 0, 0,
			      0, 0, 0, 0, 0, 0, 0, 0);
	if (ret < 0)
		fprintf(stderr, "osd: disable plane: %s\n", strerror(errno));
	osd->visible = false;
	return ret;
}

static int osd_find_plane(int fd, int video_plane)
{
	drmModePlaneRes *res;
	int found = -1;
	unsigned int i, j;

	res = drmModeGetPlaneResources(fd);
	if (!res)
		return -1;

	for (i = 1; i < res->count_planes && found < 0; i++) {
		drmModePlane *plane;

		if ((int)i == video_plane)
			continue;
		plane = drmModeGetPlane(fd, res->planes[i]);
		if (!plane)
			continue;
		for (j = 0; j < plane->count_formats; j++) {
			if (plane->formats[j] == DRM_FORMAT_ARGB8888) {
				found = (int)i;
				break;
			}
		}
		drmModeFreePlane(plane);
	}
	drmModeFreePlaneResources(res);
	return found;
}

static void osd_destroy_buffers(struct video_osd *osd)
{
	int i;

	for (i = 0; i < OSD_BUFS; i++) {
		if (osd->fb_id[i]) {
			drmModeRmFB(osd->fd, osd->fb_id[i]);
			osd->fb_id[i] = 0;
		}
		if (osd->map[i] && osd->map[i] != MAP_FAILED) {
			munmap(osd->map[i], osd->size);
			osd->map[i] = NULL;
		}
		if (osd->handle[i]) {
			struct drm_mode_destroy_dumb destroy = {
				.handle = osd->handle[i],
			};

			drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB,
				 &destroy);
			osd->handle[i] = 0;
		}
	}
}

static int osd_create_buffer(struct video_osd *osd, int index)
{
	struct drm_mode_create_dumb create;
	struct drm_mode_map_dumb map;
	uint32_t handles[4];
	uint32_t pitches[4];
	uint32_t offsets[4] = { 0 };
	uint64_t offset;

	memset(&create, 0, sizeof(create));
	create.width = osd->screen_w;
	create.height = OSD_H;
	create.bpp = 32;
	if (drmIoctl(osd->fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) {
		fprintf(stderr, "osd: create dumb %d: %s\n", index,
			strerror(errno));
		return -1;
	}
	if (index == 0) {
		osd->pitch = create.pitch;
		osd->stride = create.pitch / 4;
		osd->size = create.size;
	} else if (create.pitch != osd->pitch || create.size != osd->size) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: buffer %d has different geometry\n",
			index);
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		return -1;
	}
	osd->handle[index] = create.handle;

	memset(&map, 0, sizeof(map));
	map.handle = create.handle;
	if (drmIoctl(osd->fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: map dumb %d: %s\n", index,
			strerror(errno));
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		osd->handle[index] = 0;
		return -1;
	}
	offset = map.offset;
	osd->map[index] = mmap(NULL, osd->size, PROT_READ | PROT_WRITE,
			       MAP_SHARED, osd->fd, offset);
	if (osd->map[index] == MAP_FAILED) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: mmap %d: %s\n", index,
			strerror(errno));
		osd->map[index] = NULL;
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		osd->handle[index] = 0;
		return -1;
	}

	handles[0] = create.handle;
	pitches[0] = create.pitch;
	if (drmModeAddFB2(osd->fd, osd->screen_w, OSD_H,
			  DRM_FORMAT_ARGB8888, handles, pitches, offsets,
			  &osd->fb_id[index], 0) < 0) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: AddFB2 %d: %s\n", index,
			strerror(errno));
		munmap(osd->map[index], osd->size);
		osd->map[index] = NULL;
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		osd->handle[index] = 0;
		return -1;
	}
	return 0;
}

struct video_osd *video_osd_open(int drm_fd, uint32_t crtc_id,
				 int video_plane, unsigned int screen_w,
				 unsigned int screen_h)
{
	struct video_osd *osd;
	int plane_index, i;

	if (screen_w < 640 || screen_h < OSD_H)
		return NULL;

	plane_index = osd_find_plane(drm_fd, video_plane);
	if (plane_index < 0) {
		fprintf(stderr, "osd: no ARGB overlay plane found\n");
		return NULL;
	}

	osd = calloc(1, sizeof(*osd));
	if (!osd)
		return NULL;
	osd->fd = drm_fd;
	osd->crtc_id = crtc_id;
	osd->screen_w = screen_w;
	osd->screen_h = screen_h;
	osd->input_fd = -1;
	osd->dirty = true;
	osd->volume = -1;
	osd->last_activity_us = osd_now_us();

	{
		drmModePlaneRes *res = drmModeGetPlaneResources(drm_fd);

		if (!res || (unsigned int)plane_index >= res->count_planes) {
			if (res)
				drmModeFreePlaneResources(res);
			free(osd);
			return NULL;
		}
		osd->plane_id = res->planes[plane_index];
		drmModeFreePlaneResources(res);
	}

	for (i = 0; i < OSD_BUFS; i++) {
		if (osd_create_buffer(osd, i) < 0) {
			osd_destroy_buffers(osd);
			free(osd);
			return NULL;
		}
	}

	/*
	 * Cache the static glass card.  Dynamic redraws then only copy this
	 * layer and repaint the time/progress/buttons, which keeps touch
	 * dragging responsive on the FPU-less F1C100s.
	 */
	osd->background = calloc(1, osd->size);
	if (!osd->background)
		fprintf(stderr, "osd: no background cache, redrawing card\n");

	osd->input_fd = open("/dev/input/event0",
			     O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (osd->input_fd < 0) {
		fprintf(stderr, "osd: no /dev/input/event0: %s\n",
			strerror(errno));
	} else {
		struct input_absinfo info;

		memset(&info, 0, sizeof(info));
		if (ioctl(osd->input_fd, EVIOCGABS(ABS_X), &info) == 0) {
			osd->x_min = info.minimum;
			osd->x_max = info.maximum;
		}
		memset(&info, 0, sizeof(info));
		if (ioctl(osd->input_fd, EVIOCGABS(ABS_Y), &info) == 0) {
			osd->y_min = info.minimum;
			osd->y_max = info.maximum;
		}
	}

	osd->front = 1;		/* first osd_draw() renders into buffer 0 */
	osd->visible = true;
	osd_draw(osd);
	osd->last_draw_us = osd_now_us();
	printf("osd: plane %u crtc %u %ux%u fb %u/%u\n", osd->plane_id,
	       crtc_id, screen_w, OSD_H, osd->fb_id[0], osd->fb_id[1]);
	return osd;
}

void video_osd_close(struct video_osd *osd)
{
	if (!osd)
		return;
	if (osd->visible)
		osd_hide_plane(osd);
	free(osd->background);
	osd_destroy_buffers(osd);
	if (osd->input_fd >= 0)
		close(osd->input_fd);
	free(osd);
}

void video_osd_set_duration(struct video_osd *osd, int64_t duration_us)
{
	if (!osd)
		return;
	osd->duration_us = duration_us > 0 ? duration_us : 0;
	osd->dirty = true;
}

void video_osd_set_position(struct video_osd *osd, int64_t position_us)
{
	if (!osd || osd->seeking)
		return;
	if (position_us < 0)
		position_us = 0;
	if (osd->duration_us > 0 && position_us > osd->duration_us)
		position_us = osd->duration_us;
	if (position_us != osd->position_us) {
		int64_t old_sec = osd->position_us / 1000000;
		int64_t new_sec = position_us / 1000000;

		osd->position_us = position_us;
		if (new_sec != old_sec)
			osd->dirty = true;
	}
}

void video_osd_set_paused(struct video_osd *osd, int paused)
{
	if (!osd)
		return;
	osd->paused = paused != 0;
	osd->last_activity_us = osd_now_us();
	osd->dirty = true;
	if (osd->paused && !osd->visible)
		osd->visible = true;
}

void video_osd_set_volume(struct video_osd *osd, int volume)
{
	if (!osd)
		return;
	if (volume < 0)
		volume = 0;
	if (volume > 100)
		volume = 100;
	osd->volume = volume;
	osd->dirty = true;
}

int video_osd_get_volume(struct video_osd *osd)
{
	if (!osd || osd->volume < 0)
		return 0;
	return osd->volume;
}

void video_osd_show(struct video_osd *osd)
{
	if (!osd)
		return;
	osd->volume_only = false;
	osd->volume_gesture = false;
	osd->volume_restore_osd = false;
	osd->last_activity_us = osd_now_us();
	osd->visible = true;
	osd->dirty = true;
}

void video_osd_hide(struct video_osd *osd)
{
	if (!osd)
		return;
	if (osd->seeking)
		return;
	osd->volume_only = false;
	osd->volume_gesture = false;
	osd->volume_restore_osd = false;
	if (osd->visible)
		(void)osd_hide_plane(osd);
}

static int osd_hit_distance(int x, int y, int cx, int cy, int r)
{
	int dx = x - cx;
	int dy = y - cy;
	int hit = r + OSD_HIT_PAD;
	int d2 = dx * dx + dy * dy;

	return d2 <= hit * hit ? d2 : -1;
}

static int osd_button_at(int x, int y)
{
	int best = 0;
	int best_d2 = 0x7fffffff;
	int d2;

#define OSD_TRY_BUTTON(id, cx, cy, r)			\
	do {						\
		d2 = osd_hit_distance(x, y, cx, cy, r);	\
		if (d2 >= 0 && d2 < best_d2) {		\
			best = id;			\
			best_d2 = d2;			\
		}					\
	} while (0)

	OSD_TRY_BUTTON(1, BTN_BACK_X, BTN_CY, BTN_BACK_R);
	OSD_TRY_BUTTON(2, BTN_PLAY_X, BTN_CY, BTN_PLAY_R);
	OSD_TRY_BUTTON(3, BTN_FWD_X, BTN_CY, BTN_FWD_R);
	OSD_TRY_BUTTON(4, EXIT_X, BTN_CY, EXIT_R);

#undef OSD_TRY_BUTTON

	return best;
}

static int osd_progress_at(int x, int y)
{
	return x >= PROGRESS_X && x < PROGRESS_X + PROGRESS_W &&
	       y >= PROGRESS_Y - 12 && y <= PROGRESS_Y + 18;
}

static int64_t osd_progress_seek(struct video_osd *osd, int x)
{
	int64_t duration = osd->duration_us > 0 ? osd->duration_us : 0;
	int rel = x - PROGRESS_X;

	if (rel < 0)
		rel = 0;
	if (rel > PROGRESS_W)
		rel = PROGRESS_W;
	if (duration <= 0)
		return 0;
	return duration * rel / PROGRESS_W;
}

static int osd_local_y(struct video_osd *osd)
{
	return osd->last_y - (int)(osd->screen_h - OSD_H);
}

enum video_osd_action video_osd_poll(struct video_osd *osd, int64_t *seek_us)
{
	struct input_event ev;
	enum video_osd_action action = VIDEO_OSD_NONE;

	if (!osd)
		return VIDEO_OSD_NONE;

	if (osd->input_fd >= 0) {
		while (read(osd->input_fd, &ev, sizeof(ev)) ==
		       (ssize_t)sizeof(ev)) {
			if (ev.type == EV_ABS) {
				if (ev.code == ABS_X ||
				    ev.code == ABS_MT_POSITION_X)
					osd->last_x = osd_scale_axis(
						ev.value, osd->x_min, osd->x_max,
						osd->screen_w);
				else if (ev.code == ABS_Y ||
					 ev.code == ABS_MT_POSITION_Y)
					osd->last_y = osd_scale_axis(
						ev.value, osd->y_min, osd->y_max,
						osd->screen_h);

				if (osd->down && osd->volume_gesture) {
					int span = (int)osd->screen_h *
						   VOLUME_SWIPE_PCT / 100;
					int dy;
					int value;

					if (span < 1)
						span = 1;
					dy = osd->gesture_start_y -
					     osd->last_y;
					value = osd->gesture_start_volume +
						(dy * 100 +
						 (dy >= 0 ? span / 2 :
							    -span / 2)) /
							span;
					if (value < 0)
						value = 0;
					if (value > 100)
						value = 100;
					if (value != osd->volume) {
						osd->volume = value;
						osd->volume_us =
							osd_now_us();
						osd->last_activity_us =
							osd->volume_us;
						osd->dirty = true;
						action =
							VIDEO_OSD_VOLUME;
					}
					continue;
				}
				if (osd->down) {
					int ly = osd_local_y(osd);

					if (osd->seeking) {
						int64_t preview =
							osd_progress_seek(
								osd,
								osd->last_x);

						if (preview != osd->preview_us) {
							osd->preview_us = preview;
							osd->dirty = true;
						}
					} else if (osd->down_in_osd) {
						int b = osd_button_at(
							osd->last_x, ly);

						if (b != osd->pressed_button) {
							osd->pressed_button = b;
							osd->dirty = true;
						}
					} else if (osd_progress_at(osd->last_x,
								   ly)) {
						osd->down_in_osd = 1;
						osd->seeking = 1;
						osd->preview_us =
							osd_progress_seek(
								osd,
								osd->last_x);
						osd->dirty = true;
					} else if (osd_button_at(osd->last_x,
								 ly)) {
						int b = osd_button_at(
							osd->last_x, ly);

						osd->down_in_osd = 1;
						if (b != osd->pressed_button) {
							osd->pressed_button = b;
							osd->dirty = true;
						}
					}
				}
			} else if (ev.type == EV_KEY &&
				   (ev.code == BTN_TOUCH ||
				    ev.code == BTN_LEFT)) {
				int ly = osd_local_y(osd);

				if (ev.value) {
					osd->down = 1;
					osd->down_x = osd->last_x;
					osd->down_y = osd->last_y;
					osd->down_in_osd = 0;
					osd->last_activity_us = osd_now_us();
					{
						int zone =
							(osd->visible &&
							 !osd->volume_only) ?
								VOLUME_EDGE_W :
								(int)osd->screen_w /
									4;

						if (osd->last_x < zone) {
							osd->volume_gesture =
								true;
							osd->gesture_start_y =
								osd->last_y;
							osd->gesture_start_volume =
								osd->volume < 0 ?
									0 :
									osd->volume;
							if (!osd->volume_only)
								osd->volume_restore_osd =
									osd->visible;
							osd->volume_only = true;
							osd->visible = true;
							osd->volume_us =
								osd_now_us();
							osd->last_activity_us =
								osd->volume_us;
							osd->pressed_button = 0;
							osd->down_in_osd = 0;
							osd->seeking = 0;
							osd->dirty = true;
							continue;
						}
					}
					if (osd->volume_only) {
						osd->volume_only = false;
						osd->volume_gesture = false;
						osd->volume_restore_osd = false;
						osd->visible = true;
						osd->dirty = true;
						continue;
					}
					if (!osd->visible) {
						video_osd_show(osd);
						continue;
					}
					if (osd_progress_at(osd->last_x, ly)) {
						osd->down_in_osd = 1;
						osd->seeking = 1;
						osd->preview_us =
							osd_progress_seek(
								osd,
								osd->last_x);
						osd->dirty = true;
					} else {
						int b = osd_button_at(
							osd->last_x, ly);

						if (b) {
							osd->pressed_button = b;
							osd->down_in_osd = 1;
							osd->dirty = true;
						}
					}
				} else if (osd->down) {
					if (osd->volume_gesture) {
						osd->down = 0;
						osd->volume_gesture = false;
						osd->volume_us =
							osd_now_us();
						osd->last_activity_us =
							osd->volume_us;
						osd->dirty = true;
						continue;
					}
					{
					int button = osd->pressed_button;

					osd->down = 0;
					osd->last_activity_us = osd_now_us();
					if (osd->seeking || osd->down_in_osd ||
					    button)
						osd->dirty = true;
					if (osd->seeking) {
						osd->seeking = 0;
						osd->position_us =
							osd_progress_seek(
								osd,
								osd->last_x);
						if (seek_us)
							*seek_us =
								osd->position_us;
						action = VIDEO_OSD_SEEK;
					} else if (osd->down_in_osd) {
						int b = osd_button_at(
							osd->last_x, ly);

						if (!b)
							b = button;
						switch (b) {
						case 1:
						case 3:
							osd->position_us +=
								b == 1 ?
								-10000000 :
								10000000;
							if (osd->position_us <
							    0)
								osd->position_us =
									0;
							if (osd->duration_us >
								0 &&
							    osd->position_us >
							    osd->duration_us)
								osd->position_us =
									osd->duration_us;
							if (seek_us)
								*seek_us =
									osd->position_us;
							action =
								VIDEO_OSD_SEEK;
							break;
						case 2:
							action =
								VIDEO_OSD_TOGGLE_PAUSE;
							break;
						case 4:
							action =
								VIDEO_OSD_EXIT;
							break;
						}
					}
					osd->pressed_button = 0;
					osd->down_in_osd = 0;
					}
				}
			}
		}
	}

	if (osd->volume_only && !osd->volume_gesture &&
	    osd_now_us() - osd->volume_us >= VOLUME_INDICATOR_US) {
		osd->volume_only = false;
		if (osd->volume_restore_osd) {
			osd->visible = true;
			osd->last_activity_us = osd_now_us();
			osd->dirty = true;
		} else {
			(void)osd_hide_plane(osd);
		}
		osd->volume_restore_osd = false;
	}

	if (osd->visible && !osd->paused && !osd->seeking &&
	    !osd->down && !osd->volume_only &&
	    osd_now_us() - osd->last_activity_us > OSD_TIMEOUT_US) {
		(void)osd_hide_plane(osd);
		return VIDEO_OSD_NONE;
	}

	if (osd->dirty && osd->visible) {
		int64_t now = osd_now_us();

		if (now - osd->last_draw_us >= 30000) {
			osd_draw(osd);
			osd->last_draw_us = now;
		}
	}
	return action;
}
