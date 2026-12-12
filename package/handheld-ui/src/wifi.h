#ifndef HANDHELD_WIFI_H
#define HANDHELD_WIFI_H
#include <stddef.h>
#include <stdint.h>
#define WIFI_VERSION 1
#define WIFI_MAX 64
#define WIFI_SOCKET "/var/run/wifi-manager.sock"
#define WIFI_STATE_FILE "/var/run/wifi-state"
typedef enum { WIFI_OFF, WIFI_ABSENT, WIFI_IDLE, WIFI_SCANNING, WIFI_ASSOCIATING,
 WIFI_DHCP, WIFI_CONNECTED, WIFI_WRONG_KEY, WIFI_TIMEOUT, WIFI_DHCP_FAILED,
 WIFI_ERROR, WIFI_UNSUPPORTED, WIFI_BAD_PASSWORD_FORMAT } wifi_state;
typedef struct {
 unsigned char ssid[32];
 int len, security, signal, id; /* security: 0 open, 1 PSK, 2 unsupported */
 char name[129];
} wifi_ap;
typedef struct {
 uint32_t version;
 int enabled, present, state, scanning, count, current_id, save_error, operation_state;
 uint64_t updated, connect_cookie;
 char ssid[129], ip[48];
 wifi_ap aps[WIFI_MAX];
} wifi_snapshot;
enum { WIFI_SCAN=1, WIFI_CONNECT, WIFI_CANCEL, WIFI_FORGET, WIFI_ENABLE };
typedef struct {
 uint32_t version;
 int op, value;
 uint64_t cookie;
 wifi_ap ap;
 char password[65];
} wifi_request;
int wifi_read(wifi_snapshot *s);
int wifi_send(const wifi_request *r);
int wifi_decode(const char *s, unsigned char *out, int max);
void wifi_name(wifi_ap *a);
int wifi_parse_scan(char *text, wifi_ap *aps, int max);
const char *wifi_state_text(int state);
#endif
