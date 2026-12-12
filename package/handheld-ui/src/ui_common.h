#ifndef HANDHELD_UI_COMMON_H
#define HANDHELD_UI_COMMON_H

#include <lvgl/lvgl.h>

#include "click-input.h"
#include "platform.h"
#include "ui_fonts.h"
#include "ui_images.h"
#include "ui_icons.h"
#include "ui_theme.h"

#define SCREEN_W 1024
#define SCREEN_H 600
#define STATUS_H 40
#define CONTENT_Y 112
#define CONTENT_H (SCREEN_H - CONTENT_Y)
#define CARD_RADIUS 24

typedef struct {
	lv_obj_t *row;
	lv_obj_t *title;
	lv_obj_t *value;
} ui_row_t;

lv_obj_t *ui_bg_image(lv_obj_t *parent, const lv_image_dsc_t *src);
lv_obj_t *ui_glass_card(lv_obj_t *parent, int x, int y, int w, int h,
			int radius);
lv_obj_t *ui_section(lv_obj_t *parent, int y, const char *title);
lv_obj_t *ui_settings_section(lv_obj_t *parent, int y, const char *title);
void ui_separator(lv_obj_t *parent, int y, int x, int w);
lv_obj_t *ui_icon_tile(lv_obj_t *parent, const char *icon, lv_color_t color,
		       int size);
ui_row_t ui_row(lv_obj_t *group, int y, int h, const char *icon,
		lv_color_t icon_color, const char *title, const char *value,
		bool chevron);
ui_row_t ui_settings_row(lv_obj_t *group, int y, const char *icon,
			 lv_color_t icon_color, const char *title,
			 const char *value, bool chevron);
void ui_empty_state(lv_obj_t *parent, const char *icon, lv_color_t color,
		    const char *title, const char *caption);
void ui_empty_state_image(lv_obj_t *parent, const lv_image_dsc_t *src,
			  const char *title, const char *caption);
lv_obj_t *ui_chip(lv_obj_t *parent, int x, int y, int w, const char *text,
		  bool active);

lv_obj_t *ui_std_screen(const char *title, lv_obj_t **content_out);
/*
 * Same as ui_std_screen(), but lets an app handle the back button itself.
 * Passing NULL keeps the normal navigation-stack behavior.
 */
lv_obj_t *ui_std_screen_with_back(const char *title, lv_obj_t **content_out,
				  lv_event_cb_t back_cb, void *user_data);
void ui_statusbar(lv_obj_t *scr);

void ui_debug_log_apply(void);

lv_obj_t *ui_placeholder_screen(const char *title,
				const lv_image_dsc_t *icon);

#endif /* HANDHELD_UI_COMMON_H */
