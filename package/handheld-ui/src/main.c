/*
 * LiuLianPi handheld UI
 *
 * HyperOS 4 inspired "soft light glass" UI.
 * LVGL 9.6, Linux DRM/KMS (/dev/dri/card0) with fbdev fallback,
 * GT911 evdev (/dev/input/event0).
 */

#include <lvgl/lvgl.h>

#include "ui_icons.h"
#include "ui_images.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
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
#define STATUS_H 40
#define CONTENT_Y 112
#define CONTENT_H (SCREEN_H - CONTENT_Y)

#ifndef SD_PATH
#define SD_PATH "/mnt/sd"
#endif

#define FONT_SMALL    (&ui_font_mi_16)
#define FONT_ZH       (&ui_font_mi_18)
#define FONT_APP      (&ui_font_mi_24)
#define FONT_TITLE    (&ui_font_mi_24)
#define FONT_KEY      (&ui_font_mi_28)
#define FONT_NUM      (&ui_font_mi_48)
#define FONT_ICON     (&ui_font_icon_22)
#define FONT_ICON_BIG (&ui_font_icon_44)

LV_FONT_DECLARE(ui_font_mi_16);
LV_FONT_DECLARE(ui_font_mi_18);
LV_FONT_DECLARE(ui_font_mi_24);
LV_FONT_DECLARE(ui_font_mi_28);
LV_FONT_DECLARE(ui_font_mi_48);
LV_FONT_DECLARE(ui_font_icon_22);
LV_FONT_DECLARE(ui_font_icon_44);

#define CARD_RADIUS 24

typedef struct app app_t;
struct app {
	const char *name;
	const lv_image_dsc_t *icon150;
	lv_obj_t *(*create)(void);
};

static int dark_theme = 1;
static int volume = 40;
static bool debug_log_master;
static bool debug_log_lvgl = true;
static volatile sig_atomic_t quit;

typedef struct {
	const char *key;
	const char *label;
	const char *caption;
	bool *enabled;
} debug_log_cat_t;

static debug_log_cat_t debug_log_cats[] = {
	{ "lvgl", "LVGL 调试日志", "FPS / CPU / render / flush",
	  &debug_log_lvgl },
};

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
	return color_hex(dark_theme ? 0x0A0C12 : 0xEEF2FA);
}

static lv_color_t theme_text(void)
{
	return color_hex(dark_theme ? 0xFFFFFF : 0x171A21);
}

static lv_color_t theme_text2(void)
{
	return color_hex(dark_theme ? 0xA9AEBC : 0x646A78);
}

static lv_color_t theme_text3(void)
{
	return color_hex(dark_theme ? 0x717787 : 0x8D93A2);
}

static lv_color_t theme_accent(void)
{
	return color_hex(dark_theme ? 0x3D8BFF : 0x2F6BFF);
}

static lv_color_t theme_orange(void)
{
	return color_hex(0xFF6A00);
}

static lv_color_t theme_green(void)
{
	return color_hex(0x00C48C);
}

static lv_color_t theme_red(void)
{
	return color_hex(0xFF5C5C);
}

static lv_color_t theme_glass_top(void)
{
	return color_hex(dark_theme ? 0x232733 : 0xFFFFFF);
}

static lv_color_t theme_glass_bottom(void)
{
	return color_hex(dark_theme ? 0x171A22 : 0xF3F6FD);
}

static lv_color_t theme_glass_border(void)
{
	return color_hex(dark_theme ? 0x3A4050 : 0xD6DDEA);
}

static lv_color_t theme_pressed(void)
{
	return color_hex(dark_theme ? 0x2E3442 : 0xE7ECF7);
}

static const lv_image_dsc_t *theme_home_wallpaper(void)
{
	return dark_theme ? &wallpaper_home_dark : &wallpaper_home_light;
}

static const lv_image_dsc_t *theme_app_wallpaper(void)
{
	return dark_theme ? &wallpaper_app_dark : &wallpaper_app_light;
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
		else if (sscanf(line, "log_master=%d", &v) == 1)
			debug_log_master = v ? 1 : 0;
		else if (sscanf(line, "log_lvgl=%d", &v) == 1)
			debug_log_lvgl = v ? 1 : 0;
	}
	fclose(f);
}

static void config_save(void)
{
	FILE *f = fopen("/root/.handheld-ui.conf", "w");

	if (!f)
		return;
	fprintf(f, "theme=%d\nvolume=%d\nlog_master=%d\nlog_lvgl=%d\n",
		dark_theme, volume, debug_log_master ? 1 : 0,
		debug_log_lvgl ? 1 : 0);
	fclose(f);
}

static void debug_log_apply(void)
{
#if LV_USE_SYSMON && LV_USE_PERF_MONITOR
	lv_display_t *disp = lv_display_get_default();

	if (!disp)
		return;
	if (debug_log_master && debug_log_lvgl)
		lv_sysmon_performance_resume(disp);
	else
		lv_sysmon_performance_pause(disp);
#endif
}

#if LV_USE_LOG
static void handheld_lv_log_cb(lv_log_level_t level, const char *buf)
{
	if (level == LV_LOG_LEVEL_USER &&
	    !(debug_log_master && debug_log_lvgl))
		return;

	fputs(buf, stdout);
	fflush(stdout);
}
#endif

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
/* WiFi status                                                        */
/* ------------------------------------------------------------------ */

static void trim_line(char *s)
{
	size_t n = strlen(s);

	while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' ||
			 s[n - 1] == ' ' || s[n - 1] == '\t'))
		s[--n] = '\0';
}

static bool read_first_line(const char *path, char *buf, size_t len)
{
	FILE *f = fopen(path, "r");

	if (!f)
		return false;
	if (!fgets(buf, len, f)) {
		fclose(f);
		return false;
	}
	fclose(f);
	trim_line(buf);
	return buf[0] != '\0';
}

static bool wifi_iface_present(void)
{
	return access("/sys/class/net/wlan0", F_OK) == 0;
}

static bool wifi_link_up(void)
{
	char buf[32];

	if (read_first_line("/sys/class/net/wlan0/carrier", buf, sizeof(buf)))
		return buf[0] == '1';
	if (read_first_line("/sys/class/net/wlan0/operstate", buf, sizeof(buf)))
		return strcmp(buf, "up") == 0;
	return false;
}

static bool wifi_status_text(char *buf, size_t len)
{
	FILE *f;
	char line[160];
	char ssid[64] = "";
	char signal[32] = "";
	char ip[32] = "";
	struct ifaddrs *ifa;
	struct ifaddrs *p;

	f = popen("/usr/sbin/iw dev wlan0 link 2>/dev/null", "r");
	if (!f)
		return false;

	while (fgets(line, sizeof(line), f)) {
		char *v = line;

		while (*v == ' ' || *v == '\t')
			v++;
		if (!strncmp(v, "SSID:", 5)) {
			v += 5;
			while (*v == ' ' || *v == '\t')
				v++;
			snprintf(ssid, sizeof(ssid), "%s", v);
			trim_line(ssid);
		} else if ((v = strstr(v, "signal:")) != NULL) {
			v += 7;
			while (*v == ' ' || *v == '\t')
				v++;
			snprintf(signal, sizeof(signal), "%s", v);
			trim_line(signal);
		}
	}
	pclose(f);

	if (!ssid[0])
		return false;

	if (getifaddrs(&ifa) == 0) {
		for (p = ifa; p; p = p->ifa_next) {
			struct sockaddr_in *sin;

			if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET)
				continue;
			if (strcmp(p->ifa_name, "wlan0"))
				continue;
			sin = (struct sockaddr_in *)p->ifa_addr;
			inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip));
			break;
		}
		freeifaddrs(ifa);
	}

	if (ip[0])
		snprintf(buf, len, "%s · %s", ssid,
			 signal[0] ? signal : ip);
	else
		snprintf(buf, len, "%s · 等待 IP", ssid);

	return true;
}

