/*
 * LiuLianPi handheld UI
 *
 * LVGL 9.6, Linux DRM/KMS (/dev/dri/card0) with fbdev fallback,
 * GT911 evdev (/dev/input/event0).
 */

#include <lvgl/lvgl.h>

#include "ui_icons.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define SCREEN_W 1024
#define SCREEN_H 600

#ifndef SD_PATH
#define SD_PATH "/mnt/sd"
#endif

#define FONT_ZH       (&ui_font_zh_16)
#define FONT_TITLE    (&ui_font_zh_20)
#define FONT_ICON_44  (&ui_font_icon_44)
#define FONT_ICON_28  (&ui_font_icon_28)
#define FONT_ICON_20  (&ui_font_icon_20)
#define FONT_SMALL    (&lv_font_montserrat_14)
#define FONT_STATUS   (&lv_font_montserrat_16)
#define FONT_NUM      (&lv_font_montserrat_28)
#define FONT_DISPLAY  (&lv_font_montserrat_48)

LV_FONT_DECLARE(ui_font_zh_16);
LV_FONT_DECLARE(ui_font_zh_20);
LV_FONT_DECLARE(ui_font_icon_44);
LV_FONT_DECLARE(ui_font_icon_28);
LV_FONT_DECLARE(ui_font_icon_20);

#define GROUP_RADIUS 18

typedef struct app app_t;
struct app {
	const char *name;
	const char *icon;
	uint32_t color;
	lv_obj_t *(*create)(void);
};

static int dark_theme = 1;
static int volume = 40;
static volatile sig_atomic_t quit;

static lv_obj_t *home_screen;
static lv_obj_t *nav_stack[4];
static int nav_depth;

/* ------------------------------------------------------------------ */
/* Theme                                                              */
/* ------------------------------------------------------------------ */

static lv_color_t color_hex(uint32_t v)
{
	return lv_color_hex(v);
}

static lv_color_t theme_bg(void)
{
	return color_hex(dark_theme ? 0x0B0F1A : 0xF2F2F7);
}

static lv_color_t theme_surface(void)
{
	return color_hex(dark_theme ? 0x1C1C1E : 0xFFFFFF);
}

static lv_color_t theme_surface2(void)
{
	return color_hex(dark_theme ? 0x2C2C2E : 0xE5E5EA);
}

static lv_color_t theme_separator(void)
{
	return color_hex(dark_theme ? 0x38383A : 0xC6C6C8);
}

static lv_color_t theme_text(void)
{
	return color_hex(dark_theme ? 0xFFFFFF : 0x000000);
}

static lv_color_t theme_text2(void)
{
	return color_hex(dark_theme ? 0xA1A1A6 : 0x6C6C70);
}

static lv_color_t theme_text3(void)
{
	return color_hex(dark_theme ? 0x636366 : 0x8E8E93);
}

static lv_color_t theme_accent(void)
{
	return color_hex(0x0A84FF);
}

static lv_color_t theme_red(void)
{
	return color_hex(0xFF453A);
}

static lv_color_t theme_key_func(void)
{
	return color_hex(dark_theme ? 0xA5A5A5 : 0xD1D1D6);
}

/* ------------------------------------------------------------------ */
/* Config / time persistence                                          */
/* ------------------------------------------------------------------ */

static void config_load(void)
{
	FILE *f = fopen("/root/.handheld-ui.conf", "r");
	char line[128];

	if (!f)
		return;

	while (fgets(line, sizeof(line), f)) {
		int v;

		if (sscanf(line, "theme=%d", &v) == 1)
			dark_theme = v ? 1 : 0;
		else if (sscanf(line, "volume=%d", &v) == 1)
			volume = v;
	}
	fclose(f);
}

static void config_save(void)
{
	FILE *f = fopen("/root/.handheld-ui.conf", "w");

	if (!f)
		return;
	fprintf(f, "theme=%d\nvolume=%d\n", dark_theme, volume);
	fclose(f);
}

static void time_load(void)
{
	FILE *f = fopen("/root/.hwclock", "r");
	long long t = 0;

	if (!f)
		return;
	if (fscanf(f, "%lld", &t) == 1 && t > 0) {
		struct timeval tv;

		tv.tv_sec = (time_t)t;
		tv.tv_usec = 0;
		(void)settimeofday(&tv, NULL);
	}
	fclose(f);
}

static void time_save(void)
{
	FILE *f = fopen("/root/.hwclock", "w");

	if (!f)
		return;
	fprintf(f, "%lld\n", (long long)time(NULL));
	fclose(f);
}

static void time_save_cb(lv_timer_t *t)
{
	(void)t;
	time_save();
}

/* ------------------------------------------------------------------ */
/* fbcon / tick                                                       */
/* ------------------------------------------------------------------ */

static void fbcon_set_bind(int bind)
{
	char name_path[64];
	char bind_path[64];
	char name[128];
	int i;

	for (i = 0; i < 16; i++) {
		int fd;
		ssize_t n;

		snprintf(name_path, sizeof(name_path),
			 "/sys/class/vtconsole/vtcon%d/name", i);
		fd = open(name_path, O_RDONLY);
		if (fd < 0)
			continue;

		n = read(fd, name, sizeof(name) - 1);
		close(fd);
		if (n <= 0)
			continue;
		name[n] = '\0';

		if (!strstr(name, "frame buffer"))
			continue;

		snprintf(bind_path, sizeof(bind_path),
			 "/sys/class/vtconsole/vtcon%d/bind", i);
		fd = open(bind_path, O_WRONLY);
		if (fd < 0)
			continue;
		(void)write(fd, bind ? "1" : "0", 1);
		close(fd);
	}
}

