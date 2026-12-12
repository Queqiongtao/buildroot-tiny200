#ifndef HANDHELD_UI_THEME_H
#define HANDHELD_UI_THEME_H

#include <lvgl/lvgl.h>

#include "ui_images.h"

lv_color_t color_hex(uint32_t v);

lv_color_t theme_bg(void);
lv_color_t theme_text(void);
lv_color_t theme_text2(void);
lv_color_t theme_text3(void);
lv_color_t theme_accent(void);
lv_color_t theme_orange(void);
lv_color_t theme_green(void);
lv_color_t theme_red(void);
lv_color_t theme_glass_top(void);
lv_color_t theme_glass_bottom(void);
lv_color_t theme_glass_border(void);
lv_color_t theme_pressed(void);

const lv_image_dsc_t *theme_home_wallpaper(void);
const lv_image_dsc_t *theme_app_wallpaper(void);

#endif /* HANDHELD_UI_THEME_H */