/* ------------------------------------------------------------------ */
/* Status bar                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
	lv_obj_t *time_label;
	lv_obj_t *sd_icon;
	lv_obj_t *wifi_icon;
	lv_timer_t *timer;
} status_ctx_t;

static lv_obj_t *status_icon(lv_obj_t *parent, const char *icon,
			     lv_color_t color)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_style_text_font(label, FONT_ICON, 0);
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
	lv_obj_set_style_text_color(ctx->wifi_icon,
				    wifi_link_up() ? theme_accent() :
						     theme_text2(), 0);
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
	lv_obj_set_size(bar, SCREEN_W, STATUS_H);
	lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(bar, 0, 0);
	lv_obj_set_style_pad_left(bar, 24, 0);
	lv_obj_set_style_pad_right(bar, 24, 0);
	lv_obj_set_style_pad_top(bar, 0, 0);
	lv_obj_set_style_pad_bottom(bar, 0, 0);
	lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

	ctx->time_label = lv_label_create(bar);
	lv_obj_set_style_text_font(ctx->time_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_obj_align(ctx->time_label, LV_ALIGN_LEFT_MID, 0, 0);
	lv_label_set_text(ctx->time_label, "--:--");

	right = lv_obj_create(bar);
	lv_obj_set_size(right, LV_SIZE_CONTENT, STATUS_H);
	lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(right, 0, 0);
	lv_obj_set_style_pad_all(right, 0, 0);
	lv_obj_set_style_pad_column(right, 16, 0);
	lv_obj_set_flex_flow(right, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(right, LV_FLEX_ALIGN_END,
			      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
	lv_obj_remove_flag(right, LV_OBJ_FLAG_SCROLLABLE);

	ctx->sd_icon = status_icon(right, UI_ICON_SD, theme_text2());
	ctx->wifi_icon = status_icon(right, UI_ICON_WIFI, theme_text2());
	status_icon(right, UI_ICON_USB, theme_text2());
	status_icon(right, UI_ICON_BATTERY, theme_text2());

	ctx->timer = lv_timer_create(status_timer_cb, 1000, ctx);
	lv_obj_add_event_cb(scr, status_delete_cb, LV_EVENT_DELETE, ctx);
	status_timer_cb(ctx->timer);
}

/* ------------------------------------------------------------------ */
/* UI helpers                                                         */
/* ------------------------------------------------------------------ */

static void back_click_cb(lv_event_t *e);
static lv_obj_t *home_create(void);
static lv_obj_t *settings_create(void);
static lv_obj_t *about_create(void);
static lv_obj_t *logs_create(void);

static lv_obj_t *ui_bg_image(lv_obj_t *parent, const lv_image_dsc_t *src)
{
	lv_obj_t *img = lv_image_create(parent);

	lv_image_set_src(img, src);
	lv_obj_set_pos(img, 0, 0);
	lv_obj_set_size(img, SCREEN_W, SCREEN_H);
	lv_obj_remove_flag(img, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);

	return img;
}

static lv_obj_t *ui_glass_card(lv_obj_t *parent, int x, int y, int w, int h,
			       int radius)
{
	lv_obj_t *card = lv_obj_create(parent);

	lv_obj_set_pos(card, x, y);
	lv_obj_set_size(card, w, h);
	lv_obj_set_style_bg_color(card, theme_glass_top(), 0);
	lv_obj_set_style_bg_grad_color(card, theme_glass_bottom(), 0);
	lv_obj_set_style_bg_grad_dir(card, LV_GRAD_DIR_VER, 0);
	lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(card, radius, 0);
	lv_obj_set_style_border_width(card, 1, 0);
	lv_obj_set_style_border_color(card, theme_glass_border(), 0);
	lv_obj_set_style_border_opa(card, dark_theme ? LV_OPA_60 : LV_OPA_80,
				    0);
	lv_obj_set_style_shadow_width(card, 0, 0);
	lv_obj_set_style_pad_all(card, 0, 0);
	lv_obj_set_style_clip_corner(card, true, 0);
	lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

	return card;
}

static lv_obj_t *ui_section(lv_obj_t *parent, int y, const char *title)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_pos(label, 40, y);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, title);

	return label;
}

static void ui_separator(lv_obj_t *parent, int y, int x, int w)
{
	lv_obj_t *line = lv_obj_create(parent);

	lv_obj_set_pos(line, x, y);
	lv_obj_set_size(line, w, 1);
	lv_obj_set_style_bg_color(line, theme_glass_border(), 0);
	lv_obj_set_style_bg_opa(line, LV_OPA_40, 0);
	lv_obj_set_style_border_width(line, 0, 0);
	lv_obj_set_style_radius(line, 0, 0);
	lv_obj_set_style_pad_all(line, 0, 0);
	lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);
}

static lv_obj_t *ui_icon_tile(lv_obj_t *parent, const char *icon,
			      lv_color_t color, int size)
{
	lv_obj_t *tile = lv_obj_create(parent);
	lv_obj_t *label;

	lv_obj_set_size(tile, size, size);
	lv_obj_set_style_radius(tile, size * 32 / 100, 0);
	lv_obj_set_style_bg_color(tile, color, 0);
	lv_obj_set_style_bg_grad_color(tile, lv_color_darken(color, 22), 0);
	lv_obj_set_style_bg_grad_dir(tile, LV_GRAD_DIR_VER, 0);
	lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(tile, 1, 0);
	lv_obj_set_style_border_color(tile, color_hex(0xFFFFFF), 0);
	lv_obj_set_style_border_opa(tile, LV_OPA_30, 0);
	lv_obj_set_style_pad_all(tile, 0, 0);
	lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

	label = lv_label_create(tile);
	lv_obj_set_style_text_font(label, FONT_ICON, 0);
	lv_obj_set_style_text_color(label, color_hex(0xFFFFFF), 0);
	lv_label_set_text(label, icon);
	lv_obj_center(label);

	return tile;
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
	lv_obj_t *tile;

	r.row = lv_obj_create(group);
	lv_obj_set_pos(r.row, 0, y);
	lv_obj_set_size(r.row, 976, h);
	lv_obj_set_style_bg_opa(r.row, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(r.row, 0, 0);
	lv_obj_set_style_pad_all(r.row, 0, 0);
	lv_obj_set_style_bg_color(r.row, theme_pressed(), LV_STATE_PRESSED);
	lv_obj_set_style_bg_opa(r.row, LV_OPA_20, LV_STATE_PRESSED);
	lv_obj_remove_flag(r.row, LV_OBJ_FLAG_SCROLLABLE);

	if (chevron)
		lv_obj_add_flag(r.row, LV_OBJ_FLAG_CLICKABLE);

	if (icon) {
		tile = ui_icon_tile(r.row, icon, icon_color, 32);
		lv_obj_align(tile, LV_ALIGN_LEFT_MID, 16, 0);
	}

	r.title = lv_label_create(r.row);
	lv_obj_set_style_text_font(r.title, FONT_ZH, 0);
	lv_obj_set_style_text_color(r.title, theme_text(), 0);
	lv_label_set_text(r.title, title);
	lv_obj_align(r.title, LV_ALIGN_LEFT_MID, icon ? 60 : 20, 0);

	if (value) {
		r.value = lv_label_create(r.row);
		lv_obj_set_style_text_font(r.value, FONT_ZH, 0);
		lv_obj_set_style_text_color(r.value, theme_text2(), 0);
		lv_obj_set_width(r.value, 500);
		lv_obj_set_style_text_align(r.value, LV_TEXT_ALIGN_RIGHT, 0);
		lv_label_set_long_mode(r.value, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(r.value, value);
		lv_obj_align(r.value, LV_ALIGN_RIGHT_MID,
			     chevron ? -44 : -16, 0);
	}

	if (chevron) {
		lv_obj_t *ch = lv_label_create(r.row);

		lv_obj_set_style_text_font(ch, FONT_ICON, 0);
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
	lv_obj_set_style_radius(tile, 28, 0);
	lv_obj_set_style_bg_color(tile, color, 0);
	lv_obj_set_style_bg_opa(tile, LV_OPA_20, 0);
	lv_obj_set_style_border_width(tile, 0, 0);
	lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(tile, LV_ALIGN_TOP_MID, 0, 0);

	icon_label = lv_label_create(tile);
	lv_obj_set_style_text_font(icon_label, FONT_ICON_BIG, 0);
	lv_obj_set_style_text_color(icon_label, color, 0);
	lv_label_set_text(icon_label, icon);
	lv_obj_center(icon_label);

	t = lv_label_create(box);
	lv_obj_set_style_text_font(t, FONT_TITLE, 0);
	lv_obj_set_style_text_color(t, theme_text(), 0);
	lv_label_set_text(t, title);
	lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 112);

	c = lv_label_create(box);
	lv_obj_set_style_text_font(c, FONT_SMALL, 0);
	lv_obj_set_style_text_color(c, theme_text2(), 0);
	lv_label_set_text(c, caption);
	lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 150);
}

static void ui_empty_state_image(lv_obj_t *parent, const lv_image_dsc_t *src,
				 const char *title, const char *caption)
{
	lv_obj_t *box = lv_obj_create(parent);
	lv_obj_t *img;
	lv_obj_t *t;
	lv_obj_t *c;

	lv_obj_set_size(box, 420, 320);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_align(box, LV_ALIGN_CENTER, 0, -20);

	img = lv_image_create(box);
	lv_image_set_src(img, src);
	lv_obj_set_size(img, 150, 150);
	lv_obj_align(img, LV_ALIGN_TOP_MID, 0, 0);

	t = lv_label_create(box);
	lv_obj_set_style_text_font(t, FONT_TITLE, 0);
	lv_obj_set_style_text_color(t, theme_text(), 0);
	lv_label_set_text(t, title);
	lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 170);

	c = lv_label_create(box);
	lv_obj_set_style_text_font(c, FONT_SMALL, 0);
	lv_obj_set_style_text_color(c, theme_text2(), 0);
	lv_label_set_text(c, caption);
	lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 212);
}