static uint32_t tick_get_cb(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (uint32_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

static void on_signal(int sig)
{
	(void)sig;
	quit = 1;
}

static void wait_for_path(const char *path, int ms)
{
	int i;

	for (i = 0; i < ms / 100; i++) {
		if (access(path, F_OK) == 0)
			return;
		usleep(100000);
	}
}

/* ------------------------------------------------------------------ */
/* Status bar                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
	lv_obj_t *time_label;
	lv_obj_t *sd_icon;
	lv_timer_t *timer;
} status_ctx_t;

static lv_obj_t *status_icon(lv_obj_t *parent, const char *icon,
			     lv_color_t color)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_style_text_font(label, FONT_ICON_20, 0);
	lv_obj_set_style_text_color(label, color, 0);
	lv_label_set_text(label, icon);

	return label;
}

static void status_timer_cb(lv_timer_t *timer)
{
	status_ctx_t *ctx = lv_timer_get_user_data(timer);
	struct statvfs st;
	time_t now = time(NULL);
	struct tm tm;
	char buf[16];
	int mounted;

	localtime_r(&now, &tm);
	strftime(buf, sizeof(buf), "%H:%M", &tm);
	lv_label_set_text(ctx->time_label, buf);

	mounted = statvfs(SD_PATH, &st) == 0;
	lv_obj_set_style_text_color(ctx->sd_icon,
				    mounted ? theme_accent() : theme_text2(), 0);
}

static void status_delete_cb(lv_event_t *e)
{
	status_ctx_t *ctx = lv_event_get_user_data(e);

	lv_timer_delete(ctx->timer);
	free(ctx);
}

static void ui_statusbar(lv_obj_t *scr)
{
	status_ctx_t *ctx = calloc(1, sizeof(*ctx));
	lv_obj_t *bar;
	lv_obj_t *right;

	if (!ctx)
		return;

	bar = lv_obj_create(scr);
	lv_obj_set_pos(bar, 0, 0);
	lv_obj_set_size(bar, SCREEN_W, 44);
	lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(bar, 0, 0);
	lv_obj_set_style_pad_left(bar, 24, 0);
	lv_obj_set_style_pad_right(bar, 24, 0);
	lv_obj_set_style_pad_top(bar, 0, 0);
	lv_obj_set_style_pad_bottom(bar, 0, 0);
	lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

	ctx->time_label = lv_label_create(bar);
	lv_obj_set_style_text_font(ctx->time_label, FONT_STATUS, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_obj_align(ctx->time_label, LV_ALIGN_LEFT_MID, 0, 0);
	lv_label_set_text(ctx->time_label, "--:--");

	right = lv_obj_create(bar);
	lv_obj_set_size(right, LV_SIZE_CONTENT, 44);
	lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(right, 0, 0);
	lv_obj_set_style_pad_all(right, 0, 0);
	lv_obj_set_style_pad_column(right, 18, 0);
	lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(right, LV_FLEX_ALIGN_END,
			      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
	lv_obj_remove_flag(right, LV_OBJ_FLAG_SCROLLABLE);

	ctx->sd_icon = status_icon(right, UI_ICON_STORAGE, theme_text2());
	status_icon(right, UI_ICON_WIFI, theme_text2());
	status_icon(right, UI_ICON_USB, theme_text2());
	status_icon(right, UI_ICON_BATTERY, theme_text2());

	ctx->timer = lv_timer_create(status_timer_cb, 1000, ctx);
	lv_obj_add_event_cb(scr, status_delete_cb, LV_EVENT_DELETE, ctx);
	status_timer_cb(ctx->timer);
}

/* ------------------------------------------------------------------ */
/* Screen helpers                                                     */
/* ------------------------------------------------------------------ */

static void back_click_cb(lv_event_t *e);
static lv_obj_t *home_create(void);

static lv_obj_t *ui_std_screen(const char *title, lv_obj_t **content_out)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *nav;
	lv_obj_t *back;
	lv_obj_t *back_label;
	lv_obj_t *title_label;
	lv_obj_t *line;
	lv_obj_t *content;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_statusbar(scr);

	nav = lv_obj_create(scr);
	lv_obj_set_pos(nav, 0, 44);
	lv_obj_set_size(nav, SCREEN_W, 44);
	lv_obj_set_style_bg_opa(nav, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(nav, 0, 0);
	lv_obj_set_style_pad_left(nav, 20, 0);
	lv_obj_set_style_pad_right(nav, 20, 0);
	lv_obj_set_style_pad_top(nav, 0, 0);
	lv_obj_set_style_pad_bottom(nav, 0, 0);
	lv_obj_remove_flag(nav, LV_OBJ_FLAG_SCROLLABLE);

	back = lv_button_create(nav);
	lv_obj_set_size(back, 40, 40);
	lv_obj_set_style_radius(back, 20, 0);
	lv_obj_set_style_bg_color(back, theme_surface2(), 0);
	lv_obj_set_style_border_width(back, 0, 0);
	lv_obj_set_style_shadow_width(back, 0, 0);
	lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
	lv_obj_add_event_cb(back, back_click_cb, LV_EVENT_CLICKED, NULL);

	back_label = lv_label_create(back);
	lv_label_set_text(back_label, UI_ICON_BACK);
	lv_obj_set_style_text_font(back_label, FONT_ICON_20, 0);
	lv_obj_set_style_text_color(back_label, theme_accent(), 0);
	lv_obj_center(back_label);

	title_label = lv_label_create(nav);
	lv_obj_set_style_text_font(title_label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(title_label, theme_text(), 0);
	lv_label_set_text(title_label, title);
	lv_obj_align(title_label, LV_ALIGN_CENTER, 0, 0);

	line = lv_obj_create(scr);
	lv_obj_set_pos(line, 0, 87);
	lv_obj_set_size(line, SCREEN_W, 1);
	lv_obj_set_style_bg_color(line, theme_separator(), 0);
	lv_obj_set_style_bg_opa(line, LV_OPA_50, 0);
	lv_obj_set_style_border_width(line, 0, 0);
	lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);

	content = lv_obj_create(scr);
	lv_obj_set_pos(content, 0, 100);
	lv_obj_set_size(content, SCREEN_W, SCREEN_H - 100);
	lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(content, 0, 0);
	lv_obj_set_style_pad_all(content, 0, 0);
	lv_obj_set_scroll_dir(content, LV_DIR_VER);
	lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_AUTO);

	if (content_out)
		*content_out = content;

	return scr;
}

static lv_obj_t *ui_group(lv_obj_t *parent, int x, int y, int w, int h)
{
	lv_obj_t *group = lv_obj_create(parent);

	lv_obj_set_pos(group, x, y);
	lv_obj_set_size(group, w, h);
	lv_obj_set_style_bg_color(group, theme_surface(), 0);
	lv_obj_set_style_bg_opa(group, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(group, GROUP_RADIUS, 0);
	lv_obj_set_style_border_width(group, 0, 0);
	lv_obj_set_style_pad_all(group, 0, 0);
	lv_obj_set_style_clip_corner(group, true, 0);
	lv_obj_remove_flag(group, LV_OBJ_FLAG_SCROLLABLE);

	return group;
}

static lv_obj_t *ui_section(lv_obj_t *parent, int y, const char *title)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_pos(label, 36, y);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, title);

	return label;
}

