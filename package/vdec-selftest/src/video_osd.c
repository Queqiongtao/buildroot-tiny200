/*
 * Floating glass OSD for the F1C100s video player.
 *
 * The video decoder owns an opaque NV12 primary plane; this module owns
 * ARGB8888 overlay planes for the bottom OSD, the top filename/back bar and
 * the side volume/brightness HUDs. It deliberately does not use LVGL: the UI
 * process has exited, and the player must stay small.
 *
 * The card is drawn procedurally (no full-screen bitmap assets). Only the
 * small icons and the digit subset come from osd_assets.c.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <poll.h>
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

#define OSD_H 160
#define OSD_BUFS 2
#define OSD_TIMEOUT_US 3000000
#define OSD_HIT_PAD 10
#define OSD_SLOT_MARGIN 8

/* Floating top pill: back button, filename and small resolution label. */
#define TOP_X 24
#define TOP_Y 16
#define TOP_W 976
#define TOP_H 56
#define TOP_R 28
#define TOP_BTN_X (TOP_X + 36)
#define TOP_BTN_CY (TOP_Y + TOP_H / 2)
#define TOP_BTN_R 20
#define TOP_ICON_SIZE 22
#define TOP_TITLE_X (TOP_X + 72)
#define TOP_TITLE_Y (TOP_Y + (TOP_H - 28) / 2)
#define TOP_INFO_MARGIN 22
#define TOP_TITLE_MAX_W 720

/* Floating bottom control card. */
#define BOTTOM_X 24
#define BOTTOM_W 976
#define BOTTOM_H 156
#define BOTTOM_MARGIN 16
#define BOTTOM_R 34
#define BOTTOM_INNER_X (BOTTOM_X + 28)
#define BOTTOM_INNER_R (BOTTOM_X + BOTTOM_W - 28)
#define BOTTOM_TIME_Y 24
#define BOTTOM_PROGRESS_H 6
#define BOTTOM_PROGRESS_GAP 18

#define BTN_BACK_X 424
#define BTN_PLAY_X 512
#define BTN_FWD_X 600
#define BTN_CY 108
#define BTN_BACK_R 28
#define BTN_PLAY_R 34
#define BTN_FWD_R 28

#define STATUS_ICON_SIZE 22
#define STATUS_LEFT_ICON_X (BOTTOM_INNER_X + 11)
#define STATUS_LEFT_TEXT_X (BOTTOM_INNER_X + 30)
#define STATUS_RIGHT_ICON_X (BOTTOM_INNER_R - 11)
#define STATUS_RIGHT_TEXT_RIGHT (BOTTOM_INNER_R - 30)
#define STATUS_TEXT_Y (BTN_CY - 12)

/* Independent floating vertical HUD capsules. */
#define HUD_W 76
#define HUD_H 220
#define HUD_R 38
#define HUD_X_MARGIN 16
#define HUD_ICON_CY 30
#define HUD_ICON_SIZE 22
#define HUD_TRACK_X ((HUD_W - HUD_TRACK_W) / 2)
#define HUD_TRACK_Y 58
#define HUD_TRACK_W 6
#define HUD_TRACK_H 96
#define HUD_VALUE_Y 174

/*
 * UI-rendered filename mask, produced by handheld-ui when a video is tapped.
 * Layout: magic, version, width, height (little-endian uint32_t), then
 * height tightly packed rows of `width` alpha bytes.
 */
#define OSD_TITLE_PATH "/var/run/handheld-video-title.bin"
#define OSD_TITLE_MAGIC 0x5444534fU
#define OSD_TITLE_VERSION 1U
#define OSD_TITLE_MAX_W 720
#define OSD_TITLE_MAX_H 40

#define VOLUME_INDICATOR_US 1500000
#define GESTURE_SWIPE_PCT 70
#define GESTURE_TRIGGER_PX 30

#if TOP_BTN_X - TOP_BTN_R < TOP_X
#error "top back button falls outside the top card"
#endif
#if TOP_TITLE_X + OSD_TITLE_MAX_W > TOP_X + TOP_W
#error "top filename mask overflows the top card"
#endif
#if BTN_CY - BTN_PLAY_R <= BOTTOM_TIME_Y + OSD_GLYPH_H
#error "bottom progress row overlaps transport controls"
#endif
#if BTN_CY + BTN_PLAY_R >= BOTTOM_H
#error "bottom play button falls outside the card"
#endif
#if BTN_BACK_X - BTN_BACK_R <= BOTTOM_INNER_X
#error "bottom transport controls fall outside the card"
#endif
#if BTN_FWD_X + BTN_FWD_R >= BOTTOM_INNER_R
#error "bottom forward button falls outside the card"
#endif
#if STATUS_LEFT_TEXT_X + 3 * OSD_GLYPH_W >= BTN_BACK_X - BTN_BACK_R
#error "left status readout overlaps transport controls"
#endif
#if STATUS_RIGHT_TEXT_RIGHT - 4 * OSD_GLYPH_W <= BTN_FWD_X + BTN_FWD_R
#error "right status readout overlaps transport controls"
#endif
#if HUD_TRACK_X < 0 || HUD_TRACK_X + HUD_TRACK_W > HUD_W
#error "vertical HUD track falls outside the HUD"
#endif
#if HUD_VALUE_Y + OSD_GLYPH_H + 12 > HUD_H
#error "vertical HUD value text falls outside the HUD"
#endif

#define GLASS_TOP    0x9a1b202b
#define GLASS_BOTTOM 0x8510131a
#define GLASS_BORDER 0x55ffffff
#define SHADOW       0x30000000
#define ACCENT       0xff3d8bff
#define ACCENT_HI    0xff5aa0ff
#define TEXT         0xffffffff
#define TEXT_DIM     0xccffffff
#define TEXT_MUTED   0xa8ffffff
#define TRACK        0x45ffffff
#define BTN         0x34ffffff
#define BTN_PRESS   0x66ffffff
#define BADGE_BG    0xe610131a

enum osd_indicator {
	OSD_INDICATOR_NONE = 0,
	OSD_INDICATOR_VOLUME,
	OSD_INDICATOR_BRIGHTNESS,
};

enum osd_damage_kind {
	OSD_DMG_NONE = 0,
	OSD_DMG_TOP,
	OSD_DMG_PROGRESS,
	OSD_DMG_PROGRESS_LEFT,
	OSD_DMG_PROGRESS_BAR,
	OSD_DMG_PROGRESS_RIGHT,
	OSD_DMG_CONTROLS,
	OSD_DMG_STATUS_LEFT,
	OSD_DMG_STATUS_RIGHT,
	OSD_DMG_HUD_LEFT_FULL,
	OSD_DMG_HUD_RIGHT_FULL,
	OSD_DMG_HUD_LEFT_TRACK,
	OSD_DMG_HUD_RIGHT_TRACK,
	OSD_DMG_HUD_LEFT_VALUE,
	OSD_DMG_HUD_RIGHT_VALUE,
};

struct osd_rect {
	int x;
	int y;
	int w;
	int h;
	int kind;
};

struct osd_cache {
	int x;
	int y;
	int w;
	int h;
	uint32_t *pixels;
};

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
	int canvas_w;
	int canvas_h;
	bool clipped;
	int clip_x0;
	int clip_y0;
	int clip_x1;
	int clip_y1;
	struct osd_cache cache_top;
	struct osd_cache cache_bottom;
	struct osd_cache cache_hud[2];
	void *map[OSD_BUFS];
	int front;
	bool plane_on;
	bool cache_ready;
	struct osd_rect last_dirty[16];
	int last_dirty_count;
	int rendered_rail;
	unsigned int screen_w;
	unsigned int screen_h;
	int input_fd;
	int x_min;
	int x_max;
	int y_min;
	int y_max;

	bool visible;
	bool top_dirty;
	bool progress_dirty;
	bool controls_dirty;
	bool status_vol_dirty;
	bool status_bright_dirty;
	bool paused;
	bool seeking;
	int down;
	int down_in_osd;
	bool top_button_down;
	bool tap_candidate;
	int down_x;
	int down_y;
	int pressed_button;
	int last_x;
	int last_y;
	int volume;
	int brightness;
	unsigned int video_w;
	unsigned int video_h;
	uint8_t *title_mask;
	int title_w;
	int title_h;
	bool indicator_gesture;
	bool indicator_armed;
	bool hud_visible;
	bool hud_dirty;
	int indicator_kind;
	int indicator_start_y;
	int indicator_start_value;
	int64_t indicator_us;
	int64_t duration_us;
	int64_t position_us;
	int64_t preview_us;
	bool progress_geom_valid;
	int progress_cur_w;
	int progress_total_w;
	int64_t last_activity_us;
	int64_t last_draw_us;
};

