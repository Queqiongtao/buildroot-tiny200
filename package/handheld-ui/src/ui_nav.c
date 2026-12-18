/*
 * Screen navigation. Only this file knows the home screen and the
 * back stack; app modules just ask to open a page.
 */
#include <stdbool.h>

#include "platform.h"
#include "shell_home.h"
#include "ui_nav.h"

static lv_obj_t *home_screen;
static lv_obj_t *nav_stack[4];
static int nav_depth;

void ui_nav_show_home(void)
{
	home_screen = home_create();
	if (home_screen)
		lv_screen_load(home_screen);
}

void ui_nav_show_root(lv_obj_t *scr)
{
	if (!scr)
		return;
	nav_depth = 0;
	home_screen = NULL;
	lv_screen_load(scr);
}

int ui_nav_open(lv_obj_t *scr)
{
	lv_obj_t *cur;
	bool from_home;

	if (!scr)
		return -1;

	cur = lv_screen_active();
	from_home = (cur == home_screen);
	if (!from_home && nav_depth < (int)(sizeof(nav_stack) /
					    sizeof(nav_stack[0])))
		nav_stack[nav_depth++] = cur;
	if (from_home)
		home_screen = NULL;

	lv_screen_load_anim(scr, LV_SCREEN_LOAD_ANIM_OVER_LEFT, 200, 0,
			    from_home);
	return 0;
}

void ui_nav_back(void)
{
	lv_obj_t *target;

	if (nav_depth > 0) {
		target = nav_stack[--nav_depth];
	} else {
		target = home_create();
		if (!target)
			return;
		home_screen = target;
	}

	lv_screen_load_anim(target, LV_SCREEN_LOAD_ANIM_OVER_RIGHT,
			    200, 0, true);
}

void ui_request_exit(void)
{
	platform_request_exit();
}
