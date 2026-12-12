#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "wifi.h"
#include "wifi_status.h"

bool wifi_iface_present(void)
{
	return access("/sys/class/net/wlan0", F_OK) == 0;
}

bool wifi_link_up(void)
{
	wifi_snapshot s;

	return wifi_read(&s) == 0 && s.enabled && s.ip[0];
}

bool wifi_status_text(char *buf, size_t len)
{
	wifi_snapshot s;

	if (wifi_read(&s) < 0)
		return false;
	snprintf(buf, len, "%s%s%s",
		 s.ssid[0] ? s.ssid : wifi_state_text(s.state),
		 s.ssid[0] ? " · " : "",
		 s.ssid[0] ? wifi_state_text(s.state) : "");
	return true;
}
