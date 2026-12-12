#ifndef HANDHELD_PLATFORM_H
#define HANDHELD_PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

#ifndef HANDHELD_SD_PATH
#define HANDHELD_SD_PATH "/mnt/sd"
#endif
#ifndef HANDHELD_CONFIG_PATH
#define HANDHELD_CONFIG_PATH "/root/.handheld-ui.conf"
#endif
#ifndef HANDHELD_HWCLOCK_PATH
#define HANDHELD_HWCLOCK_PATH "/root/.hwclock"
#endif

void platform_fbcon_bind(int bind);
void platform_fbdev_clear(void);
void platform_printk_set(int level);
void platform_wait_for_path(const char *path, int ms);
uint32_t platform_tick_get(void);
void platform_time_load(void);
void platform_time_save(void);

void platform_request_exit(void);
bool platform_exit_requested(void);

#endif /* HANDHELD_PLATFORM_H */
