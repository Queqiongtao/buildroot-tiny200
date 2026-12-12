#include "app.h"
#include "ui_common.h"

static lv_obj_t *app_photos_create(app_ctx_t *ctx)
{
	(void)ctx;
	return ui_placeholder_screen("照片", &img_app_photos_150);
}

const app_desc_t app_photos_desc = {
	.id = "photos",
	.name = "照片",
	.icon150 = &img_app_photos_150,
	.kind = APP_PAGE,
	.create = app_photos_create,
};
