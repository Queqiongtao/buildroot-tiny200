#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

#include "app.h"
#include "click-input.h"
#include "config.h"
#include "platform.h"
#include "shell_home.h"
#include "ui_common.h"
#include "ui_theme.h"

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

	if (statvfs(HANDHELD_SD_PATH, &st) == 0) {
		lv_label_set_text(ctx->sd_value, "已挂载");
		lv_obj_set_style_text_color(ctx->sd_value,
					    theme_accent(), 0);
	} else {
		lv_label_set_text(ctx->sd_value, "未挂载");
		lv_obj_set_style_text_color(ctx->sd_value,
					    theme_text2(), 0);
	}

	lv_label_set_text_fmt(ctx->volume_value, "%d%%", config_volume());
}

static void home_delete_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);

	lv_timer_delete(ctx->timer);
	free(ctx);
}

static void app_click_cb(lv_event_t *e)
{
	const app_desc_t *app = lv_event_get_user_data(e);

	app_activate(app, NULL);
}

static lv_obj_t *home_icon(lv_obj_t *parent, const app_desc_t *app,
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
	click_input_mark(img);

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
	int total = app_count();
	int count = total - first;
	int i;

	if (count > 6)
		count = 6;

	for (i = first; i < first + count; i++) {
		const app_desc_t *app = app_at(i);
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

		home_icon(tile, app, app->icon150, x, y, 150);

		label = lv_label_create(tile);
		lv_obj_set_pos(label, x, y + 152);
		lv_obj_set_width(label, 150);
		lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_set_style_text_font(label, FONT_APP, 0);
		lv_obj_set_style_text_color(label, theme_text(), 0);
		lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(label, app->name);
		lv_obj_add_flag(label, LV_OBJ_FLAG_CLICKABLE);
		lv_obj_add_event_cb(label, app_click_cb, LV_EVENT_CLICKED,
				    (void *)app);
		click_input_mark(label);
	}
}

static void home_widget_click_cb(lv_event_t *e)
{
	(void)e;
	app_activate(app_find("settings"), NULL);
}

lv_obj_t *home_create(void)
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
	lv_label_set_text_fmt(ctx->volume_value, "%d%%", config_volume());
	lv_obj_align(ctx->volume_value, LV_ALIGN_TOP_RIGHT, -48, 112);

	btn = lv_button_create(scr);
	lv_obj_set_pos(btn, 640, 48);
	lv_obj_set_size(btn, 360, 90);
	lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(btn, 0, 0);
	lv_obj_set_style_shadow_width(btn, 0, 0);
	lv_obj_add_event_cb(btn, home_widget_click_cb, LV_EVENT_CLICKED, NULL);
	click_input_mark(btn);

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