static void ui_separator(lv_obj_t *group, int y, int x, int w)
{
	lv_obj_t *line = lv_obj_create(group);

	lv_obj_set_pos(line, x, y);
	lv_obj_set_size(line, w, 1);
	lv_obj_set_style_bg_color(line, theme_separator(), 0);
	lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(line, 0, 0);
	lv_obj_set_style_radius(line, 0, 0);
	lv_obj_set_style_pad_all(line, 0, 0);
	lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);
}

typedef struct {
	lv_obj_t *row;
	lv_obj_t *title;
	lv_obj_t *value;
} ui_row_t;

static ui_row_t ui_row(lv_obj_t *group, int y, int h, const char *icon,
		       lv_color_t icon_color, const char *title,
		       const char *value, bool chevron)
{
	ui_row_t r = { 0 };
	int tx = 16;

	r.row = lv_obj_create(group);
	lv_obj_set_pos(r.row, 0, y);
	lv_obj_set_size(r.row, SCREEN_W - 40, h);
	lv_obj_set_style_bg_opa(r.row, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(r.row, 0, 0);
	lv_obj_set_style_pad_all(r.row, 0, 0);
	lv_obj_set_style_bg_color(r.row, theme_surface2(), LV_STATE_PRESSED);
	lv_obj_set_style_bg_opa(r.row, LV_OPA_30, LV_STATE_PRESSED);
	lv_obj_remove_flag(r.row, LV_OBJ_FLAG_SCROLLABLE);

	if (chevron)
		lv_obj_add_flag(r.row, LV_OBJ_FLAG_CLICKABLE);

	if (icon) {
		lv_obj_t *icon_label = lv_label_create(r.row);

		lv_obj_set_style_text_font(icon_label, FONT_ICON_20, 0);
		lv_obj_set_style_text_color(icon_label, icon_color, 0);
		lv_label_set_text(icon_label, icon);
		lv_obj_align(icon_label, LV_ALIGN_LEFT_MID, 16, 0);
		tx = 52;
	}

	r.title = lv_label_create(r.row);
	lv_obj_set_style_text_font(r.title, FONT_ZH, 0);
	lv_obj_set_style_text_color(r.title, theme_text(), 0);
	lv_label_set_text(r.title, title);
	lv_obj_align(r.title, LV_ALIGN_LEFT_MID, tx, 0);

	if (value) {
		r.value = lv_label_create(r.row);
		lv_obj_set_style_text_font(r.value, FONT_ZH, 0);
		lv_obj_set_style_text_color(r.value, theme_text2(), 0);
		lv_obj_set_width(r.value, 520);
		lv_obj_set_style_text_align(r.value, LV_TEXT_ALIGN_RIGHT, 0);
		lv_label_set_long_mode(r.value, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(r.value, value);
		lv_obj_align(r.value, LV_ALIGN_RIGHT_MID,
			     chevron ? -44 : -16, 0);
	}

	if (chevron) {
		lv_obj_t *ch = lv_label_create(r.row);

		lv_obj_set_style_text_font(ch, FONT_ICON_20, 0);
		lv_obj_set_style_text_color(ch, theme_text3(), 0);
		lv_label_set_text(ch, UI_ICON_CHEVRON);
		lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -16, 0);
	}

	return r;
}

static void ui_empty_state(lv_obj_t *parent, const char *icon,
			   lv_color_t color, const char *title,
			   const char *caption)
{
	lv_obj_t *box = lv_obj_create(parent);
	lv_obj_t *tile;
	lv_obj_t *icon_label;
	lv_obj_t *t;
	lv_obj_t *c;

	lv_obj_set_size(box, 420, 260);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(box, LV_ALIGN_CENTER, 0, -20);

	tile = lv_obj_create(box);
	lv_obj_set_size(tile, 96, 96);
	lv_obj_set_style_radius(tile, 24, 0);
	lv_obj_set_style_bg_color(tile, color, 0);
	lv_obj_set_style_bg_opa(tile, LV_OPA_20, 0);
	lv_obj_set_style_border_width(tile, 0, 0);
	lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(tile, LV_ALIGN_TOP_MID, 0, 0);

	icon_label = lv_label_create(tile);
	lv_obj_set_style_text_font(icon_label, FONT_ICON_44, 0);
	lv_obj_set_style_text_color(icon_label, color, 0);
	lv_label_set_text(icon_label, icon);
	lv_obj_center(icon_label);

	t = lv_label_create(box);
	lv_obj_set_style_text_font(t, FONT_TITLE, 0);
	lv_obj_set_style_text_color(t, theme_text(), 0);
	lv_label_set_text(t, title);
	lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 112);

	c = lv_label_create(box);
	lv_obj_set_style_text_font(c, FONT_ZH, 0);
	lv_obj_set_style_text_color(c, theme_text2(), 0);
	lv_label_set_text(c, caption);
	lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 148);
}

/* ------------------------------------------------------------------ */
/* Volume                                                             */
/* ------------------------------------------------------------------ */

static void set_volume(int v)
{
	char cmd[160];

	if (v < 0)
		v = 0;
	if (v > 63)
		v = 63;

	snprintf(cmd, sizeof(cmd),
		 "tinymix set 'Headphone Playback Volume' %d", v);
	(void)system(cmd);
	snprintf(cmd, sizeof(cmd),
		 "tinymix set 'Headphone PA Enable' 1");
	(void)system(cmd);
}

static void volume_cb(lv_event_t *e)
{
	lv_obj_t *slider = lv_event_get_target(e);
	lv_obj_t *label = lv_event_get_user_data(e);
	int v = lv_slider_get_value(slider);

	volume = v;
	config_save();
	lv_label_set_text_fmt(label, "%d", v);
	set_volume(v);
}