static int64_t osd_now_us(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static void osd_load_title(struct video_osd *osd)
{
	FILE *f = fopen(OSD_TITLE_PATH, "rb");
	uint32_t header[4];
	uint32_t width, height;
	size_t size;

	if (!f)
		return;
	if (fread(header, sizeof(header), 1, f) != 1 ||
	    header[0] != OSD_TITLE_MAGIC ||
	    header[1] != OSD_TITLE_VERSION) {
		fprintf(stderr, "osd: ignoring bad title header\n");
		goto out;
	}
	width = header[2];
	height = header[3];
	if (width == 0 || width > OSD_TITLE_MAX_W || height == 0 ||
	    height > OSD_TITLE_MAX_H) {
		fprintf(stderr, "osd: ignoring title size %ux%u\n", width,
			height);
		goto out;
	}
	size = (size_t)width * height;
	osd->title_mask = malloc(size);
	if (!osd->title_mask)
		goto out;
	if (fread(osd->title_mask, 1, size, f) != size) {
		fprintf(stderr, "osd: truncated title mask\n");
		free(osd->title_mask);
		osd->title_mask = NULL;
		goto out;
	}
	osd->title_w = (int)width;
	osd->title_h = (int)height;
	printf("osd: title %ux%u\n", width, height);
out:
	fclose(f);
	unlink(OSD_TITLE_PATH);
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

/* floor(65536 / alpha), alpha 1..255; used to avoid software division. */
static const uint32_t osd_alpha_recip[256] = {
	0, 65536, 32768, 21845, 16384, 13107, 10922, 9362,
	8192, 7281, 6553, 5957, 5461, 5041, 4681, 4369,
	4096, 3855, 3640, 3449, 3276, 3120, 2978, 2849,
	2730, 2621, 2520, 2427, 2340, 2259, 2184, 2114,
	2048, 1985, 1927, 1872, 1820, 1771, 1724, 1680,
	1638, 1598, 1560, 1524, 1489, 1456, 1424, 1394,
	1365, 1337, 1310, 1285, 1260, 1236, 1213, 1191,
	1170, 1149, 1129, 1110, 1092, 1074, 1057, 1040,
	1024, 1008, 992, 978, 963, 949, 936, 923,
	910, 897, 885, 873, 862, 851, 840, 829,
	819, 809, 799, 789, 780, 771, 762, 753,
	744, 736, 728, 720, 712, 704, 697, 689,
	682, 675, 668, 661, 655, 648, 642, 636,
	630, 624, 618, 612, 606, 601, 595, 590,
	585, 579, 574, 569, 564, 560, 555, 550,
	546, 541, 537, 532, 528, 524, 520, 516,
	512, 508, 504, 500, 496, 492, 489, 485,
	481, 478, 474, 471, 468, 464, 461, 458,
	455, 451, 448, 445, 442, 439, 436, 434,
	431, 428, 425, 422, 420, 417, 414, 412,
	409, 407, 404, 402, 399, 397, 394, 392,
	390, 387, 385, 383, 381, 378, 376, 374,
	372, 370, 368, 366, 364, 362, 360, 358,
	356, 354, 352, 350, 348, 346, 344, 343,
	341, 339, 337, 336, 334, 332, 330, 329,
	327, 326, 324, 322, 321, 319, 318, 316,
	315, 313, 312, 310, 309, 307, 306, 304,
	303, 302, 300, 299, 297, 296, 295, 293,
	292, 291, 289, 288, 287, 286, 284, 283,
	282, 281, 280, 278, 277, 276, 275, 274,
	273, 271, 270, 269, 268, 267, 266, 265,
	264, 263, 262, 261, 260, 259, 258, 257,
};

static uint32_t blend_argb(uint32_t dst, uint32_t src)
{
	unsigned int sa = src >> 24;
	unsigned int da;
	unsigned int ds;
	unsigned int oa;
	unsigned int inv;
	unsigned int r, g, b;

	if (!sa)
		return dst;
	if (sa == 255)
		return src;

	da = dst >> 24;
	ds = (da * (255 - sa) + 127) / 255;
	oa = sa + ds;
	if (!oa)
		return 0;
	inv = osd_alpha_recip[oa];
	r = ((((src >> 16) & 255) * sa + ((dst >> 16) & 255) * ds) *
	     inv + 32768) >> 16;
	g = ((((src >> 8) & 255) * sa + ((dst >> 8) & 255) * ds) *
	     inv + 32768) >> 16;
	b = (((src & 255) * sa + (dst & 255) * ds) * inv + 32768) >> 16;

	return (oa << 24) | (r << 16) | (g << 8) | b;
}

static void osd_pixel(struct video_osd *osd, int x, int y, uint32_t color)
{
	int w = osd->canvas_w > 0 ? osd->canvas_w : (int)osd->screen_w;
	int h = osd->canvas_h > 0 ? osd->canvas_h : OSD_H;
	uint32_t *p;

	if (x < 0 || y < 0 || x >= w || y >= h)
		return;
	if (osd->clipped && (x < osd->clip_x0 || x >= osd->clip_x1 ||
			     y < osd->clip_y0 || y >= osd->clip_y1))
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
	if (c == '%')
		return 14;
	if (c == 'x')
		return 15;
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
				{
					unsigned int sh = mask * 0x80 / 255;

					osd_pixel(osd, x + gx + 1, y + gy + 1,
						  sh << 24);
				}
				alpha = mask * color_alpha / 255;
				osd_pixel(osd, x + gx, y + gy,
					  (alpha << 24) | (color & 0xffffff));
			}
		}
		x += OSD_GLYPH_W;
	}
}

