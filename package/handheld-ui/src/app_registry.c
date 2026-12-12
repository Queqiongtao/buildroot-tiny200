/*
 * Static app registry. Apps are compile-time modules; there is no
 * dynamic plugin mechanism.
 */
#include <string.h>

#include "app.h"

#define APP_ENTRY(name) extern const app_desc_t app_##name##_desc;
#include "apps/registry.inc"
#undef APP_ENTRY

static const app_desc_t *const app_table[] = {
#define APP_ENTRY(name) &app_##name##_desc,
#include "apps/registry.inc"
#undef APP_ENTRY
};

int app_count(void)
{
	return (int)(sizeof(app_table) / sizeof(app_table[0]));
}

const app_desc_t *app_at(int index)
{
	if (index < 0 || index >= app_count())
		return NULL;
	return app_table[index];
}

const app_desc_t *app_find(const char *id)
{
	int i;

	if (!id)
		return NULL;

	for (i = 0; i < app_count(); i++) {
		if (!strcmp(app_table[i]->id, id))
			return app_table[i];
	}
	return NULL;
}