/* ------------------------------------------------------------------ */
/* Apps                                                               */
/* ------------------------------------------------------------------ */

static lv_obj_t *settings_create(void);
static lv_obj_t *files_create(void);
static lv_obj_t *clock_create(void);
static lv_obj_t *calc_create(void);
static lv_obj_t *about_create(void);
static lv_obj_t *music_create(void);
static lv_obj_t *photos_create(void);
static lv_obj_t *video_create(void);

static void app_open(lv_obj_t *scr)
{
	lv_obj_t *cur;
	bool from_home;

	if (!scr)
		return;

	cur = lv_screen_active();
	from_home = (cur == home_screen);
	if (!from_home && nav_depth < (int)(sizeof(nav_stack) /
					    sizeof(nav_stack[0])))
		nav_stack[nav_depth++] = cur;
	if (from_home)
		home_screen = NULL;

	lv_screen_load_anim(scr, LV_SCREEN_LOAD_ANIM_OVER_LEFT, 180, 0,
			    from_home);
}

static bool theme_reload_pending;
static lv_timer_t *theme_reload_timer;

static void theme_reload_cb(lv_timer_t *t)
{
	theme_reload_pending = false;
	theme_reload_timer = NULL;
	lv_timer_delete(t);
	lv_screen_load_anim(settings_create(), LV_SCREEN_LOAD_ANIM_NONE,
			    0, 0, true);
}

static void theme_timer_delete_cb(lv_event_t *e)
{
	(void)e;

	if (theme_reload_timer) {
		lv_timer_delete(theme_reload_timer);
		theme_reload_timer = NULL;
		theme_reload_pending = false;
	}
}

static void theme_switch_cb(lv_event_t *e)
{
	lv_obj_t *sw = lv_event_get_target(e);

	dark_theme = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0;
	config_save();

	if (!theme_reload_pending) {
		theme_reload_pending = true;
		theme_reload_timer = lv_timer_create(theme_reload_cb, 80,
						     NULL);
	}
}

static void about_click_cb(lv_event_t *e)
{
	(void)e;
	app_open(about_create());
}

static void exit_click_cb(lv_event_t *e)
{
	(void)e;
	quit = 1;
}