static void draw_title_mask(struct video_osd *osd, int x, int y,
			    uint32_t color)
{
	unsigned int color_alpha = color >> 24;
	int row;

	if (!osd->title_mask || osd->title_w <= 0 || osd->title_h <= 0)
		return;
	for (row = 0; row < osd->title_h; row++) {
		const uint8_t *src = osd->title_mask +
				     (size_t)row * osd->title_w;
		int col;

		for (col = 0; col < osd->title_w; col++) {
			unsigned int alpha;

			if (!src[col])
				continue;
			{
				unsigned int sh = src[col] * 0x70 / 255;

				osd_pixel(osd, x + col + 1, y + row + 1,
					  sh << 24);
			}
			alpha = src[col] * color_alpha / 255;
			osd_pixel(osd, x + col, y + row,
				  (alpha << 24) | (color & 0xffffff));
		}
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

static void progress_time_widths(int64_t shown, int64_t duration,
				  int *cur_w, int *total_w)
{
	char cur[32], total[32];

	format_time(shown, cur, sizeof(cur));
	format_time(duration, total, sizeof(total));
	*cur_w = (int)strlen(cur) * OSD_GLYPH_W;
	*total_w = (int)strlen(total) * OSD_GLYPH_W;
}

static int bottom_progress_geometry(const struct video_osd *osd,
				    int64_t shown, int64_t duration,
				    int *bar_x, int *bar_w)
{
	int cur_w, total_w, x, w;

	(void)osd;
	progress_time_widths(shown, duration, &cur_w, &total_w);
	x = BOTTOM_INNER_X + cur_w + BOTTOM_PROGRESS_GAP;
	w = (BOTTOM_INNER_R - total_w - BOTTOM_PROGRESS_GAP) - x;
	if (w < 32)
		w = 32;
	if (bar_x)
		*bar_x = x;
	if (bar_w)
		*bar_w = w;
	return w;
}

static void osd_record_progress_geometry(struct video_osd *osd, int64_t shown,
					 int64_t duration)
{
	int cur_w, total_w;

	progress_time_widths(shown, duration, &cur_w, &total_w);
	osd->progress_cur_w = cur_w;
	osd->progress_total_w = total_w;
	osd->progress_geom_valid = true;
}

static void draw_bottom_time_left(struct video_osd *osd, int64_t shown)
{
	char cur[32];

	format_time(shown, cur, sizeof(cur));
	draw_text(osd, cur, BOTTOM_INNER_X, BOTTOM_TIME_Y, TEXT);
}

static void draw_bottom_time_right(struct video_osd *osd, int64_t duration)
{
	char total[32];
	int total_w;

	format_time(duration, total, sizeof(total));
	total_w = (int)strlen(total) * OSD_GLYPH_W;
	draw_text(osd, total, BOTTOM_INNER_R - total_w, BOTTOM_TIME_Y,
		  TEXT_DIM);
}

static void draw_bottom_bar(struct video_osd *osd, int64_t shown,
			    int64_t duration)
{
	int bar_x, bar_w;
	int track_y, cy, fill, knob;
	int64_t total_us = duration > 0 ? duration : 1;

	bottom_progress_geometry(osd, shown, duration, &bar_x, &bar_w);
	cy = BOTTOM_TIME_Y + 12;
	track_y = cy - BOTTOM_PROGRESS_H / 2;
	fill = (int)((uint64_t)bar_w * shown / total_us);
	if (fill < 0)
		fill = 0;
	if (fill > bar_w)
		fill = bar_w;

	round_rect_gradient(osd, bar_x, track_y, bar_w, BOTTOM_PROGRESS_H,
			    BOTTOM_PROGRESS_H / 2, TRACK, TRACK);
	if (fill > 0)
		round_rect_gradient(osd, bar_x, track_y, fill,
				    BOTTOM_PROGRESS_H,
				    BOTTOM_PROGRESS_H / 2, ACCENT, ACCENT);
	knob = bar_x + fill;
	fill_circle(osd, knob, cy, 9, 0x333d8bff);
	fill_circle(osd, knob, cy, 7, TEXT);
	fill_circle(osd, knob, cy, 3, ACCENT);
}

static void draw_bottom_progress(struct video_osd *osd, int64_t shown,
				 int64_t duration)
{
	draw_bottom_time_left(osd, shown);
	draw_bottom_time_right(osd, duration);
	draw_bottom_bar(osd, shown, duration);
}

static int hud_level(const struct video_osd *osd)
{
	int level = osd->indicator_kind == OSD_INDICATOR_BRIGHTNESS ?
			    osd->brightness : osd->volume;

	if (level < 0)
		level = 0;
	if (level > 100)
		level = 100;
	return level;
}

static void draw_hud_icon(struct video_osd *osd)
{
	int is_bright = osd->indicator_kind == OSD_INDICATOR_BRIGHTNESS;
	const uint32_t *icon = is_bright ? osd_icon_brightness :
					 osd_icon_volume_up;

	blit_icon(osd, icon, HUD_W / 2, HUD_ICON_CY, HUD_ICON_SIZE);
}

static void draw_hud_gauge(struct video_osd *osd)
{
	int level = hud_level(osd);
	int fill = HUD_TRACK_H * level / 100;
	int knob_y;

	round_rect_gradient(osd, HUD_TRACK_X, HUD_TRACK_Y, HUD_TRACK_W,
			    HUD_TRACK_H, HUD_TRACK_W / 2, TRACK, TRACK);
	if (fill > 0)
		round_rect_gradient(osd, HUD_TRACK_X,
				    HUD_TRACK_Y + HUD_TRACK_H - fill,
				    HUD_TRACK_W, fill, HUD_TRACK_W / 2,
				    ACCENT, ACCENT);
	knob_y = HUD_TRACK_Y + HUD_TRACK_H - fill;
	fill_circle(osd, HUD_W / 2, knob_y, 8, 0x333d8bff);
	fill_circle(osd, HUD_W / 2, knob_y, 6, TEXT);
	fill_circle(osd, HUD_W / 2, knob_y, 3, ACCENT);
}

static void draw_hud_value(struct video_osd *osd)
{
	char value[8];
	int width;
	int x;

	snprintf(value, sizeof(value), "%d%%", hud_level(osd));
	width = (int)strlen(value) * OSD_GLYPH_W;
	x = (HUD_W - width) / 2;
	draw_text(osd, value, x, HUD_VALUE_Y, TEXT);
}

static void draw_hud(struct video_osd *osd)
{
	if (osd->indicator_kind != OSD_INDICATOR_VOLUME &&
	    osd->indicator_kind != OSD_INDICATOR_BRIGHTNESS)
		return;
	draw_hud_icon(osd);
	draw_hud_gauge(osd);
	draw_hud_value(osd);
}

static void draw_top_bar(struct video_osd *osd)
{
	bool pressed = osd->pressed_button == 4;
	char res[32];
	int res_w;

	circle_button(osd, TOP_BTN_X, TOP_BTN_CY, TOP_BTN_R,
		      pressed ? BTN_PRESS : BTN, pressed);
	blit_icon(osd, osd_icon_arrow_back, TOP_BTN_X, TOP_BTN_CY,
		  TOP_ICON_SIZE);
	if (osd->title_mask)
		draw_title_mask(osd, TOP_TITLE_X, TOP_TITLE_Y, TEXT);
	if (osd->video_w && osd->video_h) {
		snprintf(res, sizeof(res), "%ux%u", osd->video_w,
			 osd->video_h);
		res_w = (int)strlen(res) * OSD_GLYPH_W;
		draw_text(osd, res,
			  TOP_X + TOP_W - TOP_INFO_MARGIN - res_w,
			  TOP_Y + (TOP_H - OSD_GLYPH_H) / 2, TEXT_MUTED);
	}
}

static void draw_status_readout(struct video_osd *osd, bool left,
				const uint32_t *icon, int level)
{
	char value[8];
	int width;

	if (level < 0)
		level = 0;
	if (level > 100)
		level = 100;
	snprintf(value, sizeof(value), "%d%%", level);
	width = (int)strlen(value) * OSD_GLYPH_W;
	if (left) {
		blit_icon(osd, icon, STATUS_LEFT_ICON_X, BTN_CY,
			  STATUS_ICON_SIZE);
		draw_text(osd, value, STATUS_LEFT_TEXT_X, STATUS_TEXT_Y,
			  TEXT_DIM);
	} else {
		blit_icon(osd, icon, STATUS_RIGHT_ICON_X, BTN_CY,
			  STATUS_ICON_SIZE);
		draw_text(osd, value, STATUS_RIGHT_TEXT_RIGHT - width,
			  STATUS_TEXT_Y, TEXT_DIM);
	}
}

static void draw_transport_controls(struct video_osd *osd)
{
	int cy = BTN_CY;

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
}

static void osd_render_foreground(struct video_osd *osd, int64_t shown,
				  int64_t duration)
{
	draw_bottom_progress(osd, shown, duration);
	draw_transport_controls(osd);
	draw_status_readout(osd, true, osd_icon_volume_up, osd->volume);
	draw_status_readout(osd, false, osd_icon_brightness,
			    osd->brightness);
}

static uint32_t osd_glass_color(const struct video_osd *osd, int y)
{
	int den = (int)osd->screen_h - 1;

	if (den <= 0)
		return GLASS_TOP;
	if (y < 0)
		y = 0;
	if (y > den)
		y = den;
	return lerp_color(GLASS_TOP, GLASS_BOTTOM, y, den);
}

static void osd_clear_rect(uint32_t *dst, int stride, int x, int y, int w,
			   int h)
{
	int row;

	if (w <= 0 || h <= 0)
		return;
	for (row = 0; row < h; row++)
		memset(dst + (size_t)(y + row) * stride + x, 0,
		       (size_t)w * sizeof(uint32_t));
}

static void osd_copy_rect(uint32_t *dst, const uint32_t *src, int stride,
			   int x, int y, int w, int h)
{
	int row;

	if (w <= 0 || h <= 0)
		return;
	for (row = 0; row < h; row++)
		memcpy(dst + (size_t)(y + row) * stride + x,
		       src + (size_t)(y + row) * stride + x,
		       (size_t)w * sizeof(uint32_t));
}

static int osd_bottom_y(const struct video_osd *osd)
{
	return (int)osd->screen_h - BOTTOM_H - BOTTOM_MARGIN;
}

static int osd_hud_y(const struct video_osd *osd)
{
	int min_y = TOP_Y + TOP_H + 8;
	int bottom_y = osd_bottom_y(osd) - 8 - HUD_H;
	int y = ((TOP_Y + TOP_H) + osd_bottom_y(osd)) / 2 - HUD_H / 2;

	if (bottom_y < min_y)
		bottom_y = min_y;
	if (y < min_y)
		y = min_y;
	if (y > bottom_y)
		y = bottom_y;
	return y;
}

static int osd_hud_x(const struct video_osd *osd, int side)
{
	if (side == OSD_INDICATOR_BRIGHTNESS)
		return (int)osd->screen_w - HUD_X_MARGIN - HUD_W;
	return HUD_X_MARGIN;
}

static void osd_draw_glass_card_on(struct video_osd *canvas, int x, int y,
				   int w, int h, int r, int abs_y)
{
	uint32_t top = osd_glass_color(canvas, abs_y);
	uint32_t bottom = osd_glass_color(canvas, abs_y + h - 1);

	round_rect_gradient(canvas, x, y + 4, w, h, r, SHADOW, SHADOW);
	round_rect_gradient(canvas, x - 1, y - 1, w + 2, h + 2, r + 1,
			    GLASS_BORDER, GLASS_BORDER);
	round_rect_gradient(canvas, x, y, w, h, r, top, bottom);
}

static int osd_build_cache(struct video_osd *osd, struct osd_cache *c,
			   int card_x, int card_y, int card_w, int card_h,
			   int card_r)
{
	struct video_osd canvas = *osd;
	int lx = OSD_SLOT_MARGIN;
	int ly = OSD_SLOT_MARGIN;

	c->x = card_x - OSD_SLOT_MARGIN;
	c->y = card_y - OSD_SLOT_MARGIN;
	c->w = card_w + OSD_SLOT_MARGIN * 2;
	c->h = card_h + OSD_SLOT_MARGIN * 2;
	c->pixels = calloc((size_t)c->w * c->h, sizeof(uint32_t));
	if (!c->pixels)
		return -1;
	canvas.pixels = c->pixels;
	canvas.stride = (unsigned int)c->w;
	canvas.screen_w = osd->screen_w;
	canvas.screen_h = osd->screen_h;
	canvas.canvas_w = c->w;
	canvas.canvas_h = c->h;
	canvas.clipped = false;
	osd_draw_glass_card_on(&canvas, lx, ly, card_w, card_h, card_r,
			       card_y);
	return 0;
}

static void osd_init_caches(struct video_osd *osd)
{
	int bottom_y = osd_bottom_y(osd);

	if (osd_build_cache(osd, &osd->cache_top, TOP_X, TOP_Y,
			    TOP_W, TOP_H, TOP_R) < 0 ||
	    osd_build_cache(osd, &osd->cache_bottom, BOTTOM_X, bottom_y,
			    BOTTOM_W, BOTTOM_H, BOTTOM_R) < 0 ||
	    osd_build_cache(osd, &osd->cache_hud[0],
			    osd_hud_x(osd, OSD_INDICATOR_VOLUME),
			    osd_hud_y(osd), HUD_W, HUD_H, HUD_R) < 0 ||
	    osd_build_cache(osd, &osd->cache_hud[1],
			    osd_hud_x(osd, OSD_INDICATOR_BRIGHTNESS),
			    osd_hud_y(osd), HUD_W, HUD_H, HUD_R) < 0) {
		fprintf(stderr, "osd: background cache unavailable\n");
		return;
	}
	osd->cache_ready = true;
}

static void osd_free_caches(struct video_osd *osd)
{
	free(osd->cache_top.pixels);
	free(osd->cache_bottom.pixels);
	free(osd->cache_hud[0].pixels);
	free(osd->cache_hud[1].pixels);
	osd->cache_top.pixels = NULL;
	osd->cache_bottom.pixels = NULL;
	osd->cache_hud[0].pixels = NULL;
	osd->cache_hud[1].pixels = NULL;
}

static int osd_cache_blit(uint32_t *dst, int stride,
			  const struct osd_cache *c, int rx, int ry, int rw,
			  int rh)
{
	int x0, y0, x1, y1, y;

	if (!c || !c->pixels || rw <= 0 || rh <= 0)
		return -1;
	x0 = rx > c->x ? rx : c->x;
	y0 = ry > c->y ? ry : c->y;
	x1 = rx + rw < c->x + c->w ? rx + rw : c->x + c->w;
	y1 = ry + rh < c->y + c->h ? ry + rh : c->y + c->h;
	if (x0 >= x1 || y0 >= y1)
		return 0;
	for (y = y0; y < y1; y++)
		memcpy(dst + (size_t)y * stride + x0,
		       c->pixels + (size_t)(y - c->y) * c->w +
			       (x0 - c->x),
		       (size_t)(x1 - x0) * sizeof(uint32_t));
	return 0;
}

static void osd_set_clip(struct video_osd *canvas, int x0, int y0, int x1,
			 int y1)
{
	canvas->clipped = true;
	canvas->clip_x0 = x0;
	canvas->clip_y0 = y0;
	canvas->clip_x1 = x1;
	canvas->clip_y1 = y1;
}

static void osd_render_top_full(struct video_osd *osd, uint32_t *dst)
{
	struct video_osd canvas = *osd;

	osd_clear_rect(dst, osd->stride, TOP_X - OSD_SLOT_MARGIN,
		       TOP_Y - OSD_SLOT_MARGIN,
		       TOP_W + OSD_SLOT_MARGIN * 2,
		       TOP_H + OSD_SLOT_MARGIN * 2);
	canvas.pixels = dst;
	canvas.stride = osd->stride;
	canvas.screen_w = osd->screen_w;
	canvas.canvas_w = (int)osd->screen_w;
	canvas.canvas_h = (int)osd->screen_h;
	canvas.clipped = false;
	if (osd_cache_blit(dst, osd->stride, &osd->cache_top,
			   osd->cache_top.x, osd->cache_top.y,
			   osd->cache_top.w, osd->cache_top.h) < 0)
		osd_draw_glass_card_on(&canvas, TOP_X, TOP_Y, TOP_W,
				       TOP_H, TOP_R, TOP_Y);
	draw_top_bar(&canvas);
}

static void osd_render_bottom_full(struct video_osd *osd, uint32_t *dst)
{
	struct video_osd canvas = *osd;
	int bottom_y = osd_bottom_y(osd);
	int64_t shown = osd->seeking ? osd->preview_us : osd->position_us;
	int64_t duration = osd->duration_us > 0 ? osd->duration_us : 1;

	osd_clear_rect(dst, osd->stride, BOTTOM_X - OSD_SLOT_MARGIN,
		       bottom_y - OSD_SLOT_MARGIN,
		       BOTTOM_W + OSD_SLOT_MARGIN * 2,
		       BOTTOM_H + OSD_SLOT_MARGIN * 2);
	canvas.pixels = dst;
	canvas.stride = osd->stride;
	canvas.screen_w = osd->screen_w;
	canvas.canvas_w = (int)osd->screen_w;
	canvas.canvas_h = (int)osd->screen_h;
	canvas.clipped = false;
	if (osd_cache_blit(dst, osd->stride, &osd->cache_bottom,
			   osd->cache_bottom.x, osd->cache_bottom.y,
			   osd->cache_bottom.w, osd->cache_bottom.h) < 0)
		osd_draw_glass_card_on(&canvas, BOTTOM_X, bottom_y,
				       BOTTOM_W, BOTTOM_H, BOTTOM_R,
				       bottom_y);
	canvas.pixels = dst + (size_t)bottom_y * osd->stride;
	canvas.canvas_h = BOTTOM_H;
	osd_render_foreground(&canvas, shown, duration);
	osd_record_progress_geometry(osd, shown, duration);
}

static void osd_render_rail_full(struct video_osd *osd, uint32_t *dst,
				 int side)
{
	struct video_osd canvas = *osd;
	int hud_x = osd_hud_x(osd, side);
	int hud_y = osd_hud_y(osd);
	int idx = side == OSD_INDICATOR_BRIGHTNESS ? 1 : 0;

	osd_clear_rect(dst, osd->stride, hud_x - OSD_SLOT_MARGIN,
		       hud_y - OSD_SLOT_MARGIN,
		       HUD_W + OSD_SLOT_MARGIN * 2,
		       HUD_H + OSD_SLOT_MARGIN * 2);
	canvas.pixels = dst;
	canvas.stride = osd->stride;
	canvas.screen_w = osd->screen_w;
	canvas.canvas_w = (int)osd->screen_w;
	canvas.canvas_h = (int)osd->screen_h;
	canvas.clipped = false;
	if (osd_cache_blit(dst, osd->stride, &osd->cache_hud[idx],
			   osd->cache_hud[idx].x, osd->cache_hud[idx].y,
			   osd->cache_hud[idx].w,
			   osd->cache_hud[idx].h) < 0)
		osd_draw_glass_card_on(&canvas, hud_x, hud_y, HUD_W,
				       HUD_H, HUD_R, hud_y);
	canvas.pixels = dst + (size_t)hud_y * osd->stride + hud_x;
	canvas.screen_w = HUD_W;
	canvas.canvas_w = HUD_W;
	canvas.canvas_h = HUD_H;
	canvas.indicator_kind = side;
	draw_hud(&canvas);
}

static struct osd_rect osd_damage_rect(const struct video_osd *osd, int kind)
{
	int bottom_y = osd_bottom_y(osd);
	bool left_kind = kind == OSD_DMG_HUD_LEFT_FULL ||
			 kind == OSD_DMG_HUD_LEFT_TRACK ||
			 kind == OSD_DMG_HUD_LEFT_VALUE;
	int hud_x = left_kind ? osd_hud_x(osd, OSD_INDICATOR_VOLUME) :
				osd_hud_x(osd, OSD_INDICATOR_BRIGHTNESS);
	int hud_y = osd_hud_y(osd);
	struct osd_rect r = { 0, 0, 0, 0, kind };

	switch (kind) {
	case OSD_DMG_TOP:
		r.x = TOP_X;
		r.y = TOP_Y;
		r.w = TOP_W;
		r.h = TOP_H;
		break;
	case OSD_DMG_PROGRESS:
		r.x = BOTTOM_X + 24;
		r.y = bottom_y + 22;
		r.w = BOTTOM_W - 48;
		r.h = 30;
		break;
	case OSD_DMG_PROGRESS_LEFT:
	case OSD_DMG_PROGRESS_RIGHT: {
		int64_t shown = osd->seeking ? osd->preview_us :
						  osd->position_us;
		int64_t duration = osd->duration_us > 0 ?
					   osd->duration_us : 1;
		int cur_w, total_w;
		int width;

		progress_time_widths(shown, duration, &cur_w, &total_w);
		if (kind == OSD_DMG_PROGRESS_LEFT) {
			r.x = BOTTOM_INNER_X - 2;
			width = cur_w;
		} else {
			width = total_w;
			r.x = BOTTOM_INNER_R - width - 2;
		}
		r.y = bottom_y + BOTTOM_TIME_Y - 2;
		r.w = width + 4;
		r.h = OSD_GLYPH_H + 6;
		break;
	}
	case OSD_DMG_PROGRESS_BAR: {
		int64_t shown = osd->seeking ? osd->preview_us :
						  osd->position_us;
		int64_t duration = osd->duration_us > 0 ?
					   osd->duration_us : 1;
		int bar_x, bar_w;

		bottom_progress_geometry(osd, shown, duration, &bar_x,
					 &bar_w);
		r.x = bar_x - 11;
		r.y = bottom_y + BOTTOM_TIME_Y + 1;
		r.w = bar_w + 23;
		r.h = BOTTOM_PROGRESS_H + 17;
		break;
	}
	case OSD_DMG_CONTROLS:
		r.x = BTN_BACK_X - 34;
		r.y = bottom_y + BTN_CY - 40;
		r.w = (BTN_FWD_X - BTN_BACK_X) + 68;
		r.h = 84;
		break;
	case OSD_DMG_STATUS_LEFT:
		r.x = BOTTOM_INNER_X - 4;
		r.y = bottom_y + 88;
		r.w = 96;
		r.h = 40;
		break;
	case OSD_DMG_STATUS_RIGHT:
		r.x = BOTTOM_INNER_R - 96;
		r.y = bottom_y + 88;
		r.w = 96;
		r.h = 40;
		break;
	case OSD_DMG_HUD_LEFT_FULL:
	case OSD_DMG_HUD_RIGHT_FULL:
		r.x = hud_x - OSD_SLOT_MARGIN;
		r.y = hud_y - OSD_SLOT_MARGIN;
		r.w = HUD_W + OSD_SLOT_MARGIN * 2;
		r.h = HUD_H + OSD_SLOT_MARGIN * 2;
		break;
	case OSD_DMG_HUD_LEFT_TRACK:
	case OSD_DMG_HUD_RIGHT_TRACK:
		r.x = hud_x + 24;
		r.y = hud_y + 46;
		r.w = 28;
		r.h = 120;
		break;
	case OSD_DMG_HUD_LEFT_VALUE:
	case OSD_DMG_HUD_RIGHT_VALUE:
		r.x = hud_x + 8;
		r.y = hud_y + 172;
		r.w = 60;
		r.h = 30;
		break;
	default:
		break;
	}
	return r;
}

static void osd_render_damage_rect(struct video_osd *osd, uint32_t *dst,
				   const struct osd_rect *r,
				   int desired_rail)
{
	struct video_osd canvas;

	switch (r->kind) {
	case OSD_DMG_TOP:
		osd_cache_blit(dst, osd->stride, &osd->cache_top,
			       r->x, r->y, r->w, r->h);
		canvas = *osd;
		canvas.pixels = dst;
		canvas.stride = osd->stride;
		canvas.screen_w = osd->screen_w;
		canvas.canvas_w = (int)osd->screen_w;
		canvas.canvas_h = (int)osd->screen_h;
		osd_set_clip(&canvas, r->x, r->y, r->x + r->w,
			     r->y + r->h);
		draw_top_bar(&canvas);
		break;
	case OSD_DMG_PROGRESS:
	case OSD_DMG_PROGRESS_LEFT:
	case OSD_DMG_PROGRESS_BAR:
	case OSD_DMG_PROGRESS_RIGHT:
	case OSD_DMG_CONTROLS:
	case OSD_DMG_STATUS_LEFT:
	case OSD_DMG_STATUS_RIGHT: {
		int bottom_y = osd_bottom_y(osd);
		int64_t shown = osd->seeking ? osd->preview_us :
						      osd->position_us;
		int64_t duration = osd->duration_us > 0 ?
					   osd->duration_us : 1;

		osd_cache_blit(dst, osd->stride, &osd->cache_bottom,
			       r->x, r->y, r->w, r->h);
		canvas = *osd;
		canvas.pixels = dst + (size_t)bottom_y * osd->stride;
		canvas.stride = osd->stride;
		canvas.screen_w = osd->screen_w;
		canvas.canvas_w = (int)osd->screen_w;
		canvas.canvas_h = BOTTOM_H;
		osd_set_clip(&canvas, r->x, r->y - bottom_y,
			     r->x + r->w, r->y - bottom_y + r->h);
		if (r->kind == OSD_DMG_PROGRESS) {
			draw_bottom_progress(&canvas, shown, duration);
			osd_record_progress_geometry(osd, shown, duration);
		} else if (r->kind == OSD_DMG_PROGRESS_LEFT) {
			draw_bottom_time_left(&canvas, shown);
		} else if (r->kind == OSD_DMG_PROGRESS_BAR) {
			draw_bottom_bar(&canvas, shown, duration);
		} else if (r->kind == OSD_DMG_PROGRESS_RIGHT) {
			draw_bottom_time_right(&canvas, duration);
		} else if (r->kind == OSD_DMG_CONTROLS) {
			draw_transport_controls(&canvas);
		} else if (r->kind == OSD_DMG_STATUS_LEFT) {
			draw_status_readout(&canvas, true,
					    osd_icon_volume_up, osd->volume);
		} else {
			draw_status_readout(&canvas, false,
					    osd_icon_brightness,
					    osd->brightness);
		}
		break;
	}
	case OSD_DMG_HUD_LEFT_FULL:
	case OSD_DMG_HUD_RIGHT_FULL: {
		int side = r->kind == OSD_DMG_HUD_LEFT_FULL ?
				   OSD_INDICATOR_VOLUME :
				   OSD_INDICATOR_BRIGHTNESS;
		int idx = side == OSD_INDICATOR_BRIGHTNESS ? 1 : 0;
		int hud_x = osd_hud_x(osd, side);
		int hud_y = osd_hud_y(osd);

		if (desired_rail != side) {
			osd_clear_rect(dst, osd->stride, r->x, r->y,
				       r->w, r->h);
			break;
		}
		osd_cache_blit(dst, osd->stride, &osd->cache_hud[idx],
			       r->x, r->y, r->w, r->h);
		canvas = *osd;
		canvas.pixels = dst + (size_t)hud_y * osd->stride + hud_x;
		canvas.stride = osd->stride;
		canvas.screen_w = HUD_W;
		canvas.canvas_w = HUD_W;
		canvas.canvas_h = HUD_H;
		canvas.clipped = false;
		canvas.indicator_kind = side;
		draw_hud(&canvas);
		break;
	}
	case OSD_DMG_HUD_LEFT_TRACK:
	case OSD_DMG_HUD_RIGHT_TRACK:
	case OSD_DMG_HUD_LEFT_VALUE:
	case OSD_DMG_HUD_RIGHT_VALUE: {
		bool left = r->kind == OSD_DMG_HUD_LEFT_TRACK ||
			    r->kind == OSD_DMG_HUD_LEFT_VALUE;
		int side = left ? OSD_INDICATOR_VOLUME :
					 OSD_INDICATOR_BRIGHTNESS;
		int idx = side == OSD_INDICATOR_BRIGHTNESS ? 1 : 0;
		int hud_x = osd_hud_x(osd, side);
		int hud_y = osd_hud_y(osd);

		if (desired_rail != side)
			break;
		osd_cache_blit(dst, osd->stride, &osd->cache_hud[idx],
			       r->x, r->y, r->w, r->h);
		canvas = *osd;
		canvas.pixels = dst + (size_t)hud_y * osd->stride + hud_x;
		canvas.stride = osd->stride;
		canvas.screen_w = HUD_W;
		canvas.canvas_w = HUD_W;
		canvas.canvas_h = HUD_H;
		osd_set_clip(&canvas, r->x - hud_x, r->y - hud_y,
			     r->x + r->w - hud_x,
			     r->y + r->h - hud_y);
		canvas.indicator_kind = side;
		if (r->kind == OSD_DMG_HUD_LEFT_TRACK ||
		    r->kind == OSD_DMG_HUD_RIGHT_TRACK)
			draw_hud_gauge(&canvas);
		else
			draw_hud_value(&canvas);
		break;
	}
	default:
		break;
	}
}

static int osd_present(struct video_osd *osd, int index)
{
	int ret;

	ret = drmModeSetPlane(osd->fd, osd->plane_id, osd->crtc_id,
			      osd->fb_id[index], 0, 0, 0,
			      osd->screen_w, osd->screen_h,
			      0, 0, osd->screen_w << 16,
			      osd->screen_h << 16);
	if (ret < 0) {
		fprintf(stderr, "osd: SetPlane(fb %d): %s\n", index,
			strerror(errno));
		return -1;
	}
	return 0;
}

static int osd_hide_plane(struct video_osd *osd)
{
	int ret;

	ret = drmModeSetPlane(osd->fd, osd->plane_id, osd->crtc_id, 0, 0,
			      0, 0, 0, 0, 0, 0, 0, 0);
	if (ret < 0)
		fprintf(stderr, "osd: disable plane: %s\n", strerror(errno));
	osd->plane_on = false;
	osd->last_dirty_count = 0;
	osd->rendered_rail = OSD_INDICATOR_NONE;
	osd->visible = false;
	return ret;
}

static bool osd_rect_covered(const struct osd_rect *list, int count,
			     const struct osd_rect *r)
{
	int i;

	for (i = 0; i < count; i++) {
		const struct osd_rect *c = &list[i];

		if (r->x >= c->x && r->y >= c->y &&
		    r->x + r->w <= c->x + c->w &&
		    r->y + r->h <= c->y + c->h)
			return true;
	}
	return false;
}

static bool osd_rail_kind(int kind)
{
	return kind == OSD_INDICATOR_VOLUME ||
	       kind == OSD_INDICATOR_BRIGHTNESS;
}

static void osd_clear_dirty_flags(struct video_osd *osd)
{
	osd->top_dirty = false;
	osd->progress_dirty = false;
	osd->controls_dirty = false;
	osd->status_vol_dirty = false;
	osd->status_bright_dirty = false;
	osd->hud_dirty = false;
}

static void osd_fill_damage_rects(struct video_osd *osd,
				 struct osd_rect *cur, int *cur_n,
				 int desired_rail)
{
	if (osd->visible) {
		if (osd->top_dirty)
			cur[(*cur_n)++] = osd_damage_rect(osd, OSD_DMG_TOP);
		if (osd->progress_dirty) {
			int64_t shown = osd->seeking ? osd->preview_us :
							  osd->position_us;
			int64_t duration = osd->duration_us > 0 ?
						   osd->duration_us : 1;
			int cur_w, total_w;

			progress_time_widths(shown, duration, &cur_w,
					      &total_w);
			if (osd->progress_geom_valid &&
			    osd->progress_cur_w == cur_w &&
			    osd->progress_total_w == total_w) {
				cur[(*cur_n)++] = osd_damage_rect(
					osd, OSD_DMG_PROGRESS_LEFT);
				cur[(*cur_n)++] = osd_damage_rect(
					osd, OSD_DMG_PROGRESS_BAR);
				cur[(*cur_n)++] = osd_damage_rect(
					osd, OSD_DMG_PROGRESS_RIGHT);
			} else {
				cur[(*cur_n)++] = osd_damage_rect(
					osd, OSD_DMG_PROGRESS);
			}
		}
		if (osd->controls_dirty)
			cur[(*cur_n)++] = osd_damage_rect(osd,
							  OSD_DMG_CONTROLS);
		if (osd->status_vol_dirty)
			cur[(*cur_n)++] = osd_damage_rect(osd,
							  OSD_DMG_STATUS_LEFT);
		if (osd->status_bright_dirty)
			cur[(*cur_n)++] = osd_damage_rect(osd,
							  OSD_DMG_STATUS_RIGHT);
	}
	if (desired_rail != osd->rendered_rail) {
		if (osd->rendered_rail == OSD_INDICATOR_VOLUME)
			cur[(*cur_n)++] = osd_damage_rect(
				osd, OSD_DMG_HUD_LEFT_FULL);
		if (osd->rendered_rail == OSD_INDICATOR_BRIGHTNESS)
			cur[(*cur_n)++] = osd_damage_rect(
				osd, OSD_DMG_HUD_RIGHT_FULL);
		if (desired_rail == OSD_INDICATOR_VOLUME)
			cur[(*cur_n)++] = osd_damage_rect(
				osd, OSD_DMG_HUD_LEFT_FULL);
		if (desired_rail == OSD_INDICATOR_BRIGHTNESS)
			cur[(*cur_n)++] = osd_damage_rect(
				osd, OSD_DMG_HUD_RIGHT_FULL);
	} else if (desired_rail == OSD_INDICATOR_VOLUME &&
		   osd->hud_dirty) {
		cur[(*cur_n)++] = osd_damage_rect(osd,
						  OSD_DMG_HUD_LEFT_TRACK);
		cur[(*cur_n)++] = osd_damage_rect(osd,
						  OSD_DMG_HUD_LEFT_VALUE);
	} else if (desired_rail == OSD_INDICATOR_BRIGHTNESS &&
		   osd->hud_dirty) {
		cur[(*cur_n)++] = osd_damage_rect(osd,
						  OSD_DMG_HUD_RIGHT_TRACK);
		cur[(*cur_n)++] = osd_damage_rect(osd,
						  OSD_DMG_HUD_RIGHT_VALUE);
	}
}

static void osd_draw(struct video_osd *osd)
{
	bool want_show = osd->visible || osd->hud_visible;
	int desired_rail = osd->hud_visible ? osd->indicator_kind :
						    OSD_INDICATOR_NONE;
	bool full;
	int back;
	uint32_t *dst, *src;
	struct osd_rect cur[16];
	int cur_n = 0;
	int i;

	if (!osd_rail_kind(desired_rail))
		desired_rail = OSD_INDICATOR_NONE;
	if (!want_show) {
		if (osd->plane_on)
			(void)osd_hide_plane(osd);
		osd_clear_dirty_flags(osd);
		return;
	}
	full = !osd->plane_on || !osd->cache_ready;
	back = 1 - osd->front;
	dst = osd->map[back];
	src = osd->map[osd->front];
	if (!dst)
		return;

	if (full) {
		struct osd_rect slots[4];
		int slot_n = 4;
		int bottom_y = osd_bottom_y(osd);
		int hud_y = osd_hud_y(osd);
		int lx = osd_hud_x(osd, OSD_INDICATOR_VOLUME);
		int rx = osd_hud_x(osd, OSD_INDICATOR_BRIGHTNESS);

		slots[0] = (struct osd_rect){ TOP_X - OSD_SLOT_MARGIN,
			TOP_Y - OSD_SLOT_MARGIN,
			TOP_W + OSD_SLOT_MARGIN * 2,
			TOP_H + OSD_SLOT_MARGIN * 2, OSD_DMG_TOP };
		slots[1] = (struct osd_rect){ BOTTOM_X - OSD_SLOT_MARGIN,
			bottom_y - OSD_SLOT_MARGIN,
			BOTTOM_W + OSD_SLOT_MARGIN * 2,
			BOTTOM_H + OSD_SLOT_MARGIN * 2, OSD_DMG_PROGRESS };
		slots[2] = (struct osd_rect){ lx - OSD_SLOT_MARGIN,
			hud_y - OSD_SLOT_MARGIN,
			HUD_W + OSD_SLOT_MARGIN * 2,
			HUD_H + OSD_SLOT_MARGIN * 2,
			OSD_DMG_HUD_LEFT_FULL };
		slots[3] = (struct osd_rect){ rx - OSD_SLOT_MARGIN,
			hud_y - OSD_SLOT_MARGIN,
			HUD_W + OSD_SLOT_MARGIN * 2,
			HUD_H + OSD_SLOT_MARGIN * 2,
			OSD_DMG_HUD_RIGHT_FULL };

		osd_clear_rect(dst, osd->stride, slots[0].x, slots[0].y,
			       slots[0].w, slots[0].h);
		osd_clear_rect(dst, osd->stride, slots[1].x, slots[1].y,
			       slots[1].w, slots[1].h);
		osd_clear_rect(dst, osd->stride, slots[2].x, slots[2].y,
			       slots[2].w, slots[2].h);
		osd_clear_rect(dst, osd->stride, slots[3].x, slots[3].y,
			       slots[3].w, slots[3].h);
		if (osd->visible) {
			osd_render_top_full(osd, dst);
			osd_render_bottom_full(osd, dst);
		}
		if (desired_rail != OSD_INDICATOR_NONE)
			osd_render_rail_full(osd, dst, desired_rail);
		if (osd_present(osd, back) < 0)
			return;
		osd->front = back;
		osd->plane_on = true;
		osd->rendered_rail = desired_rail;
		for (i = 0; i < slot_n; i++)
			cur[i] = slots[i];
		cur_n = slot_n;
		memcpy(osd->last_dirty, cur, sizeof(cur));
		osd->last_dirty_count = cur_n;
		osd_clear_dirty_flags(osd);
		return;
	}

	osd_fill_damage_rects(osd, cur, &cur_n, desired_rail);
	if (cur_n == 0) {
		osd_clear_dirty_flags(osd);
		return;
	}
	for (i = 0; i < osd->last_dirty_count; i++)
		if (!osd_rect_covered(cur, cur_n, &osd->last_dirty[i]))
			osd_copy_rect(dst, src, osd->stride,
				      osd->last_dirty[i].x,
				      osd->last_dirty[i].y,
				      osd->last_dirty[i].w,
				      osd->last_dirty[i].h);
	for (i = 0; i < cur_n; i++)
		osd_render_damage_rect(osd, dst, &cur[i], desired_rail);
	if (osd_present(osd, back) < 0)
		return;
	osd->front = back;
	osd->rendered_rail = desired_rail;
	memcpy(osd->last_dirty, cur, sizeof(cur));
	osd->last_dirty_count = cur_n;
	osd_clear_dirty_flags(osd);
}

static int osd_find_plane(int fd, int video_plane, int used1, int used2)
{
	drmModePlaneRes *res;
	int found = -1;
	unsigned int i, j;

	res = drmModeGetPlaneResources(fd);
	if (!res)
		return -1;

	for (i = 1; i < res->count_planes && found < 0; i++) {
		drmModePlane *plane;

		if ((int)i == video_plane || (int)i == used1 ||
		    (int)i == used2)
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

static void osd_destroy_buffer_set(struct video_osd *osd, int count,
				   uint32_t *fb_ids, uint32_t *handles,
				   void **maps, uint64_t size)
{
	int i;

	for (i = 0; i < count; i++) {
		if (fb_ids[i]) {
			drmModeRmFB(osd->fd, fb_ids[i]);
			fb_ids[i] = 0;
		}
		if (maps[i] && maps[i] != MAP_FAILED) {
			munmap(maps[i], size);
			maps[i] = NULL;
		}
		if (handles[i]) {
			struct drm_mode_destroy_dumb destroy = {
				.handle = handles[i],
			};

			drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB,
				 &destroy);
			handles[i] = 0;
		}
	}
}

static void osd_destroy_buffers(struct video_osd *osd)
{
	osd_destroy_buffer_set(osd, OSD_BUFS, osd->fb_id, osd->handle,
			       osd->map, osd->size);
}

static int osd_create_buffer_common(struct video_osd *osd,
				    unsigned int width, unsigned int height,
				    int index, const char *tag,
				    uint32_t format,
				    uint32_t *fb_ids, uint32_t *handles,
				    void **maps, uint32_t *pitch_out,
				    unsigned int *stride_out,
				    uint64_t *size_out)
{
	struct drm_mode_create_dumb create;
	struct drm_mode_map_dumb map;
	uint32_t args_handles[4];
	uint32_t pitches[4];
	uint32_t offsets[4] = { 0 };
	uint64_t offset;

	memset(&create, 0, sizeof(create));
	create.width = width;
	create.height = height;
	create.bpp = 32;
	if (drmIoctl(osd->fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) {
		fprintf(stderr, "osd: %s create dumb %d: %s\n", tag, index,
			strerror(errno));
		return -1;
	}
	if (index == 0) {
		*pitch_out = create.pitch;
		*stride_out = create.pitch / 4;
		*size_out = create.size;
	} else if (create.pitch != *pitch_out ||
		   create.size != *size_out) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: %s buffer %d has different geometry\n",
			tag, index);
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		return -1;
	}
	handles[index] = create.handle;

	memset(&map, 0, sizeof(map));
	map.handle = create.handle;
	if (drmIoctl(osd->fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: %s map dumb %d: %s\n", tag, index,
			strerror(errno));
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		handles[index] = 0;
		return -1;
	}
	offset = map.offset;
	maps[index] = mmap(NULL, *size_out, PROT_READ | PROT_WRITE,
			   MAP_SHARED, osd->fd, offset);
	if (maps[index] == MAP_FAILED) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: %s mmap %d: %s\n", tag, index,
			strerror(errno));
		maps[index] = NULL;
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		handles[index] = 0;
		return -1;
	}

	args_handles[0] = create.handle;
	pitches[0] = create.pitch;
	if (drmModeAddFB2(osd->fd, width, height, format,
			  args_handles, pitches, offsets, &fb_ids[index],
			  0) < 0) {
		struct drm_mode_destroy_dumb destroy = {
			.handle = create.handle,
		};

		fprintf(stderr, "osd: %s AddFB2 %d: %s\n", tag, index,
			strerror(errno));
		munmap(maps[index], *size_out);
		maps[index] = NULL;
		drmIoctl(osd->fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
		handles[index] = 0;
		return -1;
	}
	return 0;
}

static int osd_create_buffer(struct video_osd *osd, int index)
{
	return osd_create_buffer_common(osd, osd->screen_w, osd->screen_h,
					index, "osd", DRM_FORMAT_ARGB8888,
					osd->fb_id, osd->handle, osd->map,
					&osd->pitch, &osd->stride, &osd->size);
}

struct video_osd *video_osd_open(int drm_fd, uint32_t crtc_id,
				 int video_plane, unsigned int screen_w,
				 unsigned int screen_h)
{
	struct video_osd *osd;
	int plane_index, i;

	if (screen_w < 640 || screen_h < 480)
		return NULL;

	plane_index = osd_find_plane(drm_fd, video_plane, -1, -1);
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
	osd->progress_dirty = true;
	osd->controls_dirty = true;
	osd->status_vol_dirty = true;
	osd->status_bright_dirty = true;
	osd->top_dirty = true;
	osd->volume = -1;
	osd->brightness = 80;
	osd->rendered_rail = OSD_INDICATOR_NONE;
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

	osd_load_title(osd);
	osd_init_caches(osd);
	osd->front = 1;
	osd->visible = true;
	osd->plane_on = false;
	osd_draw(osd);
	osd->last_draw_us = osd_now_us();
	printf("osd: unified plane %u crtc %u %ux%u fb %u/%u size %llu\n",
	       osd->plane_id, crtc_id, screen_w, screen_h, osd->fb_id[0],
	       osd->fb_id[1],
	       (unsigned long long)osd->size * OSD_BUFS);
	return osd;
}

void video_osd_close(struct video_osd *osd)
{
	if (!osd)
		return;
	if (osd->plane_on)
		(void)osd_hide_plane(osd);
	osd_free_caches(osd);
	free(osd->title_mask);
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
	osd->progress_dirty = true;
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
			osd->progress_dirty = true;
	}
}

