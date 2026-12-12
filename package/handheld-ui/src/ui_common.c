/*
 * Shared LVGL building blocks. App modules depend on this file, never on
 * main.c internals.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

#include "config.h"
#include "ui_common.h"
#include "ui_nav.h"
#include "wifi_status.h"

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

	mounted = statvfs(HANDHELD_SD_PATH, &st) == 0;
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

void ui_statusbar(lv_obj_t *scr)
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
/* Shared widgets                                                     */
/* ------------------------------------------------------------------ */

lv_obj_t *ui_bg_image(lv_obj_t *parent, const lv_image_dsc_t *src)
{
	lv_obj_t *img = lv_image_create(parent);

	lv_image_set_src(img, src);
	lv_obj_set_pos(img, 0, 0);
	lv_obj_set_size(img, SCREEN_W, SCREEN_H);
	lv_obj_remove_flag(img, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);

	return img;
}

lv_obj_t *ui_glass_card(lv_obj_t *parent, int x, int y, int w, int h,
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
	lv_obj_set_style_border_opa(card,
				    config_dark_theme() ? LV_OPA_60 :
							  LV_OPA_80,
				    0);
	lv_obj_set_style_shadow_width(card, 0, 0);
	lv_obj_set_style_pad_all(card, 0, 0);
	lv_obj_set_style_clip_corner(card, true, 0);
	lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

	return card;
}

lv_obj_t *ui_section(lv_obj_t *parent, int y, const char *title)
{
	lv_obj_t *label = lv_label_create(parent);

	lv_obj_set_pos(label, 40, y);
	lv_obj_set_style_text_font(label, FONT_SECTION, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, title);

	return label;
}

lv_obj_t *ui_settings_section(lv_obj_t *parent, int y, const char *title)
{
	lv_obj_t *label = ui_section(parent, y, title);

	lv_obj_set_style_text_font(label, FONT_ZH, 0);
	return label;
}

void ui_separator(lv_obj_t *parent, int y, int x, int w)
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

lv_obj_t *ui_icon_tile(lv_obj_t *parent, const char *icon, lv_color_t color,
		       int size)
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

ui_row_t ui_row(lv_obj_t *group, int y, int h, const char *icon,
		lv_color_t icon_color, const char *title, const char *value,
		bool chevron)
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
	lv_obj_set_style_text_font(r.title, FONT_PRIMARY, 0);
	lv_obj_set_style_text_color(r.title, theme_text(), 0);
	lv_label_set_text(r.title, title);
	lv_obj_align(r.title, LV_ALIGN_LEFT_MID, icon ? 60 : 20, 0);

	if (value) {
		r.value = lv_label_create(r.row);
		lv_obj_set_style_text_font(r.value, FONT_SECTION, 0);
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

ui_row_t ui_settings_row(lv_obj_t *group, int y, const char *icon,
			 lv_color_t icon_color, const char *title,
			 const char *value, bool chevron)
{
	ui_row_t r = ui_row(group, y, 64, icon, icon_color, title, value,
			    chevron);

	lv_obj_set_style_text_font(r.title, FONT_PRIMARY, 0);
	return r;
}

void ui_empty_state(lv_obj_t *parent, const char *icon, lv_color_t color,
		    const char *title, const char *caption)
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

void ui_empty_state_image(lv_obj_t *parent, const lv_image_dsc_t *src,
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

lv_obj_t *ui_chip(lv_obj_t *parent, int x, int y, int w, const char *text,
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
	return chip;
}

/* ------------------------------------------------------------------ */
/* Standard app screen                                                */
/* ------------------------------------------------------------------ */

static void back_click_cb(lv_event_t *e)
{
	(void)e;
	ui_nav_back();
}

lv_obj_t *ui_std_screen_with_back(const char *title, lv_obj_t **content_out,
				  lv_event_cb_t back_cb, void *user_data)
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
	lv_obj_add_event_cb(back, back_cb ? back_cb : back_click_cb,
			    LV_EVENT_CLICKED, user_data);
	click_input_mark(back);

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
	lv_obj_set_style_bg_opa(gesture,
				config_dark_theme() ? LV_OPA_30 : LV_OPA_20,
				0);
	lv_obj_set_style_radius(gesture, 2, 0);
	lv_obj_set_style_border_width(gesture, 0, 0);
	lv_obj_set_style_pad_all(gesture, 0, 0);
	lv_obj_remove_flag(gesture, LV_OBJ_FLAG_SCROLLABLE);

	if (content_out)
		*content_out = content;

	return scr;
}

lv_obj_t *ui_std_screen(const char *title, lv_obj_t **content_out)
{
	return ui_std_screen_with_back(title, content_out, NULL, NULL);
}

/* ------------------------------------------------------------------ */
/* Debug / placeholders                                               */
/* ------------------------------------------------------------------ */

void ui_debug_log_apply(void)
{
#if LV_USE_SYSMON && LV_USE_PERF_MONITOR
	lv_display_t *disp = lv_display_get_default();

	if (!disp)
		return;
	if (config_debug_master() && config_debug_lvgl())
		lv_sysmon_performance_resume(disp);
	else
		lv_sysmon_performance_pause(disp);
#endif
}

lv_obj_t *ui_placeholder_screen(const char *title,
				const lv_image_dsc_t *icon)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen(title, &content);

	ui_empty_state_image(content, icon, "功能开发中", "敬请期待");

	return scr;
}
