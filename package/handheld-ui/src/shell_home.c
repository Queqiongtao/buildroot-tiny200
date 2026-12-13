#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "click-input.h"
#include "config.h"
#include "shell_home.h"
#include "ui_common.h"
#include "ui_theme.h"

#define HOME_PAGE_SIZE 6
#define HOME_ITEMS_MAX 16
#define HOME_ITEM_W 150
#define HOME_ITEM_H 180
#define HOME_EDGE_ZONE 48
#define HOME_EDGE_DWELL_MS 500
#define HOME_REFLOW_MS 150
#define HOME_LIFT_MS 100
#define HOME_DROP_MS 160
#define HOME_DOT_MS 120

typedef struct home_ctx home_ctx_t;

typedef struct {
	home_ctx_t *ctx;
	const app_desc_t *app;
	int index;
	lv_obj_t *obj;
} home_item_t;

struct home_ctx {
	lv_obj_t *tv;
	lv_obj_t *tiles[2];
	lv_obj_t *dots[2];
	home_item_t items[HOME_ITEMS_MAX];
	home_item_t *slots[HOME_ITEMS_MAX];
	home_item_t *preview[HOME_ITEMS_MAX];
	home_item_t *base[HOME_ITEMS_MAX];
	int item_count;

	lv_obj_t *drag_layer;
	lv_obj_t *drag_proxy;
	lv_indev_t *drag_indev;
	home_item_t *drag_item;
	int drag_from;
	int drag_target;
	int drag_page;
	int edge_dir;
	uint32_t edge_since;
	int drop_x0;
	int drop_y0;
	int drop_x1;
	int drop_y1;
	int drop_scale0;
	int drop_scale1;
	int proxy_scale;
	bool dragging;
	bool dropping;
	bool page_sliding;
	bool page_locked;
	bool suppress_click;
};

static void home_page_update(home_ctx_t *ctx, int page);
static void home_apply_slots(home_ctx_t *ctx, bool animate);
static void home_apply_preview(home_ctx_t *ctx, bool animate);
static void home_drag_update(home_item_t *item, lv_indev_t *indev);
static void home_drop_finish(home_ctx_t *ctx);
static void home_drop_anim_cb(void *var, int32_t v);
static void home_drop_complete_cb(lv_anim_t *a);
static void app_click_cb(lv_event_t *e);
static void home_item_long_press_cb(lv_event_t *e);
static void home_item_pressing_cb(lv_event_t *e);
static void home_item_released_cb(lv_event_t *e);
static void home_item_press_lost_cb(lv_event_t *e);
static void home_scroll_end_cb(lv_event_t *e);

static void home_anim_set_x(void *var, int32_t value)
{
	lv_obj_set_x((lv_obj_t *)var, value);
}

static void home_anim_set_y(void *var, int32_t value)
{
	lv_obj_set_y((lv_obj_t *)var, value);
}

static void home_anim_set_width(void *var, int32_t value)
{
	lv_obj_set_width((lv_obj_t *)var, value);
}

static void home_proxy_scale(home_ctx_t *ctx, int32_t scale)
{
	lv_obj_t *icon;

	if (!ctx->drag_proxy)
		return;
	icon = lv_obj_get_child(ctx->drag_proxy, 1);
	if (icon)
		lv_image_set_scale(icon, (uint32_t)scale);
}

static void home_anim_lift_cb(void *var, int32_t value)
{
	home_ctx_t *ctx = var;

	ctx->proxy_scale = value;
	home_proxy_scale(ctx, value);
}

static int home_page_count(home_ctx_t *ctx, int page)
{
	int count = ctx->item_count - page * HOME_PAGE_SIZE;

	if (count < 0)
		count = 0;
	if (count > HOME_PAGE_SIZE)
		count = HOME_PAGE_SIZE;
	return count;
}

