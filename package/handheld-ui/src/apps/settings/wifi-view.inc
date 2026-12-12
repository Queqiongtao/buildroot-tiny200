/* Main-thread LVGL view. No worker stores an LVGL object or page pointer. */
typedef struct wifi_view wifi_view;
typedef struct { wifi_view *view; wifi_ap ap; } wifi_choice;
struct wifi_view {
 lv_obj_t *screen,*content,*status,*toggle,*list,*dialog,*password,*keyboard,*message,*detail;
 lv_timer_t *timer;
 lv_timer_t *key_timer;
 wifi_snapshot snapshot;
 wifi_choice choices[WIFI_MAX];
 wifi_ap selected;
 bool submitting;
 uint64_t connect_cookie;
 uint32_t last_scan;
};
static uint32_t wifi_ui_serial;
static lv_font_t wifi_font;
static lv_font_t wifi_title_font;
static lv_font_t wifi_caption_font;
static lv_font_t wifi_keyboard_font;
static void wifi_fonts_init(void)
{
 wifi_font=ui_font_mi_18;
 wifi_font.fallback=&ui_font_cjk_a;
 wifi_title_font=ui_font_mi_24;
 wifi_title_font.fallback=&ui_font_cjk_a;
 wifi_caption_font=ui_font_mi_16;
 wifi_caption_font.fallback=&ui_font_cjk_a;
 wifi_keyboard_font=ui_font_mi_18;
 wifi_keyboard_font.fallback=&lv_font_montserrat_14;
}
static lv_obj_t *wifi_label(lv_obj_t *parent,const char *text,int x,int y,int width)
{
 lv_obj_t *label=lv_label_create(parent);lv_obj_set_pos(label,x,y);lv_obj_set_width(label,width);
 lv_obj_set_style_text_font(label,&wifi_font,0);lv_obj_set_style_text_color(label,theme_text(),0);lv_label_set_text(label,text);return label;
}
static lv_obj_t *wifi_title_label(lv_obj_t *parent,const char *text,int x,int y,int width)
{
 lv_obj_t *label=lv_label_create(parent);lv_obj_set_pos(label,x,y);lv_obj_set_width(label,width);
 lv_obj_set_style_text_font(label,&wifi_title_font,0);lv_obj_set_style_text_color(label,theme_text(),0);lv_label_set_text(label,text);return label;
}
typedef enum { WIFI_BUTTON_NORMAL, WIFI_BUTTON_PRIMARY, WIFI_BUTTON_DANGER } wifi_button_kind;
static lv_obj_t *wifi_button_kind_create(lv_obj_t *parent,const char *text,int x,int y,int width,
                                          lv_event_cb_t cb,void *data,wifi_button_kind kind)
{
 lv_color_t base=kind==WIFI_BUTTON_PRIMARY?theme_accent():kind==WIFI_BUTTON_DANGER?theme_red():theme_glass_bottom();
 lv_color_t pressed=kind==WIFI_BUTTON_DANGER?lv_color_darken(theme_red(),28):theme_accent();
 lv_obj_t *b=lv_button_create(parent);lv_obj_set_pos(b,x,y);lv_obj_set_size(b,width,44);
 lv_obj_set_style_bg_color(b,base,0);lv_obj_set_style_bg_grad_color(b,kind==WIFI_BUTTON_NORMAL?theme_glass_top():base,0);
 lv_obj_set_style_bg_grad_dir(b,kind==WIFI_BUTTON_NORMAL?LV_GRAD_DIR_VER:LV_GRAD_DIR_NONE,0);
 lv_obj_set_style_radius(b,14,0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,theme_glass_border(),0);
 lv_obj_set_style_shadow_width(b,0,0);lv_obj_set_style_bg_color(b,pressed,LV_STATE_PRESSED);lv_obj_set_style_bg_color(b,pressed,LV_STATE_FOCUSED);lv_obj_set_style_bg_color(b,pressed,LV_STATE_CHECKED);
 lv_obj_set_style_bg_grad_dir(b,LV_GRAD_DIR_NONE,LV_STATE_PRESSED);lv_obj_set_style_bg_grad_dir(b,LV_GRAD_DIR_NONE,LV_STATE_FOCUSED);
 lv_obj_set_style_border_color(b,theme_accent(),LV_STATE_PRESSED);lv_obj_set_style_border_color(b,theme_accent(),LV_STATE_FOCUSED);lv_obj_set_style_border_color(b,theme_accent(),LV_STATE_CHECKED);
 lv_obj_set_style_border_width(b,2,LV_STATE_FOCUSED);lv_obj_set_style_shadow_width(b,8,LV_STATE_PRESSED);lv_obj_set_style_shadow_width(b,8,LV_STATE_FOCUSED);
 lv_obj_set_style_shadow_color(b,theme_accent(),LV_STATE_PRESSED);lv_obj_set_style_shadow_color(b,theme_accent(),LV_STATE_FOCUSED);
 lv_obj_set_style_bg_opa(b,LV_OPA_50,LV_STATE_DISABLED);lv_obj_set_state_trickle(b,true);
 lv_obj_t *l=wifi_label(b,text,0,0,width-8);lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
 lv_obj_set_style_text_color(l,kind==WIFI_BUTTON_NORMAL?theme_text():lv_color_white(),0);
 lv_obj_set_style_text_color(l,lv_color_white(),LV_STATE_PRESSED);lv_obj_set_style_text_color(l,lv_color_white(),LV_STATE_FOCUSED);lv_obj_set_style_text_color(l,lv_color_white(),LV_STATE_CHECKED);
 lv_obj_center(l);
 lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,data);click_input_mark(b);return b;
}
static lv_obj_t *wifi_button(lv_obj_t *parent,const char *text,int x,int y,int width,lv_event_cb_t cb,void *data)
{ return wifi_button_kind_create(parent,text,x,y,width,cb,data,WIFI_BUTTON_NORMAL); }
static lv_obj_t *wifi_primary_button(lv_obj_t *parent,const char *text,int x,int y,int width,lv_event_cb_t cb,void *data)
{ return wifi_button_kind_create(parent,text,x,y,width,cb,data,WIFI_BUTTON_PRIMARY); }
static lv_obj_t *wifi_danger_button(lv_obj_t *parent,const char *text,int x,int y,int width,lv_event_cb_t cb,void *data)
{ return wifi_button_kind_create(parent,text,x,y,width,cb,data,WIFI_BUTTON_DANGER); }
static bool wifi_dispatch(wifi_view *v,wifi_request *r)
{
 r->version=WIFI_VERSION;
 r->cookie=((uint64_t)getpid()<<32)|++wifi_ui_serial;
 if(wifi_send(r)<0){lv_label_set_text(v->status,"WiFi 服务不可用，请稍后重试");return false;}return true;
}
static void wifi_close_dialog(wifi_view *v)
{
 /* Clear password before deleting its storage. LVGL owns the page only on this thread. */
 if(v->key_timer){lv_timer_delete(v->key_timer);v->key_timer=NULL;}
 if(v->password)lv_textarea_set_text(v->password,"");
 if(v->dialog)lv_obj_delete(v->dialog);
 v->dialog=v->password=v->keyboard=v->message=v->detail=NULL;v->submitting=false;
}
static void wifi_dialog_cancel(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);
 if(v->submitting){wifi_request r={.op=WIFI_CANCEL};wifi_dispatch(v,&r);}
 wifi_close_dialog(v);
}
static void wifi_keyboard_clear_focus(lv_timer_t *timer)
{
 wifi_view *v=lv_timer_get_user_data(timer);if(!v||!v->keyboard)return;
 lv_buttonmatrix_set_selected_button(v->keyboard,LV_BUTTONMATRIX_BUTTON_NONE);
 lv_obj_remove_state(v->keyboard,LV_STATE_FOCUSED);
 v->key_timer=NULL;lv_timer_delete(timer);
}
static void wifi_keyboard_release(wifi_view *v)
{
 if(v->key_timer)lv_timer_delete(v->key_timer);
 v->key_timer=lv_timer_create(wifi_keyboard_clear_focus,150,v);
}
static void wifi_password_changed(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);if(!v||!v->password||!v->message||v->submitting)return;
 const char *p=lv_textarea_get_text(v->password);size_t n=strlen(p);
 if(n==0)lv_label_set_text(v->message,"请输入密码 · 8–63 位，或 64 位十六进制密钥");
 else {char text[96];snprintf(text,sizeof(text),"密码长度 %u/64",(unsigned)n);lv_label_set_text(v->message,text);}
}
static void wifi_reveal(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);bool hidden=!lv_textarea_get_password_mode(v->password);
 lv_textarea_set_password_mode(v->password,hidden);
 lv_label_set_text(lv_obj_get_child(lv_event_get_current_target(e),0),hidden?"显示":"隐藏");
}
static void wifi_submit(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);
 if(v->submitting)return;
 wifi_request r={.op=WIFI_CONNECT,.value=-1,.ap=v->selected};
 const char *p=lv_textarea_get_text(v->password);size_t n=strlen(p);
 bool hexkey=n==64;for(size_t i=0;hexkey&&i<n;i++)if(!((p[i]>='0'&&p[i]<='9')||(p[i]>='a'&&p[i]<='f')||(p[i]>='A'&&p[i]<='F')))hexkey=false;
 if(!((n>=8&&n<=63)||hexkey)){lv_label_set_text(v->message,"密码需为 8–63 位字符或 64 位十六进制密钥");return;}
 snprintf(r.password,sizeof(r.password),"%s",p);
 if(wifi_dispatch(v,&r)){
  v->connect_cookie=r.cookie;v->submitting=true;lv_label_set_text(v->message,"正在连接，可以返回；取消将停止本次连接");
  lv_textarea_set_text(v->password,"");lv_obj_add_state(v->password,LV_STATE_DISABLED);lv_obj_set_hidden(v->keyboard,true);
 }
 memset(r.password,0,sizeof(r.password));
}
static void wifi_keyboard_event(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);lv_event_code_t code=lv_event_get_code(e);
 if(code==LV_EVENT_PRESSED){
  if(v->key_timer){lv_timer_delete(v->key_timer);v->key_timer=NULL;}
  lv_obj_add_state(v->keyboard,LV_STATE_FOCUSED);
 } else if(code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST)wifi_keyboard_release(v);
 else if(code==LV_EVENT_READY)wifi_submit(e);
 else if(code==LV_EVENT_CANCEL)wifi_dialog_cancel(e);
}
static void wifi_forget(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);wifi_request r={.op=WIFI_FORGET,.value=v->selected.id};wifi_dispatch(v,&r);wifi_close_dialog(v);
}
static void wifi_reconnect(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);wifi_request r={.op=WIFI_CONNECT,.value=v->selected.id,.ap=v->selected};wifi_dispatch(v,&r);wifi_close_dialog(v);
}
static void wifi_password_dialog(wifi_view *v)
{
 if(v->dialog)wifi_close_dialog(v);
 v->dialog=lv_obj_create(v->screen);lv_obj_set_pos(v->dialog,12,100);lv_obj_set_size(v->dialog,1000,488);
 lv_obj_set_scrollable(v->dialog,false);lv_obj_set_style_bg_color(v->dialog,theme_bg(),0);lv_obj_set_style_radius(v->dialog,20,0);
 lv_obj_set_style_border_width(v->dialog,1,0);lv_obj_set_style_border_color(v->dialog,theme_glass_border(),0);
 wifi_title_label(v->dialog,v->selected.name,8,0,700);
 wifi_button(v->dialog,"取消",832,0,120,wifi_dialog_cancel,v);
 v->password=lv_textarea_create(v->dialog);lv_obj_set_pos(v->password,8,54);lv_obj_set_size(v->password,720,50);
 lv_obj_set_style_text_font(v->password,&wifi_keyboard_font,0);lv_obj_set_style_bg_color(v->password,theme_glass_top(),0);
 lv_obj_set_style_text_color(v->password,theme_text(),0);lv_obj_set_style_border_width(v->password,1,0);
 lv_obj_set_style_border_color(v->password,theme_glass_border(),0);lv_obj_set_style_radius(v->password,12,0);
 lv_obj_set_style_border_width(v->password,2,LV_STATE_FOCUSED);lv_obj_set_style_border_width(v->password,2,LV_STATE_FOCUS_KEY);
 lv_obj_set_style_border_color(v->password,theme_accent(),LV_STATE_FOCUSED);lv_obj_set_style_border_color(v->password,theme_accent(),LV_STATE_FOCUS_KEY);
 lv_obj_set_style_outline_width(v->password,2,LV_STATE_FOCUSED);lv_obj_set_style_outline_width(v->password,2,LV_STATE_FOCUS_KEY);
 lv_obj_set_style_outline_color(v->password,theme_accent(),LV_STATE_FOCUSED);lv_obj_set_style_outline_color(v->password,theme_accent(),LV_STATE_FOCUS_KEY);
 lv_textarea_set_one_line(v->password,true);lv_textarea_set_password_mode(v->password,true);
 lv_textarea_set_max_length(v->password,64);lv_textarea_set_placeholder_text(v->password,"输入密码");
 wifi_button(v->dialog,"显示",740,54,92,wifi_reveal,v);wifi_primary_button(v->dialog,"连接",844,54,108,wifi_submit,v);
 v->message=wifi_label(v->dialog,"请输入密码 · 8–63 位，或 64 位十六进制密钥",8,114,936);
 lv_obj_set_style_text_font(v->message,&wifi_caption_font,0);lv_obj_set_style_text_color(v->message,theme_text2(),0);lv_obj_add_event_cb(v->password,wifi_password_changed,LV_EVENT_VALUE_CHANGED,v);
 v->keyboard=lv_keyboard_create(v->dialog);lv_obj_set_size(v->keyboard,952,278);lv_obj_set_align(v->keyboard,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(v->keyboard,0,162);
 lv_obj_set_style_bg_color(v->keyboard,theme_glass_bottom(),0);lv_obj_set_style_border_width(v->keyboard,1,0);
 lv_obj_set_style_border_color(v->keyboard,theme_glass_border(),0);lv_obj_set_style_radius(v->keyboard,16,0);
 lv_obj_set_style_pad_all(v->keyboard,8,0);lv_obj_set_style_pad_row(v->keyboard,6,0);lv_obj_set_style_pad_column(v->keyboard,6,0);
 lv_obj_set_style_text_font(v->keyboard,&wifi_keyboard_font,LV_PART_ITEMS);
 lv_obj_set_style_bg_color(v->keyboard,theme_glass_top(),LV_PART_ITEMS);lv_obj_set_style_text_color(v->keyboard,theme_text(),LV_PART_ITEMS);
 lv_obj_set_style_border_width(v->keyboard,1,LV_PART_ITEMS);lv_obj_set_style_border_color(v->keyboard,theme_glass_border(),LV_PART_ITEMS);
 lv_obj_set_style_radius(v->keyboard,10,LV_PART_ITEMS);
 lv_obj_set_style_bg_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_PRESSED);
 lv_obj_set_style_text_color(v->keyboard,lv_color_white(),LV_PART_ITEMS|LV_STATE_PRESSED);
 lv_obj_set_style_border_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_PRESSED);
 lv_obj_set_style_shadow_width(v->keyboard,8,LV_PART_ITEMS|LV_STATE_PRESSED);
 lv_obj_set_style_shadow_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_PRESSED);
 lv_obj_set_style_bg_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_FOCUSED);lv_obj_set_style_bg_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_FOCUS_KEY);
 lv_obj_set_style_text_color(v->keyboard,lv_color_white(),LV_PART_ITEMS|LV_STATE_FOCUSED);lv_obj_set_style_text_color(v->keyboard,lv_color_white(),LV_PART_ITEMS|LV_STATE_FOCUS_KEY);
 lv_obj_set_style_border_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_FOCUSED);lv_obj_set_style_border_color(v->keyboard,theme_accent(),LV_PART_ITEMS|LV_STATE_FOCUS_KEY);
 lv_obj_set_style_border_width(v->keyboard,2,LV_PART_ITEMS|LV_STATE_FOCUSED);lv_obj_set_style_border_width(v->keyboard,2,LV_PART_ITEMS|LV_STATE_FOCUS_KEY);
 lv_obj_set_style_bg_color(v->keyboard,theme_pressed(),LV_PART_ITEMS|LV_STATE_CHECKED);
 lv_obj_set_style_text_color(v->keyboard,theme_text(),LV_PART_ITEMS|LV_STATE_CHECKED);
 lv_obj_set_style_bg_opa(v->keyboard,LV_OPA_40,LV_PART_ITEMS|LV_STATE_DISABLED);
 lv_keyboard_set_textarea(v->keyboard,v->password);lv_obj_add_event_cb(v->keyboard,wifi_keyboard_event,LV_EVENT_ALL,v);
}
static void wifi_change_password(lv_event_t *e){wifi_password_dialog(lv_event_get_user_data(e));}
static void wifi_choose(lv_event_t *e)
{
 wifi_choice *choice=lv_event_get_user_data(e);wifi_view *v=choice->view;v->selected=choice->ap;
 if(v->dialog)wifi_close_dialog(v);
 if(v->selected.id<0){
  if(v->selected.security==2){lv_label_set_text(v->status,"暂不支持 WEP、企业认证或仅 WPA3 的网络");return;}
  if(v->selected.security){wifi_password_dialog(v);return;}
  wifi_request r={.op=WIFI_CONNECT,.value=-1,.ap=v->selected};wifi_dispatch(v,&r);return;
 }
 v->dialog=lv_obj_create(v->screen);lv_obj_set_pos(v->dialog,120,140);lv_obj_set_size(v->dialog,784,344);
 lv_obj_set_scrollable(v->dialog,false);lv_obj_set_style_bg_color(v->dialog,theme_bg(),0);
 lv_obj_set_style_radius(v->dialog,20,0);lv_obj_set_style_border_width(v->dialog,1,0);lv_obj_set_style_border_color(v->dialog,theme_glass_border(),0);
 wifi_title_label(v->dialog,v->selected.name,12,12,700);
 v->detail=wifi_label(v->dialog,"",12,62,700);lv_obj_set_style_text_color(v->detail,theme_text2(),0);lv_obj_set_style_text_line_space(v->detail,6,0);
 if(v->selected.id!=v->snapshot.current_id){wifi_request r={.op=WIFI_CONNECT,.value=v->selected.id,.ap=v->selected};wifi_dispatch(v,&r);}
 wifi_primary_button(v->dialog,"连接",12,170,150,wifi_reconnect,v);
 if(v->selected.security==1)wifi_button(v->dialog,"修改密码",178,170,170,wifi_change_password,v);
 wifi_danger_button(v->dialog,"忘记网络",364,170,170,wifi_forget,v);
 wifi_button(v->dialog,"返回",550,170,150,wifi_dialog_cancel,v);
}
static void wifi_refresh(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);wifi_request r={.op=WIFI_SCAN};wifi_dispatch(v,&r);
}
static void wifi_cancel_attempt(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);wifi_request r={.op=WIFI_CANCEL};wifi_dispatch(v,&r);if(v->dialog)wifi_close_dialog(v);
}
static void wifi_toggle_cb(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);wifi_request r={.op=WIFI_ENABLE,.value=lv_obj_has_state(v->toggle,LV_STATE_CHECKED)};wifi_dispatch(v,&r);
}
static void wifi_view_update(lv_timer_t *timer)
{
 wifi_view *v=lv_timer_get_user_data(timer);wifi_snapshot s;int rc=wifi_read(&s);
 int display_state=s.operation_state>=WIFI_WRONG_KEY?s.operation_state:s.state;
 char text[384];snprintf(text,sizeof(text),"%s%s%s%s%s%s",wifi_state_text(display_state),s.ssid[0]?" · ":"",s.ssid,s.ip[0]?" · ":"",s.ip,s.save_error?" · 配置保存失败":"");lv_label_set_text(v->status,text);
 if(s.enabled)lv_obj_add_state(v->toggle,LV_STATE_CHECKED);else lv_obj_remove_state(v->toggle,LV_STATE_CHECKED);
 if(v->detail){
  char details[256];bool current=v->selected.id>=0&&v->selected.id==s.current_id;
  char signal[48];if(v->selected.signal<=-999)snprintf(signal,sizeof(signal),"不在范围内");else snprintf(signal,sizeof(signal),"%d dBm",v->selected.signal);
  snprintf(details,sizeof(details),"%s · %s\nIPv4: %s\n信号: %s",current?wifi_state_text(s.state):s.state==WIFI_ASSOCIATING?wifi_state_text(s.state):"已保存",v->selected.security?"加密网络":"开放网络",current&&s.ip[0]?s.ip:"—",signal);
  lv_label_set_text(v->detail,details);
 }
 if(v->submitting&&v->message&&s.connect_cookie==v->connect_cookie){
  if(s.operation_state==WIFI_CONNECTED){wifi_close_dialog(v);}
  else if(s.operation_state>=WIFI_WRONG_KEY){lv_label_set_text(v->message,wifi_state_text(s.operation_state));v->submitting=false;lv_obj_remove_state(v->password,LV_STATE_DISABLED);lv_obj_set_hidden(v->keyboard,false);}
 }
 if(s.count!=v->snapshot.count||s.current_id!=v->snapshot.current_id||s.enabled!=v->snapshot.enabled||s.present!=v->snapshot.present||s.scanning!=v->snapshot.scanning||memcmp(s.aps,v->snapshot.aps,sizeof(s.aps))){
  lv_obj_clean(v->list);
  int n=s.enabled?s.count:0;
   if(!n){lv_obj_t *empty=wifi_label(v->list,rc<0?"WiFi 服务不可用":!s.enabled?"WiFi 已关闭":!s.present?"请插入 USB WiFi 网卡":s.scanning?"正在扫描附近网络…":"暂无网络，点击刷新",12,34,936);lv_obj_set_style_text_color(empty,theme_text2(),0);lv_obj_set_style_text_align(empty,LV_TEXT_ALIGN_CENTER,0);}
  int current=-1;for(int i=0;i<n;i++)if(s.aps[i].id>=0&&s.aps[i].id==s.current_id){current=i;break;}
  for(int i=0;i<n;i++){
   int j=current<0?i:i==0?current:i<=current?i-1:i;
   wifi_ap *a=&s.aps[j];v->choices[i]=(wifi_choice){.view=v,.ap=*a};
   lv_obj_t *row=lv_button_create(v->list);lv_obj_set_pos(row,0,i*68);lv_obj_set_size(row,936,62);
   lv_obj_set_style_bg_color(row,theme_glass_top(),0);lv_obj_set_style_border_width(row,1,0);lv_obj_set_style_border_color(row,a->id>=0&&a->id==s.current_id?theme_accent():theme_glass_border(),0);
   lv_obj_set_style_bg_color(row,theme_accent(),LV_STATE_PRESSED);lv_obj_set_style_bg_color(row,theme_accent(),LV_STATE_FOCUSED);lv_obj_set_style_bg_color(row,theme_pressed(),LV_STATE_CHECKED);
   lv_obj_set_style_border_color(row,theme_accent(),LV_STATE_PRESSED);lv_obj_set_style_border_color(row,theme_accent(),LV_STATE_FOCUSED);lv_obj_set_style_border_color(row,theme_accent(),LV_STATE_CHECKED);
   lv_obj_set_style_border_width(row,2,LV_STATE_FOCUSED);lv_obj_set_style_border_width(row,2,LV_STATE_CHECKED);
   lv_obj_set_style_shadow_width(row,7,LV_STATE_PRESSED);lv_obj_set_style_shadow_width(row,7,LV_STATE_FOCUSED);lv_obj_set_style_shadow_color(row,theme_accent(),LV_STATE_PRESSED);lv_obj_set_style_shadow_color(row,theme_accent(),LV_STATE_FOCUSED);
   lv_obj_set_style_radius(row,14,0);lv_obj_set_state_trickle(row,true);if(a->id>=0&&a->id==s.current_id)lv_obj_add_state(row,LV_STATE_CHECKED);
   lv_obj_t *name=wifi_title_label(row,a->name,8,0,610);lv_obj_set_style_text_color(name,a->id>=0&&a->id==s.current_id?theme_accent():theme_text(),0);lv_obj_set_style_text_color(name,lv_color_white(),LV_STATE_PRESSED);lv_obj_set_style_text_color(name,lv_color_white(),LV_STATE_FOCUSED);lv_label_set_long_mode(name,LV_LABEL_LONG_DOT);
   char info[160];snprintf(info,sizeof(info),"%s%s%s",a->id>=0&&a->id==s.current_id?"当前网络 · ":a->id>=0?"已保存 · ":"",a->security==2?"不支持的加密":a->security?"加密":"开放",a->signal<=-999?" · 不在范围内":"");
   lv_obj_t *meta=wifi_label(row,info,8,30,720);lv_obj_set_style_text_color(meta,theme_text2(),0);lv_obj_set_style_text_color(meta,lv_color_white(),LV_STATE_PRESSED);lv_obj_set_style_text_color(meta,lv_color_white(),LV_STATE_FOCUSED);
   if(a->signal>-999){snprintf(info,sizeof(info),"信号 %d dBm",a->signal);lv_obj_t *sig=wifi_label(row,info,770,12,150);lv_obj_set_style_text_color(sig,theme_text2(),0);lv_obj_set_style_text_color(sig,lv_color_white(),LV_STATE_PRESSED);lv_obj_set_style_text_color(sig,lv_color_white(),LV_STATE_FOCUSED);}
   lv_obj_add_event_cb(row,wifi_choose,LV_EVENT_CLICKED,&v->choices[i]);
   click_input_mark(row);
  }
 }
 v->snapshot=s;
 if(lv_screen_active()==v->screen&&s.enabled&&s.present&&!s.scanning&&!v->submitting&&s.state!=WIFI_ASSOCIATING&&s.state!=WIFI_DHCP&&lv_tick_elaps(v->last_scan)>20000){wifi_request r={.op=WIFI_SCAN};wifi_dispatch(v,&r);v->last_scan=lv_tick_get();}
}
static void wifi_view_delete(lv_event_t *e)
{
 wifi_view *v=lv_event_get_user_data(e);if(v->timer)lv_timer_delete(v->timer);if(v->key_timer)lv_timer_delete(v->key_timer);
 /* Leaving the page keeps the daemon's connection attempt alive. */
 free(v);
}
static void wifi_open(lv_event_t *e)
{
 (void)e;wifi_view *v=calloc(1,sizeof(*v));if(!v)return;
 v->snapshot.count=-1;v->last_scan=lv_tick_get();v->screen=ui_std_screen("WiFi",&v->content);
 lv_obj_set_user_data(v->screen,v);
 v->toggle=lv_switch_create(v->content);lv_obj_set_pos(v->toggle,28,8);lv_obj_set_size(v->toggle,60,34);
 lv_obj_add_event_cb(v->toggle,wifi_toggle_cb,LV_EVENT_VALUE_CHANGED,v);
 click_input_mark(v->toggle);
 wifi_title_label(v->content,"WiFi",108,12,180);
 wifi_button(v->content,"刷新",704,0,132,wifi_refresh,v);wifi_button(v->content,"取消连接",848,0,148,wifi_cancel_attempt,v);
 v->status=wifi_label(v->content,"读取状态…",28,58,968);
 lv_obj_set_size(v->status,968,42);lv_obj_set_style_bg_color(v->status,theme_glass_top(),0);lv_obj_set_style_bg_opa(v->status,LV_OPA_COVER,0);lv_obj_set_style_border_width(v->status,1,0);lv_obj_set_style_border_color(v->status,theme_glass_border(),0);lv_obj_set_style_radius(v->status,12,0);lv_obj_set_style_pad_left(v->status,14,0);lv_obj_set_style_pad_top(v->status,8,0);
 v->list=lv_obj_create(v->content);lv_obj_set_pos(v->list,24,110);lv_obj_set_size(v->list,976,356);
 lv_obj_set_style_bg_opa(v->list,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(v->list,0,0);lv_obj_set_style_pad_all(v->list,4,0);
 lv_obj_add_event_cb(v->screen,wifi_view_delete,LV_EVENT_DELETE,v);
 v->timer=lv_timer_create(wifi_view_update,750,v);wifi_view_update(v->timer);
 wifi_request r={.op=WIFI_SCAN};wifi_dispatch(v,&r);ui_nav_open(v->screen);
}