static void ui_chip(lv_obj_t *parent, int x, int y, int w, const char *text,
		    bool active)
{
	lv_obj_t *chip = lv_obj_create(parent);
	lv_obj_t *label;

	lv_obj_set_pos(chip, x, y);
	lv_obj_set_size(chip, w, 36);
	lv_obj_set_style_radius(chip, 18, 0);
	lv_obj_set_style_bg_color(chip, active ? theme_accent() :
				  theme_glass_top(), 0);
	lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(chip, 1, 0);
	lv_obj_set_style_border_color(chip, active ? theme_accent() :
				      theme_glass_border(), 0);
	lv_obj_set_style_border_opa(chip, LV_OPA_60, 0);
	lv_obj_set_style_pad_all(chip, 0, 0);
	lv_obj_remove_flag(chip, LV_OBJ_FLAG_SCROLLABLE);

	label = lv_label_create(chip);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, active ? color_hex(0xFFFFFF) :
				    theme_text2(), 0);
	lv_label_set_text(label, text);
	lv_obj_center(label);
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
/* App navigation                                                     */
/* ------------------------------------------------------------------ */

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

	lv_screen_load_anim(scr, LV_SCREEN_LOAD_ANIM_OVER_LEFT, 200, 0,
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

static void settings_click_cb(lv_event_t *e)
{
	(void)e;
	app_open(settings_create());
}

static void debug_log_click_cb(lv_event_t *e)
{
	(void)e;
	app_open(logs_create());
}

/* ------------------------------------------------------------------ */
/* Standard screen                                                    */
/* ------------------------------------------------------------------ */

static lv_obj_t *ui_std_screen(const char *title, lv_obj_t **content_out)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *back;
	lv_obj_t *back_label;
	lv_obj_t *title_label;
	lv_obj_t *content;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_bg_image(scr, theme_app_wallpaper());
	ui_statusbar(scr);

	back = lv_button_create(scr);
	lv_obj_set_pos(back, 24, 50);
	lv_obj_set_size(back, 40, 40);
	lv_obj_set_style_radius(back, 20, 0);
	lv_obj_set_style_bg_color(back, theme_glass_top(), 0);
	lv_obj_set_style_bg_opa(back, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(back, 1, 0);
	lv_obj_set_style_border_color(back, theme_glass_border(), 0);
	lv_obj_set_style_border_opa(back, LV_OPA_60, 0);
	lv_obj_set_style_shadow_width(back, 0, 0);
	lv_obj_add_event_cb(back, back_click_cb, LV_EVENT_CLICKED, NULL);

	back_label = lv_label_create(back);
	lv_label_set_text(back_label, UI_ICON_BACK);
	lv_obj_set_style_text_font(back_label, FONT_ICON, 0);
	lv_obj_set_style_text_color(back_label, theme_text(), 0);
	lv_obj_center(back_label);

	title_label = lv_label_create(scr);
	lv_obj_set_pos(title_label, 80, 56);
	lv_obj_set_style_text_font(title_label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(title_label, theme_text(), 0);
	lv_label_set_text(title_label, title);

	content = lv_obj_create(scr);
	lv_obj_set_pos(content, 0, CONTENT_Y);
	lv_obj_set_size(content, SCREEN_W, CONTENT_H);
	lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(content, 0, 0);
	lv_obj_set_style_pad_all(content, 0, 0);
	lv_obj_set_scroll_dir(content, LV_DIR_VER);
	lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_AUTO);

	lv_obj_t *gesture = lv_obj_create(scr);
	lv_obj_set_pos(gesture, 462, 590);
	lv_obj_set_size(gesture, 100, 4);
	lv_obj_set_style_bg_color(gesture, theme_text(), 0);
	lv_obj_set_style_bg_opa(gesture, dark_theme ? LV_OPA_30 : LV_OPA_20, 0);
	lv_obj_set_style_radius(gesture, 2, 0);
	lv_obj_set_style_border_width(gesture, 0, 0);
	lv_obj_set_style_pad_all(gesture, 0, 0);
	lv_obj_remove_flag(gesture, LV_OBJ_FLAG_SCROLLABLE);

	if (content_out)
		*content_out = content;

	return scr;
}

/* ------------------------------------------------------------------ */
/* Debug logs                                                         */
/* ------------------------------------------------------------------ */

static void debug_log_master_cb(lv_event_t *e)
{
	lv_obj_t *sw = lv_event_get_target(e);

	debug_log_master = lv_obj_has_state(sw, LV_STATE_CHECKED);
	config_save();
	debug_log_apply();
}

static void debug_log_cat_cb(lv_event_t *e)
{
	debug_log_cat_t *cat = lv_event_get_user_data(e);
	lv_obj_t *sw = lv_event_get_target(e);

	*cat->enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
	config_save();
	debug_log_apply();
}

static lv_obj_t *logs_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("调试日志", &content);
	lv_obj_t *card;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *sw;
	lv_obj_t *group;
	lv_obj_t *row;
	unsigned int i;
	int count = (int)(sizeof(debug_log_cats) / sizeof(debug_log_cats[0]));
	int y;

	card = ui_glass_card(content, 24, 8, 976, 96, CARD_RADIUS);
	ui_icon_tile(card, UI_ICON_TERMINAL, color_hex(0x8E93A3), 32);
	icon = lv_obj_get_child(card, -1);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

	label = lv_label_create(card);
	lv_obj_set_pos(label, 64, 14);
	lv_obj_set_style_text_font(label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "调试日志总开关");

	label = lv_label_create(card);
	lv_obj_set_pos(label, 64, 48);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "关闭后所有调试分类静默");

	sw = lv_switch_create(card);
	lv_obj_set_size(sw, 52, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(sw, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, theme_accent(),
				  LV_PART_INDICATOR | LV_STATE_CHECKED);
	if (debug_log_master)
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, debug_log_master_cb, LV_EVENT_VALUE_CHANGED,
			    NULL);

	y = 120;
	ui_section(content, y, "调试分类");
	group = ui_glass_card(content, 24, y + 24, 976, count * 56,
			      CARD_RADIUS);

	for (i = 0; i < (unsigned int)count; i++) {
		debug_log_cat_t *cat = &debug_log_cats[i];

		row = lv_obj_create(group);
		lv_obj_set_pos(row, 0, i * 56);
		lv_obj_set_size(row, 976, 56);
		lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

		ui_icon_tile(row, UI_ICON_TERMINAL, color_hex(0x4A9EFF), 32);
		icon = lv_obj_get_child(row, -1);
		lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

		label = lv_label_create(row);
		lv_obj_set_pos(label, 60, 10);
		lv_obj_set_style_text_font(label, FONT_ZH, 0);
		lv_obj_set_style_text_color(label, theme_text(), 0);
		lv_label_set_text(label, cat->label);

		label = lv_label_create(row);
		lv_obj_set_pos(label, 60, 32);
		lv_obj_set_style_text_font(label, FONT_SMALL, 0);
		lv_obj_set_style_text_color(label, theme_text2(), 0);
		lv_label_set_text(label, cat->caption);

		sw = lv_switch_create(row);
		lv_obj_set_size(sw, 52, 30);
		lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
		lv_obj_set_style_bg_color(sw, theme_glass_bottom(), LV_PART_MAIN);
		lv_obj_set_style_bg_color(sw, theme_accent(),
					  LV_PART_INDICATOR | LV_STATE_CHECKED);
		if (*cat->enabled)
			lv_obj_add_state(sw, LV_STATE_CHECKED);
		lv_obj_add_event_cb(sw, debug_log_cat_cb,
				    LV_EVENT_VALUE_CHANGED, cat);

		if (i + 1 < (unsigned int)count)
			ui_separator(group, (i + 1) * 56 - 1, 60, 900);
	}

	label = lv_label_create(content);
	lv_obj_set_pos(label, 40, y + 24 + count * 56 + 16);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "后续调试分类会加入此页。");

	label = lv_label_create(content);
	lv_obj_set_pos(label, 40, y + 24 + count * 56 + 38);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "不控制系统内核 printk 日志。");

	return scr;
}

