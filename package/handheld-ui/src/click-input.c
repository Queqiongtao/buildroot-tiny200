#include "click-input.h"
#include "click-sound.h"
static lv_obj_t *slider_obj;
static int32_t slider_start;
static void click_input_event(lv_event_t *event)
{
 lv_event_code_t code = lv_event_get_code(event);
 lv_indev_t *indev = lv_event_get_target(event);
 lv_obj_t *obj = lv_event_get_param(event);
 if (!obj) return;
 if (code == LV_EVENT_PRESSED) {
  slider_obj = NULL;
  if (lv_obj_check_type(obj, &lv_slider_class)) {
   slider_obj = obj; slider_start = lv_slider_get_value(obj);
  }
  return;
 }
 if (code == LV_EVENT_PRESS_LOST) { slider_obj = NULL; return; }
 if (code == LV_EVENT_RELEASED && lv_obj_check_type(obj, &lv_keyboard_class)) {
  uint32_t id = lv_buttonmatrix_get_selected_button(obj);
  if (id != LV_BUTTONMATRIX_BUTTON_NONE && !lv_indev_get_scroll_obj(indev) &&
      !lv_obj_has_state(obj, LV_STATE_DISABLED) &&
      !lv_buttonmatrix_has_button_ctrl(obj, id, LV_BUTTONMATRIX_CTRL_DISABLED) &&
      !lv_buttonmatrix_has_button_ctrl(obj, id, LV_BUTTONMATRIX_CTRL_HIDDEN)) click_sound_play();
  return;
 }
 if (code == LV_EVENT_CLICKED && lv_obj_get_user_flag(obj, 0) &&
     !lv_obj_has_state(obj, LV_STATE_DISABLED)) click_sound_play();
}
static void slider_release(lv_event_t *event)
{
 lv_obj_t *obj = lv_event_get_current_target(event);
 if (obj != slider_obj) return;
 if (lv_event_get_code(event) == LV_EVENT_RELEASED && lv_indev_active() &&
     lv_slider_get_value(obj) != slider_start && !lv_obj_has_state(obj, LV_STATE_DISABLED)) click_sound_play();
 slider_obj = NULL;
}
void click_input_track_slider(lv_obj_t *slider)
{
 lv_obj_add_event_cb(slider, slider_release, LV_EVENT_RELEASED, NULL);
 lv_obj_add_event_cb(slider, slider_release, LV_EVENT_PRESS_LOST, NULL);
}
void click_input_attach(lv_indev_t *indev)
{
 if (indev) lv_indev_add_event_cb(indev, click_input_event, LV_EVENT_ALL, NULL);
}