static lv_obj_t *settings_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("设置", &content);
	lv_obj_t *group;
	lv_obj_t *sw;
	lv_obj_t *slider;
	lv_obj_t *vol_label;
	lv_obj_t *icon;
	lv_obj_t *title;
	lv_obj_t *row;
	ui_row_t r;
	int y;

	lv_obj_add_event_cb(scr, theme_timer_delete_cb, LV_EVENT_DELETE, NULL);

	y = 0;
	ui_section(content, y, "外观");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 60);
	r = ui_row(group, 0, 60, UI_ICON_MOON, color_hex(0xBF5AF2),
		   "深色模式", NULL, false);

	sw = lv_switch_create(r.row);
	lv_obj_set_size(sw, 52, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(sw, theme_surface2(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, theme_accent(),
				  LV_PART_INDICATOR | LV_STATE_CHECKED);
	if (dark_theme)
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, theme_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);

	y = 92;
	ui_section(content, y, "声音");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 76);
	row = lv_obj_create(group);
	lv_obj_set_pos(row, 0, 0);
	lv_obj_set_size(row, SCREEN_W - 40, 76);
	lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(row, 0, 0);
	lv_obj_set_style_pad_all(row, 0, 0);
	lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

	icon = lv_label_create(row);
	lv_obj_set_style_text_font(icon, FONT_ICON_20, 0);
	lv_obj_set_style_text_color(icon, color_hex(0xFF375F), 0);
	lv_label_set_text(icon, UI_ICON_VOLUME);
	lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 16, 10);

	title = lv_label_create(row);
	lv_obj_set_pos(title, 52, 12);
	lv_obj_set_style_text_font(title, FONT_ZH, 0);
	lv_obj_set_style_text_color(title, theme_text(), 0);
	lv_label_set_text(title, "音量");

	vol_label = lv_label_create(row);
	lv_obj_set_style_text_font(vol_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(vol_label, theme_text2(), 0);
	lv_label_set_text_fmt(vol_label, "%d", volume);
	lv_obj_align(vol_label, LV_ALIGN_RIGHT_MID, -16, -14);

	slider = lv_slider_create(row);
	lv_obj_set_pos(slider, 52, 44);
	lv_obj_set_size(slider, 900, 20);
	lv_slider_set_range(slider, 0, 63);
	lv_slider_set_value(slider, volume, LV_ANIM_OFF);
	lv_obj_set_style_bg_color(slider, theme_surface2(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(slider, theme_accent(), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(slider, color_hex(0xFFFFFF), LV_PART_KNOB);
	lv_obj_set_style_border_width(slider, 1, LV_PART_KNOB);
	lv_obj_set_style_border_color(slider, theme_separator(), LV_PART_KNOB);
	lv_obj_set_style_border_opa(slider, LV_OPA_60, LV_PART_KNOB);
	lv_obj_add_event_cb(slider, volume_cb, LV_EVENT_VALUE_CHANGED,
			    vol_label);

	y = 200;
	ui_section(content, y, "硬件");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 144);
	r = ui_row(group, 0, 48, UI_ICON_SUN, color_hex(0xFF9F0A),
		   "亮度", "未接入", false);
	ui_separator(group, 47, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 48, 48, UI_ICON_WIFI, color_hex(0x0A84FF),
		   "WiFi", "未接入", false);
	ui_separator(group, 95, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 96, 48, UI_ICON_BATTERY, color_hex(0x30D158),
		   "电池", "USB 供电", false);

	y = 376;
	ui_section(content, y, "系统");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 96);
	r = ui_row(group, 0, 48, UI_ICON_INFO, color_hex(0x64D2FF),
		   "关于本机", NULL, true);
	lv_obj_add_event_cb(r.row, about_click_cb, LV_EVENT_CLICKED, NULL);
	ui_separator(group, 47, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 48, 48, UI_ICON_POWER, theme_red(),
		   "退出界面", NULL, false);
	lv_obj_set_style_text_color(r.title, theme_red(), 0);
	lv_obj_add_flag(r.row, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_event_cb(r.row, exit_click_cb, LV_EVENT_CLICKED, NULL);

	return scr;
}

static void format_size(char *buf, size_t len, unsigned long long size)
{
	if (size >= 1024ULL * 1024ULL)
		snprintf(buf, len, "%.1f MB",
			 (double)size / (1024.0 * 1024.0));
	else if (size >= 1024ULL)
		snprintf(buf, len, "%.1f KB", (double)size / 1024.0);
	else
		snprintf(buf, len, "%llu B", size);
}

typedef struct {
	char name[256];
	bool is_dir;
	unsigned long long size;
} file_entry_t;

static int file_entry_cmp(const void *a, const void *b)
{
	const file_entry_t *ea = a;
	const file_entry_t *eb = b;

	if (ea->is_dir != eb->is_dir)
		return ea->is_dir ? -1 : 1;
	return strcasecmp(ea->name, eb->name);
}

static lv_obj_t *files_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("文件", &content);
	lv_obj_t *head;
	lv_obj_t *sub;
	lv_obj_t *group;
	file_entry_t *entries;
	DIR *dir;
	struct dirent *de;
	int count = 0;
	int i;

	head = lv_label_create(content);
	lv_obj_set_pos(head, 36, 8);
	lv_obj_set_style_text_font(head, FONT_TITLE, 0);
	lv_obj_set_style_text_color(head, theme_text(), 0);
	lv_label_set_text(head, "SD 卡");

	dir = opendir(SD_PATH);
	if (!dir) {
		sub = lv_label_create(content);
		lv_obj_set_pos(sub, 36, 38);
		lv_obj_set_style_text_font(sub, FONT_ZH, 0);
		lv_obj_set_style_text_color(sub, theme_text2(), 0);
		lv_label_set_text(sub, "未挂载");
		ui_empty_state(content, UI_ICON_STORAGE,
			       color_hex(0xFF9F0A), "未检测到 SD 卡",
			       "插入 SD 卡后自动挂载");
		return scr;
	}

	entries = calloc(200, sizeof(*entries));
	if (!entries) {
		closedir(dir);
		ui_empty_state(content, UI_ICON_STORAGE,
			       color_hex(0xFF9F0A), "SD 卡读取失败",
			       "请重新插拔 SD 卡");
		return scr;
	}

	for (de = readdir(dir); de != NULL && count < 200; de = readdir(dir)) {
		char path[512];
		struct stat st;
		file_entry_t *e;

		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
			continue;

		e = &entries[count];
		snprintf(e->name, sizeof(e->name), "%s", de->d_name);
		snprintf(path, sizeof(path), SD_PATH "/%s", de->d_name);
		if (stat(path, &st) == 0) {
			e->is_dir = S_ISDIR(st.st_mode);
			e->size = (unsigned long long)st.st_size;
		}
		count++;
	}
	closedir(dir);
	qsort(entries, count, sizeof(*entries), file_entry_cmp);

	sub = lv_label_create(content);
	lv_obj_set_pos(sub, 36, 38);
	lv_obj_set_style_text_font(sub, FONT_ZH, 0);
	lv_obj_set_style_text_color(sub, theme_text2(), 0);
	lv_label_set_text_fmt(sub, SD_PATH " · %d 项", count);

	if (count == 0) {
		free(entries);
		ui_empty_state(content, UI_ICON_FOLDER,
			       color_hex(0x0A84FF), "SD 卡为空",
			       "拷贝文件到 SD 卡后刷新");
		return scr;
	}

	group = ui_group(content, 20, 66, SCREEN_W - 40, count * 57 - 1);

	for (i = 0; i < count; i++) {
		file_entry_t *e = &entries[i];
		char size_buf[32] = "";
		lv_obj_t *row;
		lv_obj_t *ic;
		lv_obj_t *name;
		lv_obj_t *size;

		if (i != 0)
			ui_separator(group, i * 57 - 1, 52,
				     SCREEN_W - 40 - 68);

		if (!e->is_dir)
			format_size(size_buf, sizeof(size_buf), e->size);

		row = lv_obj_create(group);
		lv_obj_set_pos(row, 0, i * 57);
		lv_obj_set_size(row, SCREEN_W - 40, 56);
		lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

		ic = lv_label_create(row);
		lv_obj_set_style_text_font(ic, FONT_ICON_20, 0);
		lv_obj_set_style_text_color(ic, e->is_dir ?
					    color_hex(0x0A84FF) : theme_text3(),
					    0);
		lv_label_set_text(ic, e->is_dir ? UI_ICON_FOLDER : UI_ICON_FILE);
		lv_obj_align(ic, LV_ALIGN_LEFT_MID, 16, 0);

		name = lv_label_create(row);
		lv_obj_set_width(name, 700);
		lv_obj_set_style_text_font(name, FONT_ZH, 0);
		lv_obj_set_style_text_color(name, theme_text(), 0);
		lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(name, e->name);
		lv_obj_align(name, LV_ALIGN_LEFT_MID, 52, 0);

		if (size_buf[0]) {
			size = lv_label_create(row);
			lv_obj_set_style_text_font(size, FONT_ZH, 0);
			lv_obj_set_style_text_color(size, theme_text2(), 0);
			lv_label_set_text(size, size_buf);
			lv_obj_align(size, LV_ALIGN_RIGHT_MID, -16, 0);
		}
	}

	free(entries);
	return scr;
}

typedef struct {
	lv_obj_t *time_label;
	lv_obj_t *date_label;
	lv_timer_t *timer;
} clock_ctx_t;

static void clock_update(lv_timer_t *timer)
{
	clock_ctx_t *ctx = lv_timer_get_user_data(timer);
	time_t now = time(NULL);
	struct tm tm;
	char buf[64];

	localtime_r(&now, &tm);
	strftime(buf, sizeof(buf), "%H:%M:%S", &tm);
	lv_label_set_text(ctx->time_label, buf);
	strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
	lv_label_set_text(ctx->date_label, buf);
}

static void clock_delete_cb(lv_event_t *e)
{
	clock_ctx_t *ctx = lv_event_get_user_data(e);

	lv_timer_delete(ctx->timer);
	free(ctx);
}

static lv_obj_t *clock_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("时钟", &content);
	lv_obj_t *card;
	clock_ctx_t *ctx = calloc(1, sizeof(*ctx));

	if (!ctx)
		return scr;

	card = ui_group(content, 212, 110, 600, 280);
	lv_obj_set_style_radius(card, 24, 0);

	ctx->time_label = lv_label_create(card);
	lv_obj_set_pos(ctx->time_label, 0, 44);
	lv_obj_set_width(ctx->time_label, 600);
	lv_obj_set_style_text_align(ctx->time_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->time_label, FONT_DISPLAY, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_label_set_text(ctx->time_label, "--:--:--");

	ctx->date_label = lv_label_create(card);
	lv_obj_set_pos(ctx->date_label, 0, 130);
	lv_obj_set_width(ctx->date_label, 600);
	lv_obj_set_style_text_align(ctx->date_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->date_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->date_label, theme_text2(), 0);
	lv_label_set_text(ctx->date_label, "----/--/--");

	lv_obj_t *tz = lv_label_create(card);
	lv_obj_set_pos(tz, 0, 180);
	lv_obj_set_width(tz, 600);
	lv_obj_set_style_text_align(tz, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(tz, FONT_ZH, 0);
	lv_obj_set_style_text_color(tz, theme_text3(), 0);
	lv_label_set_text(tz, "北京时间");

	ctx->timer = lv_timer_create(clock_update, 1000, ctx);
	lv_obj_add_event_cb(scr, clock_delete_cb, LV_EVENT_DELETE, ctx);
	clock_update(ctx->timer);

	return scr;
}

static lv_obj_t *calc_display;
static long long calc_acc;
static char calc_op;
static int calc_fresh = 1;
static char calc_buf[32];

static void calc_btn_cb(lv_event_t *e)
{
	const char *key = lv_event_get_user_data(e);
	long long v;

	if (!strcmp(key, "C")) {
		strcpy(calc_buf, "0");
		calc_acc = 0;
		calc_op = 0;
		calc_fresh = 1;
	} else if (!strcmp(key, "=")) {
		v = strtoll(calc_buf, NULL, 10);
		switch (calc_op) {
		case '+': calc_acc += v; break;
		case '-': calc_acc -= v; break;
		case '*': calc_acc *= v; break;
		case '/':
			if (v == 0) {
				strcpy(calc_buf, "Error");
				calc_acc = 0;
				calc_op = 0;
				calc_fresh = 1;
				goto out;
			}
			calc_acc /= v;
			break;
		default:
			calc_acc = v;
			break;
		}
		snprintf(calc_buf, sizeof(calc_buf), "%lld", calc_acc);
		calc_op = 0;
		calc_fresh = 1;
	} else if (key[0] == '+' || key[0] == '-' ||
		   key[0] == '*' || key[0] == '/') {
		calc_acc = strtoll(calc_buf, NULL, 10);
		calc_op = key[0];
		calc_fresh = 1;
	} else {
		if (calc_fresh) {
			snprintf(calc_buf, sizeof(calc_buf), "%s", key);
			calc_fresh = 0;
		} else if (strlen(calc_buf) < sizeof(calc_buf) - 2) {
			strcat(calc_buf, key);
		}
	}

out:
	lv_label_set_text(calc_display, calc_buf);
	lv_obj_set_style_text_color(calc_display,
				    strcmp(calc_buf, "Error") == 0 ?
				    theme_red() : theme_text(), 0);
}

static lv_obj_t *calc_create(void)
{
	static const char *keys[16] = {
		"7", "8", "9", "/",
		"4", "5", "6", "*",
		"1", "2", "3", "-",
		"0", "C", "+", "=",
	};
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("计算器", &content);
	lv_obj_t *display;
	int i;

	strcpy(calc_buf, "0");
	calc_acc = 0;
	calc_op = 0;
	calc_fresh = 1;

	display = ui_group(content, 20, 10, SCREEN_W - 40, 104);
	lv_obj_set_style_radius(display, 20, 0);
	calc_display = lv_label_create(display);
	lv_obj_set_width(calc_display, SCREEN_W - 40 - 48);
	lv_obj_set_style_text_align(calc_display, LV_TEXT_ALIGN_RIGHT, 0);
	lv_obj_set_style_text_font(calc_display, FONT_DISPLAY, 0);
	lv_obj_set_style_text_color(calc_display, theme_text(), 0);
	lv_label_set_long_mode(calc_display, LV_LABEL_LONG_MODE_DOTS);
	lv_obj_align(calc_display, LV_ALIGN_RIGHT_MID, -24, 0);
	lv_label_set_text(calc_display, "0");

	for (i = 0; i < 16; i++) {
		int col = i % 4;
		int row = i / 4;
		const char *key = keys[i];
		bool is_op = key[0] == '/' || key[0] == '*' ||
			     key[0] == '-' || key[0] == '+';
		bool is_eq = key[0] == '=';
		bool is_c = key[0] == 'C';
		lv_obj_t *btn = lv_button_create(content);
		lv_obj_t *label;
		lv_color_t text_color;

		lv_obj_set_pos(btn, 20 + col * 250, 130 + row * 84);
		lv_obj_set_size(btn, 234, 70);
		lv_obj_set_style_radius(btn, 16, 0);
		lv_obj_set_style_border_width(btn, 0, 0);
		lv_obj_set_style_shadow_width(btn, 0, 0);
		lv_obj_set_style_opa(btn, LV_OPA_70, LV_STATE_PRESSED);

		if (is_op || is_eq) {
			lv_obj_set_style_bg_color(btn, color_hex(0xFF9F0A), 0);
			text_color = color_hex(0xFFFFFF);
		} else if (is_c) {
			lv_obj_set_style_bg_color(btn, theme_key_func(), 0);
			text_color = color_hex(0x000000);
		} else {
			lv_obj_set_style_bg_color(btn, theme_surface2(), 0);
			text_color = theme_text();
		}

		lv_obj_add_event_cb(btn, calc_btn_cb, LV_EVENT_CLICKED,
				    (void *)key);

		label = lv_label_create(btn);
		lv_label_set_text(label, key);
		lv_obj_set_style_text_font(label, FONT_NUM, 0);
		lv_obj_set_style_text_color(label, text_color, 0);
		lv_obj_center(label);
	}

	return scr;
}

static lv_obj_t *about_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("关于", &content);
	struct utsname un;
	struct sysinfo si;
	struct statvfs vfs;
	char host[64] = "liulianpi";
	unsigned long long total_mb = 0, free_mb = 0, disk_mb = 0;
	lv_obj_t *hero;
	lv_obj_t *tile;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *group;
	lv_obj_t *footer;
	ui_row_t r;
	int y;

	if (uname(&un) != 0) {
		strcpy(un.release, "5.4.99");
		strcpy(un.sysname, "Linux");
	}
	if (sysinfo(&si) == 0) {
		total_mb = (unsigned long long)si.totalram * si.mem_unit /
			   (1024ULL * 1024ULL);
		free_mb = (unsigned long long)si.freeram * si.mem_unit /
			  (1024ULL * 1024ULL);
	}
	if (statvfs("/", &vfs) == 0)
		disk_mb = (unsigned long long)vfs.f_bavail * vfs.f_frsize /
			  (1024ULL * 1024ULL);
	(void)gethostname(host, sizeof(host) - 1);

	hero = lv_obj_create(content);
	lv_obj_set_size(hero, SCREEN_W, 160);
	lv_obj_set_style_bg_opa(hero, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(hero, 0, 0);
	lv_obj_set_style_pad_all(hero, 0, 0);
	lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 0);

	tile = lv_obj_create(hero);
	lv_obj_set_size(tile, 96, 96);
	lv_obj_set_style_radius(tile, 24, 0);
	lv_obj_set_style_bg_color(tile, color_hex(0x64D2FF), 0);
	lv_obj_set_style_bg_opa(tile, LV_OPA_20, 0);
	lv_obj_set_style_border_width(tile, 0, 0);
	lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(tile, LV_ALIGN_TOP_MID, 0, 0);

	icon = lv_label_create(tile);
	lv_obj_set_style_text_font(icon, FONT_ICON_44, 0);
	lv_obj_set_style_text_color(icon, color_hex(0x64D2FF), 0);
	lv_label_set_text(icon, UI_ICON_INFO);
	lv_obj_center(icon);

	label = lv_label_create(hero);
	lv_obj_set_style_text_font(label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "LiuLianPi 掌上显示器");
	lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 108);

	label = lv_label_create(hero);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "F1C100s / 1024 x 600");
	lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 136);

	y = 160;
	ui_section(content, y, "设备");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 4 * 52);
	r = ui_row(group, 0, 52, UI_ICON_DISPLAY, color_hex(0x0A84FF),
		   "屏幕", "1024 x 600", false);
	ui_separator(group, 51, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 52, 52, UI_ICON_TOUCH, color_hex(0x64D2FF),
		   "触摸", "GT911", false);
	ui_separator(group, 103, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 104, 52, UI_ICON_SERVER, color_hex(0xBF5AF2),
		   "内存", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用 / %llu MB",
			      free_mb, total_mb);
	ui_separator(group, 155, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 156, 52, UI_ICON_STORAGE, color_hex(0xFF9F0A),
		   "存储", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用", disk_mb);

	y = 400;
	ui_section(content, y, "系统");
	group = ui_group(content, 20, y + 24, SCREEN_W - 40, 3 * 52);
	r = ui_row(group, 0, 52, UI_ICON_LINUX, color_hex(0x30D158),
		   "内核", "", false);
	lv_label_set_text_fmt(r.value, "%s %s", un.sysname, un.release);
	ui_separator(group, 51, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 52, 52, UI_ICON_CUBE, color_hex(0x0A84FF),
		   "图形库", "LVGL 9.6.0", false);
	ui_separator(group, 103, 52, SCREEN_W - 40 - 68);
	r = ui_row(group, 104, 52, UI_ICON_HOME, color_hex(0x8E8E93),
		   "主机名", "", false);
	lv_label_set_text(r.value, host);

	footer = lv_label_create(content);
	lv_obj_set_style_text_font(footer, FONT_SMALL, 0);
	lv_obj_set_style_text_color(footer, theme_text3(), 0);
	lv_label_set_text(footer, "Made with LVGL 9.6.0");
	lv_obj_align(footer, LV_ALIGN_TOP_MID, 0, 592);

	return scr;
}

