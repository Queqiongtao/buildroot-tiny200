#ifndef HANDHELD_UI_FONTS_H
#define HANDHELD_UI_FONTS_H

#include <lvgl/lvgl.h>

LV_FONT_DECLARE(ui_font_cjk_a);
LV_FONT_DECLARE(ui_font_cjk_b);
LV_FONT_DECLARE(ui_font_mi_16);
LV_FONT_DECLARE(ui_font_mi_18);
LV_FONT_DECLARE(ui_font_mi_24);
LV_FONT_DECLARE(ui_font_mi_48);
LV_FONT_DECLARE(ui_font_icon_22);
LV_FONT_DECLARE(ui_font_icon_44);

/*
 * Typography scale, modeled on the settings page:
 *   48 display, 24 primary, 18 secondary, 16 caption.
 * The old names stay as aliases while pages migrate.
 */
#define FONT_DISPLAY   (&ui_font_mi_48)
#define FONT_PRIMARY   (&ui_font_mi_24)
#define FONT_SECTION   (&ui_font_mi_18)
#define FONT_CAPTION   (&ui_font_mi_16)
#define FONT_ACTION    (&ui_font_mi_18)
#define FONT_KEYPAD    (&ui_font_mi_24)

#define FONT_SMALL    FONT_CAPTION
#define FONT_ZH       FONT_SECTION
#define FONT_SETTINGS FONT_PRIMARY
#define FONT_APP      FONT_PRIMARY
#define FONT_TITLE    FONT_PRIMARY
#define FONT_KEY      FONT_KEYPAD
#define FONT_NUM      FONT_DISPLAY
#define FONT_ICON     (&ui_font_icon_22)
#define FONT_ICON_BIG (&ui_font_icon_44)

#endif /* HANDHELD_UI_FONTS_H */
