/* Exercise the production config reader and writer without touching /root. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char test_config_path[] = "/tmp/handheld-config-XXXXXX";
static char test_volume_path[] = "/tmp/handheld-volume-XXXXXX";
#define HANDHELD_CONFIG_PATH test_config_path
#define PLAYER_VOLUME_PATH test_volume_path
#include "config.c"

int main(void)
{
	int fd = mkstemp(test_config_path);
	FILE *f;

	assert(fd >= 0);
	close(fd);

	f = fopen(test_config_path, "w");
	assert(f);
	fputs("theme=0\nvolume=27\nclick_sound=1\nlog_master=1\nlog_lvgl=0\n", f);
	fclose(f);

	config_load();
	assert(!config_dark_theme());
	assert(config_volume() == 27);
	assert(config_click_sound());
	assert(config_debug_master());
	assert(!config_debug_lvgl());

	config_set_volume(0);
	config_set_dark_theme(true);
	config_set_click_sound(false);
	config_set_debug_master(false);
	config_set_debug_lvgl(true);
	config_save();

	config_set_volume(63);
	config_set_dark_theme(false);
	config_set_click_sound(true);
	config_set_debug_master(true);
	config_set_debug_lvgl(false);
	config_load();
	assert(config_dark_theme());
	assert(config_volume() == 0);
	assert(!config_click_sound());
	assert(!config_debug_master());
	assert(config_debug_lvgl());

	/* In-player volume is handed back through /var/run. */
	fd = mkstemp(test_volume_path);
	assert(fd >= 0);
	close(fd);
	f = fopen(test_volume_path, "w");
	assert(f);
	fputs("45\n", f);
	fclose(f);
	assert(config_take_player_volume());
	assert(access(test_volume_path, F_OK) != 0);
	config_set_volume(63);
	config_load();
	assert(config_volume() == 45);

	unlink(test_config_path);
	puts("config: defaults, theme/volume/click/log persistence and player volume passed");
	return 0;
}