void video_osd_set_paused(struct video_osd *osd, int paused)
{
	if (!osd)
		return;
	osd->paused = paused != 0;
	osd->last_activity_us = osd_now_us();
	osd->controls_dirty = true;
	if (osd->paused && !osd->visible) {
		osd->visible = true;
		osd->top_dirty = true;
		osd->progress_dirty = true;
		osd->status_vol_dirty = true;
		osd->status_bright_dirty = true;
	}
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
	osd->status_vol_dirty = true;
	if (osd->hud_visible && osd->indicator_kind == OSD_INDICATOR_VOLUME)
		osd->hud_dirty = true;
}

int video_osd_get_volume(struct video_osd *osd)
{
	if (!osd || osd->volume < 0)
		return 0;
	return osd->volume;
}

void video_osd_set_brightness(struct video_osd *osd, int brightness)
{
	if (!osd)
		return;
	if (brightness < 0)
		brightness = 0;
	if (brightness > 100)
		brightness = 100;
	osd->brightness = brightness;
	osd->status_bright_dirty = true;
	if (osd->hud_visible &&
	    osd->indicator_kind == OSD_INDICATOR_BRIGHTNESS)
		osd->hud_dirty = true;
}

int video_osd_get_brightness(struct video_osd *osd)
{
	if (!osd || osd->brightness < 0)
		return 0;
	return osd->brightness;
}

