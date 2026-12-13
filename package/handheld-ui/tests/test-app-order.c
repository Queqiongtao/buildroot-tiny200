/* Exercise the runtime home order without pulling in the LVGL app pages. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app.h"

const app_desc_t app_settings_desc = { .id = "settings", .name = "设置" };
const app_desc_t app_files_desc = { .id = "files", .name = "文件" };
const app_desc_t app_clock_desc = { .id = "clock", .name = "时钟" };
const app_desc_t app_calculator_desc = { .id = "calculator", .name = "计算器" };
const app_desc_t app_about_desc = { .id = "about", .name = "关于" };
const app_desc_t app_music_desc = { .id = "music", .name = "音乐" };
const app_desc_t app_photos_desc = { .id = "photos", .name = "照片" };
const app_desc_t app_video_desc = { .id = "video", .name = "视频" };

#include "app_registry.c"

static void expect_order(const char *expected)
{
	char buf[128];

	app_order_to_csv(buf, sizeof(buf));
	assert(!strcmp(buf, expected));
}

int main(void)
{
	app_order_init(NULL);
	assert(app_count() == 8);
	assert(!strcmp(app_at(0)->id, "settings"));
	assert(!strcmp(app_at(7)->id, "video"));
	assert(app_at(8) == NULL);
	expect_order("settings,files,clock,calculator,about,music,photos,video");

	app_order_init("files,settings,clock");
	expect_order("files,settings,clock,calculator,about,music,photos,video");

	/* Unknown and duplicate IDs are ignored, spaces are trimmed. */
	app_order_init("bogus,files,files, settings ,settings");
	expect_order("files,settings,clock,calculator,about,music,photos,video");

	app_order_init(NULL);
	assert(app_order_move(0, 7));
	expect_order("files,clock,calculator,about,music,photos,video,settings");
	assert(app_order_move(7, 1));
	expect_order("files,settings,clock,calculator,about,music,photos,video");
	assert(!app_order_move(2, 2));
	assert(!app_order_move(-1, 0));
	assert(!app_order_move(0, 8));

	assert(!strcmp(app_find("about")->id, "about"));
	assert(app_find("missing") == NULL);

	puts("app order: defaults, csv parsing, invalid ids, move and serialization passed");
	return 0;
}