/* ------------------------------------------------------------------ */
/* Settings                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
	lv_obj_t *value;
	lv_timer_t *timer;
} settings_wifi_ctx_t;

static void settings_wifi_update(lv_timer_t *timer)
{
	settings_wifi_ctx_t *ctx = lv_timer_get_user_data(timer);
	char buf[96];

	if (!ctx || !ctx->value)
		return;

	if (!wifi_iface_present()) {
		lv_label_set_text(ctx->value, "未检测到");
		lv_obj_set_style_text_color(ctx->value, theme_text3(), 0);
	} else if (!wifi_link_up()) {
		lv_label_set_text(ctx->value, "未连接");
		lv_obj_set_style_text_color(ctx->value, theme_text2(), 0);
	} else if (wifi_status_text(buf, sizeof(buf))) {
		lv_label_set_text(ctx->value, buf);
		lv_obj_set_style_text_color(ctx->value, theme_accent(), 0);
	} else {
		lv_label_set_text(ctx->value, "等待 IP");
		lv_obj_set_style_text_color(ctx->value, theme_text2(), 0);
	}
}

static void settings_wifi_delete_cb(lv_event_t *e)
{
	settings_wifi_ctx_t *ctx = lv_event_get_user_data(e);

	if (ctx->timer)
		lv_timer_delete(ctx->timer);
	free(ctx);
}

static lv_obj_t *settings_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("设置", &content);
	lv_obj_t *card;
	lv_obj_t *group;
	lv_obj_t *sw;
	lv_obj_t *slider;
	lv_obj_t *vol_label;
	lv_obj_t *icon;
	lv_obj_t *title;
	lv_obj_t *row;
	lv_obj_t *device;
	settings_wifi_ctx_t *wifi_ctx;
	ui_row_t r;
	int y;

	lv_obj_add_event_cb(scr, theme_timer_delete_cb, LV_EVENT_DELETE, NULL);

	/* device card */
	card = ui_glass_card(content, 24, 8, 976, 96, CARD_RADIUS);
	lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_event_cb(card, about_click_cb, LV_EVENT_CLICKED, NULL);

	device = lv_image_create(card);
	lv_image_set_src(device, &img_device_80);
	lv_obj_set_pos(device, 20, 8);
	lv_obj_set_size(device, 80, 80);

	title = lv_label_create(card);
	lv_obj_set_pos(title, 116, 10);
	lv_obj_set_style_text_font(title, FONT_TITLE, 0);
	lv_obj_set_style_text_color(title, theme_text(), 0);
	lv_label_set_text(title, "LiuLianPi 掌上终端");

	title = lv_label_create(card);
	lv_obj_set_pos(title, 116, 46);
	lv_obj_set_style_text_font(title, FONT_SMALL, 0);
	lv_obj_set_style_text_color(title, theme_text2(), 0);
	lv_label_set_text(title, "F1C100s · 1024 × 600");

	title = lv_label_create(card);
	lv_obj_set_pos(title, 116, 68);
	lv_obj_set_style_text_font(title, FONT_SMALL, 0);
	lv_obj_set_style_text_color(title, theme_text3(), 0);
	lv_label_set_text(title, "LiuLianPi UI 1.0");

	icon = lv_label_create(card);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text3(), 0);
	lv_label_set_text(icon, UI_ICON_CHEVRON);
	lv_obj_align(icon, LV_ALIGN_RIGHT_MID, -16, 0);

	/* network */
	y = 120;
	ui_section(content, y, "网络与连接");
	group = ui_glass_card(content, 24, y + 24, 976, 112, CARD_RADIUS);
	r = ui_row(group, 0, 56, UI_ICON_WIFI, color_hex(0x4A9EFF),
		   "WiFi", "未连接", false);
	wifi_ctx = calloc(1, sizeof(*wifi_ctx));
	if (wifi_ctx) {
		wifi_ctx->value = r.value;
		wifi_ctx->timer = lv_timer_create(settings_wifi_update, 3000,
						  wifi_ctx);
		if (wifi_ctx->timer) {
			lv_obj_add_event_cb(scr, settings_wifi_delete_cb,
					    LV_EVENT_DELETE, wifi_ctx);
			settings_wifi_update(wifi_ctx->timer);
		} else {
			free(wifi_ctx);
		}
	}
	ui_separator(group, 55, 60, 900);
	r = ui_row(group, 56, 56, UI_ICON_USB, color_hex(0x00C48C),
		   "USB", "外部供电", false);

	/* display */
	y = 272;
	ui_section(content, y, "显示与亮度");
	group = ui_glass_card(content, 24, y + 24, 976, 112, CARD_RADIUS);
	r = ui_row(group, 0, 56, UI_ICON_MOON, color_hex(0x8B7CFF),
		   "深色模式", NULL, false);
	sw = lv_switch_create(r.row);
	lv_obj_set_size(sw, 52, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(sw, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, theme_accent(),
				  LV_PART_INDICATOR | LV_STATE_CHECKED);
	if (dark_theme)
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, theme_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);
	ui_separator(group, 55, 60, 900);
	r = ui_row(group, 56, 56, UI_ICON_SUN, color_hex(0xFF9F0A),
		   "亮度", "未接入", false);

	/* sound */
	y = 424;
	ui_section(content, y, "声音与振动");
	group = ui_glass_card(content, 24, y + 24, 976, 84, CARD_RADIUS);
	row = lv_obj_create(group);
	lv_obj_set_pos(row, 0, 0);
	lv_obj_set_size(row, 976, 84);
	lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(row, 0, 0);
	lv_obj_set_style_pad_all(row, 0, 0);
	lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

	ui_icon_tile(row, UI_ICON_VOLUME, color_hex(0xFF5C8A), 32);
	icon = lv_obj_get_child(row, -1);
	lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 16, 10);

	title = lv_label_create(row);
	lv_obj_set_pos(title, 60, 12);
	lv_obj_set_style_text_font(title, FONT_ZH, 0);
	lv_obj_set_style_text_color(title, theme_text(), 0);
	lv_label_set_text(title, "音量");

	vol_label = lv_label_create(row);
	lv_obj_set_style_text_font(vol_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(vol_label, theme_text2(), 0);
	lv_label_set_text_fmt(vol_label, "%d", volume);
	lv_obj_align(vol_label, LV_ALIGN_RIGHT_MID, -16, -14);

	slider = lv_slider_create(row);
	lv_obj_set_pos(slider, 60, 48);
	lv_obj_set_size(slider, 880, 20);
	lv_slider_set_range(slider, 0, 63);
	lv_slider_set_value(slider, volume, LV_ANIM_OFF);
	lv_obj_set_style_bg_color(slider, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(slider, theme_accent(), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(slider, color_hex(0xFFFFFF), LV_PART_KNOB);
	lv_obj_set_style_border_width(slider, 1, LV_PART_KNOB);
	lv_obj_set_style_border_color(slider, theme_glass_border(),
				      LV_PART_KNOB);
	lv_obj_set_style_border_opa(slider, LV_OPA_60, LV_PART_KNOB);
	lv_obj_add_event_cb(slider, volume_cb, LV_EVENT_VALUE_CHANGED,
			    vol_label);

	/* system */
	y = 548;
	ui_section(content, y, "系统");
	group = ui_glass_card(content, 24, y + 24, 976, 168, CARD_RADIUS);
	r = ui_row(group, 0, 56, UI_ICON_INFO, color_hex(0x4CD6E8),
		   "关于本机", NULL, true);
	lv_obj_add_event_cb(r.row, about_click_cb, LV_EVENT_CLICKED, NULL);
	ui_separator(group, 55, 60, 900);
	r = ui_row(group, 56, 56, UI_ICON_MEMORY, color_hex(0x8E93A3),
		   "系统版本", "LVGL 9.6.0", false);
	ui_separator(group, 111, 60, 900);
	r = ui_row(group, 112, 56, UI_ICON_TERMINAL, color_hex(0x00C48C),
		   "调试日志", NULL, true);
	lv_obj_add_event_cb(r.row, debug_log_click_cb, LV_EVENT_CLICKED, NULL);

	return scr;
}

/* ------------------------------------------------------------------ */
/* Files                                                              */
/* ------------------------------------------------------------------ */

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

static lv_obj_t *files_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("文件", &content);
	lv_obj_t *search;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *storage;
	lv_obj_t *bar;
	lv_obj_t *group;
	file_entry_t *entries;
	DIR *dir;
	struct dirent *de;
	struct statvfs vfs;
	char value[96];
	int count = 0;
	int i;
	bool mounted = statvfs(SD_PATH, &vfs) == 0;

	search = ui_glass_card(content, 24, 8, 976, 48, 24);
	icon = lv_label_create(search);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text2(), 0);
	lv_label_set_text(icon, UI_ICON_SEARCH);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 20, 0);

	label = lv_label_create(search);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "搜索文件");
	lv_obj_align(label, LV_ALIGN_LEFT_MID, 56, 0);

	icon = lv_label_create(search);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text3(), 0);
	lv_label_set_text(icon, UI_ICON_MORE);
	lv_obj_align(icon, LV_ALIGN_RIGHT_MID, -20, 0);

	ui_chip(content, 24, 64, 90, "全部", true);
	ui_chip(content, 124, 64, 90, "图片", false);
	ui_chip(content, 224, 64, 90, "视频", false);
	ui_chip(content, 324, 64, 90, "文档", false);
	ui_chip(content, 424, 64, 90, "音频", false);

	storage = ui_glass_card(content, 24, 112, 976, 88, CARD_RADIUS);
	ui_icon_tile(storage, UI_ICON_SD, color_hex(0xFF9F0A), 32);
	icon = lv_obj_get_child(storage, -1);
	lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 16, 12);

	label = lv_label_create(storage);
	lv_obj_set_pos(label, 60, 10);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "SD 卡");

	label = lv_label_create(storage);
	lv_obj_set_pos(label, 60, 34);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	if (mounted) {
		unsigned long long total = (unsigned long long)vfs.f_blocks *
					   vfs.f_frsize;
		unsigned long long freeb = (unsigned long long)vfs.f_bavail *
					   vfs.f_frsize;
		snprintf(value, sizeof(value), "%llu MB 可用 / %llu MB",
			 freeb / (1024ULL * 1024ULL),
			 total / (1024ULL * 1024ULL));
	} else {
		snprintf(value, sizeof(value), "未挂载");
	}
	lv_label_set_text(label, value);

	bar = lv_bar_create(storage);
	lv_obj_set_pos(bar, 60, 64);
	lv_obj_set_size(bar, 880, 6);
	lv_bar_set_range(bar, 0, 100);
	if (mounted) {
		unsigned long long total = (unsigned long long)vfs.f_blocks *
					   vfs.f_frsize;
		unsigned long long freeb = (unsigned long long)vfs.f_bavail *
					   vfs.f_frsize;
		int pct = total ? (int)((total - freeb) * 100 / total) : 0;
		lv_bar_set_value(bar, pct, LV_ANIM_OFF);
	} else {
		lv_bar_set_value(bar, 0, LV_ANIM_OFF);
	}
	lv_obj_set_style_bg_color(bar, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
	lv_obj_set_style_radius(bar, 3, LV_PART_MAIN);
	lv_obj_set_style_bg_color(bar, theme_accent(), LV_PART_INDICATOR);
	lv_obj_set_style_radius(bar, 3, LV_PART_INDICATOR);

	dir = opendir(SD_PATH);
	if (!dir) {
		lv_obj_t *empty = lv_obj_create(content);
		lv_obj_set_pos(empty, 0, 212);
		lv_obj_set_size(empty, SCREEN_W, 276);
		lv_obj_set_style_bg_opa(empty, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(empty, 0, 0);
		lv_obj_set_style_pad_all(empty, 0, 0);
		lv_obj_remove_flag(empty, LV_OBJ_FLAG_SCROLLABLE);
		ui_empty_state(empty, UI_ICON_SD,
			       color_hex(0xFF9F0A), "未检测到 SD 卡",
			       "插入 SD 卡后自动挂载");
		return scr;
	}

	entries = calloc(200, sizeof(*entries));
	if (!entries) {
		closedir(dir);
		lv_obj_t *empty = lv_obj_create(content);
		lv_obj_set_pos(empty, 0, 212);
		lv_obj_set_size(empty, SCREEN_W, 276);
		lv_obj_set_style_bg_opa(empty, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(empty, 0, 0);
		lv_obj_set_style_pad_all(empty, 0, 0);
		lv_obj_remove_flag(empty, LV_OBJ_FLAG_SCROLLABLE);
		ui_empty_state(empty, UI_ICON_SD,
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

	if (count == 0) {
		lv_obj_t *empty = lv_obj_create(content);
		lv_obj_set_pos(empty, 0, 212);
		lv_obj_set_size(empty, SCREEN_W, 276);
		lv_obj_set_style_bg_opa(empty, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(empty, 0, 0);
		lv_obj_set_style_pad_all(empty, 0, 0);
		lv_obj_remove_flag(empty, LV_OBJ_FLAG_SCROLLABLE);
		free(entries);
		ui_empty_state(empty, UI_ICON_FOLDER,
			       color_hex(0x4A9EFF), "SD 卡为空",
			       "拷贝文件到 SD 卡后刷新");
		return scr;
	}

	group = ui_glass_card(content, 24, 212, 976, count * 57 - 1,
			      CARD_RADIUS);
	for (i = 0; i < count; i++) {
		file_entry_t *e = &entries[i];
		char size_buf[32] = "";
		lv_obj_t *row;
		lv_obj_t *name;
		lv_obj_t *size;

		if (i != 0)
			ui_separator(group, i * 57 - 1, 60, 900);

		if (!e->is_dir)
			format_size(size_buf, sizeof(size_buf), e->size);

		row = lv_obj_create(group);
		lv_obj_set_pos(row, 0, i * 57);
		lv_obj_set_size(row, 976, 56);
		lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

		ui_icon_tile(row, e->is_dir ? UI_ICON_FOLDER : UI_ICON_FILE,
			     e->is_dir ? color_hex(0x4A9EFF) :
			     color_hex(0x8E93A3), 32);
		icon = lv_obj_get_child(row, -1);
		lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

		name = lv_label_create(row);
		lv_obj_set_width(name, 760);
		lv_obj_set_style_text_font(name, FONT_ZH, 0);
		lv_obj_set_style_text_color(name, theme_text(), 0);
		lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(name, e->name);
		lv_obj_align(name, LV_ALIGN_LEFT_MID, 60, 0);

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

/* ------------------------------------------------------------------ */
/* Clock                                                              */
/* ------------------------------------------------------------------ */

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
	lv_obj_t *accent;
	lv_obj_t *info;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *line;
	clock_ctx_t *ctx = calloc(1, sizeof(*ctx));

	if (!ctx)
		return scr;

	card = ui_glass_card(content, 192, 40, 640, 320, 28);

	accent = lv_obj_create(card);
	lv_obj_set_pos(accent, 318, 24);
	lv_obj_set_size(accent, 4, 36);
	lv_obj_set_style_bg_color(accent, theme_orange(), 0);
	lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(accent, 2, 0);
	lv_obj_set_style_border_width(accent, 0, 0);
	lv_obj_set_style_pad_all(accent, 0, 0);
	lv_obj_remove_flag(accent, LV_OBJ_FLAG_SCROLLABLE);

	ctx->time_label = lv_label_create(card);
	lv_obj_set_pos(ctx->time_label, 0, 68);
	lv_obj_set_width(ctx->time_label, 640);
	lv_obj_set_style_text_align(ctx->time_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->time_label, FONT_NUM, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_label_set_text(ctx->time_label, "--:--:--");

	ctx->date_label = lv_label_create(card);
	lv_obj_set_pos(ctx->date_label, 0, 154);
	lv_obj_set_width(ctx->date_label, 640);
	lv_obj_set_style_text_align(ctx->date_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->date_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->date_label, theme_text2(), 0);
	lv_label_set_text(ctx->date_label, "----/--/--");

	lv_obj_t *tz = lv_label_create(card);
	lv_obj_set_pos(tz, 0, 196);
	lv_obj_set_width(tz, 640);
	lv_obj_set_style_text_align(tz, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(tz, FONT_ZH, 0);
	lv_obj_set_style_text_color(tz, theme_text3(), 0);
	lv_label_set_text(tz, "北京时间");

	info = ui_glass_card(content, 192, 376, 640, 96, CARD_RADIUS);
	ui_icon_tile(info, UI_ICON_CLOCK, color_hex(0x4A9EFF), 32);
	icon = lv_obj_get_child(info, -1);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 24, 0);
	label = lv_label_create(info);
	lv_obj_set_pos(label, 68, 16);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "世界时钟");
	label = lv_label_create(info);
	lv_obj_set_pos(label, 68, 42);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "北京");

	line = lv_obj_create(info);
	lv_obj_set_pos(line, 320, 20);
	lv_obj_set_size(line, 1, 56);
	lv_obj_set_style_bg_color(line, theme_glass_border(), 0);
	lv_obj_set_style_bg_opa(line, LV_OPA_40, 0);
	lv_obj_set_style_border_width(line, 0, 0);
	lv_obj_set_style_pad_all(line, 0, 0);
	lv_obj_remove_flag(line, LV_OBJ_FLAG_SCROLLABLE);

	ui_icon_tile(info, UI_ICON_CLOCK, color_hex(0xFF9F0A), 32);
	icon = lv_obj_get_child(info, -1);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 344, 0);
	label = lv_label_create(info);
	lv_obj_set_pos(label, 388, 16);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "闹钟");
	label = lv_label_create(info);
	lv_obj_set_pos(label, 388, 42);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "未设置");

	ctx->timer = lv_timer_create(clock_update, 1000, ctx);
	lv_obj_add_event_cb(scr, clock_delete_cb, LV_EVENT_DELETE, ctx);
	clock_update(ctx->timer);

	return scr;
}

/* ------------------------------------------------------------------ */
/* Calculator                                                         */
/* ------------------------------------------------------------------ */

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

	display = ui_glass_card(content, 24, 8, 976, 104, CARD_RADIUS);
	calc_display = lv_label_create(display);
	lv_obj_set_width(calc_display, 928);
	lv_obj_set_style_text_align(calc_display, LV_TEXT_ALIGN_RIGHT, 0);
	lv_obj_set_style_text_font(calc_display, FONT_NUM, 0);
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

		lv_obj_set_pos(btn, 24 + col * 248, 124 + row * 84);
		lv_obj_set_size(btn, 232, 70);
		lv_obj_set_style_radius(btn, 20, 0);
		lv_obj_set_style_border_width(btn, 1, 0);
		lv_obj_set_style_border_color(btn, theme_glass_border(), 0);
		lv_obj_set_style_border_opa(btn, LV_OPA_40, 0);
		lv_obj_set_style_shadow_width(btn, 0, 0);
		lv_obj_set_style_bg_grad_dir(btn, LV_GRAD_DIR_VER, 0);
		lv_obj_set_style_opa(btn, LV_OPA_70, LV_STATE_PRESSED);

		if (is_op) {
			lv_obj_set_style_bg_color(btn, color_hex(0xFF8A3D), 0);
			lv_obj_set_style_bg_grad_color(btn, color_hex(0xFF5A00), 0);
			text_color = color_hex(0xFFFFFF);
		} else if (is_eq) {
			lv_obj_set_style_bg_color(btn, theme_accent(), 0);
			lv_obj_set_style_bg_grad_color(btn,
						       lv_color_darken(theme_accent(), 24), 0);
			text_color = color_hex(0xFFFFFF);
		} else if (is_c) {
			lv_obj_set_style_bg_color(btn, color_hex(0x3A3F4D), 0);
			lv_obj_set_style_bg_grad_color(btn, color_hex(0x242833), 0);
			text_color = color_hex(0xFFFFFF);
		} else {
			lv_obj_set_style_bg_color(btn, theme_glass_top(), 0);
			lv_obj_set_style_bg_grad_color(btn, theme_glass_bottom(), 0);
			text_color = theme_text();
		}

		lv_obj_add_event_cb(btn, calc_btn_cb, LV_EVENT_CLICKED,
				    (void *)key);

		label = lv_label_create(btn);
		lv_label_set_text(label, key);
		lv_obj_set_style_text_font(label, FONT_KEY, 0);
		lv_obj_set_style_text_color(label, text_color, 0);
		lv_obj_center(label);
	}

	return scr;
}

