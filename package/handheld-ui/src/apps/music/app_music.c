#include "app.h"
#include "ui_common.h"

static lv_obj_t *app_music_create(app_ctx_t *ctx)
{
	(void)ctx;
	return ui_placeholder_screen("音乐", &img_app_music_150);
}

const app_desc_t app_music_desc = {
	.id = "music",
	.name = "音乐",
	.icon150 = &img_app_music_150,
	.kind = APP_PAGE,
	.create = app_music_create,
};
