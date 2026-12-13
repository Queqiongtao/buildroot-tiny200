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
	char line[128];

	assert(fd >= 0);
	close(fd);

	/* Old configs stored the raw 0..63 codec value. */
	f = fopen(test_config_path, "w");
	assert(f);
	fputs("theme=0\nvolume=27\nclick_sound=1\nlog_master=1\nlog_lvgl=0\n", f);
	fclose(f);

	config_load();
	assert(!config_dark_theme());
	assert(config_volume() == 43);
	assert(config_click_sound());
	assert(config_debug_master());
	assert(!config_debug_lvgl());
	assert(!strcmp(config_app_order(), ""));

	/* Migration must persist the new percentage key and keep 27/63. */
	f = fopen(test_config_path, "r");
	assert(f);
	bool saw_pct = false, saw_hw = false;
	while (fgets(line, sizeof(line), f)) {
		if (!strcmp(line, "volume_pct=43\n"))
			saw_pct = true;
		if (!strcmp(line, "volume=27\n"))
			saw_hw = true;
	}
	fclose(f);
	assert(saw_pct && saw_hw);

	config_set_volume(0);
	config_set_dark_theme(true);
	config_set_click_sound(false);
	config_set_debug_master(false);
	config_set_debug_lvgl(true);
	config_save();

	config_set_volume(100);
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

	/* New percentage key wins over the legacy hardware key. */
	f = fopen(test_config_path, "w");
	assert(f);
	fputs("theme=1\nvolume_pct=73\nvolume=40\nclick_sound=0\n", f);
	fclose(f);
	config_load();
	assert(config_volume() == 73);

	/* In-player volume is handed back through /var/run. */
	fd = mkstemp(test_volume_path);
	assert(fd >= 0);
	close(fd);
	f = fopen(test_volume_path, "w");
	assert(f);
	fputs("95\n", f);
	fclose(f);
	assert(config_take_player_volume());
	assert(access(test_volume_path, F_OK) != 0);
	config_set_volume(0);
	config_load();
	assert(config_volume() == 95);

	config_set_volume(120);
	assert(config_volume() == 100);
	config_set_volume(-1);
	assert(config_volume() == 0);

	/* Home-screen order is stored as a comma-separated ID list. */
	config_set_app_order("files,settings,clock");
	config_save();
	config_set_app_order("");
	config_load();
	assert(!strcmp(config_app_order(), "files,settings,clock"));

	/* 0..100 UI percent <-> 0..63 codec register. */
	assert(volume_to_hw(0) == 0);
	assert(volume_to_hw(60) == 38);
	assert(volume_to_hw(100) == 63);
	assert(volume_from_hw(0) == 0);
	assert(volume_from_hw(40) == 63);
	assert(volume_from_hw(63) == 100);

	unlink(test_config_path);
	puts("config: defaults, legacy volume migration, percent volume and player volume passed");
	return 0;
}