/* ------------------------------------------------------------------ */
/* About                                                              */
/* ------------------------------------------------------------------ */

static lv_obj_t *about_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("关于", &content);
	struct utsname un;
	struct sysinfo si;
	struct statvfs vfs;
	char host[64] = "liulianpi";
	unsigned long long total_mb = 0, free_mb = 0, disk_mb = 0;
	lv_obj_t *card;
	lv_obj_t *img;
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

	card = ui_glass_card(content, 24, 8, 976, 112, CARD_RADIUS);
	img = lv_image_create(card);
	lv_image_set_src(img, &img_device_80);
	lv_obj_set_pos(img, 22, 16);
	lv_obj_set_size(img, 80, 80);

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 14);
	lv_obj_set_style_text_font(label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "LiuLianPi 掌上终端");

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 50);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "F1C100s · 1024 × 600");

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 72);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "LiuLianPi UI 1.0");

	y = 136;
	ui_section(content, y, "设备");
	group = ui_glass_card(content, 24, y + 24, 976, 4 * 52, CARD_RADIUS);
	r = ui_row(group, 0, 52, UI_ICON_COMPUTER, color_hex(0x4A9EFF),
		   "屏幕", "1024 × 600", false);
	ui_separator(group, 51, 60, 900);
	r = ui_row(group, 52, 52, UI_ICON_TOUCH, color_hex(0x4CD6E8),
		   "触摸", "GT911", false);
	ui_separator(group, 103, 60, 900);
	r = ui_row(group, 104, 52, UI_ICON_MEMORY, color_hex(0x8B7CFF),
		   "内存", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用 / %llu MB",
			      free_mb, total_mb);
	ui_separator(group, 155, 60, 900);
	r = ui_row(group, 156, 52, UI_ICON_SD, color_hex(0xFF9F0A),
		   "存储", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用", disk_mb);

	y = 384;
	ui_section(content, y, "系统");
	group = ui_glass_card(content, 24, y + 24, 976, 4 * 52, CARD_RADIUS);
	r = ui_row(group, 0, 52, UI_ICON_TERMINAL, color_hex(0x00C48C),
		   "内核", "", false);
	lv_label_set_text_fmt(r.value, "%s %s", un.sysname, un.release);
	ui_separator(group, 51, 60, 900);
	r = ui_row(group, 52, 52, UI_ICON_DEVICES, color_hex(0x4A9EFF),
		   "图形库", "LVGL 9.6.0", false);
	ui_separator(group, 103, 60, 900);
	r = ui_row(group, 104, 52, UI_ICON_HOME, color_hex(0x8E93A3),
		   "主机名", "", false);
	lv_label_set_text(r.value, host);
	ui_separator(group, 155, 60, 900);
	r = ui_row(group, 156, 52, UI_ICON_SETTINGS, color_hex(0x8B7CFF),
		   "版本", "LiuLianPi UI 1.0", false);

	footer = lv_label_create(content);
	lv_obj_set_style_text_font(footer, FONT_SMALL, 0);
	lv_obj_set_style_text_color(footer, theme_text3(), 0);
	lv_label_set_text(footer, "LiuLianPi · LVGL 9.6.0 · MiSans");
	lv_obj_align(footer, LV_ALIGN_TOP_MID, 0, 632);

	return scr;
}

