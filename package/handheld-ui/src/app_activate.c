/*
 * App activation policy.
 *
 * Normal apps are pages inside the LVGL process. Takeover apps write a
 * session request and exit the UI; ui-supervisor starts the engine and
 * restarts the UI when the engine finishes.
 */
#include <stdio.h>

#include "app.h"
#include "services/session_client.h"
#include "ui_nav.h"

static app_ctx_t app_ctx;

int app_activate(const app_desc_t *app, const char *arg)
{
	lv_obj_t *screen;

	if (!app)
		return -1;

	switch (app->kind) {
	case APP_PAGE:
	case APP_SERVICE:
		screen = app->create(&app_ctx);
		if (!screen)
			return -1;
		return ui_nav_open(screen);

	case APP_TAKEOVER:
		/*
		 * A takeover app still has a normal launcher page (for video:
		 * the SD-card list). Only a concrete action argument starts the
		 * external engine.
		 */
		if (!arg || !arg[0]) {
			screen = app->create(&app_ctx);
			if (!screen)
				return -1;
			return ui_nav_open(screen);
		}

		if (session_client_start(app->id, arg) < 0) {
			fprintf(stderr, "app: cannot start session for %s\n",
				app->id);
			return -1;
		}
		ui_request_exit();
		return 0;
	}

	return -1;
}

int app_open_root(const app_desc_t *app)
{
	lv_obj_t *screen;

	if (!app)
		return -1;
	screen = app->create(&app_ctx);
	if (!screen)
		return -1;
	ui_nav_show_root(screen);
	return 0;
}
