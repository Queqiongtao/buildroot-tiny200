/*
 * LiuLianPi handheld UI
 *
 * LVGL 9.6, Linux DRM/KMS (/dev/dri/card0) with fbdev fallback,
 * GT911 evdev (/dev/input/event0).
 */

#include <lvgl/lvgl.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>

#define FONT_ZH    (&ui_font_zh_16)
#define FONT_ICON  (&lv_font_montserrat_28)
#define FONT_SMALL (&lv_font_montserrat_14)

LV_FONT_DECLARE(ui_font_zh_16);

#define SCREEN_W 1024
#define SCREEN_H 600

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
static int drm_master_fd = -1;

/* ------------------------------------------------------------------ */
/* Theme                                                              */
/* ------------------------------------------------------------------ */

static lv_color_t color_hex(uint32_t v)
{
	return lv_color_hex(v);
}

static lv_color_t theme_bg(void)
{
	return color_hex(dark_theme ? 0x0B1020 : 0xE8F0FF);
}

static lv_color_t theme_bg2(void)
{
	return color_hex(dark_theme ? 0x1B2A4A : 0xF7F9FC);
}

static lv_color_t theme_surface(void)
{
	return color_hex(dark_theme ? 0x1C1F26 : 0xFFFFFF);
}

static lv_color_t theme_text(void)
{
	return color_hex(dark_theme ? 0xFFFFFF : 0x1C1C1E);
}

