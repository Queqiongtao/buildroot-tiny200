#define _GNU_SOURCE
#include "wifi.h"
#include <wpa_ctrl.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/wait.h>
#define CONF "/etc/wpa_supplicant.conf"
#define CTRL "/var/run/wpa_supplicant/wlan0"
#define DISABLED "/etc/wifi-disabled"
static wifi_snapshot state;
static struct wpa_ctrl *ctrl,*events;
static wifi_ap saved[WIFI_MAX];
static int nsaved, pending=-1, replace=-1, previous=-1, link_id=-1, target=-1;
static pid_t dhcp;
static unsigned token;
static char link_bssid[32];
static time_t assoc_deadline,dhcp_deadline,scan_deadline;
static int attempt;
static volatile sig_atomic_t stopping;
static time_t now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec;}
static void stop_signal(int sig){(void)sig;stopping=1;}
static int command(char *out,size_t cap,const char *fmt,...)
{
 char cmd[512];va_list ap;va_start(ap,fmt);vsnprintf(cmd,sizeof(cmd),fmt,ap);va_end(ap);
 size_t n=cap-1;if(!ctrl||wpa_ctrl_request(ctrl,cmd,strlen(cmd),out,&n,NULL)<0){out[0]=0;return -1;}
 out[n]=0;return !strncmp(out,"FAIL",4)?-1:0;
}
static int call(const char *fmt,...)
{
 char cmd[512],out[64];va_list ap;va_start(ap,fmt);vsnprintf(cmd,sizeof(cmd),fmt,ap);va_end(ap);
 return command(out,sizeof(out),"%s",cmd);
}
static int field(const char *text,const char *key,char *out,size_t cap)
{
 size_t n=strlen(key);const char *p=text;
 while(p&&*p){if(!strncmp(p,key,n)&&p[n]=='='){p+=n+1;size_t k=strcspn(p,"\r\n");if(k>=cap)k=cap-1;memcpy(out,p,k);out[k]=0;return 1;}p=strchr(p,'\n');if(p)p++;}
 out[0]=0;return 0;
}
static int run(char *const args[])
{
#ifdef WIFI_TEST
 (void)args;return 0;
#else
 pid_t p=fork();if(!p){int fd=open("/dev/null",O_RDWR);if(fd>=0){dup2(fd,0);dup2(fd,1);dup2(fd,2);}execv(args[0],args);_exit(127);}if(p<0)return -1;
 int status;while(waitpid(p,&status,0)<0){if(errno!=EINTR)return -1;}return WIFEXITED(status)&&WEXITSTATUS(status)==0?0:-1;
#endif
}
static int atomic_write(const char *path,const void *data,size_t len)
{
 char tmp[160];snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);if(fd<0)return -1;
 if(fchmod(fd,0600)<0){close(fd);unlink(tmp);return -1;}
 int ok=write(fd,data,len)==(ssize_t)len&&fsync(fd)==0;close(fd);
 if(ok&&rename(tmp,path)==0)return 0;
 unlink(tmp);return -1;
}
static void publish(void)
{
 state.version=WIFI_VERSION;state.updated=now();
 /* Runtime snapshot contains no credentials. Atomic rename keeps UI reads bounded. */
 atomic_write(WIFI_STATE_FILE,&state,sizeof(state));
}
static int same(const wifi_ap *a,const wifi_ap *b){return a->len==b->len&&a->security==b->security&&!memcmp(a->ssid,b->ssid,a->len);}
static int valid_hex(const char *s){for(;*s;s++)if(!((*s>='0'&&*s<='9')||(*s>='a'&&*s<='f')||(*s>='A'&&*s<='F')))return 0;return 1;}
static void networks(void)
{
 char buf[16384],out[256],*line,*save;nsaved=0;
 if(command(buf,sizeof(buf),"LIST_NETWORKS")<0)return;
 line=strtok_r(buf,"\n",&save);
 while((line=strtok_r(NULL,"\n",&save))&&nsaved<WIFI_MAX){
  char *end;int id=strtol(line,&end,10);if(*end!='\t'||id==pending)continue;
  wifi_ap a={.id=id,.signal=-999};
  if(command(out,sizeof(out),"GET_NETWORK %d id_str",id)==0&&!strcmp(out,"\"wifi-pending\"\n")){call("REMOVE_NETWORK %d",id);continue;}
  if(command(out,sizeof(out),"GET_NETWORK %d ssid",id)<0)continue;
  size_t len=strcspn(out,"\r\n");out[len]=0;
  if(out[0]=='"'&&len>=2){out[len-1]=0;a.len=len-2;if(a.len>32)continue;memcpy(a.ssid,out+1,a.len);}
  else if(len<=64&&len%2==0&&valid_hex(out)){a.len=len/2;for(int j=0;j<a.len;j++){char pair[3]={out[j*2],out[j*2+1],0};a.ssid[j]=strtoul(pair,NULL,16);}}
  if(a.len<1)continue;
  if(command(out,sizeof(out),"GET_NETWORK %d key_mgmt",id)<0)continue;
  a.security=strstr(out,"WPA-PSK")?1:strstr(out,"NONE")?0:2;
  /* WEP uses NONE too, but isn't an open network. */
  if(!a.security && command(out,sizeof(out),"GET_NETWORK %d wep_key0",id)==0)a.security=2;
  wifi_name(&a);saved[nsaved++]=a;
 }
}
static void merge_saved(void)
{
 for(int i=0;i<state.count;i++){state.aps[i].id=-1;for(int j=0;j<nsaved;j++)if(same(&state.aps[i],&saved[j])){state.aps[i].id=saved[j].id;break;}}
 for(int j=0;j<nsaved&&state.count<WIFI_MAX;j++){int i;for(i=0;i<state.count;i++)if(same(&state.aps[i],&saved[j]))break;if(i==state.count)state.aps[state.count++]=saved[j];}
}
static void enable_saved(void){for(int i=0;i<nsaved;i++)call("ENABLE_NETWORK %d",saved[i].id);}
static int save_config(void)
{
 int rc=call("SAVE_CONFIG");if(!rc)chmod(CONF,0600);state.save_error=rc<0;return rc;
}
static void stop_dhcp(void)
{
 unlink("/var/run/wifi-lease-token");
 if(dhcp>0){kill(dhcp,SIGTERM);for(int i=0;i<20;i++){if(waitpid(dhcp,NULL,WNOHANG)==dhcp){dhcp=0;break;}usleep(10000);}if(dhcp>0){kill(dhcp,SIGKILL);waitpid(dhcp,NULL,0);}dhcp=0;}
 /* Serialize address cleanup with lease callbacks. */
 int fd=open("/var/run/wifi-dhcp.lock",O_CREAT|O_RDWR|O_CLOEXEC,0600);if(fd>=0)flock(fd,LOCK_EX);
 unlink("/var/run/wifi-lease");
 char *args[]={"/usr/bin/wifi-dhcp","deconfig",NULL};run(args);
 if(fd>=0){flock(fd,LOCK_UN);close(fd);}
 state.ip[0]=0;dhcp_deadline=0;link_id=-1;link_bssid[0]=0;
}
static void start_dhcp(int id,const char *bssid)
{
 stop_dhcp();link_id=id;snprintf(link_bssid,sizeof(link_bssid),"%s",bssid);
 char val[32];snprintf(val,sizeof(val),"%u",++token);atomic_write("/var/run/wifi-lease-token",val,strlen(val));
 #ifndef WIFI_TEST
 dhcp=fork();if(!dhcp){setenv("WIFI_LEASE_TOKEN",val,1);int fd=open("/dev/null",O_RDWR);if(fd>=0){dup2(fd,0);dup2(fd,1);dup2(fd,2);}execl("/sbin/udhcpc","udhcpc","-f","-i","wlan0","-p","/var/run/udhcpc.wlan0.pid","-s","/usr/bin/wifi-dhcp",(char*)NULL);_exit(127);}
 if(dhcp<0)dhcp=0;
#endif
 dhcp_deadline=now()+30;state.state=WIFI_DHCP;if(attempt)state.operation_state=WIFI_DHCP;
}
static void rollback(int result)
{
 if(attempt||pending>=0){call("DISCONNECT");stop_dhcp();if(pending>=0)call("REMOVE_NETWORK %d",pending);pending=-1;replace=-1;enable_saved();if(previous>=0)call("SELECT_NETWORK %d",previous);else call("RECONNECT");enable_saved();}
 attempt=0;
 assoc_deadline=0;state.state=result;state.operation_state=result;
}
static void scan(void)
{
 if(!ctrl||!state.enabled||pending>=0)return;
 if(call("SCAN")==0){state.scanning=1;scan_deadline=now()+15;if(state.state==WIFI_IDLE)state.state=WIFI_SCANNING;}
}
static void connect_request(const wifi_request *r)
{
 if(!ctrl||!state.enabled){state.state=WIFI_ERROR;return;}
 if(r->ap.security==2){state.state=WIFI_UNSUPPORTED;return;}
 rollback(WIFI_IDLE);previous=state.current_id;state.save_error=0;stop_dhcp();
 if(r->value>=0){ /* Saved network; password is never fetched or sent to UI. */
  int found=0;for(int i=0;i<nsaved;i++)if(saved[i].id==r->value)found=1;
  if(!found){state.state=WIFI_ERROR;return;}
  if(call("SELECT_NETWORK %d",r->value)<0){state.state=WIFI_ERROR;return;}
  target=r->value;attempt=1;assoc_deadline=now()+30;state.state=WIFI_ASSOCIATING;return;
 }
 if(r->ap.len<1||r->ap.len>32){state.state=WIFI_ERROR;return;}
 size_t plen=strlen(r->password);
 if(r->ap.security==1 && !((plen>=8&&plen<=63)||(plen==64&&valid_hex(r->password)))){state.state=WIFI_BAD_PASSWORD_FORMAT;return;}
 char out[64],hexssid[65],psk[140];
 for(int i=0;i<r->ap.len;i++)snprintf(hexssid+i*2,3,"%02x",r->ap.ssid[i]);
 if(command(out,sizeof(out),"ADD_NETWORK")<0){state.state=WIFI_ERROR;return;}
 pending=atoi(out);replace=-1;for(int i=0;i<nsaved;i++)if(same(&saved[i],&r->ap))replace=saved[i].id;
 int rc=call("SET_NETWORK %d ssid %s",pending,hexssid);
 rc|=call("SET_NETWORK %d id_str \"wifi-pending\"",pending);
 rc|=call("SET_NETWORK %d key_mgmt %s",pending,r->ap.security?"WPA-PSK":"NONE");
 if(r->ap.security){
  int o=0;if(plen==64)snprintf(psk,sizeof(psk),"%s",r->password);
  /* config.c parses quoted PSKs literally, including internal quotes and backslashes. */
  else{psk[o++]='"';for(size_t i=0;i<plen;i++){unsigned char c=r->password[i];if(c<32||c>126){rollback(WIFI_BAD_PASSWORD_FORMAT);return;}psk[o++]=c;}psk[o++]='"';psk[o]=0;}
  rc|=call("SET_NETWORK %d psk %s",pending,psk);memset(psk,0,sizeof(psk));
 }
 if(rc||call("SELECT_NETWORK %d",pending)<0){rollback(WIFI_ERROR);return;}
 target=pending;attempt=1;assoc_deadline=now()+30;state.state=WIFI_ASSOCIATING;
}
static int prepare_config(void)
{
 /* Preserve existing profiles. Replace only the update_config global directive. */
 FILE *in=fopen(CONF,"r");char *text=NULL;size_t len=0;char line[2048];
 FILE *out=open_memstream(&text,&len);if(!out){if(in)fclose(in);return -1;}
 int block=0;
 if(in){while(fgets(line,sizeof(line),in)){char *p=line;while(*p==' '||*p=='\t')p++;if(!block&&!strncmp(p,"update_config",13)&&(p[13]=='='||p[13]==' '||p[13]=='\t'))continue;fputs(line,out);if(!strncmp(p,"network=",8)||!strncmp(p,"network =",9))block=1;if(*p=='}')block=0;}fclose(in);}
 else fputs("ctrl_interface=/var/run/wpa_supplicant\nap_scan=1\n",out);
 fputs("\nupdate_config=1\n",out);fclose(out);int rc=atomic_write(CONF,text,len);free(text);return rc;
}
static int open_ctrl(void)
{
 ctrl=wpa_ctrl_open(CTRL);events=wpa_ctrl_open(CTRL);
 if(!ctrl||!events||wpa_ctrl_attach(events)<0){if(ctrl)wpa_ctrl_close(ctrl);if(events)wpa_ctrl_close(events);ctrl=events=NULL;return -1;}return 0;
}
static void close_ctrl(void)
{
 if(ctrl){if(pending>=0)rollback(WIFI_IDLE);call("TERMINATE");wpa_ctrl_close(ctrl);}if(events)wpa_ctrl_close(events);ctrl=events=NULL;
 stop_dhcp();state.count=0;nsaved=0;state.current_id=-1;state.ssid[0]=0;state.scanning=0;assoc_deadline=0;
}
static void request(wifi_request *r)
{
 if(r->version!=WIFI_VERSION)return;
 r->password[64]=0;
 switch(r->op){
 case WIFI_ENABLE:
  if(r->value){if(unlink(DISABLED)<0&&errno!=ENOENT){state.save_error=1;break;}state.enabled=1;state.save_error=0;}
  else{if(atomic_write(DISABLED,"off\n",4)<0){state.save_error=1;break;}state.enabled=0;close_ctrl();char *down[]={"/sbin/ifconfig","wlan0","down",NULL};run(down);state.state=WIFI_OFF;state.operation_state=WIFI_OFF;}
  break;
 case WIFI_SCAN:scan();break;
 case WIFI_CONNECT:state.connect_cookie=r->cookie;connect_request(r);state.operation_state=state.state;break;
 case WIFI_CANCEL:rollback(WIFI_IDLE);break;
 case WIFI_FORGET:
  if(ctrl){rollback(WIFI_IDLE);int valid=0;for(int i=0;i<nsaved;i++)if(saved[i].id==r->value)valid=1;
   if(valid&&call("REMOVE_NETWORK %d",r->value)==0){networks();enable_saved();save_config();state.count=0;merge_saved();scan();}}
  break;
 }
 memset(r->password,0,sizeof(r->password));
}
static void poll_status(void)
{
 char buf[4096],value[256],bssid[32];
 if(command(buf,sizeof(buf),"STATUS")<0){close_ctrl();state.state=WIFI_ERROR;return;}
 field(buf,"wpa_state",value,sizeof(value));
 if(!strcmp(value,"COMPLETED")){
  field(buf,"id",value,sizeof(value));int id=atoi(value);
  field(buf,"ssid",value,sizeof(value));wifi_ap a={0};a.len=wifi_decode(value,a.ssid,32);wifi_name(&a);snprintf(state.ssid,sizeof(state.ssid),"%s",a.name);state.current_id=id;
  field(buf,"bssid",bssid,sizeof(bssid));
  if(pending==id || (pending<0 && assoc_deadline)){
   if(pending==id){call("SET_NETWORK %d id_str \"\"",id);if(replace>=0){call("REMOVE_NETWORK %d",replace);if(previous==replace)previous=pending;}pending=-1;replace=-1;}
   assoc_deadline=0;networks();
   /* Normalize priorities to bounded values; most recent successful selection wins. */
   for(int i=0;i<nsaved;i++)call("SET_NETWORK %d priority %d",saved[i].id,saved[i].id==id?10:0);
   enable_saved();save_config();merge_saved();
  }
  if(id!=link_id||strcmp(bssid,link_bssid))start_dhcp(id,bssid);
  FILE *f=fopen("/var/run/wifi-lease","r");char lease[96]={0};if(f){fgets(lease,sizeof(lease),f);fclose(f);}
  unsigned generation=0;char ip[48]={0};
  struct in_addr addr;
  if(sscanf(lease,"%u %47s",&generation,ip)==2&&generation==token&&inet_pton(AF_INET,ip,&addr)==1&&addr.s_addr!=0){snprintf(state.ip,sizeof(state.ip),"%s",ip);state.state=WIFI_CONNECTED;if(attempt)state.operation_state=WIFI_CONNECTED;dhcp_deadline=0;attempt=0;}
  else {
   state.ip[0]=0;
   if(state.state==WIFI_CONNECTED){state.state=WIFI_DHCP;dhcp_deadline=now()+30;}
   if(dhcp_deadline&&now()>=dhcp_deadline){stop_dhcp();link_id=id;snprintf(link_bssid,sizeof(link_bssid),"%s",bssid);state.state=WIFI_DHCP_FAILED;if(attempt)state.operation_state=WIFI_DHCP_FAILED;attempt=0;}
  }
 }else{
  if(link_id>=0)stop_dhcp();
  state.current_id=-1;state.ssid[0]=0;
  if(assoc_deadline&&now()>=assoc_deadline)rollback(WIFI_TIMEOUT);
  else if(!assoc_deadline&&(state.state==WIFI_CONNECTED||state.state==WIFI_DHCP))state.state=WIFI_IDLE;
 }
}
static void event_poll(void)
{
 while(events&&wpa_ctrl_pending(events)>0){char buf[4096];size_t len=sizeof(buf)-1;if(wpa_ctrl_recv(events,buf,&len)<0)break;buf[len]=0;
  if(strstr(buf,"CTRL-EVENT-SCAN-RESULTS")){
   char scanbuf[32768];state.scanning=0;scan_deadline=0;
   if(command(scanbuf,sizeof(scanbuf),"SCAN_RESULTS")==0){memset(state.aps,0,sizeof(state.aps));state.count=wifi_parse_scan(scanbuf,state.aps,WIFI_MAX);networks();merge_saved();}
   if(state.state==WIFI_SCANNING)state.state=WIFI_IDLE;
  }
  if(strstr(buf,"CTRL-EVENT-SSID-TEMP-DISABLED")&&strstr(buf,"reason=WRONG_KEY")&&assoc_deadline){int id=-1;char *p=strstr(buf,"id=");if(p&&sscanf(p,"id=%d",&id)==1&&id==target)rollback(WIFI_WRONG_KEY);}
 }
 if(scan_deadline&&now()>=scan_deadline){state.scanning=0;scan_deadline=0;if(state.state==WIFI_SCANNING)state.state=WIFI_TIMEOUT;}
}
int main(int argc,char **argv)
{
 if(argc<2||strcmp(argv[1],"--daemon"))return 2;
 umask(077);mkdir("/var/run/wpa_supplicant",0700);
 int lock=open("/var/run/wifi-manager.lock",O_CREAT|O_RDWR|O_CLOEXEC,0600);if(lock<0||flock(lock,LOCK_EX|LOCK_NB)<0)return 1;
 signal(SIGTERM,stop_signal);signal(SIGINT,stop_signal);
 state.enabled=access(DISABLED,F_OK)!=0;state.current_id=-1;state.state=WIFI_ABSENT;
 int sock=socket(AF_UNIX,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);struct sockaddr_un a={.sun_family=AF_UNIX};strcpy(a.sun_path,WIFI_SOCKET);unlink(WIFI_SOCKET);
 if(sock<0||bind(sock,(void*)&a,sizeof(a))<0)return 1;
 chmod(WIFI_SOCKET,0600);
 char *mod[]={"/sbin/modprobe","r8188eu",NULL};run(mod);
 time_t last=0,retry=0;
 while(!stopping){
  wifi_request r;ssize_t n;while((n=recv(sock,&r,sizeof(r),MSG_DONTWAIT|MSG_TRUNC))>=0){if(n==sizeof(r))request(&r);memset(&r,0,sizeof(r));}
  if(now()!=last){last=now();state.present=access("/sys/class/net/wlan0",F_OK)==0;
   if(!state.enabled)state.state=WIFI_OFF;
   else if(!state.present){if(ctrl)close_ctrl();state.state=WIFI_ABSENT;}
   else if(!ctrl&&last>=retry){retry=last+5;
    char *up[]={"/sbin/ifconfig","wlan0","up",NULL};run(up);
    if(open_ctrl()<0){if(prepare_config()<0)state.save_error=1;
     else{char *wp[]={"/usr/sbin/wpa_supplicant","-B","-i","wlan0","-c",CONF,"-P","/var/run/wpa_supplicant.wlan0.pid","-D","nl80211,wext",NULL};run(wp);open_ctrl();}}
    if(ctrl){networks();merge_saved();state.state=WIFI_IDLE;scan();}else state.state=WIFI_ERROR;
   }
   if(ctrl){event_poll();poll_status();}publish();
  }
  usleep(100000);
 }
 close_ctrl();unlink(WIFI_SOCKET);unlink(WIFI_STATE_FILE);close(sock);close(lock);return 0;
}