static lv_obj_t *placeholder_create(const char *title, const char *icon,
				    lv_color_t color)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen(title, &content);

	ui_empty_state(content, icon, color, "功能开发中", "敬请期待");

	return scr;
}

static lv_obj_t *music_create(void)
{
	return placeholder_create("音乐", UI_ICON_MUSIC, color_hex(0xFF375F));
}

static lv_obj_t *photos_create(void)
{
	return placeholder_create("照片", UI_ICON_PHOTO, color_hex(0xFFD60A));
}

static lv_obj_t *video_create(void)
{
	return placeholder_create("视频", UI_ICON_VIDEO, color_hex(0xBF5AF2));
}

static const app_t apps[] = {
	{ "设置", UI_ICON_SETTINGS, 0x636366, settings_create },
	{ "文件", UI_ICON_FOLDER, 0x0A84FF, files_create },
	{ "时钟", UI_ICON_CLOCK, 0xFF9F0A, clock_create },
	{ "计算器", UI_ICON_CALC, 0x30D158, calc_create },
	{ "关于", UI_ICON_INFO, 0x64D2FF, about_create },
	{ "音乐", UI_ICON_MUSIC, 0xFF375F, music_create },
	{ "照片", UI_ICON_PHOTO, 0xFFD60A, photos_create },
	{ "视频", UI_ICON_VIDEO, 0xBF5AF2, video_create },
};

