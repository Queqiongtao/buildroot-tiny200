/*
 * Handheld UI application contract.
 *
 * Every icon is a self-contained app module. The app owns its UI and
 * declares how it is activated; the shell never knows app internals.
 */
#ifndef HANDHELD_APP_H
#define HANDHELD_APP_H

#include <stdbool.h>
#include <stddef.h>

#include <lvgl/lvgl.h>

struct ui_host;
struct music_client;
struct session_client;

typedef struct app_ctx {
	struct ui_host *ui;
	struct music_client *music;
	struct session_client *session;
} app_ctx_t;

typedef enum {
	APP_PAGE,	/* pure LVGL page */
	APP_SERVICE,	/* page + background daemon */
	APP_TAKEOVER,	/* UI exits, external engine owns DRM */
} app_kind_t;

typedef struct app_desc {
	const char *id;
	const char *name;
	const lv_image_dsc_t *icon150;
	app_kind_t kind;
	lv_obj_t *(*create)(app_ctx_t *ctx);
} app_desc_t;

int app_count(void);
const app_desc_t *app_at(int index);
const app_desc_t *app_find(const char *id);

/* Runtime home-screen order, persisted as a comma-separated ID list. */
void app_order_init(const char *csv);
bool app_order_move(int from, int to);
void app_order_to_csv(char *buf, size_t size);

/* Open a page, or start a takeover engine. Returns 0 on success. */
int app_activate(const app_desc_t *app, const char *arg);

/* Load an app page directly as the root screen (boot shortcut). */
int app_open_root(const app_desc_t *app);

#endif /* HANDHELD_APP_H */
