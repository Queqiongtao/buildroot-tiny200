#define _GNU_SOURCE
#include "wifi.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>
static int hex(int c) { if(c>='0'&&c<='9')return c-'0'; if(c>='a'&&c<='f')return c-'a'+10; if(c>='A'&&c<='F')return c-'A'+10; return -1; }
int wifi_decode(const char *s, unsigned char *out, int max)
{
 int n=0;
 while(*s && n<max) {
  unsigned char c=*s++;
  if(c=='\\' && *s) {
   c=*s++;
   if(c=='x' && s[0] && s[1] && hex(s[0])>=0 && hex(s[1])>=0) { c=hex(s[0])*16+hex(s[1]); s+=2; }
   else if(c=='n')c='\n'; else if(c=='r')c='\r'; else if(c=='t')c='\t'; else if(c=='e')c=27;
  }
  out[n++]=c;
 }
 return n;
}
/* Display valid UTF-8, escape control/invalid bytes. Identity always uses raw bytes. */
void wifi_name(wifi_ap *a)
{
 int i=0,o=0;
 while(i<a->len && o<124) {
  unsigned char c=a->ssid[i];
  int k=c<128?1:c>=0xc2&&c<=0xdf?2:c>=0xe0&&c<=0xef?3:c>=0xf0&&c<=0xf4?4:0;
  int valid=k && i+k<=a->len;
  for(int j=1;valid&&j<k;j++)if((a->ssid[i+j]&0xc0)!=0x80)valid=0;
  if(valid&&k>=3 && ((c==0xe0&&a->ssid[i+1]<0xa0)||(c==0xed&&a->ssid[i+1]>=0xa0)||(c==0xf0&&a->ssid[i+1]<0x90)||(c==0xf4&&a->ssid[i+1]>=0x90)))valid=0;
  if(!valid || c<32 || c==127) { o+=snprintf(a->name+o,sizeof(a->name)-o,"\\x%02x",c); i++; }
  else { memcpy(a->name+o,a->ssid+i,k); i+=k;o+=k; }
 }
 a->name[o]=0;
}
int wifi_parse_scan(char *text, wifi_ap *aps, int max)
{
 int count=0;char *line,*save;
 for(line=strtok_r(text,"\n",&save);line;line=strtok_r(NULL,"\n",&save)) {
  char *f[5],*p=line;int j;
  for(j=0;j<4;j++){f[j]=p;p=strchr(p,'\t');if(!p)break;*p++=0;}
  if(j!=4)continue;
  f[4]=p;
  if(!strchr(f[0],':'))continue;
  wifi_ap a={.id=-1,.signal=atoi(f[2])};
  a.len=wifi_decode(f[4],a.ssid,32);if(!a.len)continue;
  a.security=(strstr(f[3],"WEP")||strstr(f[3],"EAP")||strstr(f[3],"SAE"))?2:0;
  if(strstr(f[3],"PSK"))a.security=1;
  wifi_name(&a);
  for(j=0;j<count;j++)if(aps[j].len==a.len&&aps[j].security==a.security&&!memcmp(aps[j].ssid,a.ssid,a.len))break;
  if(j<count){if(a.signal>aps[j].signal)aps[j]=a;}else if(count<max)aps[count++]=a;
 }
 for(int i=0;i<count;i++)for(int j=i+1;j<count;j++)if(aps[j].signal>aps[i].signal){wifi_ap t=aps[i];aps[i]=aps[j];aps[j]=t;}
 return count;
}
int wifi_read(wifi_snapshot *s)
{
 FILE *f=fopen(WIFI_STATE_FILE,"rb");int ok=0;
 if(f){ok=fread(s,sizeof(*s),1,f)==1&&s->version==WIFI_VERSION&&s->count>=0&&s->count<=WIFI_MAX;fclose(f);}
 if(!ok){memset(s,0,sizeof(*s));s->current_id=-1;s->state=WIFI_ERROR;return -1;}
 struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);
 if((uint64_t)ts.tv_sec>s->updated+20){s->state=WIFI_ERROR;return -1;}return 0;
}
int wifi_send(const wifi_request *r)
{
 int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);if(fd<0)return -1;
 struct sockaddr_un a={.sun_family=AF_UNIX};strcpy(a.sun_path,WIFI_SOCKET);
 int ok=sendto(fd,r,sizeof(*r),MSG_DONTWAIT,(void*)&a,sizeof(a))==(int)sizeof(*r);close(fd);return ok?0:-1;
}
const char *wifi_state_text(int s)
{
 static const char *t[]={"已关闭","未检测到网卡","未连接","正在扫描","正在连接","正在获取 IP","已连接","密码错误","连接超时","获取 IP 失败","服务不可用","不支持此加密方式","密码格式不正确"};
 return s>=0&&s<(int)(sizeof(t)/sizeof(t[0]))?t[s]:t[WIFI_ERROR];
}