static lv_color_t theme_muted(void)
{
	return color_hex(dark_theme ? 0x8A8F98 : 0x8E8E93);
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
/* fbcon / tick                                                      */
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
/* Status bar                                                        */
/* ------------------------------------------------------------------ */

typedef struct {
	lv_obj_t *time_label;
	lv_obj_t *sd_label;
	lv_timer_t *timer;
} status_ctx_t;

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

	mounted = statvfs("/mnt/sd", &st) == 0;
	lv_obj_set_style_text_color(ctx->sd_label,
				    mounted ? theme_text() : theme_muted(), 0);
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
	lv_obj_t *wifi;
	lv_obj_t *usb;

	if (!ctx)
		return;

	bar = lv_obj_create(scr);
	lv_obj_set_pos(bar, 0, 0);
	lv_obj_set_size(bar, SCREEN_W, 40);
	lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(bar, 0, 0);
	lv_obj_set_style_pad_all(bar, 0, 0);
	lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

	ctx->time_label = lv_label_create(bar);
	lv_obj_set_style_text_font(ctx->time_label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_obj_set_pos(ctx->time_label, 20, 10);
	lv_label_set_text(ctx->time_label, "--:--");

	right = lv_obj_create(bar);
	lv_obj_set_pos(right, SCREEN_W - 300, 0);
	lv_obj_set_size(right, 280, 40);
	lv_obj_set_style_bg_opa(right, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(right, 0, 0);
	lv_obj_set_style_pad_all(right, 0, 0);
	lv_obj_remove_flag(right, LV_OBJ_FLAG_SCROLLABLE);

	ctx->sd_label = lv_label_create(right);
	lv_obj_set_style_text_font(ctx->sd_label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(ctx->sd_label, theme_muted(), 0);
	lv_obj_set_pos(ctx->sd_label, 0, 10);
	lv_label_set_text(ctx->sd_label, "SD");

	wifi = lv_label_create(right);
	lv_obj_set_style_text_font(wifi, FONT_SMALL, 0);
	lv_obj_set_style_text_color(wifi, theme_muted(), 0);
	lv_obj_set_pos(wifi, 80, 10);
	lv_label_set_text(wifi, "WiFi");

	usb = lv_label_create(right);
	lv_obj_set_style_text_font(usb, FONT_SMALL, 0);
	lv_obj_set_style_text_color(usb, theme_muted(), 0);
	lv_obj_set_pos(usb, 180, 10);
	lv_label_set_text(usb, "USB");

	ctx->timer = lv_timer_create(status_timer_cb, 1000, ctx);
	lv_obj_add_event_cb(scr, status_delete_cb, LV_EVENT_DELETE, ctx);
	status_timer_cb(ctx->timer);
}

/* ------------------------------------------------------------------ */
/* Screen helpers                                                    */
/* ------------------------------------------------------------------ */

static void back_click_cb(lv_event_t *e);
static lv_obj_t *home_create(void);

static lv_obj_t *ui_std_screen(const char *title, lv_obj_t **content_out)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *back;
	lv_obj_t *back_label;
	lv_obj_t *title_label;
	lv_obj_t *content;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_grad_color(scr, theme_bg2(), 0);
	lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_statusbar(scr);

	back = lv_button_create(scr);
	lv_obj_set_pos(back, 12, 50);
	lv_obj_set_size(back, 44, 44);
	lv_obj_set_style_radius(back, 22, 0);
	lv_obj_set_style_bg_color(back, theme_surface(), 0);
	lv_obj_set_style_border_width(back, 0, 0);
	lv_obj_set_style_shadow_width(back, 0, 0);
	lv_obj_add_event_cb(back, back_click_cb, LV_EVENT_CLICKED, NULL);

	back_label = lv_label_create(back);
	lv_label_set_text(back_label, "<");
	lv_obj_set_style_text_font(back_label, FONT_ICON, 0);
	lv_obj_set_style_text_color(back_label, theme_text(), 0);
	lv_obj_center(back_label);

	title_label = lv_label_create(scr);
	lv_obj_set_pos(title_label, 70, 58);
	lv_obj_set_style_text_font(title_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(title_label, theme_text(), 0);
	lv_label_set_text(title_label, title);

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

static lv_obj_t *make_row(lv_obj_t *parent, int y, const char *title,
			  const char *value)
{
	lv_obj_t *row = lv_obj_create(parent);
	lv_obj_t *t;
	lv_obj_t *v;

	lv_obj_set_pos(row, 20, y);
	lv_obj_set_size(row, SCREEN_W - 40, 72);
	lv_obj_set_style_bg_color(row, theme_surface(), 0);
	lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(row, 14, 0);
	lv_obj_set_style_border_width(row, 0, 0);
	lv_obj_set_style_pad_all(row, 0, 0);
	lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

	t = lv_label_create(row);
	lv_obj_set_pos(t, 20, 10);
	lv_obj_set_style_text_font(t, FONT_ZH, 0);
	lv_obj_set_style_text_color(t, theme_text(), 0);
	lv_label_set_text(t, title);

	v = lv_label_create(row);
	lv_obj_set_pos(v, 20, 38);
	lv_obj_set_style_text_font(v, FONT_ZH, 0);
	lv_obj_set_style_text_color(v, theme_muted(), 0);
	lv_label_set_text(v, value ? value : "");

	return row;
}

static lv_obj_t *make_button_row(lv_obj_t *parent, int y, const char *title,
				 lv_event_cb_t cb)
{
	lv_obj_t *row = lv_button_create(parent);
	lv_obj_t *label;

	lv_obj_set_pos(row, 20, y);
	lv_obj_set_size(row, SCREEN_W - 40, 72);
	lv_obj_set_style_bg_color(row, theme_surface(), 0);
	lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(row, 14, 0);
	lv_obj_set_style_border_width(row, 0, 0);
	lv_obj_set_style_shadow_width(row, 0, 0);
	lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, NULL);

	label = lv_label_create(row);
	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, title);
	lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);

	return row;
}

/* ------------------------------------------------------------------ */
/* Volume                                                            */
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
/* Apps                                                              */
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
	if (!scr)
		return;
	lv_screen_load_anim(scr, LV_SCREEN_LOAD_ANIM_OVER_LEFT, 200, 0, true);
}