void video_osd_set_resolution(struct video_osd *osd, unsigned int width,
			      unsigned int height)
{
	if (!osd)
		return;
	osd->video_w = width;
	osd->video_h = height;
	osd->top_dirty = true;
}

void video_osd_show(struct video_osd *osd)
{
	if (!osd)
		return;
	osd->indicator_gesture = false;
	osd->indicator_armed = false;
	osd->indicator_kind = OSD_INDICATOR_NONE;
	osd->hud_visible = false;
	osd->hud_dirty = false;
	osd->top_button_down = false;
	osd->tap_candidate = false;
	if (osd->pressed_button == 4) {
		osd->pressed_button = 0;
		osd->top_dirty = true;
	}
	osd->last_activity_us = osd_now_us();
	osd->visible = true;
	osd->top_dirty = true;
	osd->progress_dirty = true;
	osd->controls_dirty = true;
	osd->status_vol_dirty = true;
	osd->status_bright_dirty = true;
}

void video_osd_hide(struct video_osd *osd)
{
	if (!osd)
		return;
	if (osd->seeking)
		return;
	osd->indicator_gesture = false;
	osd->indicator_armed = false;
	osd->indicator_kind = OSD_INDICATOR_NONE;
	osd->hud_visible = false;
	osd->hud_dirty = false;
	osd->top_button_down = false;
	osd->tap_candidate = false;
	if (osd->pressed_button == 4) {
		osd->pressed_button = 0;
		osd->top_dirty = true;
	}
	if (osd->visible || osd->plane_on)
		(void)osd_hide_plane(osd);
	osd_clear_dirty_flags(osd);
}

