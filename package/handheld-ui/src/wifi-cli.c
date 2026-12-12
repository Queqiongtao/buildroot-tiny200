#include "wifi.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(int argc,char **argv)
{
 wifi_request r={.version=WIFI_VERSION,.value=-1};
 if(argc==1||!strcmp(argv[1],"status")){
  wifi_snapshot s;if(wifi_read(&s)<0){fprintf(stderr,"WiFi service unavailable\n");return 1;}
  printf("%s\nSSID: %s\nIPv4: %s\n",wifi_state_text(s.state),s.ssid,s.ip);
  if(s.operation_state>=WIFI_WRONG_KEY)printf("Last request: %s\n",wifi_state_text(s.operation_state));
  if(s.save_error)puts("Configuration save failed");
  for(int i=0;i<s.count;i++)printf("%d\t%d dBm\t%s\t%s\n",s.aps[i].id,s.aps[i].signal,s.aps[i].security?"secured":"open",s.aps[i].name);
  return 0;
 }
 if(!strcmp(argv[1],"scan"))r.op=WIFI_SCAN;
 else if(!strcmp(argv[1],"cancel"))r.op=WIFI_CANCEL;
 else if(!strcmp(argv[1],"on")||!strcmp(argv[1],"off")){r.op=WIFI_ENABLE;r.value=!strcmp(argv[1],"on");}
 else if(!strcmp(argv[1],"forget")&&argc==3){r.op=WIFI_FORGET;r.value=atoi(argv[2]);}
 else if(!strcmp(argv[1],"connect")&&argc>=3){
  r.op=WIFI_CONNECT;r.ap.len=strlen(argv[2]);if(r.ap.len<1||r.ap.len>32)return 2;memcpy(r.ap.ssid,argv[2],r.ap.len);
  if(argc==4){if(strlen(argv[3])>64)return 2;snprintf(r.password,sizeof(r.password),"%s",argv[3]);}
  else if(argc==5&&!strcmp(argv[3],"--password-stdin")){if(!fgets(r.password,sizeof(r.password),stdin))return 2;r.password[strcspn(r.password,"\r\n")]=0;}
  else if(argc!=3)return 2;
  r.ap.security=r.password[0]?1:0;
 }else{fprintf(stderr,"Usage: wifi-ctl status|scan|on|off|cancel|forget ID|connect SSID [password | --password-stdin -]\n");return 2;}
 int rc=wifi_send(&r);memset(r.password,0,sizeof(r.password));if(rc<0){fprintf(stderr,"WiFi service unavailable\n");return 1;}puts("WiFi request queued; use wifi-status to inspect progress.");return 0;
}