static void app_click_cb(lv_event_t *e)
{
	const app_t *app = lv_event_get_user_data(e);

	app_open(app->create());
}

static void app_tile(lv_obj_t *parent, const app_t *app, int x, int y,
		     int size, int with_label, const lv_font_t *icon_font)
{
	lv_obj_t *box = lv_obj_create(parent);
	lv_obj_t *btn;
	lv_obj_t *icon;
	lv_obj_t *name;

	lv_obj_set_pos(box, x, y);
	lv_obj_set_size(box, size, with_label ? size + 28 : size);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);

	btn = lv_button_create(box);
	lv_obj_set_size(btn, size, size);
	lv_obj_set_style_radius(btn, size / 4, 0);
	lv_obj_set_style_bg_color(btn, color_hex(app->color), 0);
	lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(btn, 0, 0);
	lv_obj_set_style_shadow_width(btn, 0, 0);
	lv_obj_set_style_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
	lv_obj_add_event_cb(btn, app_click_cb, LV_EVENT_CLICKED,
			    (void *)app);

	icon = lv_label_create(btn);
	lv_label_set_text(icon, app->icon);
	lv_obj_set_style_text_font(icon, icon_font, 0);
	lv_obj_set_style_text_color(icon, color_hex(0xFFFFFF), 0);
	lv_obj_center(icon);

	if (!with_label)
		return;

	name = lv_label_create(box);
	lv_obj_set_pos(name, 0, size + 4);
	lv_obj_set_width(name, size);
	lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(name, FONT_ZH, 0);
	lv_obj_set_style_text_color(name, theme_text(), 0);
	lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
	lv_label_set_text(name, app->name);
}

