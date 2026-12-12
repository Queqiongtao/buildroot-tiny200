#include <stdlib.h>
#include <time.h>

#include "app.h"
#include "ui_common.h"
#include "ui_theme.h"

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

static lv_obj_t *app_clock_create(app_ctx_t *app_ctx)
{
	(void)app_ctx;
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
	lv_obj_set_style_text_font(ctx->date_label, FONT_SECTION, 0);
	lv_obj_set_style_text_color(ctx->date_label, theme_text2(), 0);
	lv_label_set_text(ctx->date_label, "----/--/--");

	lv_obj_t *tz = lv_label_create(card);
	lv_obj_set_pos(tz, 0, 196);
	lv_obj_set_width(tz, 640);
	lv_obj_set_style_text_align(tz, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(tz, FONT_SECTION, 0);
	lv_obj_set_style_text_color(tz, theme_text3(), 0);
	lv_label_set_text(tz, "北京时间");

	info = ui_glass_card(content, 192, 376, 640, 104, CARD_RADIUS);
	ui_icon_tile(info, UI_ICON_CLOCK, color_hex(0x4A9EFF), 32);
	icon = lv_obj_get_child(info, -1);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 24, 0);
	label = lv_label_create(info);
	lv_obj_set_pos(label, 68, 8);
	lv_obj_set_style_text_font(label, FONT_PRIMARY, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "世界时钟");
	label = lv_label_create(info);
	lv_obj_set_pos(label, 68, 38);
	lv_obj_set_style_text_font(label, FONT_SECTION, 0);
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
	lv_obj_set_pos(label, 388, 8);
	lv_obj_set_style_text_font(label, FONT_PRIMARY, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "闹钟");
	label = lv_label_create(info);
	lv_obj_set_pos(label, 388, 38);
	lv_obj_set_style_text_font(label, FONT_SECTION, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "未设置");

	ctx->timer = lv_timer_create(clock_update, 1000, ctx);
	lv_obj_add_event_cb(scr, clock_delete_cb, LV_EVENT_DELETE, ctx);
	clock_update(ctx->timer);

	return scr;
}

const app_desc_t app_clock_desc = {
	.id = "clock",
	.name = "时钟",
	.icon150 = &img_app_clock_150,
	.kind = APP_PAGE,
	.create = app_clock_create,
};
