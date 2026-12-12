/* Fake supplicant: exercises the actual manager state machine without hardware. */
#define main manager_entry
#define WIFI_TEST 1
#include "wifi-manager.c"
#undef main
#include <assert.h>
struct wpa_ctrl { int dummy; } fake;
struct profile { int exists; char ssid[65],key[140],mgmt[24],tag[64]; } profiles[32];
static int next_id=1,selected=-1,completed,saves,fail_save;
static char event[512];
static void reply(char *out,size_t *len,const char *s){size_t n=strlen(s);if(n>*len)n=*len;memcpy(out,s,n);*len=n;}
struct wpa_ctrl *wpa_ctrl_open(const char *p){(void)p;return &fake;}
void wpa_ctrl_close(struct wpa_ctrl *p){(void)p;}
int wpa_ctrl_attach(struct wpa_ctrl *p){(void)p;return 0;}
int wpa_ctrl_pending(struct wpa_ctrl *p){(void)p;return event[0]!=0;}
int wpa_ctrl_recv(struct wpa_ctrl *p,char *out,size_t *len){(void)p;reply(out,len,event);event[0]=0;return 0;}
int wpa_ctrl_request(struct wpa_ctrl *p,const char *input,size_t size,char *out,size_t *len,void (*cb)(char *,size_t))
{
 (void)p;(void)cb;char cmd[1024],response[4096]="OK\n";assert(size<sizeof(cmd));memcpy(cmd,input,size);cmd[size]=0;int id;char key[64];
 if(!strcmp(cmd,"LIST_NETWORKS")){
  strcpy(response,"network id\tssid\tbssid\tflags\n");for(int i=0;i<next_id;i++)if(profiles[i].exists){char line[256];snprintf(line,sizeof(line),"%d\tname\tany\t\n",i);strcat(response,line);}
 }else if(sscanf(cmd,"GET_NETWORK %d %63s",&id,key)==2){
  assert(id>=0&&id<32);
  if(!strcmp(key,"ssid"))snprintf(response,sizeof(response),"%s\n",profiles[id].ssid);
  else if(!strcmp(key,"key_mgmt"))snprintf(response,sizeof(response),"%s\n",profiles[id].mgmt);
  else if(!strcmp(key,"id_str")&&profiles[id].tag[0])snprintf(response,sizeof(response),"%s\n",profiles[id].tag);
  else strcpy(response,"FAIL\n");
 }else if(!strcmp(cmd,"ADD_NETWORK")){assert(next_id<32);profiles[next_id].exists=1;snprintf(response,sizeof(response),"%d\n",next_id++);}
 else if(!strncmp(cmd,"SET_NETWORK ",12)){
  int offset=0;assert(sscanf(cmd,"SET_NETWORK %d %63s %n",&id,key,&offset)==2);char *v=cmd+offset;
  if(!strcmp(key,"ssid"))snprintf(profiles[id].ssid,sizeof(profiles[id].ssid),"%s",v);
  if(!strcmp(key,"psk"))snprintf(profiles[id].key,sizeof(profiles[id].key),"%s",v);
  if(!strcmp(key,"key_mgmt"))snprintf(profiles[id].mgmt,sizeof(profiles[id].mgmt),"%s",v);
  if(!strcmp(key,"id_str"))snprintf(profiles[id].tag,sizeof(profiles[id].tag),"%s",v);
 }else if(sscanf(cmd,"REMOVE_NETWORK %d",&id)==1){profiles[id].exists=0;if(selected==id)selected=-1;}
 else if(sscanf(cmd,"SELECT_NETWORK %d",&id)==1){assert(profiles[id].exists);selected=id;}
 else if(!strcmp(cmd,"DISCONNECT"))completed=0;
 else if(!strcmp(cmd,"SAVE_CONFIG")){saves++;if(fail_save)strcpy(response,"FAIL\n");}
 else if(!strcmp(cmd,"STATUS")){
  if(completed)snprintf(response,sizeof(response),"wpa_state=COMPLETED\nid=%d\nssid=Test\\x20AP\nbssid=00:11:22:33:44:55\n",selected);
  else strcpy(response,"wpa_state=DISCONNECTED\n");
 }else if(!strcmp(cmd,"SCAN_RESULTS"))strcpy(response,"bssid / frequency / signal level / flags / ssid\n");
 reply(out,len,response);return 0;
}
static wifi_request connect_to(const char *name,const char *password)
{
 wifi_request r={.version=WIFI_VERSION,.op=WIFI_CONNECT,.value=-1};r.ap.len=strlen(name);memcpy(r.ap.ssid,name,r.ap.len);r.ap.security=1;snprintf(r.password,sizeof(r.password),"%s",password);return r;
}
int main(void)
{
 umask(077);ctrl=events=&fake;state.enabled=1;state.current_id=-1;state.state=WIFI_IDLE;
 FILE *f=fopen(CONF,"w");assert(f);fputs("ctrl_interface=/tmp/wpa\nupdate_config=0\nnetwork={\n ssid=\"Old\"\n psk=\"old-password\"\n}\n",f);fclose(f);
 assert(prepare_config()==0);char conf[1024];f=fopen(CONF,"r");size_t n=fread(conf,1,sizeof(conf)-1,f);conf[n]=0;fclose(f);assert(strstr(conf,"old-password")&&strstr(conf,"update_config=1")&&!strstr(conf,"update_config=0"));struct stat st;assert(!stat(CONF,&st)&&(st.st_mode&0777)==0600);
 profiles[0].exists=1;strcpy(profiles[0].ssid,"54657374204150");strcpy(profiles[0].mgmt,"WPA-PSK");strcpy(profiles[0].key,"\"old-password\"");networks();assert(nsaved==1);
 wifi_request r=connect_to("Test AP","a\"b\\c$`123");request(&r);assert(pending==1&&replace==0&&saves==0);assert(!strcmp(profiles[1].key,"\"a\"b\\c$`123\""));assert(!strcmp(profiles[0].key,"\"old-password\""));assert(r.password[0]==0);
 strcpy(event,"<3>CTRL-EVENT-SSID-TEMP-DISABLED id=99 reason=WRONG_KEY");event_poll();assert(pending==1);
 strcpy(event,"<3>CTRL-EVENT-SSID-TEMP-DISABLED id=1 reason=WRONG_KEY");event_poll();assert(state.state==WIFI_WRONG_KEY&&pending==-1&&profiles[0].exists&&!profiles[1].exists&&saves==0);
 r=connect_to("Test AP","new-password");request(&r);assoc_deadline=now()-1;poll_status();assert(state.state==WIFI_TIMEOUT&&profiles[0].exists&&!profiles[2].exists&&saves==0);
 r=connect_to("Test AP","new-password");request(&r);wifi_request cancel={.version=WIFI_VERSION,.op=WIFI_CANCEL};request(&cancel);assert(!attempt&&profiles[0].exists&&!profiles[3].exists&&saves==0);
 r=connect_to("Test AP","new-password");request(&r);int new_id=pending;completed=1;poll_status();assert(state.state==WIFI_DHCP&&saves==1&&!profiles[0].exists&&profiles[new_id].exists&&pending==-1);assert(!strcmp(profiles[new_id].tag,"\"\""));
 f=fopen("/var/run/wifi-lease","w");assert(f);fprintf(f,"%u 192.168.1.55\n",token-1);fclose(f);poll_status();assert(state.state==WIFI_DHCP);
 f=fopen("/var/run/wifi-lease","w");fprintf(f,"%u 192.168.1.55\n",token);fclose(f);poll_status();assert(state.state==WIFI_CONNECTED&&!strcmp(state.ip,"192.168.1.55"));
 unlink("/var/run/wifi-lease");poll_status();assert(!state.ip[0]&&state.state==WIFI_DHCP);
 r=connect_to("Other AP","other-password");request(&r);completed=1;poll_status();assert(state.state==WIFI_DHCP&&saves==2&&profiles[new_id].exists);dhcp_deadline=now()-1;poll_status();assert(state.state==WIFI_DHCP_FAILED&&profiles[selected].exists&&saves==2);
 int other=selected;fail_save=1;r=(wifi_request){.version=WIFI_VERSION,.op=WIFI_FORGET,.value=new_id};request(&r);assert(!profiles[new_id].exists&&profiles[other].exists&&state.save_error);
 r=(wifi_request){.version=WIFI_VERSION,.op=WIFI_ENABLE,.value=0};request(&r);assert(!state.enabled&&state.state==WIFI_OFF&&!state.ip[0]&&!ctrl);
 puts("backend: migration, permissions, staged credentials, special password, event identity, timeout, cancellation, fresh DHCP, multi-profile, forget/save failure, disable passed");
 wifi_ap aps[8];char scanbuf[]="bssid / frequency / signal level / flags / ssid\n00:01:02:03:04:05\t2412\t-70\t[WPA2-PSK-CCMP][ESS]\tTest\\x20AP\n00:01:02:03:04:06\t2437\t-42\t[WPA2-PSK-CCMP][ESS]\tTest AP\n00:01:02:03:04:07\t2412\t-60\t[ESS]\tTest AP\n00:01:02:03:04:08\t2412\t-50\t[WPA2-EAP-CCMP][ESS]\t中文\\\\\\\"\n";
 assert(wifi_parse_scan(scanbuf,aps,8)==3&&aps[0].signal==-42&&aps[0].security==1);assert(!strcmp(aps[1].name,"中文\\\""));
 wifi_ap invalid={.ssid={0xff,0,0xe0,0x80,0x80},.len=5};wifi_name(&invalid);assert(strstr(invalid.name,"\\xff\\x00"));
 puts("parser: duplicate BSS, security identity, Chinese, spaces, quotes/backslashes, invalid UTF-8 passed");return 0;
}