static int osd_hit_distance(int x, int y, int cx, int cy, int r)
{
	int dx = x - cx;
	int dy = y - cy;
	int hit = r + OSD_HIT_PAD;
	int d2 = dx * dx + dy * dy;

	return d2 <= hit * hit ? d2 : -1;
}

static int osd_top_bar_at(const struct video_osd *osd, int x, int y)
{
	return (osd->visible || osd->hud_visible) &&
	       x >= TOP_X && x < TOP_X + TOP_W &&
	       y >= TOP_Y && y < TOP_Y + TOP_H;
}

static int osd_top_back_at(const struct video_osd *osd, int x, int y)
{
	if (!osd->visible && !osd->hud_visible)
		return 0;
	return osd_hit_distance(x, y, TOP_BTN_X, TOP_BTN_CY,
				TOP_BTN_R) >= 0;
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

#undef OSD_TRY_BUTTON

	return best;
}

static int osd_progress_at(struct video_osd *osd, int x, int y)
{
	int bar_x, bar_w;
	int cy = BOTTOM_TIME_Y + 12;
	int64_t shown = osd->seeking ? osd->preview_us : osd->position_us;

	bottom_progress_geometry(osd, shown, osd->duration_us, &bar_x,
				 &bar_w);
	return x >= bar_x && x < bar_x + bar_w &&
	       y >= cy - 14 && y <= cy + 14;
}

