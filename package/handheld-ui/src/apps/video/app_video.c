#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "app.h"
#include "platform.h"
#include "ui_common.h"
#include "ui_theme.h"

typedef struct {
	char path[512];
	char name[256];
	unsigned long long size;
} video_entry_t;


typedef struct {
	video_entry_t *entries;
	int count;
} video_page_t;

static lv_font_t video_title_font;
static bool video_font_ready;

static void video_font_init(void)
{
	if (video_font_ready)
		return;
	video_title_font = ui_font_mi_24;
	video_title_font.fallback = &ui_font_cjk_a;
	video_font_ready = true;
}

static int has_mp4_suffix(const char *name)
{
	size_t n = strlen(name);

	return n > 4 && !strcasecmp(name + n - 4, ".mp4");
}

static int video_entry_cmp(const void *a, const void *b)
{
	const video_entry_t *ea = a;
	const video_entry_t *eb = b;

	return strcasecmp(ea->name, eb->name);
}

static void format_size(char *buf, size_t len, unsigned long long size)
{
	if (size >= 1024ULL * 1024ULL)
		snprintf(buf, len, "%.1f MB",
			 (double)size / (1024.0 * 1024.0));
	else if (size >= 1024ULL)
		snprintf(buf, len, "%.1f KB", (double)size / 1024.0);
	else
		snprintf(buf, len, "%llu B", size);
}

static void video_click_cb(lv_event_t *e)
{
	const video_entry_t *entry = lv_event_get_user_data(e);
	const app_desc_t *app = app_find("video");

	if (entry && app)
		app_activate(app, entry->path);
}

static void video_delete_cb(lv_event_t *e)
{
	video_page_t *page = lv_event_get_user_data(e);

	if (!page)
		return;
	free(page->entries);
	free(page);
}

static lv_obj_t *empty_page(lv_obj_t *content, const char *icon,
			    lv_color_t color, const char *title,
			    const char *caption)
{
	lv_obj_t *box = lv_obj_create(content);

	lv_obj_set_pos(box, 0, 24);
	lv_obj_set_size(box, SCREEN_W, CONTENT_H - 24);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
	ui_empty_state(box, icon, color, title, caption);
	return box;
}

static lv_obj_t *app_video_create(app_ctx_t *ctx)
{
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("视频", &content);
	lv_obj_t *list;
	lv_obj_t *note;
	lv_obj_t *label;
	video_page_t *page;
	DIR *dir;
	struct dirent *de;
	int count = 0;
	int i;

	(void)ctx;

	video_font_init();
	page = calloc(1, sizeof(*page));
	if (!page)
		return scr;
	lv_obj_add_event_cb(scr, video_delete_cb, LV_EVENT_DELETE, page);

	dir = opendir(HANDHELD_SD_PATH);
	if (!dir) {
		empty_page(content, UI_ICON_SD, color_hex(0xFF9F0A),
			   "未检测到 SD 卡", "插入 SD 卡后自动挂载");
		return scr;
	}

	page->entries = calloc(200, sizeof(*page->entries));
	if (!page->entries) {
		closedir(dir);
		empty_page(content, UI_ICON_SD, color_hex(0xFF9F0A),
			   "SD 卡读取失败", "请重新插拔 SD 卡");
		return scr;
	}

	while ((de = readdir(dir)) != NULL && count < 200) {
		video_entry_t *entry;
		struct stat st;

		if (!has_mp4_suffix(de->d_name))
			continue;

		entry = &page->entries[count];
		snprintf(entry->path, sizeof(entry->path), "%s/%s",
			 HANDHELD_SD_PATH, de->d_name);
		snprintf(entry->name, sizeof(entry->name), "%s", de->d_name);
		if (stat(entry->path, &st) != 0 || !S_ISREG(st.st_mode))
			continue;
		entry->size = (unsigned long long)st.st_size;
		count++;
	}
	closedir(dir);
	page->count = count;

	if (count == 0) {
		empty_page(content, UI_ICON_MOVIE, color_hex(0xA67CFF),
			   "没有找到 MP4 视频",
			   "请用 tools/convert-for-f1c100s.sh 转码后放入 SD 卡");
		return scr;
	}

	qsort(page->entries, count, sizeof(*page->entries),
	      video_entry_cmp);

	list = ui_glass_card(content, 24, 8, 976, count * 72 - 1,
			     CARD_RADIUS);
	for (i = 0; i < count; i++) {
		video_entry_t *entry = &page->entries[i];
		lv_obj_t *row;
		lv_obj_t *icon;
		lv_obj_t *name;
		lv_obj_t *size;
		char size_buf[32];

		if (i != 0)
			ui_separator(list, i * 72 - 1, 60, 900);

		row = lv_obj_create(list);
		lv_obj_set_pos(row, 0, i * 72);
		lv_obj_set_size(row, 976, 71);
		lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
		lv_obj_set_style_border_width(row, 0, 0);
		lv_obj_set_style_pad_all(row, 0, 0);
		lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
		lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
		lv_obj_add_event_cb(row, video_click_cb, LV_EVENT_CLICKED,
				    entry);
		click_input_mark(row);

		ui_icon_tile(row, UI_ICON_PLAY, color_hex(0xA67CFF), 40);
		icon = lv_obj_get_child(row, -1);
		lv_obj_align(icon, LV_ALIGN_LEFT_MID, 16, 0);

		name = lv_label_create(row);
		lv_obj_set_width(name, 720);
		lv_obj_set_style_text_font(name, &video_title_font, 0);
		lv_obj_set_style_text_color(name, theme_text(), 0);
		lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(name, entry->name);
		lv_obj_set_pos(name, 68, 6);

		format_size(size_buf, sizeof(size_buf), entry->size);
		size = lv_label_create(row);
		lv_obj_set_style_text_font(size, FONT_SECTION, 0);
		lv_obj_set_style_text_color(size, theme_text2(), 0);
		lv_label_set_text(size, size_buf);
		lv_obj_set_pos(size, 68, 40);

		label = lv_label_create(row);
		lv_obj_set_style_text_font(label, FONT_ICON, 0);
		lv_obj_set_style_text_color(label, theme_text3(), 0);
		lv_label_set_text(label, UI_ICON_CHEVRON);
		lv_obj_align(label, LV_ALIGN_RIGHT_MID, -20, 0);
	}

	note = lv_label_create(content);
	lv_obj_set_pos(note, 40, count * 72 + 24);
	lv_obj_set_style_text_font(note, FONT_SMALL, 0);
	lv_obj_set_style_text_color(note, theme_text3(), 0);
	lv_label_set_text(note,
			  "H.264 + AAC MP4 · 支持 1024×600 或 720p · 触摸进入");

	return scr;
}

const app_desc_t app_video_desc = {
	.id = "video",
	.name = "视频",
	.icon150 = &img_app_video_150,
	.kind = APP_TAKEOVER,
	.create = app_video_create,
};