static void theme_click_cb(lv_event_t *e)
{
	lv_obj_t *label = lv_event_get_user_data(e);

	dark_theme = !dark_theme;
	config_save();
	lv_label_set_text(label, dark_theme ? "当前：深色（返回桌面生效）" :
					     "当前：浅色（返回桌面生效）");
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
	lv_obj_t *row;
	lv_obj_t *value_label;
	lv_obj_t *btn;
	lv_obj_t *btn_label;
	lv_obj_t *slider;
	lv_obj_t *vol_label;
	int y = 10;

	row = make_row(content, y, "主题", "");
	value_label = lv_label_create(row);
	lv_obj_set_pos(value_label, 550, 28);
	lv_obj_set_style_text_font(value_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(value_label, theme_muted(), 0);
	lv_label_set_text(value_label, dark_theme ? "当前：深色（返回桌面生效）" :
						       "当前：浅色（返回桌面生效）");
	btn = lv_button_create(row);
	lv_obj_set_pos(btn, 800, 16);
	lv_obj_set_size(btn, 150, 40);
	lv_obj_set_style_radius(btn, 10, 0);
	lv_obj_set_style_bg_color(btn, color_hex(0x0A84FF), 0);
	lv_obj_set_style_border_width(btn, 0, 0);
	lv_obj_set_style_shadow_width(btn, 0, 0);
	lv_obj_add_event_cb(btn, theme_click_cb, LV_EVENT_CLICKED, value_label);
	btn_label = lv_label_create(btn);
	lv_label_set_text(btn_label, "切换");
	lv_obj_set_style_text_color(btn_label, color_hex(0xFFFFFF), 0);
	lv_obj_set_style_text_font(btn_label, FONT_ZH, 0);
	lv_obj_center(btn_label);
	y += 82;

	row = make_row(content, y, "音量", "");
	slider = lv_slider_create(row);
	lv_obj_set_pos(slider, 300, 20);
	lv_obj_set_size(slider, 500, 20);
	lv_slider_set_range(slider, 0, 63);
	lv_slider_set_value(slider, volume, LV_ANIM_OFF);
	vol_label = lv_label_create(row);
	lv_obj_set_pos(vol_label, 830, 28);
	lv_obj_set_style_text_font(vol_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(vol_label, theme_text(), 0);
	lv_label_set_text_fmt(vol_label, "%d", volume);
	lv_obj_add_event_cb(slider, volume_cb, LV_EVENT_VALUE_CHANGED,
			    vol_label);
	y += 82;

	make_row(content, y, "亮度", "固定亮度（硬件未接入）");
	y += 82;
	make_row(content, y, "WiFi", "未接入（硬件未接入）");
	y += 82;
	make_row(content, y, "电池", "USB 供电（硬件未接入）");
	y += 82;

	make_button_row(content, y, "关于", about_click_cb);
	y += 82;
	make_button_row(content, y, "退出界面", exit_click_cb);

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

static lv_obj_t *files_create(void)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("文件", &content);
	DIR *dir;
	struct dirent *de;
	int y = 10;
	int count = 0;

	dir = opendir("/mnt/sd");
	if (!dir) {
		lv_obj_t *label = lv_label_create(content);
		lv_obj_set_style_text_font(label, FONT_ZH, 0);
		lv_obj_set_style_text_color(label, theme_muted(), 0);
		lv_label_set_text(label, "未检测到 SD 卡");
		lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
		return scr;
	}

	while ((de = readdir(dir)) != NULL && y < 4000) {
		char path[512];
		struct stat st;
		char size_buf[32] = "";
		lv_obj_t *row;
		lv_obj_t *name;
		lv_obj_t *size;

		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
			continue;

		snprintf(path, sizeof(path), "/mnt/sd/%s", de->d_name);
		if (stat(path, &st) == 0 && S_ISREG(st.st_mode))
			format_size(size_buf, sizeof(size_buf),
				    (unsigned long long)st.st_size);

		row = lv_obj_create(content);
		lv_obj_set_pos(row, 20, y);
		lv_obj_set_size(row, SCREEN_W - 40, 52);
		lv_obj_set_style_bg_color(row, theme_surface(), 0);
		lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
		lv_obj_set_style_radius(row, 10, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

		name = lv_label_create(row);
		lv_obj_set_pos(name, 16, 16);
		lv_obj_set_width(name, 760);
		lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
		lv_obj_set_style_text_font(name, FONT_ZH, 0);
		lv_obj_set_style_text_color(name, theme_text(), 0);
		lv_label_set_text(name, de->d_name);

		if (size_buf[0]) {
			size = lv_label_create(row);
			lv_obj_align(size, LV_ALIGN_RIGHT_MID, -16, 0);
			lv_obj_set_style_text_font(size, FONT_ZH, 0);
			lv_obj_set_style_text_color(size, theme_muted(), 0);
			lv_label_set_text(size, size_buf);
		}

		count++;
		y += 60;
	}
	closedir(dir);

	if (!count) {
		lv_obj_t *label = lv_label_create(content);
		lv_obj_set_style_text_font(label, FONT_ZH, 0);
		lv_obj_set_style_text_color(label, theme_muted(), 0);
		lv_label_set_text(label, "SD 卡为空");
		lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
	}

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
	clock_ctx_t *ctx = calloc(1, sizeof(*ctx));

	if (!ctx)
		return scr;

	ctx->time_label = lv_label_create(content);
	lv_obj_set_pos(ctx->time_label, 0, 70);
	lv_obj_set_width(ctx->time_label, SCREEN_W);
	lv_obj_set_style_text_align(ctx->time_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->time_label, FONT_ICON, 0);
	lv_obj_set_style_text_color(ctx->time_label, theme_text(), 0);
	lv_label_set_text(ctx->time_label, "--:--:--");

	ctx->date_label = lv_label_create(content);
	lv_obj_set_pos(ctx->date_label, 0, 150);
	lv_obj_set_width(ctx->date_label, SCREEN_W);
	lv_obj_set_style_text_align(ctx->date_label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(ctx->date_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(ctx->date_label, theme_muted(), 0);
	lv_label_set_text(ctx->date_label, "----/--/--");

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
}

static lv_obj_t *calc_create(void)
{
	static const char *keys[16] = {
		"7", "8", "9", "/",
		"4", "5", "6", "*",
		"1", "2", "3", "-",
		"0", "C", "=", "+",
	};
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("计算器", &content);
	int i;

	strcpy(calc_buf, "0");
	calc_acc = 0;
	calc_op = 0;
	calc_fresh = 1;

	calc_display = lv_label_create(content);
	lv_obj_set_pos(calc_display, 20, 20);
	lv_obj_set_size(calc_display, SCREEN_W - 40, 90);
	lv_obj_set_style_bg_color(calc_display, theme_surface(), 0);
	lv_obj_set_style_bg_opa(calc_display, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(calc_display, 14, 0);
	lv_obj_set_style_pad_all(calc_display, 20, 0);
	lv_obj_set_style_text_align(calc_display, LV_TEXT_ALIGN_RIGHT, 0);
	lv_obj_set_style_text_font(calc_display, FONT_ICON, 0);
	lv_obj_set_style_text_color(calc_display, theme_text(), 0);
	lv_label_set_text(calc_display, "0");

	for (i = 0; i < 16; i++) {
		int col = i % 4;
		int row = i / 4;
		lv_obj_t *btn = lv_button_create(content);
		lv_obj_t *label;

		lv_obj_set_pos(btn, 20 + col * 245, 140 + row * 80);
		lv_obj_set_size(btn, 230, 64);
		lv_obj_set_style_radius(btn, 12, 0);
		lv_obj_set_style_bg_color(btn, theme_surface(), 0);
		lv_obj_set_style_border_width(btn, 0, 0);
		lv_obj_set_style_shadow_width(btn, 0, 0);
		lv_obj_add_event_cb(btn, calc_btn_cb, LV_EVENT_CLICKED,
				    (void *)keys[i]);

		label = lv_label_create(btn);
		lv_label_set_text(label, keys[i]);
		lv_obj_set_style_text_font(label, FONT_ICON, 0);
		lv_obj_set_style_text_color(label, theme_text(), 0);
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
	int y = 10;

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

	lv_obj_t *l;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_text(), 0);
	lv_label_set_text(l, "LiuLianPi 掌上显示器");
	y += 40;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_muted(), 0);
	lv_label_set_text_fmt(l, "%s %s / LVGL 9.6.0",
			      un.sysname, un.release);
	y += 32;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_text(), 0);
	lv_label_set_text_fmt(l, "主机名：%s", host);
	y += 32;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_text(), 0);
	lv_label_set_text_fmt(l, "内存：%llu MB 可用 / %llu MB",
			      free_mb, total_mb);
	y += 32;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_text(), 0);
	lv_label_set_text_fmt(l, "根文件系统：%llu MB 可用", disk_mb);
	y += 32;

	l = lv_label_create(content);
	lv_obj_set_pos(l, 20, y);
	lv_obj_set_style_text_font(l, FONT_ZH, 0);
	lv_obj_set_style_text_color(l, theme_muted(), 0);
	lv_label_set_text(l, "屏幕：1024 x 600 / 触摸：GT911");
	y += 32;

	return scr;
}

static lv_obj_t *placeholder_create(const char *title)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen(title, &content);
	lv_obj_t *label = lv_label_create(content);

	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	lv_obj_set_style_text_color(label, theme_muted(), 0);
	lv_label_set_text(label, "功能开发中");
	lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);

	return scr;
}