static int64_t osd_progress_seek(struct video_osd *osd, int x)
{
	int64_t duration = osd->duration_us > 0 ? osd->duration_us : 0;
	int bar_x, bar_w, rel;
	int64_t shown = osd->seeking ? osd->preview_us : osd->position_us;

	bottom_progress_geometry(osd, shown, duration, &bar_x, &bar_w);
	rel = x - bar_x;
	if (rel < 0)
		rel = 0;
	if (rel > bar_w)
		rel = bar_w;
	if (duration <= 0 || bar_w <= 0)
		return 0;
	return duration * rel / bar_w;
}

static int osd_local_y(struct video_osd *osd)
{
	return osd->last_y - osd_bottom_y(osd);
}

static void osd_dismiss_all_layers(struct video_osd *osd)
{
	osd->tap_candidate = false;
	osd->indicator_gesture = false;
	osd->indicator_armed = false;
	osd->indicator_kind = OSD_INDICATOR_NONE;
	osd->top_button_down = false;
	osd->pressed_button = 0;
	osd->down_in_osd = 0;
	osd->seeking = 0;
	osd->hud_visible = false;
	osd->hud_dirty = false;
	if (osd->visible || osd->plane_on)
		(void)osd_hide_plane(osd);
	osd_clear_dirty_flags(osd);
}