static void home_slot_pos(int count, int slot, int *x, int *y)
{
	static const int grid_x[] = { 129, 437, 745 };
	int row = slot / 3;
	int col = slot % 3;
	int row_count = count - row * 3;

	if (row_count > 3)
		row_count = 3;
	if (row_count <= 1)
		*x = 437;
	else if (row_count == 2)
		*x = 283 + col * 308;
	else
		*x = grid_x[col];
	*y = row * 200;
}

static int home_slot_nearest(int count, int x, int y)
{
	int best = 0;
	int best_d2 = 0x7fffffff;
	int slot;

	if (count <= 0)
		return 0;

	for (slot = 0; slot < count; slot++) {
		int sx;
		int sy;
		int dx;
		int dy;
		int d2;

		home_slot_pos(count, slot, &sx, &sy);
		dx = x - (sx + HOME_ITEM_W / 2);
		dy = y - (sy + HOME_ITEM_H / 2);
		d2 = dx * dx + dy * dy;
		if (d2 < best_d2) {
			best = slot;
			best_d2 = d2;
		}
	}
	return best;
}

static void home_item_animate_to(home_item_t *item, int x, int y,
				 uint32_t duration)
{
	lv_anim_t a;

	lv_anim_delete(item->obj, home_anim_set_x);
	lv_anim_delete(item->obj, home_anim_set_y);

	lv_anim_init(&a);
	lv_anim_set_var(&a, item->obj);
	lv_anim_set_values(&a, lv_obj_get_x(item->obj), x);
	lv_anim_set_duration(&a, duration);
	lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
	lv_anim_set_exec_cb(&a, home_anim_set_x);
	lv_anim_start(&a);

	lv_anim_init(&a);
	lv_anim_set_var(&a, item->obj);
	lv_anim_set_values(&a, lv_obj_get_y(item->obj), y);
	lv_anim_set_duration(&a, duration);
	lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
	lv_anim_set_exec_cb(&a, home_anim_set_y);
	lv_anim_start(&a);
}

static void home_item_create(lv_obj_t *parent, home_item_t *item, int x,
			     int y, bool interactive)
{
	lv_obj_t *box = lv_obj_create(parent);
	lv_obj_t *shadow;
	lv_obj_t *img;
	lv_obj_t *label;

	lv_obj_set_pos(box, x, y);
	lv_obj_set_size(box, HOME_ITEM_W, HOME_ITEM_H);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_radius(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
	item->obj = box;

	shadow = lv_image_create(box);
	lv_image_set_src(shadow, &img_shadow_150);
	lv_obj_set_pos(shadow, 0, 126);
	lv_obj_remove_flag(shadow, LV_OBJ_FLAG_CLICKABLE);

	img = lv_image_create(box);
	lv_image_set_src(img, item->app->icon150);
	lv_obj_set_pos(img, 0, 0);
	lv_obj_set_size(img, HOME_ITEM_W, HOME_ITEM_W);
	lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);

	label = lv_label_create(box);
	lv_obj_set_pos(label, 0, 150);
	lv_obj_set_width(label, HOME_ITEM_W);
	lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(label, FONT_APP, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
	lv_label_set_text(label, item->app->name);
	lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE);

	if (!interactive) {
		lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
		return;
	}

	lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_set_style_opa(box, LV_OPA_70, LV_STATE_PRESSED);
	lv_obj_add_event_cb(box, app_click_cb, LV_EVENT_CLICKED, item);
	lv_obj_add_event_cb(box, home_item_long_press_cb,
			    LV_EVENT_LONG_PRESSED, item);
	lv_obj_add_event_cb(box, home_item_pressing_cb, LV_EVENT_PRESSING,
			    item);
	lv_obj_add_event_cb(box, home_item_released_cb, LV_EVENT_RELEASED,
			    item);
	lv_obj_add_event_cb(box, home_item_press_lost_cb,
			    LV_EVENT_PRESS_LOST, item);
	click_input_mark(box);
}

