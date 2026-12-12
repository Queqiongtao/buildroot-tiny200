/* Headless LVGL uses the production WiFi view and fonts. */
#include <lvgl.h>
#include "wifi.h"
#include "click-input.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
LV_FONT_DECLARE(ui_font_mi_16);
LV_FONT_DECLARE(ui_font_mi_18);
LV_FONT_DECLARE(ui_font_mi_24);
LV_FONT_DECLARE(ui_font_cjk_a);
LV_FONT_DECLARE(ui_font_cjk_b);
static int dark=1,requests;
static int sounds;
static bool sounds_enabled;
void click_sound_play(void){if(sounds_enabled)sounds++;}
static wifi_snapshot fixture;
static wifi_request last_request;
int wifi_read(wifi_snapshot *s){*s=fixture;return 0;}
int wifi_send(const wifi_request *r){last_request=*r;requests++;return 0;}
static lv_color_t theme_bg(void){return lv_color_hex(dark?0x171b29:0xf1f4fc);}
static lv_color_t theme_text(void){return lv_color_hex(dark?0xf4f5ff:0x172031);}
static lv_color_t theme_text2(void){return lv_color_hex(dark?0xa9aebc:0x646a78);}
static lv_color_t theme_accent(void){return lv_color_hex(dark?0x3d8bff:0x2f6bff);}
static lv_color_t theme_red(void){return lv_color_hex(0xff5c5c);}
static lv_color_t theme_glass_bottom(void){return lv_color_hex(dark?0x343d59:0xdce5f7);}
static lv_color_t theme_glass_top(void){return lv_color_hex(dark?0x282e43:0xffffff);}
static lv_color_t theme_glass_border(void){return lv_color_hex(dark?0x3a4050:0xd6ddea);}
static lv_color_t theme_pressed(void){return lv_color_hex(dark?0x2e3442:0xe7ecf7);}
static lv_obj_t *ui_std_screen(const char *title,lv_obj_t **content)
{
 lv_obj_t *s=lv_obj_create(NULL);lv_obj_set_style_bg_color(s,theme_bg(),0);lv_obj_set_style_text_color(s,theme_text(),0);lv_obj_set_style_text_font(s,&ui_font_mi_18,0);
 lv_obj_t *l=lv_label_create(s);lv_label_set_text(l,title);lv_obj_set_pos(l,80,56);
 *content=lv_obj_create(s);lv_obj_set_pos(*content,0,112);lv_obj_set_size(*content,1024,488);lv_obj_set_style_pad_all(*content,0,0);lv_obj_set_style_bg_opa(*content,0,0);lv_obj_set_style_border_width(*content,0,0);return s;
}
static int ui_nav_open(lv_obj_t *s){lv_screen_load(s);return 0;}
#include "apps/settings/wifi-view.inc"
static unsigned char canvas[1024*600*3],buffer[1024*80*3];
static lv_point_t touch_point;
static lv_indev_state_t touch_state=LV_INDEV_STATE_RELEASED;
static void touch_read(lv_indev_t *indev,lv_indev_data_t *data)
{ (void)indev;data->point=touch_point;data->state=touch_state; }
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
 for(int y=a->y1;y<=a->y2;y++)memcpy(canvas+(y*1024+a->x1)*3,p+(y-a->y1)*(a->x2-a->x1+1)*3,(a->x2-a->x1+1)*3);
 lv_display_flush_ready(d);
}
static void screenshot(const char *name)
{
 lv_refr_now(NULL);FILE *f=fopen(name,"wb");assert(f);fputs("P6\n1024 600\n255\n",f);
 for(int i=0;i<1024*600;i++){fputc(canvas[i*3+2],f);fputc(canvas[i*3+1],f);fputc(canvas[i*3],f);}fclose(f);
}
static lv_obj_t *button(lv_obj_t *p,const char *text)
{
 for(uint32_t i=0;i<lv_obj_get_child_count(p);i++){
  lv_obj_t *c=lv_obj_get_child(p,i);
  if(lv_obj_check_type(c,&lv_label_class)&&!strcmp(lv_label_get_text(c),text))return p;
  lv_obj_t *b=button(c,text);if(b)return b;
 }return NULL;
}
static void click(lv_obj_t *p,const char *text){lv_obj_t *b=button(p,text);assert(b);lv_obj_send_event(b,LV_EVENT_CLICKED,NULL);}
int main(int argc,char **argv)
{
 (void)argc;(void)argv;lv_init();wifi_fonts_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB888);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
 lv_indev_t *touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(touch,touch_read);lv_indev_set_display(touch,d);
 click_input_attach(touch);
 lv_obj_t *probe_screen=lv_obj_create(NULL),*probe=lv_button_create(probe_screen);
 lv_obj_set_pos(probe,50,50);lv_obj_set_size(probe,120,80);click_input_mark(probe);
 lv_screen_load(probe_screen);lv_obj_update_layout(probe_screen);
 touch_point=(lv_point_t){80,80};touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(sounds==0);
 sounds_enabled=true;touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(sounds==1);
 lv_obj_add_state(probe,LV_STATE_DISABLED);touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(sounds==1);
 touch_point=(lv_point_t){400,400};touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(sounds==1);
 lv_obj_send_event(probe,LV_EVENT_CLICKED,NULL);assert(sounds==1);
 lv_obj_t *slider=lv_slider_create(probe_screen);lv_obj_set_pos(slider,200,100);lv_obj_set_size(slider,240,30);lv_slider_set_value(slider,0,LV_ANIM_OFF);click_input_track_slider(slider);lv_obj_update_layout(probe_screen);
 touch_point=(lv_point_t){380,115};touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(lv_slider_get_value(slider)>0&&sounds==2);
 lv_obj_t *blank=lv_obj_create(NULL);lv_screen_load(blank);lv_obj_delete(probe_screen);lv_obj_delete(blank);
 fixture.version=WIFI_VERSION;fixture.enabled=fixture.present=1;fixture.state=WIFI_IDLE;fixture.current_id=-1;fixture.count=3;
 const char *names[]={"中文测试 WiFi \\\"","Home network","Cafe"};
 for(int i=0;i<3;i++){fixture.aps[i].len=strlen(names[i]);memcpy(fixture.aps[i].ssid,names[i],fixture.aps[i].len);strcpy(fixture.aps[i].name,names[i]);fixture.aps[i].signal=-40-i*15;fixture.aps[i].id=i==1?7:-1;fixture.aps[i].security=i<2;}
 for(int theme=0;theme<2;theme++){
  dark=theme==0;wifi_open(NULL);wifi_view *v=lv_obj_get_user_data(lv_screen_active());assert(last_request.op==WIFI_SCAN);
  screenshot(dark?"wifi-dark.ppm":"wifi-light.ppm");
  lv_obj_t *row=button(v->screen,names[0]);assert(row);lv_obj_add_state(row,LV_STATE_PRESSED);lv_tick_inc(300);lv_timer_handler();
  assert(lv_color_to_u32(lv_obj_get_style_bg_color(row,0))==lv_color_to_u32(theme_accent()));
  assert(lv_obj_has_state(lv_obj_get_child(row,0),LV_STATE_PRESSED));lv_obj_remove_state(row,LV_STATE_PRESSED);
  fixture.current_id=7;wifi_view_update(v->timer);row=button(v->screen,names[1]);assert(row&&lv_obj_has_state(row,LV_STATE_CHECKED));
  fixture.current_id=-1;wifi_view_update(v->timer);
  click(v->screen,names[0]);assert(v->password&&lv_textarea_get_password_mode(v->password));
  lv_obj_update_layout(v->screen);lv_area_t ka;lv_obj_get_coords(v->keyboard,&ka);assert(ka.y1>=100&&ka.y2<600);
  touch_point=(lv_point_t){ka.x1+130,ka.y1+35};touch_state=LV_INDEV_STATE_PRESSED;lv_indev_read(touch);
  assert(lv_obj_has_state(v->keyboard,LV_STATE_PRESSED));assert(lv_buttonmatrix_get_selected_button(v->keyboard)!=LV_BUTTONMATRIX_BUTTON_NONE);
  screenshot(dark?"wifi-key-pressed-dark.ppm":"wifi-key-pressed-light.ppm");
  int before_sound=sounds;touch_state=LV_INDEV_STATE_RELEASED;lv_indev_read(touch);assert(sounds==before_sound+1);assert(v->key_timer&&lv_obj_has_state(v->keyboard,LV_STATE_FOCUSED));
  assert(!strcmp(lv_textarea_get_text(v->password),"q"));lv_tick_inc(100);lv_timer_handler();assert(v->key_timer&&lv_obj_has_state(v->keyboard,LV_STATE_FOCUSED));
  lv_tick_inc(60);lv_timer_handler();
  assert(!v->key_timer&&!lv_obj_has_state(v->keyboard,LV_STATE_FOCUSED));assert(lv_buttonmatrix_get_selected_button(v->keyboard)==LV_BUTTONMATRIX_BUTTON_NONE);
  lv_textarea_set_text(v->password,"a\"b\\c$`123");assert(strstr(lv_label_get_text(v->message),"10/64"));click(v->dialog,"显示");assert(!lv_textarea_get_password_mode(v->password));
  assert(button(v->dialog,"隐藏"));click(v->dialog,"隐藏");assert(lv_textarea_get_password_mode(v->password));click(v->dialog,"显示");
  screenshot(dark?"wifi-password-dark.ppm":"wifi-password-light.ppm");
  click(v->dialog,"连接");assert(v->submitting&&last_request.op==WIFI_CONNECT&&!strcmp(last_request.password,"a\"b\\c$`123"));assert(!lv_textarea_get_text(v->password)[0]);
  fixture.state=WIFI_CONNECTED;fixture.connect_cookie=0;wifi_view_update(v->timer);assert(v->submitting&&v->dialog); /* old connection must not complete the new request */
  fixture.connect_cookie=last_request.cookie;fixture.state=WIFI_WRONG_KEY;fixture.operation_state=WIFI_WRONG_KEY;wifi_view_update(v->timer);assert(!v->submitting&&!lv_obj_has_state(v->password,LV_STATE_DISABLED));
  lv_textarea_set_text(v->password,"new-password");click(v->dialog,"连接");click(v->dialog,"取消");assert(!v->dialog&&last_request.op==WIFI_CANCEL);
  click(v->screen,names[1]);click(v->dialog,"连接");assert(last_request.value==7&&last_request.op==WIFI_CONNECT);
  click(v->screen,names[1]);click(v->dialog,"忘记网络");assert(last_request.value==7&&last_request.op==WIFI_FORGET);
  click(v->screen,names[2]);assert(last_request.op==WIFI_CONNECT&&!last_request.password[0]&&!last_request.ap.security);
  click(v->screen,names[0]);wifi_keyboard_release(v);assert(v->key_timer);lv_textarea_set_text(v->password,"password123");click(v->dialog,"连接");int count=requests;
  lv_obj_t *blank=lv_obj_create(NULL);lv_screen_load(blank);lv_obj_delete(v->screen);assert(requests==count); /* navigating away never cancels */
  lv_tick_inc(2000);lv_timer_handler();lv_obj_delete(blank);fixture.state=WIFI_IDLE;fixture.operation_state=WIFI_IDLE;
 }
 for(int i=0;i<40;i++){wifi_open(NULL);lv_obj_t *s=lv_screen_active(),*blank=lv_obj_create(NULL);lv_screen_load(blank);lv_obj_delete(s);lv_tick_inc(1000);lv_timer_handler();lv_obj_delete(blank);}
 puts("UI: dark/light list, touch press and 150ms release feedback, password length and reveal, wrong-key retry, cancel, saved connect, forget, open network, timer cleanup, 40 page lifecycles passed");return 0;
}