static void osd_handle_tap(struct video_osd *osd)
{
	if (osd->visible || osd->hud_visible)
		osd_dismiss_all_layers(osd);
	else
		video_osd_show(osd);
}

enum video_osd_action video_osd_poll(struct video_osd *osd, int64_t *seek_us)
{
	struct input_event ev;
	enum video_osd_action action = VIDEO_OSD_NONE;
	bool urgent = false;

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

				if (osd->down && osd->indicator_gesture) {
					int span = (int)osd->screen_h *
						   GESTURE_SWIPE_PCT / 100;
					int dy;
					int value;
					int current;

					if (span < 1)
						span = 1;
					dy = osd->indicator_start_y -
					     osd->last_y;
					if (!osd->indicator_armed) {
						if (abs(dy) < GESTURE_TRIGGER_PX)
							continue;
						osd->tap_candidate = false;
						osd->indicator_armed = true;
						osd->indicator_start_y =
							osd->last_y;
						osd->indicator_start_value =
							osd->indicator_kind ==
									OSD_INDICATOR_VOLUME ?
								osd->volume :
								osd->brightness;
						if (osd->indicator_start_value < 0)
							osd->indicator_start_value =
								0;
						osd->hud_visible = true;
						osd->hud_dirty = true;
						urgent = true;
						osd->indicator_us =
							osd_now_us();
						osd->last_activity_us =
							osd->indicator_us;
						continue;
					}
					value = osd->indicator_start_value +
						(dy * 100 +
						 (dy >= 0 ? span / 2 :
							    -span / 2)) /
							span;
					if (value < 0)
						value = 0;
					if (value > 100)
						value = 100;
					current = osd->indicator_kind ==
							  OSD_INDICATOR_VOLUME ?
						  osd->volume :
						  osd->brightness;
					if (value != current) {
						if (osd->indicator_kind ==
						    OSD_INDICATOR_VOLUME) {
							osd->volume = value;
							osd->status_vol_dirty = true;
							action = VIDEO_OSD_VOLUME;
						} else {
							osd->brightness = value;
							osd->status_bright_dirty = true;
							action =
								VIDEO_OSD_BRIGHTNESS;
						}
						osd->indicator_us =
							osd_now_us();
						osd->last_activity_us =
							osd->indicator_us;
						osd->hud_dirty = true;
					}
					continue;
				}
				if (osd->down) {
					int ly = osd_local_y(osd);

					if (osd->top_button_down) {
						int b = osd_top_back_at(
								 osd,
								 osd->last_x,
								 osd->last_y) ?
							4 : 0;

						if (b != osd->pressed_button) {
							osd->pressed_button = b;
							osd->top_dirty = true;
						}
					} else if (osd->seeking) {
						int64_t preview =
							osd_progress_seek(
								osd,
								osd->last_x);

						if (preview != osd->preview_us) {
							osd->preview_us = preview;
							osd->progress_dirty = true;
						}
					} else if (osd->down_in_osd) {
						int b = osd_button_at(
							osd->last_x, ly);

						if (b != osd->pressed_button) {
							osd->pressed_button = b;
							osd->controls_dirty = true;
						}
					}
				}
			} else if (ev.type == EV_KEY &&
				   (ev.code == BTN_TOUCH ||
				    ev.code == BTN_LEFT)) {
				int ly = osd_local_y(osd);

				urgent = true;
				if (ev.value) {
					bool control = false;

					osd->down = 1;
					osd->down_x = osd->last_x;
					osd->down_y = osd->last_y;
					osd->down_in_osd = 0;
					osd->top_button_down = false;
					osd->tap_candidate = false;
					osd->indicator_gesture = false;
					osd->indicator_armed = false;
					osd->pressed_button = 0;
					osd->last_activity_us = osd_now_us();

					if ((osd->visible ||
					     osd->hud_visible) &&
					    osd_top_back_at(osd, osd->last_x,
							    osd->last_y)) {
						osd->pressed_button = 4;
						osd->top_button_down = true;
						osd->top_dirty = true;
						control = true;
					} else if (osd_top_bar_at(osd,
								  osd->last_x,
								  osd->last_y)) {
						/* Blank top-bar tap toggles OSD. */
						osd->tap_candidate = true;
						control = true;
					} else if (osd->visible ||
						   osd->hud_visible) {
						if (osd_progress_at(osd,
								    osd->last_x,
								    ly)) {
							osd->down_in_osd = 1;
							osd->seeking = 1;
							osd->preview_us =
								osd_progress_seek(
									osd,
									osd->last_x);
							osd->progress_dirty = true;
							control = true;
						} else {
							int b = osd_button_at(
								osd->last_x,
								ly);

							if (b) {
								osd->pressed_button =
									b;
								osd->down_in_osd =
									1;
								osd->controls_dirty =
									true;
								control = true;
							}
						}
					}

					if (!control) {
						int kind =
							osd->last_x <
									(int)osd->screen_w /
										2 ?
								OSD_INDICATOR_VOLUME :
								OSD_INDICATOR_BRIGHTNESS;

						osd->tap_candidate = true;
						osd->indicator_kind = kind;
						osd->indicator_gesture = true;
						osd->indicator_armed = false;
						osd->indicator_start_y =
							osd->last_y;
						if (kind == OSD_INDICATOR_VOLUME)
							osd->indicator_start_value =
								osd->volume < 0 ?
									0 :
									osd->volume;
						else
							osd->indicator_start_value =
								osd->brightness < 0 ?
									0 :
									osd->brightness;
					}
					continue;
				} else if (osd->down) {
					if (osd->indicator_gesture) {
						bool armed = osd->indicator_armed;

						osd->down = 0;
						osd->tap_candidate = false;
						osd->indicator_gesture = false;
						osd->indicator_armed = false;
						if (armed) {
							osd->indicator_us =
								osd_now_us();
							osd->last_activity_us =
								osd->indicator_us;
						} else {
							osd->last_activity_us =
								osd_now_us();
							osd_handle_tap(osd);
						}
						continue;
					}
					{
					bool was_top = osd->top_button_down;
					bool was_tap = osd->tap_candidate;
					int button = osd->pressed_button;

					osd->down = 0;
					osd->top_button_down = false;
					osd->tap_candidate = false;
					osd->last_activity_us = osd_now_us();
					if (osd->seeking)
						osd->progress_dirty = true;
					if (osd->down_in_osd ||
					    (button && button != 4))
						osd->controls_dirty = true;
					if (was_top || button == 4) {
						osd->top_dirty = true;
						if (was_top && button == 4)
							action =
								VIDEO_OSD_EXIT;
					} else if (osd->seeking) {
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
							osd->progress_dirty = true;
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
						}
					} else if (was_tap) {
						osd_handle_tap(osd);
					}
					osd->pressed_button = 0;
					osd->down_in_osd = 0;
					}
				}
			}
		}
	}

	if (osd->hud_visible && !osd->indicator_gesture &&
	    osd_now_us() - osd->indicator_us >= VOLUME_INDICATOR_US) {
		osd->hud_visible = false;
		osd->hud_dirty = false;
		osd->indicator_kind = OSD_INDICATOR_NONE;
	}

	if (osd->visible && !osd->paused && !osd->seeking &&
	    !osd->down && !osd->hud_visible &&
	    osd_now_us() - osd->last_activity_us > OSD_TIMEOUT_US) {
		osd->visible = false;
		osd->indicator_kind = OSD_INDICATOR_NONE;
		osd_clear_dirty_flags(osd);
		(void)osd_hide_plane(osd);
		return VIDEO_OSD_NONE;
	}

	{
		bool want_show = osd->visible || osd->hud_visible;
		int desired_rail = osd->hud_visible &&
				   osd_rail_kind(osd->indicator_kind) ?
						   osd->indicator_kind :
						   OSD_INDICATOR_NONE;
		bool need_draw = osd->top_dirty || osd->progress_dirty ||
				 osd->controls_dirty ||
				 osd->status_vol_dirty ||
				 osd->status_bright_dirty ||
				 osd->hud_dirty ||
				 osd->rendered_rail != desired_rail ||
				 osd->plane_on != want_show;

		if (need_draw) {
			int64_t now = osd_now_us();

			if (urgent || now - osd->last_draw_us >= 30000) {
				if (want_show || osd->plane_on)
					osd_draw(osd);
				else
					osd_clear_dirty_flags(osd);
				osd->last_draw_us = now;
			}
		}
	}
	return action;
}

void video_osd_wait(struct video_osd *osd, int timeout_ms)
{
	struct pollfd pfd;

	if (!osd || osd->input_fd < 0) {
		(void)poll(NULL, 0, timeout_ms);
		return;
	}
	pfd.fd = osd->input_fd;
	pfd.events = POLLIN;
	pfd.revents = 0;
	(void)poll(&pfd, 1, timeout_ms);
}