static void home_place_item(home_ctx_t *ctx, home_item_t *item, int index,
			    bool animate)
{
	int page = index / HOME_PAGE_SIZE;
	int slot = index % HOME_PAGE_SIZE;
	int count = home_page_count(ctx, page);
	lv_obj_t *tile = ctx->tiles[page];
	int x;
	int y;

	home_slot_pos(count, slot, &x, &y);

	if (lv_obj_get_parent(item->obj) != tile) {
		lv_anim_delete(item->obj, home_anim_set_x);
		lv_anim_delete(item->obj, home_anim_set_y);
		lv_obj_set_parent(item->obj, tile);
		lv_obj_set_pos(item->obj, x, y);
		return;
	}

	if (animate) {
		home_item_animate_to(item, x, y, HOME_REFLOW_MS);
	} else {
		lv_anim_delete(item->obj, home_anim_set_x);
		lv_anim_delete(item->obj, home_anim_set_y);
		lv_obj_set_pos(item->obj, x, y);
	}
}

static void home_apply_slots(home_ctx_t *ctx, bool animate)
{
	int i;

	for (i = 0; i < ctx->item_count; i++) {
		home_item_t *item = ctx->slots[i];

		if (!item)
			continue;
		home_place_item(ctx, item, i, animate);
		item->index = i;
	}
}

static void home_apply_preview(home_ctx_t *ctx, bool animate)
{
	int i;

	for (i = 0; i < ctx->item_count; i++) {
		home_item_t *item = ctx->preview[i];

		if (!item || item == ctx->drag_item)
			continue;
		home_place_item(ctx, item, i, animate);
	}
}

static void home_preview_move(home_ctx_t *ctx, int target)
{
	home_item_t *item = ctx->drag_item;
	int old = ctx->drag_target;
	int i;

	if (!item || target == old)
		return;

	if (old < target) {
		for (i = old; i < target; i++)
			ctx->preview[i] = ctx->preview[i + 1];
	} else {
		for (i = old; i > target; i--)
			ctx->preview[i] = ctx->preview[i - 1];
	}
	ctx->preview[target] = item;
	ctx->drag_target = target;
	home_apply_preview(ctx, true);
}

static void home_create_items(home_ctx_t *ctx)
{
	int count = app_count();
	int i;

	if (count > HOME_ITEMS_MAX)
		count = HOME_ITEMS_MAX;
	ctx->item_count = count;

	for (i = 0; i < count; i++) {
		home_item_t *item = &ctx->items[i];
		int page = i / HOME_PAGE_SIZE;
		int slot = i % HOME_PAGE_SIZE;
		int page_count = home_page_count(ctx, page);
		int x;
		int y;

		item->ctx = ctx;
		item->app = app_at(i);
		item->index = i;
		home_slot_pos(page_count, slot, &x, &y);
		home_item_create(ctx->tiles[page], item, x, y, true);
		ctx->slots[i] = item;
		ctx->preview[i] = item;
		ctx->base[i] = item;
	}
}

