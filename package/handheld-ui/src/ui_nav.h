#ifndef HANDHELD_UI_NAV_H
#define HANDHELD_UI_NAV_H

#include <lvgl/lvgl.h>

/* Show the home screen without animation (boot path). */
void ui_nav_show_home(void);

/* Show a screen as the root page without animation (startup shortcut). */
void ui_nav_show_root(lv_obj_t *scr);

/* Push/open a screen. Returns 0 on success. */
int ui_nav_open(lv_obj_t *scr);

/* Back to the previous screen, or home. */
void ui_nav_back(void);

/* Ask the main loop to exit (used by full-screen takeover apps). */
void ui_request_exit(void);

#endif /* HANDHELD_UI_NAV_H */
