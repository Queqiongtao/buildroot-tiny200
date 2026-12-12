#ifndef HANDHELD_WIFI_STATUS_H
#define HANDHELD_WIFI_STATUS_H

#include <stdbool.h>
#include <stddef.h>

bool wifi_iface_present(void);
bool wifi_link_up(void);
bool wifi_status_text(char *buf, size_t len);

#endif /* HANDHELD_WIFI_STATUS_H */