/* ------------------------------------------------------------------ */
/* Placeholders                                                       */
/* ------------------------------------------------------------------ */

static lv_obj_t *placeholder_create(const char *title,
				    const lv_image_dsc_t *icon)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen(title, &content);

	ui_empty_state_image(content, icon, "功能开发中", "敬请期待");

	return scr;
}

static lv_obj_t *music_create(void)
{
	return placeholder_create("音乐", &img_app_music_150);
}

static lv_obj_t *photos_create(void)
{
	return placeholder_create("照片", &img_app_photos_150);
}

static lv_obj_t *video_create(void)
{
	return placeholder_create("视频", &img_app_video_150);
}

/* ------------------------------------------------------------------ */
/* Home                                                               */
/* ------------------------------------------------------------------ */

static const app_t apps[] = {
	{ "设置", &img_app_settings_150, settings_create },
	{ "文件", &img_app_files_150, files_create },
	{ "时钟", &img_app_clock_150, clock_create },
	{ "计算器", &img_app_calc_150, calc_create },
	{ "关于", &img_app_about_150, about_create },
	{ "音乐", &img_app_music_150, music_create },
	{ "照片", &img_app_photos_150, photos_create },
	{ "视频", &img_app_video_150, video_create },
};

typedef struct {
	lv_obj_t *time_label;
	lv_obj_t *date_label;
	lv_obj_t *sd_value;
	lv_obj_t *volume_value;
	lv_obj_t *tv;
	lv_obj_t *tiles[2];
	lv_obj_t *dots[2];
	lv_timer_t *timer;
} home_ctx_t;

