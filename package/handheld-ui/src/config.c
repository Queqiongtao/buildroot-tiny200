/*
 * Persistent UI settings. Kept separate from the UI so app modules do
 * not need to reach into main.c.
 */
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>

#include "config.h"
#include "platform.h"

#ifndef PLAYER_VOLUME_PATH
#define PLAYER_VOLUME_PATH "/var/run/handheld-volume"
#endif

static bool dark_theme = true;
static int volume = 40;
static bool click_sound_enabled;
static bool debug_master;
static bool debug_lvgl = true;

bool config_dark_theme(void)
{
	return dark_theme;
}

void config_set_dark_theme(bool dark)
{
	dark_theme = dark;
}

int config_volume(void)
{
	return volume;
}

void config_set_volume(int value)
{
	if (value < 0)
		value = 0;
	if (value > 63)
		value = 63;
	volume = value;
}

bool config_click_sound(void)
{
	return click_sound_enabled;
}

void config_set_click_sound(bool enabled)
{
	click_sound_enabled = enabled;
}

bool config_debug_master(void)
{
	return debug_master;
}

void config_set_debug_master(bool enabled)
{
	debug_master = enabled;
}

bool config_debug_lvgl(void)
{
	return debug_lvgl;
}

void config_set_debug_lvgl(bool enabled)
{
	debug_lvgl = enabled;
}

void config_load(void)
{
	FILE *f = fopen(HANDHELD_CONFIG_PATH, "r");
	char line[128];

	if (!f)
		return;

	while (fgets(line, sizeof(line), f)) {
		int v;

		if (sscanf(line, "theme=%d", &v) == 1)
			dark_theme = v != 0;
		else if (sscanf(line, "volume=%d", &v) == 1)
			volume = v;
		else if (sscanf(line, "click_sound=%d", &v) == 1)
			click_sound_enabled = v != 0;
		else if (sscanf(line, "log_master=%d", &v) == 1)
			debug_master = v != 0;
		else if (sscanf(line, "log_lvgl=%d", &v) == 1)
			debug_lvgl = v != 0;
	}
	fclose(f);
}

void config_save(void)
{
	FILE *f = fopen(HANDHELD_CONFIG_PATH, "w");

	if (!f)
		return;
	fprintf(f,
		"theme=%d\nvolume=%d\nclick_sound=%d\nlog_master=%d\nlog_lvgl=%d\n",
		dark_theme ? 1 : 0, volume, click_sound_enabled ? 1 : 0,
		debug_master ? 1 : 0, debug_lvgl ? 1 : 0);
	fclose(f);
}

bool config_take_player_volume(void)
{
	FILE *f = fopen(PLAYER_VOLUME_PATH, "r");
	int value;

	if (!f)
		return false;
	if (fscanf(f, "%d", &value) == 1 &&
	    value >= 0 && value <= 63) {
		config_set_volume(value);
		config_save();
	}
	fclose(f);
	unlink(PLAYER_VOLUME_PATH);
	return true;
}
