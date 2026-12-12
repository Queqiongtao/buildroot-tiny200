#include <stdlib.h>

#include "app.h"
#include "app_logs.h"
#include "click-input.h"
#include "config.h"
#include "ui_common.h"
#include "ui_theme.h"

typedef struct {
	const char *key;
	const char *label;
	const char *caption;
	bool (*get)(void);
	void (*set)(bool);
} debug_log_cat_t;

static const debug_log_cat_t debug_log_cats[] = {
	{ "lvgl", "LVGL 调试日志", "FPS / CPU / render / flush",
	  config_debug_lvgl, config_set_debug_lvgl },
};

static void debug_log_master_cb(lv_event_t *e)
{
	lv_obj_t *sw = lv_event_get_target(e);

	config_set_debug_master(lv_obj_has_state(sw, LV_STATE_CHECKED));
	config_save();
	ui_debug_log_apply();
}

static void debug_log_cat_cb(lv_event_t *e)
{
	const debug_log_cat_t *cat = lv_event_get_user_data(e);
	lv_obj_t *sw = lv_event_get_target(e);

	cat->set(lv_obj_has_state(sw, LV_STATE_CHECKED));
	config_save();
	ui_debug_log_apply();
}

lv_obj_t *app_logs_create(app_ctx_t *ctx)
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

	(void)ctx;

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
	if (config_debug_master())
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, debug_log_master_cb, LV_EVENT_VALUE_CHANGED,
			    NULL);
	click_input_mark(sw);

	y = 120;
	ui_section(content, y, "调试分类");
	group = ui_glass_card(content, 24, y + 24, 976, count * 64,
			      CARD_RADIUS);

	for (i = 0; i < (unsigned int)count; i++) {
		const debug_log_cat_t *cat = &debug_log_cats[i];

		row = lv_obj_create(group);
		lv_obj_set_pos(row, 0, i * 64);
		lv_obj_set_size(row, 976, 64);
		lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

		ui_icon_tile(row, UI_ICON_TERMINAL, color_hex(0x4A9EFF), 32);
		icon = lv_obj_get_child(row, -1);
		lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

		label = lv_label_create(row);
		lv_obj_set_pos(label, 60, 6);
		lv_obj_set_style_text_font(label, FONT_PRIMARY, 0);
		lv_obj_set_style_text_color(label, theme_text(), 0);
		lv_label_set_text(label, cat->label);

		label = lv_label_create(row);
		lv_obj_set_pos(label, 60, 36);
		lv_obj_set_style_text_font(label, FONT_CAPTION, 0);
		lv_obj_set_style_text_color(label, theme_text2(), 0);
		lv_label_set_text(label, cat->caption);

		sw = lv_switch_create(row);
		lv_obj_set_size(sw, 52, 30);
		lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
		lv_obj_set_style_bg_color(sw, theme_glass_bottom(),
					  LV_PART_MAIN);
		lv_obj_set_style_bg_color(sw, theme_accent(),
					  LV_PART_INDICATOR |
					  LV_STATE_CHECKED);
		if (cat->get())
			lv_obj_add_state(sw, LV_STATE_CHECKED);
		lv_obj_add_event_cb(sw, debug_log_cat_cb,
				    LV_EVENT_VALUE_CHANGED, (void *)cat);
		click_input_mark(sw);

		if (i + 1 < (unsigned int)count)
			ui_separator(group, (i + 1) * 64 - 1, 60, 900);
	}

	label = lv_label_create(content);
	lv_obj_set_pos(label, 40, y + 24 + count * 64 + 16);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "后续调试分类会加入此页。");

	label = lv_label_create(content);
	lv_obj_set_pos(label, 40, y + 24 + count * 64 + 38);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "不控制系统内核 printk 日志。");

	return scr;
}