static void home_update_cb(lv_timer_t *timer)
{
	home_ctx_t *ctx = lv_timer_get_user_data(timer);
	time_t now = time(NULL);
	struct tm tm;
	struct statvfs st;
	char buf[64];
	static const char *weekdays[] = {
		"周日", "周一", "周二", "周三", "周四", "周五", "周六"
	};

	localtime_r(&now, &tm);
	strftime(buf, sizeof(buf), "%H:%M", &tm);
	lv_label_set_text(ctx->time_label, buf);
	snprintf(buf, sizeof(buf), "%d月%d日", tm.tm_mon + 1, tm.tm_mday);
	lv_label_set_text_fmt(ctx->date_label, "%s %s", buf,
			      weekdays[tm.tm_wday]);

	if (statvfs(SD_PATH, &st) == 0) {
		lv_label_set_text(ctx->sd_value, "已挂载");
		lv_obj_set_style_text_color(ctx->sd_value,
					    theme_accent(), 0);
	} else {
		lv_label_set_text(ctx->sd_value, "未挂载");
		lv_obj_set_style_text_color(ctx->sd_value,
					    theme_text2(), 0);
	}

	lv_label_set_text_fmt(ctx->volume_value, "%d", volume);
}

static void home_delete_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);

	lv_timer_delete(ctx->timer);
	free(ctx);
}

static void app_click_cb(lv_event_t *e)
{
	const app_t *app = lv_event_get_user_data(e);

	app_open(app->create());
}

static lv_obj_t *home_icon(lv_obj_t *parent, const app_t *app,
			   const lv_image_dsc_t *src, int x, int y, int size)
{
	lv_obj_t *shadow;
	lv_obj_t *img;

	shadow = lv_image_create(parent);
	lv_image_set_src(shadow, &img_shadow_150);
	lv_obj_set_pos(shadow, x, y + size - 24);
	lv_obj_remove_flag(shadow, LV_OBJ_FLAG_CLICKABLE);

	img = lv_image_create(parent);
	lv_image_set_src(img, src);
	lv_obj_set_pos(img, x, y);
	lv_obj_set_size(img, size, size);
	lv_obj_add_flag(img, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_opa(img, LV_OPA_70, LV_STATE_PRESSED);
	lv_obj_add_event_cb(img, app_click_cb, LV_EVENT_CLICKED, (void *)app);

	return img;
}

static void home_page_update(home_ctx_t *ctx, int page)
{
	int i;

	for (i = 0; i < 2; i++) {
		bool active = (i == page);

		lv_obj_set_width(ctx->dots[i], active ? 16 : 6);
		lv_obj_set_style_bg_color(ctx->dots[i],
					  active ? theme_text() : theme_text2(),
					  0);
		lv_obj_set_style_bg_opa(ctx->dots[i],
					active ? LV_OPA_90 : LV_OPA_60, 0);
	}
}

static void home_page_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);
	lv_obj_t *active = lv_tileview_get_tile_active(ctx->tv);
	int page = (active == ctx->tiles[1]) ? 1 : 0;

	home_page_update(ctx, page);
}

