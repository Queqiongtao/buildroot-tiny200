#ifndef HANDHELD_CLICK_INPUT_H
#define HANDHELD_CLICK_INPUT_H
#include <lvgl.h>
/* USER_1 is reserved for controls with an effective click action. */
static inline void click_input_mark(lv_obj_t *obj) { lv_obj_set_user_flag(obj, 0, true); }
void click_input_attach(lv_indev_t *indev);
void click_input_track_slider(lv_obj_t *slider);
#endif