static void home_proxy_lift(home_ctx_t *ctx)
{
	lv_anim_t a;
	lv_obj_t *icon = lv_obj_get_child(ctx->drag_proxy, 1);

	if (icon)
		lv_obj_add_flag(icon, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
	ctx->proxy_scale = 256;
	home_proxy_scale(ctx, 256);

	lv_anim_delete(ctx, home_anim_lift_cb);
	lv_anim_init(&a);
	lv_anim_set_var(&a, ctx);
	lv_anim_set_values(&a, 256, 272);
	lv_anim_set_duration(&a, HOME_LIFT_MS);
	lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
	lv_anim_set_exec_cb(&a, home_anim_lift_cb);
	lv_anim_start(&a);
}

static void home_drag_start(home_item_t *item)
{
	home_ctx_t *ctx = item->ctx;
	lv_area_t area;
	lv_obj_t *layer;
	home_item_t proxy;
	int i;

	if (!ctx || ctx->dragging || ctx->dropping)
		return;

	lv_obj_get_coords(item->obj, &area);
	ctx->dragging = true;
	ctx->drag_item = item;
	ctx->drag_from = item->index;
	ctx->drag_target = item->index;
	ctx->drag_page = item->index / HOME_PAGE_SIZE;
	ctx->drag_indev = NULL;
	ctx->edge_dir = 0;
	ctx->edge_since = 0;
	ctx->page_sliding = false;
	ctx->page_locked = false;
	ctx->suppress_click = true;
	memcpy(ctx->base, ctx->slots, sizeof(ctx->slots));
	memcpy(ctx->preview, ctx->slots, sizeof(ctx->slots));
	lv_obj_stop_scroll_anim(ctx->tv);
	lv_obj_set_scroll_dir(ctx->tv, LV_DIR_NONE);

	for (i = 0; i < ctx->item_count; i++) {
		if (!ctx->items[i].obj)
			continue;
		lv_obj_set_user_flag(ctx->items[i].obj, 0, false);
	}
	lv_obj_set_style_opa(item->obj, LV_OPA_TRANSP, 0);
	lv_obj_set_style_opa(item->obj, LV_OPA_TRANSP, LV_STATE_PRESSED);

	layer = lv_obj_create(lv_obj_get_parent(ctx->tv));
	lv_obj_set_pos(layer, 0, 0);
	lv_obj_set_size(layer, SCREEN_W, SCREEN_H);
	lv_obj_set_style_bg_opa(layer, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(layer, 0, 0);
	lv_obj_set_style_radius(layer, 0, 0);
	lv_obj_set_style_pad_all(layer, 0, 0);
	lv_obj_remove_flag(layer, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_remove_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
	ctx->drag_layer = layer;

	memset(&proxy, 0, sizeof(proxy));
	proxy.ctx = ctx;
	proxy.app = item->app;
	proxy.index = item->index;
	home_item_create(layer, &proxy, area.x1, area.y1, false);
	ctx->drag_proxy = proxy.obj;
	lv_obj_add_flag(ctx->drag_proxy, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
	lv_obj_move_foreground(layer);
	home_proxy_lift(ctx);

	home_drag_update(item, lv_indev_active());
}

static void home_drag_update(home_item_t *item, lv_indev_t *indev)
{
	home_ctx_t *ctx = item->ctx;
	lv_point_t p;
	lv_area_t area;
	int proxy_x;
	int proxy_y;
	int page;
	int count;
	int slot;
	int target;
	int dir;

	if (!ctx->dragging || ctx->drag_item != item || !indev)
		return;
	ctx->drag_indev = indev;

	lv_indev_get_point(indev, &p);

	proxy_x = p.x - HOME_ITEM_W / 2;
	proxy_y = p.y - HOME_ITEM_H / 2 - 24;
	if (proxy_x < 0)
		proxy_x = 0;
	if (proxy_x > SCREEN_W - HOME_ITEM_W)
		proxy_x = SCREEN_W - HOME_ITEM_W;
	if (proxy_y < 0)
		proxy_y = 0;
	if (proxy_y > SCREEN_H - HOME_ITEM_H)
		proxy_y = SCREEN_H - HOME_ITEM_H;
	lv_obj_set_pos(ctx->drag_proxy, proxy_x, proxy_y);

	if (ctx->page_sliding)
		return;

	if (p.x < HOME_EDGE_ZONE)
		dir = -1;
	else if (p.x > SCREEN_W - HOME_EDGE_ZONE)
		dir = 1;
	else
		dir = 0;

	if (!ctx->page_locked) {
		if (dir != ctx->edge_dir) {
			ctx->edge_dir = dir;
			ctx->edge_since = lv_tick_get();
		}
		if (dir) {
			int next = ctx->drag_page + dir;

			if (next >= 0 && next < 2 &&
			    lv_tick_elaps(ctx->edge_since) >=
				    HOME_EDGE_DWELL_MS) {
				ctx->drag_page = next;
				ctx->page_sliding = true;
				ctx->page_locked = true;
				lv_tileview_set_tile_by_index(ctx->tv,
							      next, 0,
							      LV_ANIM_ON);
				lv_obj_set_scroll_dir(ctx->tv, LV_DIR_NONE);
				ctx->edge_dir = 0;
				ctx->edge_since = lv_tick_get();
			}
		}
	}

	page = ctx->drag_page;
	count = home_page_count(ctx, page);
	lv_obj_get_coords(ctx->tv, &area);
	slot = home_slot_nearest(count, p.x - area.x1, p.y - area.y1);
	target = page * HOME_PAGE_SIZE + slot;
	if (target >= ctx->item_count)
		target = ctx->item_count - 1;
	if (target != ctx->drag_target)
		home_preview_move(ctx, target);
}

static void home_drop_start(home_ctx_t *ctx, bool cancel)
{
	home_item_t *item = ctx->drag_item;
	int index = cancel ? ctx->drag_from : ctx->drag_target;
	int page = index / HOME_PAGE_SIZE;
	int slot = index % HOME_PAGE_SIZE;
	int count = home_page_count(ctx, page);
	lv_area_t area;
	lv_anim_t a;
	int x;
	int y;

	if (!item)
		return;
	ctx->dragging = false;
	ctx->dropping = true;
	ctx->page_sliding = false;
	ctx->page_locked = false;

	if (!cancel) {
		if (ctx->drag_target != ctx->drag_from) {
			char csv[128];

			if (app_order_move(ctx->drag_from, ctx->drag_target)) {
				app_order_to_csv(csv, sizeof(csv));
				config_set_app_order(csv);
				config_save();
			}
		}
		memcpy(ctx->slots, ctx->preview, sizeof(ctx->slots));
	}

	ctx->drag_page = page;
	lv_obj_stop_scroll_anim(ctx->tv);
	lv_tileview_set_tile_by_index(ctx->tv, page, 0, LV_ANIM_OFF);
	lv_obj_scroll_to_x(ctx->tv, page * SCREEN_W, LV_ANIM_OFF);

	if (lv_obj_get_parent(item->obj) != ctx->tiles[page]) {
		lv_anim_delete(item->obj, home_anim_set_x);
		lv_anim_delete(item->obj, home_anim_set_y);
		lv_obj_set_parent(item->obj, ctx->tiles[page]);
	}
	home_slot_pos(count, slot, &x, &y);
	lv_obj_set_pos(item->obj, x, y);

	lv_obj_get_coords(ctx->tv, &area);
	ctx->drop_x0 = lv_obj_get_x(ctx->drag_proxy);
	ctx->drop_y0 = lv_obj_get_y(ctx->drag_proxy);
	ctx->drop_x1 = area.x1 + x;
	ctx->drop_y1 = area.y1 + y;
	ctx->drop_scale0 = ctx->proxy_scale;
	ctx->drop_scale1 = 256;

	lv_anim_delete(ctx, home_anim_lift_cb);

	lv_anim_init(&a);
	lv_anim_set_var(&a, ctx);
	lv_anim_set_user_data(&a, ctx);
	lv_anim_set_values(&a, 0, 100);
	lv_anim_set_duration(&a, HOME_DROP_MS);
	lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
	lv_anim_set_exec_cb(&a, home_drop_anim_cb);
	lv_anim_set_completed_cb(&a, home_drop_complete_cb);
	lv_anim_start(&a);
}

static void home_drag_finish(home_item_t *item, lv_indev_t *indev)
{
	home_ctx_t *ctx = item->ctx;

	if (!ctx->dragging || ctx->drag_item != item)
		return;
	if (indev)
		home_drag_update(item, indev);
	home_drop_start(ctx, false);
}

static void home_drag_cancel(home_item_t *item)
{
	home_ctx_t *ctx = item->ctx;

	if (!ctx->dragging || ctx->drag_item != item)
		return;
	memcpy(ctx->preview, ctx->base, sizeof(ctx->preview));
	ctx->drag_target = ctx->drag_from;
	ctx->drag_page = ctx->drag_from / HOME_PAGE_SIZE;
	home_apply_preview(ctx, true);
	home_drop_start(ctx, true);
}

static void home_drop_anim_cb(void *var, int32_t v)
{
	home_ctx_t *ctx = var;
	int x;
	int y;
	int scale;

	if (!ctx->drag_proxy)
		return;
	x = ctx->drop_x0 + (ctx->drop_x1 - ctx->drop_x0) * v / 100;
	y = ctx->drop_y0 + (ctx->drop_y1 - ctx->drop_y0) * v / 100;
	scale = ctx->drop_scale0 +
		(ctx->drop_scale1 - ctx->drop_scale0) * v / 100;
	lv_obj_set_pos(ctx->drag_proxy, x, y);
	home_proxy_scale(ctx, scale);
}

static void home_drop_complete_cb(lv_anim_t *a)
{
	home_ctx_t *ctx = lv_anim_get_user_data(a);

	home_drop_finish(ctx);
}

static void home_drop_finish(home_ctx_t *ctx)
{
	if (ctx->drag_layer) {
		lv_obj_delete(ctx->drag_layer);
		ctx->drag_layer = NULL;
	}
	ctx->drag_proxy = NULL;

	home_apply_slots(ctx, false);
	if (ctx->drag_item) {
		lv_obj_set_style_opa(ctx->drag_item->obj, LV_OPA_COVER, 0);
		lv_obj_set_style_opa(ctx->drag_item->obj, LV_OPA_70,
				     LV_STATE_PRESSED);
	}
	for (int i = 0; i < ctx->item_count; i++) {
		if (ctx->items[i].obj)
			click_input_mark(ctx->items[i].obj);
	}
	lv_obj_set_scroll_dir(ctx->tv, LV_DIR_HOR);
	home_page_update(ctx, ctx->drag_page);
	ctx->drag_item = NULL;
	ctx->dragging = false;
	ctx->dropping = false;
	ctx->page_sliding = false;
	ctx->page_locked = false;
	ctx->suppress_click = false;
	ctx->edge_dir = 0;
	ctx->edge_since = 0;
}

static void home_delete_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);

	lv_anim_delete(ctx, home_drop_anim_cb);
	lv_anim_delete(ctx, home_anim_lift_cb);
	free(ctx);
}

static void app_click_cb(lv_event_t *e)
{
	home_item_t *item = lv_event_get_user_data(e);

	if (item->ctx->dragging || item->ctx->dropping ||
	    item->ctx->suppress_click)
		return;
	app_activate(item->app, NULL);
}

static void home_item_long_press_cb(lv_event_t *e)
{
	home_item_t *item = lv_event_get_user_data(e);

	home_drag_start(item);
}

static void home_item_pressing_cb(lv_event_t *e)
{
	home_item_t *item = lv_event_get_user_data(e);

	if (item->ctx->dragging && item->ctx->drag_item == item)
		home_drag_update(item, lv_event_get_indev(e));
}

static void home_item_released_cb(lv_event_t *e)
{
	home_item_t *item = lv_event_get_user_data(e);

	if (item->ctx->dragging && item->ctx->drag_item == item)
		home_drag_finish(item, lv_event_get_indev(e));
}

static void home_item_press_lost_cb(lv_event_t *e)
{
	home_item_t *item = lv_event_get_user_data(e);

	if (item->ctx->dragging && item->ctx->drag_item == item)
		home_drag_cancel(item);
}

static void home_scroll_end_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);

	if (!ctx->page_sliding)
		return;
	ctx->page_sliding = false;
	lv_obj_stop_scroll_anim(ctx->tv);
	lv_obj_scroll_to_x(ctx->tv, ctx->drag_page * SCREEN_W,
			   LV_ANIM_OFF);
	lv_obj_set_scroll_dir(ctx->tv, LV_DIR_NONE);
	if (ctx->dragging && ctx->drag_item && ctx->drag_indev)
		home_drag_update(ctx->drag_item, ctx->drag_indev);
}

