/*
 * LiuLianPi handheld UI
 *
 * HyperOS 4 inspired "soft light glass" UI.
 * LVGL 9.6, Linux DRM/KMS (/dev/dri/card0) with fbdev fallback,
 * GT911 evdev (/dev/input/event0).
 *
 * This file is the composition root only. App pages live in apps/,
 * shared widgets in ui_common.c, navigation in ui_nav.c, and persistent
 * state in config.c.
 */

#include <lvgl/lvgl.h>

#include <signal.h>
#include <stdio.h>
#include <unistd.h>

#include "app.h"
#include "apps/settings/app_settings.h"
#include "audio_route.h"
#include "click-input.h"
#include "click-sound.h"
#include "config.h"
#include "platform.h"
#include "services/session_client.h"
#include "ui_common.h"
#include "ui_nav.h"

/* Written by mp4play when the user closes the player with the OSD button. */
#define UI_OPEN_VIDEO_MARKER "/var/run/handheld-ui-open-video"
#define VIDEO_TITLE_PATH     "/var/run/handheld-video-title.bin"

static void on_signal(int sig)
{
	(void)sig;
	platform_request_exit();
}

#if LV_USE_LOG
static void handheld_lv_log_cb(lv_log_level_t level, const char *buf)
{
	if (level == LV_LOG_LEVEL_USER &&
	    !(config_debug_master() && config_debug_lvgl()))
		return;

	fputs(buf, stdout);
	fflush(stdout);
}
#endif

static void time_save_cb(lv_timer_t *t)
{
	(void)t;
	platform_time_save();
}

int main(void)
{
	lv_display_t *disp = NULL;
	lv_indev_t *touch;
	const char *backend = NULL;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	config_load();
	app_order_init(config_app_order());
	/* Pick up an in-player volume change made before the UI restarted. */
	config_take_player_volume();
	click_sound_init();
	click_sound_set_volume(config_volume());
	click_sound_set_enabled(config_click_sound());
	platform_time_load();

	platform_fbcon_bind(0);
	platform_fbdev_clear();

	platform_wait_for_path("/dev/dri/card0", 5000);
	platform_wait_for_path("/dev/input/event0", 3000);

	lv_init();
	app_settings_init();
	lv_tick_set_cb(platform_tick_get);
#if LV_USE_LOG
	lv_log_register_print_cb(handheld_lv_log_cb);
#endif

	disp = lv_linux_drm_create();
	if (disp) {
		if (lv_linux_drm_set_file(disp, "/dev/dri/card0", -1) ==
		    LV_RESULT_OK) {
			backend = "drm";
		} else {
			fprintf(stderr,
				"handheld-ui: DRM init failed, falling back to fbdev\n");
			lv_display_delete(disp);
			disp = NULL;
		}
	}

	if (!disp) {
		platform_wait_for_path("/dev/fb0", 3000);
		disp = lv_linux_fbdev_create();
		if (!disp) {
			fprintf(stderr, "handheld-ui: cannot create fbdev display\n");
			platform_fbcon_bind(1);
			return 1;
		}

		lv_linux_fbdev_set_skip_unblank(disp, true);
		if (lv_linux_fbdev_set_file(disp, "/dev/fb0") != LV_RESULT_OK) {
			fprintf(stderr, "handheld-ui: cannot open /dev/fb0\n");
			platform_fbcon_bind(1);
			return 1;
		}
		backend = "fbdev";
	}

	touch = lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0");
	if (!touch)
		fprintf(stderr,
			"handheld-ui: cannot open /dev/input/event0\n");
	else
		click_input_attach(touch);

	ui_debug_log_apply();
	audio_route_set_volume(config_volume());
	lv_timer_create(time_save_cb, 60000, NULL);

	{
		int open_video = access(UI_OPEN_VIDEO_MARKER, F_OK) == 0;

		if (open_video)
			unlink(UI_OPEN_VIDEO_MARKER);
		/* Never show a title left over from an interrupted session. */
		unlink(VIDEO_TITLE_PATH);
		if (!(open_video &&
		      app_open_root(app_find("video")) == 0))
			ui_nav_show_home();
	}
	/* fbcon is unbound and fb0 is black, so console output stays on ttyS0. */
	platform_printk_set(7);

	printf("handheld-ui: %dx%d, %s, evdev /dev/input/event0\n",
	       lv_display_get_horizontal_resolution(disp),
	       lv_display_get_vertical_resolution(disp), backend);

	while (!platform_exit_requested()) {
		lv_timer_handler();
		usleep(5000);
	}

	fprintf(stderr, "handheld-ui: exiting\n");
	click_sound_shutdown();
	platform_time_save();
	/*
	 * Do not bring fbcon back when handing DRM to a full-screen engine:
	 * the kernel's console switch would draw text over the video before
	 * session-run has a chance to take over.  Clear fb0 so the stale
	 * console text is not restored when the last DRM client closes.
	 */
	if (session_client_pending()) {
		platform_printk_set(1);
		platform_fbcon_bind(0);
		platform_fbdev_clear();
	} else {
		platform_fbcon_bind(1);
	}
	return 0;
}
