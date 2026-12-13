/*
 * Static app registry. Apps are compile-time modules; there is no
 * dynamic plugin mechanism.
 *
 * The home screen can reorder apps. The ordered list starts as the
 * compile-time registry order and is restored from config on boot.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app.h"

#define APP_ENTRY(name) extern const app_desc_t app_##name##_desc;
#include "apps/registry.inc"
#undef APP_ENTRY

#define APP_ORDER_MAX 16

static const app_desc_t *const app_table[] = {
#define APP_ENTRY(name) &app_##name##_desc,
#include "apps/registry.inc"
#undef APP_ENTRY
};

static const app_desc_t *app_order[APP_ORDER_MAX];
static int app_order_len;
static bool app_order_ready;

static int registry_count(void)
{
	return (int)(sizeof(app_table) / sizeof(app_table[0]));
}

static bool order_contains(const app_desc_t *app)
{
	int i;

	for (i = 0; i < app_order_len; i++) {
		if (app_order[i] == app)
			return true;
	}
	return false;
}

static void app_order_reset(void)
{
	int i;
	int count = registry_count();

	app_order_len = 0;
	for (i = 0; i < count && app_order_len < APP_ORDER_MAX; i++)
		app_order[app_order_len++] = app_table[i];
	app_order_ready = true;
}

static void app_order_append(const app_desc_t *app)
{
	if (!app || order_contains(app) || app_order_len >= APP_ORDER_MAX)
		return;
	app_order[app_order_len++] = app;
}

static void app_order_ensure(void)
{
	if (!app_order_ready)
		app_order_reset();
}

void app_order_init(const char *csv)
{
	const char *p = csv ? csv : "";
	int i;

	app_order_len = 0;
	while (*p) {
		char id[32];
		const char *start;
		const char *end;
		size_t len;

		while (*p == ',' || *p == ' ' || *p == '\t')
			p++;
		start = p;
		while (*p && *p != ',')
			p++;
		end = p;
		while (end > start &&
		       (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' ||
			end[-1] == '\n'))
			end--;
		len = (size_t)(end - start);
		if (len > 0 && len < sizeof(id)) {
			memcpy(id, start, len);
			id[len] = '\0';
			app_order_append(app_find(id));
		}
		if (*p == ',')
			p++;
	}

	for (i = 0; i < registry_count() && app_order_len < APP_ORDER_MAX; i++)
		app_order_append(app_table[i]);

	app_order_ready = true;
}

int app_count(void)
{
	return registry_count();
}

const app_desc_t *app_at(int index)
{
	app_order_ensure();
	if (index < 0 || index >= app_order_len)
		return NULL;
	return app_order[index];
}

const app_desc_t *app_find(const char *id)
{
	int i;

	if (!id)
		return NULL;

	for (i = 0; i < registry_count(); i++) {
		if (!strcmp(app_table[i]->id, id))
			return app_table[i];
	}
	return NULL;
}

bool app_order_move(int from, int to)
{
	const app_desc_t *item;

	app_order_ensure();
	if (from < 0 || from >= app_order_len || to < 0 ||
	    to >= app_order_len || from == to)
		return false;

	item = app_order[from];
	if (from < to) {
		memmove(&app_order[from], &app_order[from + 1],
			(size_t)(to - from) * sizeof(app_order[0]));
	} else {
		memmove(&app_order[to + 1], &app_order[to],
			(size_t)(from - to) * sizeof(app_order[0]));
	}
	app_order[to] = item;
	return true;
}

void app_order_to_csv(char *buf, size_t size)
{
	size_t used = 0;
	int i;

	if (!buf || !size)
		return;
	buf[0] = '\0';
	app_order_ensure();

	for (i = 0; i < app_order_len; i++) {
		int n = snprintf(buf + used, size - used, "%s%s",
				 i ? "," : "", app_order[i]->id);

		if (n < 0 || (size_t)n >= size - used) {
			buf[size - 1] = '\0';
			break;
		}
		used += (size_t)n;
	}
}