static lv_obj_t *music_create(void)  { return placeholder_create("音乐"); }
static lv_obj_t *photos_create(void) { return placeholder_create("照片"); }
static lv_obj_t *video_create(void)  { return placeholder_create("视频"); }

static const app_t apps[] = {
	{ "设置", "S",  0x636366, settings_create },
	{ "文件", "F",  0x0A84FF, files_create },
	{ "时钟", "12", 0xFF9F0A, clock_create },
	{ "计算", "=",  0x30D158, calc_create },
	{ "关于", "i",  0x64D2FF, about_create },
	{ "音乐", "M",  0xFF375F, music_create },
	{ "照片", "P",  0xFFD60A, photos_create },
	{ "视频", "V",  0xBF5AF2, video_create },
};

static void app_click_cb(lv_event_t *e)
{
	const app_t *app = lv_event_get_user_data(e);

	app_open(app->create());
}

static void app_tile(lv_obj_t *parent, const app_t *app, int x, int y,
		     int size, int with_label)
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
	lv_obj_set_style_opa(btn, LV_OPA_60, LV_STATE_PRESSED);
	lv_obj_add_event_cb(btn, app_click_cb, LV_EVENT_CLICKED,
			    (void *)app);

	icon = lv_label_create(btn);
	lv_label_set_text(icon, app->icon);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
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

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_grad_color(scr, theme_bg2(), 0);
	lv_obj_set_style_bg_grad_dir(scr, LV_GRAD_DIR_VER, 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_statusbar(scr);

	for (i = 0; i < sizeof(apps) / sizeof(apps[0]); i++) {
		int col = i % 4;
		int row = i / 4;

		app_tile(scr, &apps[i], 80 + col * 256,
			 70 + row * 160, 96, 1);
	}

	dock = lv_obj_create(scr);
	lv_obj_set_pos(dock, 80, 450);
	lv_obj_set_size(dock, 864, 96);
	lv_obj_set_style_bg_color(dock, theme_surface(), 0);
	lv_obj_set_style_bg_opa(dock, LV_OPA_70, 0);
	lv_obj_set_style_radius(dock, 28, 0);
	lv_obj_set_style_border_width(dock, 0, 0);
	lv_obj_set_style_pad_all(dock, 0, 0);
	lv_obj_remove_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

	for (i = 0; i < sizeof(dock_apps) / sizeof(dock_apps[0]); i++)
		app_tile(dock, &apps[dock_apps[i]], 80 + i * 200, 16, 64, 0);

	indicator = lv_obj_create(scr);
	lv_obj_set_pos(indicator, 442, 585);
	lv_obj_set_size(indicator, 140, 5);
	lv_obj_set_style_bg_color(indicator, theme_muted(), 0);
	lv_obj_set_style_bg_opa(indicator, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(indicator, 3, 0);
	lv_obj_set_style_border_width(indicator, 0, 0);
	lv_obj_remove_flag(indicator, LV_OBJ_FLAG_SCROLLABLE);

	return scr;
}

static void back_click_cb(lv_event_t *e)
{
	lv_obj_t *home;

	(void)e;
	home = home_create();
	if (!home)
		return;
	lv_screen_load_anim(home, LV_SCREEN_LOAD_ANIM_OVER_RIGHT,
			    200, 0, true);
}

/* ------------------------------------------------------------------ */
/* Main                                                              */
/* ------------------------------------------------------------------ */

int main(void)
{
	lv_display_t *disp = NULL;
	lv_obj_t *home;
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

	/* Prefer DRM/KMS: dumb buffers + atomic page flip avoid fbdev tearing. */
	disp = lv_linux_drm_create();
	if (disp) {
		drm_master_fd = open("/dev/dri/card0", O_RDWR);
		if (drm_master_fd >= 0) {
			if (drmSetMaster(drm_master_fd) != 0) {
				fprintf(stderr,
					"handheld-ui: drmSetMaster: %s\n",
					strerror(errno));
				close(drm_master_fd);
				drm_master_fd = -1;
			}
		}

		if (lv_linux_drm_set_file(disp, "/dev/dri/card0", -1) ==
		    LV_RESULT_OK) {
			backend = "drm";
		} else {
			fprintf(stderr,
				"handheld-ui: DRM init failed, falling back to fbdev\n");
			lv_display_delete(disp);
			disp = NULL;
			if (drm_master_fd >= 0) {
				close(drm_master_fd);
				drm_master_fd = -1;
			}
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

	home = home_create();
	lv_screen_load(home);

	printf("handheld-ui: %dx%d, %s, evdev /dev/input/event0\n",
	       lv_display_get_horizontal_resolution(disp),
	       lv_display_get_vertical_resolution(disp), backend);

	while (!quit) {
		lv_timer_handler();
		usleep(5000);
	}

	time_save();
	if (drm_master_fd >= 0)
		close(drm_master_fd);
	fbcon_set_bind(1);
	return 0;
}
