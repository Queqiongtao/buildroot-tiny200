#ifndef HANDHELD_CONFIG_H
#define HANDHELD_CONFIG_H

#include <stdbool.h>

bool config_dark_theme(void);
void config_set_dark_theme(bool dark);

int config_volume(void);
void config_set_volume(int volume);

bool config_click_sound(void);
void config_set_click_sound(bool enabled);

bool config_debug_master(void);
void config_set_debug_master(bool enabled);

bool config_debug_lvgl(void);
void config_set_debug_lvgl(bool enabled);

const char *config_app_order(void);
void config_set_app_order(const char *order);

void config_load(void);
void config_save(void);
bool config_take_player_volume(void);

#endif /* HANDHELD_CONFIG_H */