static void home_page_fill(lv_obj_t *tile, int page)
{
	static const int grid_x[] = { 129, 437, 745 };
	static const int grid_y[] = { 0, 200 };
	int first = page * 6;
	int total = (int)(sizeof(apps) / sizeof(apps[0]));
	int count = total - first;
	int i;

	if (count > 6)
		count = 6;

	for (i = first; i < first + count; i++) {
		int slot = i - first;
		int x;
		int y = grid_y[slot / 3];
		lv_obj_t *label;

		if (count == 2)
			x = 283 + slot * 308;
		else if (count == 1)
			x = 437;
		else
			x = grid_x[slot % 3];

		home_icon(tile, &apps[i], apps[i].icon150, x, y, 150);

		label = lv_label_create(tile);
		lv_obj_set_pos(label, x, y + 152);
		lv_obj_set_width(label, 150);
		lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_set_style_text_font(label, FONT_APP, 0);
		lv_obj_set_style_text_color(label, theme_text(), 0);
		lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(label, apps[i].name);
		lv_obj_add_flag(label, LV_OBJ_FLAG_CLICKABLE);
		lv_obj_add_event_cb(label, app_click_cb, LV_EVENT_CLICKED,
				    (void *)&apps[i]);
	}
}

static void home_widget_click_cb(lv_event_t *e)
{
	(void)e;
	app_open(settings_create());
}

static lv_obj_t *home_create(void)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *label;
	lv_obj_t *icon;
	lv_obj_t *btn;
	lv_obj_t *accent;
	lv_obj_t *tv;
	lv_obj_t *dotbar;
	lv_obj_t *dot;
	home_ctx_t *ctx = calloc(1, sizeof(*ctx));
	unsigned int i;

	if (!ctx)
		return NULL;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_bg_image(scr, theme_home_wallpaper());
	ui_statusbar(scr);

	/* clock widget */
	accent = lv_obj_create(scr);
	lv_obj_set_pos(accent, 44, 70);
	lv_obj_set_size(accent, 4, 40);
	lv_obj_set_style_bg_color(accent, theme_orange(), 0);
	lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(accent, 2, 0);
	lv_obj_set_style_border_width(accent, 0, 0);
	lv_obj_set_style_pad_all(accent, 0, 0);
	lv_obj_remove_flag(accent, LV_OBJ_FLAG_SCROLLABLE);

	ctx->time_label = lv_label_create(scr);
	lv_obj_set_pos(ctx->time_label, 64, 50);
	lv_obj_set_style_text_font(ctx->time_label, FONT_NUM, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_label_set_text(ctx->time_label, "--:--");

	ctx->date_label = lv_label_create(scr);
	lv_obj_set_pos(ctx->date_label, 64, 110);
	lv_obj_set_style_text_font(ctx->date_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->date_label, theme_text2(), 0);
	lv_label_set_text(ctx->date_label, "----年--月--日");

	label = lv_label_create(scr);
	lv_obj_set_pos(label, 520, 112);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "北京时间");

	/* device widget */
	icon = lv_label_create(scr);
	lv_obj_set_pos(icon, 664, 56);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text2(), 0);
	lv_label_set_text(icon, UI_ICON_SD);

	label = lv_label_create(scr);
	lv_obj_set_pos(label, 694, 56);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "SD 卡");

	ctx->sd_value = lv_label_create(scr);
	lv_obj_set_style_text_font(ctx->sd_value, FONT_ZH, 0);
	lv_label_set_text(ctx->sd_value, "未挂载");
	lv_obj_set_style_text_color(ctx->sd_value, theme_text2(), 0);
	lv_obj_align(ctx->sd_value, LV_ALIGN_TOP_RIGHT, -48, 56);

	icon = lv_label_create(scr);
	lv_obj_set_pos(icon, 664, 84);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text2(), 0);
	lv_label_set_text(icon, UI_ICON_USB);

	label = lv_label_create(scr);
	lv_obj_set_pos(label, 694, 84);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "USB 供电");

	label = lv_label_create(scr);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "外部供电");
	lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -48, 84);

	icon = lv_label_create(scr);
	lv_obj_set_pos(icon, 664, 112);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text2(), 0);
	lv_label_set_text(icon, UI_ICON_VOLUME);

	label = lv_label_create(scr);
	lv_obj_set_pos(label, 694, 112);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "音量");

	ctx->volume_value = lv_label_create(scr);
	lv_obj_set_style_text_font(ctx->volume_value, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->volume_value, theme_text2(), 0);
	lv_label_set_text_fmt(ctx->volume_value, "%d", volume);
	lv_obj_align(ctx->volume_value, LV_ALIGN_TOP_RIGHT, -48, 112);

	btn = lv_button_create(scr);
	lv_obj_set_pos(btn, 640, 48);
	lv_obj_set_size(btn, 360, 90);
	lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(btn, 0, 0);
	lv_obj_set_style_shadow_width(btn, 0, 0);
	lv_obj_add_event_cb(btn, home_widget_click_cb, LV_EVENT_CLICKED, NULL);

	/* horizontally paged app grid: 3 columns x 2 rows per page */
	tv = lv_tileview_create(scr);
	lv_obj_set_pos(tv, 0, 154);
	lv_obj_set_size(tv, SCREEN_W, 386);
	lv_obj_set_style_bg_opa(tv, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(tv, 0, 0);
	lv_obj_set_style_pad_all(tv, 0, 0);
	lv_obj_set_style_radius(tv, 0, 0);
	lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);
	lv_obj_set_scroll_dir(tv, LV_DIR_HOR);
	ctx->tv = tv;

	for (i = 0; i < 2; i++) {
		lv_obj_t *tile = lv_tileview_add_tile(tv, i, 0,
						      LV_DIR_HOR);

		ctx->tiles[i] = tile;
		lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(tile, 0, 0);
		lv_obj_set_style_pad_all(tile, 0, 0);
		lv_obj_set_style_radius(tile, 0, 0);
		lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
		home_page_fill(tile, i);
	}
	lv_obj_add_event_cb(tv, home_page_cb, LV_EVENT_VALUE_CHANGED, ctx);

	/* page dots */
	dotbar = lv_obj_create(scr);
	lv_obj_set_pos(dotbar, 0, 556);
	lv_obj_set_size(dotbar, SCREEN_W, 12);
	lv_obj_set_style_bg_opa(dotbar, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(dotbar, 0, 0);
	lv_obj_set_style_pad_all(dotbar, 0, 0);
	lv_obj_set_style_pad_column(dotbar, 8, 0);
	lv_obj_set_flex_flow(dotbar, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(dotbar, LV_FLEX_ALIGN_CENTER,
			      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_remove_flag(dotbar, LV_OBJ_FLAG_SCROLLABLE);

	for (i = 0; i < 2; i++) {
		dot = lv_obj_create(dotbar);
		lv_obj_set_size(dot, 6, 6);
		lv_obj_set_style_radius(dot, 3, 0);
		lv_obj_set_style_bg_color(dot, theme_text3(), 0);
		lv_obj_set_style_bg_opa(dot, LV_OPA_30, 0);
		lv_obj_set_style_border_width(dot, 0, 0);
		lv_obj_set_style_pad_all(dot, 0, 0);
		lv_obj_remove_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
		ctx->dots[i] = dot;
	}
	home_page_update(ctx, 0);

	ctx->timer = lv_timer_create(home_update_cb, 1000, ctx);
	lv_obj_add_event_cb(scr, home_delete_cb, LV_EVENT_DELETE, ctx);
	home_update_cb(ctx->timer);

	return scr;
}

/* ------------------------------------------------------------------ */
/* Back                                                               */
/* ------------------------------------------------------------------ */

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
			    200, 0, true);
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
#if LV_USE_LOG
	lv_log_register_print_cb(handheld_lv_log_cb);
#endif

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

	debug_log_apply();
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

	fprintf(stderr, "handheld-ui: exiting\n");
	time_save();
	fbcon_set_bind(1);
	return 0;
}
