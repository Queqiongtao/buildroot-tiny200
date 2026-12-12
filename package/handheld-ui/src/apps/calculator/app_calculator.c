#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ui_common.h"
#include "ui_theme.h"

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

static lv_obj_t *app_calculator_create(app_ctx_t *ctx)
{
	(void)ctx;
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
		click_input_mark(btn);

		label = lv_label_create(btn);
		lv_label_set_text(label, key);
		lv_obj_set_style_text_font(label, FONT_KEY, 0);
		lv_obj_set_style_text_color(label, text_color, 0);
		lv_obj_center(label);
	}

	return scr;
}

const app_desc_t app_calculator_desc = {
	.id = "calculator",
	.name = "计算器",
	.icon150 = &img_app_calc_150,
	.kind = APP_PAGE,
	.create = app_calculator_create,
};