static void home_page_update(home_ctx_t *ctx, int page)
{
	int i;

	for (i = 0; i < 2; i++) {
		bool active = (i == page);
		lv_obj_t *dot = ctx->dots[i];
		int width = active ? 16 : 6;
		lv_anim_t a;

		lv_anim_delete(dot, home_anim_set_width);
		lv_anim_init(&a);
		lv_anim_set_var(&a, dot);
		lv_anim_set_values(&a, lv_obj_get_width(dot), width);
		lv_anim_set_duration(&a, HOME_DOT_MS);
		lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
		lv_anim_set_exec_cb(&a, home_anim_set_width);
		lv_anim_start(&a);

		lv_obj_set_style_bg_color(dot,
					  active ? theme_text() : theme_text2(),
					  0);
		lv_obj_set_style_bg_opa(dot,
					active ? LV_OPA_90 : LV_OPA_60, 0);
	}
}

static void home_page_cb(lv_event_t *e)
{
	home_ctx_t *ctx = lv_event_get_user_data(e);
	lv_obj_t *active = lv_tileview_get_tile_active(ctx->tv);
	int page = (active == ctx->tiles[1]) ? 1 : 0;

	home_page_update(ctx, page);
}

lv_obj_t *home_create(void)
{
	lv_obj_t *scr = lv_obj_create(NULL);
	lv_obj_t *tv;
	lv_obj_t *dotbar;
	lv_obj_t *dot;
	home_ctx_t *ctx = calloc(1, sizeof(*ctx));
	unsigned int i;

	if (!ctx)
		return NULL;

	lv_obj_set_style_bg_color(scr, theme_bg(), 0);
	lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

	ui_bg_image(scr, theme_home_wallpaper());
	ui_statusbar(scr);

	/* horizontally paged app grid: 3 columns x 2 rows per page */
	tv = lv_tileview_create(scr);
	lv_obj_set_pos(tv, 0, 104);
	lv_obj_set_size(tv, SCREEN_W, 452);
	lv_obj_set_style_bg_opa(tv, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(tv, 0, 0);
	lv_obj_set_style_pad_all(tv, 0, 0);
	lv_obj_set_style_radius(tv, 0, 0);
	lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);
	lv_obj_set_scroll_dir(tv, LV_DIR_HOR);
	ctx->tv = tv;

	for (i = 0; i < 2; i++) {
		lv_obj_t *tile = lv_tileview_add_tile(tv, i, 0,
						      LV_DIR_HOR);

		ctx->tiles[i] = tile;
		lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(tile, 0, 0);
		lv_obj_set_style_pad_all(tile, 0, 0);
		lv_obj_set_style_radius(tile, 0, 0);
		lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
	}
	home_create_items(ctx);
	lv_obj_add_event_cb(tv, home_page_cb, LV_EVENT_VALUE_CHANGED, ctx);
	lv_obj_add_event_cb(tv, home_scroll_end_cb, LV_EVENT_SCROLL_END, ctx);

	/* page dots */
	dotbar = lv_obj_create(scr);
	lv_obj_set_pos(dotbar, 0, 556);
	lv_obj_set_size(dotbar, SCREEN_W, 12);
	lv_obj_set_style_bg_opa(dotbar, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(dotbar, 0, 0);
	lv_obj_set_style_pad_all(dotbar, 0, 0);
	lv_obj_set_style_pad_column(dotbar, 8, 0);
	lv_obj_set_flex_flow(dotbar, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(dotbar, LV_FLEX_ALIGN_CENTER,
			      LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_remove_flag(dotbar, LV_OBJ_FLAG_SCROLLABLE);

	for (i = 0; i < 2; i++) {
		dot = lv_obj_create(dotbar);
		lv_obj_set_size(dot, 6, 6);
		lv_obj_set_style_radius(dot, 3, 0);
		lv_obj_set_style_bg_color(dot, theme_text3(), 0);
		lv_obj_set_style_bg_opa(dot, LV_OPA_30, 0);
		lv_obj_set_style_border_width(dot, 0, 0);
		lv_obj_set_style_pad_all(dot, 0, 0);
		lv_obj_remove_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
		ctx->dots[i] = dot;
	}
	home_page_update(ctx, 0);

	lv_obj_add_event_cb(scr, home_delete_cb, LV_EVENT_DELETE, ctx);

	return scr;
}
