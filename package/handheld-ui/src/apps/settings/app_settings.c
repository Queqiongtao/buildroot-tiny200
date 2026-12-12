#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>

#include "app.h"
#include "app_logs.h"
#include "app_settings.h"
#include "audio_route.h"
#include "click-input.h"
#include "click-sound.h"
#include "config.h"
#include "ui_common.h"
#include "ui_nav.h"
#include "ui_theme.h"
#include "wifi.h"
#include "wifi_status.h"

#include "wifi-view.inc"

static lv_obj_t *app_settings_create(app_ctx_t *ctx);

void app_settings_init(void)
{
	wifi_fonts_init();
}

static void volume_cb(lv_event_t *e)
{
	lv_obj_t *slider = lv_event_get_target(e);
	lv_obj_t *label = lv_event_get_user_data(e);
	int v = lv_slider_get_value(slider);

	config_set_volume(v);
	click_sound_set_volume(v);
	config_save();
	lv_label_set_text_fmt(label, "%d%%", v);
	audio_route_set_volume(v);
}

static void click_sound_switch_cb(lv_event_t *e)
{
	bool enabled = lv_obj_has_state(lv_event_get_target(e),
					LV_STATE_CHECKED);

	config_set_click_sound(enabled);
	click_sound_set_enabled(enabled);
	config_save();
	if (enabled && lv_indev_active())
		click_sound_play();
}
static bool theme_reload_pending;
static lv_timer_t *theme_reload_timer;

static void theme_reload_cb(lv_timer_t *t)
{
	theme_reload_pending = false;
	theme_reload_timer = NULL;
	lv_timer_delete(t);
	lv_screen_load_anim(app_settings_create(NULL),
			    LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);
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

	config_set_dark_theme(lv_obj_has_state(sw, LV_STATE_CHECKED));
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
	app_activate(app_find("about"), NULL);
}

static void debug_log_click_cb(lv_event_t *e)
{
	(void)e;
	ui_nav_open(app_logs_create(NULL));
}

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

static lv_obj_t *app_settings_create(app_ctx_t *ctx)
{
	(void)ctx;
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
	click_input_mark(card);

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
	ui_settings_section(content, y, "网络与连接");
	group = ui_glass_card(content, 24, y + 24, 976, 128, CARD_RADIUS);
	r = ui_settings_row(group, 0, UI_ICON_WIFI, color_hex(0x4A9EFF),
		   "WiFi", "未连接", true);
	lv_obj_add_event_cb(r.row, wifi_open, LV_EVENT_CLICKED, NULL);
	click_input_mark(r.row);
	lv_obj_set_style_text_font(r.value, &wifi_font, 0);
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
	ui_separator(group, 63, 60, 900);
	r = ui_settings_row(group, 64, UI_ICON_USB, color_hex(0x00C48C),
		   "USB", "外部供电", false);

	/* display */
	y = 288;
	ui_settings_section(content, y, "显示与亮度");
	group = ui_glass_card(content, 24, y + 24, 976, 128, CARD_RADIUS);
	r = ui_settings_row(group, 0, UI_ICON_MOON, color_hex(0x8B7CFF),
		   "深色模式", NULL, false);
	sw = lv_switch_create(r.row);
	lv_obj_set_size(sw, 52, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(sw, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, theme_accent(),
				  LV_PART_INDICATOR | LV_STATE_CHECKED);
	if (config_dark_theme())
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, theme_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);
	click_input_mark(sw);
	ui_separator(group, 63, 60, 900);
	r = ui_settings_row(group, 64, UI_ICON_SUN, color_hex(0xFF9F0A),
		   "亮度", "未接入", false);

	/* sound */
	y = 456;
	ui_settings_section(content, y, "声音与振动");
	group = ui_glass_card(content, 24, y + 24, 976, 148, CARD_RADIUS);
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
	lv_obj_set_style_text_font(title, FONT_SETTINGS, 0);
	lv_obj_set_style_text_color(title, theme_text(), 0);
	lv_label_set_text(title, "音量");

	vol_label = lv_label_create(row);
	lv_obj_set_style_text_font(vol_label, FONT_ZH, 0);
	lv_obj_set_style_text_color(vol_label, theme_text2(), 0);
	lv_label_set_text_fmt(vol_label, "%d%%", config_volume());
	lv_obj_align(vol_label, LV_ALIGN_RIGHT_MID, -16, -14);

	slider = lv_slider_create(row);
	lv_obj_set_pos(slider, 60, 48);
	lv_obj_set_size(slider, 880, 20);
	lv_slider_set_range(slider, 0, 100);
	lv_slider_set_value(slider, config_volume(), LV_ANIM_OFF);
	lv_obj_set_style_bg_color(slider, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(slider, theme_accent(), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(slider, color_hex(0xFFFFFF), LV_PART_KNOB);
	lv_obj_set_style_border_width(slider, 1, LV_PART_KNOB);
	lv_obj_set_style_border_color(slider, theme_glass_border(),
				      LV_PART_KNOB);
	lv_obj_set_style_border_opa(slider, LV_OPA_60, LV_PART_KNOB);
	lv_obj_add_event_cb(slider, volume_cb, LV_EVENT_VALUE_CHANGED,
			    vol_label);
	click_input_track_slider(slider);

	ui_separator(group, 83, 60, 900);
	r = ui_settings_row(group, 84, UI_ICON_VOLUME, color_hex(0xFF5C8A),
		   "按键音效", NULL, false);
	sw = lv_switch_create(r.row);
	lv_obj_set_size(sw, 52, 30);
	lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(sw, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_color(sw, theme_accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
	if (config_click_sound())
		lv_obj_add_state(sw, LV_STATE_CHECKED);
	lv_obj_add_event_cb(sw, click_sound_switch_cb, LV_EVENT_VALUE_CHANGED, NULL);

	/* system */
	y = 644;
	ui_settings_section(content, y, "系统");
	group = ui_glass_card(content, 24, y + 24, 976, 192, CARD_RADIUS);
	r = ui_settings_row(group, 0, UI_ICON_INFO, color_hex(0x4CD6E8),
		   "关于本机", NULL, true);
	lv_obj_add_event_cb(r.row, about_click_cb, LV_EVENT_CLICKED, NULL);
	click_input_mark(r.row);
	ui_separator(group, 63, 60, 900);
	r = ui_settings_row(group, 64, UI_ICON_MEMORY, color_hex(0x8E93A3),
		   "系统版本", "LVGL 9.6.0", false);
	ui_separator(group, 127, 60, 900);
	r = ui_settings_row(group, 128, UI_ICON_TERMINAL, color_hex(0x00C48C),
		   "调试日志", NULL, true);
	lv_obj_add_event_cb(r.row, debug_log_click_cb, LV_EVENT_CLICKED, NULL);
	click_input_mark(r.row);

	return scr;
}

const app_desc_t app_settings_desc = {
	.id = "settings",
	.name = "设置",
	.icon150 = &img_app_settings_150,
	.kind = APP_PAGE,
	.create = app_settings_create,
};