static lv_obj_t *home_create(void)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *dock;
	lv_obj_t *indicator;
	unsigned int i;
	static const int dock_apps[] = { 0, 1, 2, 4 };
	const int margin = 80;
	const int icon = 104;
	const int gap = 149;
	const int y0 = 84;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_statusbar(scr);

	for (i = 0; i < sizeof(apps) / sizeof(apps[0]); i++) {
		int col = i % 4;
		int row = i / 4;

		app_tile(scr, &apps[i], margin + col * (icon + gap),
			 y0 + row * (icon + 28 + 40), icon, 1,
			 FONT_ICON_44);
	}

	dock = lv_obj_create(scr);
	lv_obj_set_pos(dock, 80, 450);
	lv_obj_set_size(dock, 864, 96);
	lv_obj_set_style_bg_color(dock, theme_surface(), 0);
	lv_obj_set_style_bg_opa(dock, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(dock, 28, 0);
	lv_obj_set_style_border_width(dock, 1, 0);
	lv_obj_set_style_border_color(dock, theme_separator(), 0);
	lv_obj_set_style_border_opa(dock, LV_OPA_50, 0);
	lv_obj_set_style_pad_all(dock, 0, 0);
	lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_EVENLY,
			      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_remove_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

	for (i = 0; i < sizeof(dock_apps) / sizeof(dock_apps[0]); i++)
		app_tile(dock, &apps[dock_apps[i]], 0, 0, 64, 0,
			 FONT_ICON_28);

	indicator = lv_obj_create(scr);
	lv_obj_set_pos(indicator, 442, 580);
	lv_obj_set_size(indicator, 140, 5);
	lv_obj_set_style_bg_color(indicator, theme_text2(), 0);
	lv_obj_set_style_bg_opa(indicator, LV_OPA_40, 0);
	lv_obj_set_style_radius(indicator, 3, 0);
	lv_obj_set_style_border_width(indicator, 0, 0);
	lv_obj_set_style_pad_all(indicator, 0, 0);
	lv_obj_remove_flag(indicator, LV_OBJ_FLAG_SCROLLABLE);

	return scr;
}

static void back_click_cb(lv_event_t *e)
{
	lv_obj_t *target;

	(void)e;

	if (nav_depth > 0) {
		target = nav_stack[--nav_depth];
	} else {
		target = home_create();
		if (!target)
			return;
		home_screen = target;
	}

	lv_screen_load_anim(target, LV_SCREEN_LOAD_ANIM_OVER_RIGHT,
			    180, 0, true);
}

/* ------------------------------------------------------------------ */
/* Main                                                               */
/* ------------------------------------------------------------------ */

int main(void)
{
	lv_display_t *disp = NULL;
	const char *backend = NULL;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	config_load();
	time_load();

	fbcon_set_bind(0);

	wait_for_path("/dev/dri/card0", 5000);
	wait_for_path("/dev/input/event0", 3000);

	lv_init();
	lv_tick_set_cb(tick_get_cb);

	/*
	 * Prefer DRM/KMS: dumb buffers + atomic page flip avoid fbdev tearing.
	 *
	 * Do not pre-open /dev/dri/card0 or call drmSetMaster() here: DRM
	 * master is per-fd, and DRM_IOCTL_MODE_ATOMIC requires the committing
	 * fd to be master. lv_linux_drm_set_file() opens its own fd; as the
	 * first primary client it automatically becomes master. Pre-opening
	 * another fd would make LVGL's fd a non-master and every atomic
	 * commit would fail with -EACCES.
	 */
	disp = lv_linux_drm_create();
	if (disp) {
		if (lv_linux_drm_set_file(disp, "/dev/dri/card0", -1) ==
		    LV_RESULT_OK) {
			backend = "drm";
		} else {
			fprintf(stderr,
				"handheld-ui: DRM init failed, falling back to fbdev\n");
			lv_display_delete(disp);
			disp = NULL;
		}
	}

	if (!disp) {
		wait_for_path("/dev/fb0", 3000);
		disp = lv_linux_fbdev_create();
		if (!disp) {
			fprintf(stderr, "handheld-ui: cannot create fbdev display\n");
			fbcon_set_bind(1);
			return 1;
		}

		lv_linux_fbdev_set_skip_unblank(disp, true);
		if (lv_linux_fbdev_set_file(disp, "/dev/fb0") != LV_RESULT_OK) {
			fprintf(stderr, "handheld-ui: cannot open /dev/fb0\n");
			fbcon_set_bind(1);
			return 1;
		}
		backend = "fbdev";
	}

	if (!lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0"))
		fprintf(stderr, "handheld-ui: cannot open /dev/input/event0\n");

	set_volume(volume);
	lv_timer_create(time_save_cb, 60000, NULL);

	home_screen = home_create();
	lv_screen_load(home_screen);

	printf("handheld-ui: %dx%d, %s, evdev /dev/input/event0\n",
	       lv_display_get_horizontal_resolution(disp),
	       lv_display_get_vertical_resolution(disp), backend);

	while (!quit) {
		lv_timer_handler();
		usleep(5000);
	}

	time_save();
	fbcon_set_bind(1);
	return 0;
}
