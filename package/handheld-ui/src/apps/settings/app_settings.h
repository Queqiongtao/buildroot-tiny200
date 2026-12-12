#ifndef HANDHELD_APP_SETTINGS_H
#define HANDHELD_APP_SETTINGS_H

#include "app.h"

extern const app_desc_t app_settings_desc;

/* WiFi view fonts must be initialized after lv_init(). */
void app_settings_init(void);

#endif /* HANDHELD_APP_SETTINGS_H */
