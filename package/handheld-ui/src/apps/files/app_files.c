#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include "app.h"
#include "platform.h"
#include "ui_common.h"
#include "ui_nav.h"
#include "ui_theme.h"

#define FILES_MAX_ENTRIES 200
#define FILES_ROW_H 68
#define FILES_PATH_MAX 512

typedef enum {
	FILE_KIND_FOLDER,
	FILE_KIND_VIDEO,
	FILE_KIND_IMAGE,
	FILE_KIND_AUDIO,
	FILE_KIND_DOCUMENT,
	FILE_KIND_OTHER,
} file_kind_t;

typedef struct {
	char name[256];
	char ext[12];
	bool is_dir;
	file_kind_t kind;
	unsigned long long size;
} file_entry_t;

typedef struct files_page files_page_t;

struct files_page {
	char path[FILES_PATH_MAX];
	lv_obj_t *screen;
	lv_obj_t *content;
};

typedef struct {
	files_page_t *page;
	char path[FILES_PATH_MAX];
} files_row_t;

typedef struct {
	files_page_t *page;
	char path[FILES_PATH_MAX];
} files_nav_t;

static lv_font_t files_title_font;
static lv_font_t files_font;
static bool files_font_ready;
static files_page_t *files_current_page;

static void files_rebuild(files_page_t *page);
static void files_schedule_navigate(files_page_t *page, const char *path);

static void files_font_init(void)
{
	if (files_font_ready)
		return;
	/*
	 * MiSans covers the common UI subset; the full CJK fonts cover
	 * arbitrary Chinese file and directory names.
	 */
	files_title_font = ui_font_mi_24;
	files_title_font.fallback = &ui_font_cjk_a;
	files_font = ui_font_mi_18;
	files_font.fallback = &ui_font_cjk_a;
	files_font_ready = true;
}

static bool files_join(char *dst, size_t len, const char *dir,
		       const char *name)
{
	int n = snprintf(dst, len, "%s/%s", dir, name);

	return n > 0 && (size_t)n < len;
}

static const char *files_root(void)
{
	return HANDHELD_SD_PATH;
}

static bool files_is_root(const files_page_t *page)
{
	return !strcmp(page->path, files_root());
}

static void files_parent_path(char *path)
{
	size_t root_len = strlen(files_root());
	size_t len = strlen(path);
	char *slash;

	if (len <= root_len)
		return;
	slash = strrchr(path, '/');
	if (!slash || (size_t)(slash - path) < root_len) {
		snprintf(path, FILES_PATH_MAX, "%s", files_root());
		return;
	}
	*slash = '\0';
	if (strlen(path) < root_len)
		snprintf(path, FILES_PATH_MAX, "%s", files_root());
}

static bool files_has_ext(const char *ext, const char *const *list)
{
	unsigned int i;

	if (!ext[0])
		return false;
	for (i = 0; list[i]; i++) {
		if (!strcasecmp(ext, list[i]))
			return true;
	}
	return false;
}

static file_kind_t files_classify(const char *name, char *ext, size_t ext_len)
{
	static const char *const videos[] = {
		"mp4", "m4v", "mkv", "avi", "mov", "webm", "flv", "ts", NULL
	};
	static const char *const images[] = {
		"jpg", "jpeg", "png", "bmp", "gif", "webp", NULL
	};
	static const char *const audios[] = {
		"mp3", "aac", "flac", "wav", "ogg", "m4a", "opus", NULL
	};
	static const char *const documents[] = {
		"txt", "md", "pdf", "doc", "docx", "xls", "xlsx", "ppt",
		"pptx", "rtf", "csv", NULL
	};
	const char *dot;
	size_t i;

	ext[0] = '\0';
	dot = strrchr(name, '.');
	if (dot && dot != name && dot[1]) {
		for (i = 0; dot[i + 1] && i + 1 < ext_len; i++) {
			char c = dot[i + 1];

			if (c >= 'a' && c <= 'z')
				c -= 'a' - 'A';
			ext[i] = c;
		}
		ext[i] = '\0';
	}

	if (files_has_ext(ext, videos))
		return FILE_KIND_VIDEO;
	if (files_has_ext(ext, images))
		return FILE_KIND_IMAGE;
	if (files_has_ext(ext, audios))
		return FILE_KIND_AUDIO;
	if (files_has_ext(ext, documents))
		return FILE_KIND_DOCUMENT;
	return FILE_KIND_OTHER;
}

static void files_kind_info(file_kind_t kind, const char **icon,
			    lv_color_t *color, const char **label)
{
	switch (kind) {
	case FILE_KIND_FOLDER:
		*icon = UI_ICON_FOLDER;
		*color = color_hex(0x4A9EFF);
		*label = "文件夹";
		break;
	case FILE_KIND_VIDEO:
		*icon = UI_ICON_MOVIE;
		*color = color_hex(0xA67CFF);
		*label = "视频";
		break;
	case FILE_KIND_IMAGE:
		*icon = UI_ICON_IMAGE;
		*color = color_hex(0x30D158);
		*label = "图片";
		break;
	case FILE_KIND_AUDIO:
		*icon = UI_ICON_MUSIC;
		*color = color_hex(0xFF5C8A);
		*label = "音频";
		break;
	case FILE_KIND_DOCUMENT:
		*icon = UI_ICON_FILE;
		*color = color_hex(0xFF9F0A);
		*label = "文档";
		break;
	default:
		*icon = UI_ICON_FILE;
		*color = color_hex(0x8E93A3);
		*label = "文件";
		break;
	}
}

static int file_entry_cmp(const void *a, const void *b)
{
	const file_entry_t *ea = a;
	const file_entry_t *eb = b;

	if (ea->is_dir != eb->is_dir)
		return ea->is_dir ? -1 : 1;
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

static int files_read_entries(const char *path, file_entry_t **out)
{
	file_entry_t *entries;
	DIR *dir;
	struct dirent *de;
	int count = 0;

	*out = NULL;
	dir = opendir(path);
	if (!dir)
		return -1;
	entries = calloc(FILES_MAX_ENTRIES, sizeof(*entries));
	if (!entries) {
		closedir(dir);
		return -1;
	}

	while ((de = readdir(dir)) != NULL && count < FILES_MAX_ENTRIES) {
		file_entry_t *entry;
		char full[FILES_PATH_MAX];
		struct stat st;

		if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
			continue;
		if (!files_join(full, sizeof(full), path, de->d_name))
			continue;
		if (lstat(full, &st) < 0 || S_ISLNK(st.st_mode))
			continue;
		if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode))
			continue;

		entry = &entries[count];
		snprintf(entry->name, sizeof(entry->name), "%s", de->d_name);
		entry->is_dir = S_ISDIR(st.st_mode);
		entry->size = entry->is_dir ? 0 :
			(unsigned long long)st.st_size;
		entry->kind = entry->is_dir ? FILE_KIND_FOLDER :
			files_classify(entry->name, entry->ext,
				       sizeof(entry->ext));
		count++;
	}
	closedir(dir);

	qsort(entries, count, sizeof(*entries), file_entry_cmp);
	*out = entries;
	return count;
}

static void files_refresh_cb(lv_event_t *e);

static void files_path_bar(files_page_t *page)
{
	char text[FILES_PATH_MAX + 16];
	const char *root = files_root();
	size_t root_len = strlen(root);
	const char *rel = page->path;
	lv_obj_t *card;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *refresh;

	if (!strncmp(rel, root, root_len))
		rel += root_len;
	if (*rel == '/')
		rel++;
	if (*rel)
		snprintf(text, sizeof(text), "SD 卡 / %s", rel);
	else
		snprintf(text, sizeof(text), "SD 卡");

	card = ui_glass_card(page->content, 24, 8, 976, 48, 24);

	icon = lv_label_create(card);
	lv_obj_set_style_text_font(icon, FONT_ICON, 0);
	lv_obj_set_style_text_color(icon, theme_text2(), 0);
	lv_label_set_text(icon, files_is_root(page) ? UI_ICON_SD :
			  UI_ICON_FOLDER_OPEN);
	lv_obj_align(icon, LV_ALIGN_LEFT_MID, 20, 0);

	label = lv_label_create(card);
	lv_obj_set_pos(label, 56, 0);
	lv_obj_set_width(label, 804);
	lv_obj_set_style_text_font(label, &files_font, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
	lv_label_set_text(label, text);
	lv_obj_align(label, LV_ALIGN_LEFT_MID, 56, 0);

	refresh = ui_chip(card, 880, 6, 80, "刷新", false);
	lv_obj_add_flag(refresh, LV_OBJ_FLAG_CLICKABLE);
	click_input_mark(refresh);
	lv_obj_add_event_cb(refresh, files_refresh_cb, LV_EVENT_CLICKED, page);
}

static void files_storage_card(files_page_t *page,
			       const struct statvfs *vfs)
{
	char value[96];
	unsigned long long total = (unsigned long long)vfs->f_blocks *
				   vfs->f_frsize;
	unsigned long long freeb = (unsigned long long)vfs->f_bavail *
				   vfs->f_frsize;
	lv_obj_t *storage;
	lv_obj_t *icon;
	lv_obj_t *label;
	lv_obj_t *bar;
	int pct = total ? (int)((total - freeb) * 100 / total) : 0;

	storage = ui_glass_card(page->content, 24, 64, 976, 88, CARD_RADIUS);
	ui_icon_tile(storage, UI_ICON_SD, color_hex(0xFF9F0A), 32);
	icon = lv_obj_get_child(storage, -1);
	lv_obj_align(icon, LV_ALIGN_TOP_LEFT, 16, 12);

	label = lv_label_create(storage);
	lv_obj_set_pos(label, 60, 6);
	lv_obj_set_style_text_font(label, FONT_PRIMARY, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "SD 卡");

	label = lv_label_create(storage);
	lv_obj_set_pos(label, 60, 38);
	lv_obj_set_style_text_font(label, FONT_SECTION, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	snprintf(value, sizeof(value), "%llu MB 可用 / %llu MB",
		 freeb / (1024ULL * 1024ULL), total / (1024ULL * 1024ULL));
	lv_label_set_text(label, value);

	bar = lv_bar_create(storage);
	lv_obj_set_pos(bar, 60, 64);
	lv_obj_set_size(bar, 880, 6);
	lv_bar_set_range(bar, 0, 100);
	lv_bar_set_value(bar, pct, LV_ANIM_OFF);
	lv_obj_set_style_bg_color(bar, theme_glass_bottom(), LV_PART_MAIN);
	lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
	lv_obj_set_style_radius(bar, 3, LV_PART_MAIN);
	lv_obj_set_style_bg_color(bar, theme_accent(), LV_PART_INDICATOR);
	lv_obj_set_style_radius(bar, 3, LV_PART_INDICATOR);
}

static void files_empty_state(files_page_t *page, int top, const char *icon,
			      lv_color_t color, const char *title,
			      const char *caption)
{
	lv_obj_t *box = lv_obj_create(page->content);

	lv_obj_set_pos(box, 0, top);
	lv_obj_set_size(box, SCREEN_W, CONTENT_H - top);
	lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(box, 0, 0);
	lv_obj_set_style_pad_all(box, 0, 0);
	lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
	ui_empty_state(box, icon, color, title, caption);
}

static void files_row_delete_cb(lv_event_t *e)
{
	free(lv_event_get_user_data(e));
}

static void files_enter_cb(lv_event_t *e)
{
	files_row_t *row = lv_event_get_user_data(e);

	if (row && row->page)
		files_schedule_navigate(row->page, row->path);
}

static void files_row_add(files_page_t *page, lv_obj_t *list,
			  const file_entry_t *entry, int index)
{
	const char *icon;
	const char *label;
	lv_color_t color;
	char subtitle[48];
	char size_buf[32] = "";
	char full[FILES_PATH_MAX];
	lv_obj_t *row;
	lv_obj_t *name;
	lv_obj_t *sub;
	lv_obj_t *right;

	files_kind_info(entry->kind, &icon, &color, &label);
	if (entry->is_dir) {
		snprintf(subtitle, sizeof(subtitle), "%s", label);
	} else if (entry->ext[0]) {
		snprintf(subtitle, sizeof(subtitle), "%s · %s", label,
			 entry->ext);
		format_size(size_buf, sizeof(size_buf), entry->size);
	} else {
		snprintf(subtitle, sizeof(subtitle), "%s", label);
		format_size(size_buf, sizeof(size_buf), entry->size);
	}

	if (index != 0)
		ui_separator(list, index * FILES_ROW_H - 1, 60, 900);

	row = lv_obj_create(list);
	lv_obj_set_pos(row, 0, index * FILES_ROW_H);
	lv_obj_set_size(row, 976, FILES_ROW_H - 1);
	lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
	lv_obj_set_style_border_width(row, 0, 0);
	lv_obj_set_style_pad_all(row, 0, 0);
	lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);

	ui_icon_tile(row, icon, color, 32);
	right = lv_obj_get_child(row, -1);
	lv_obj_align(right, LV_ALIGN_LEFT_MID, 16, 0);

	name = lv_label_create(row);
	lv_obj_set_pos(name, 60, 8);
	lv_obj_set_width(name, 760);
	lv_obj_set_style_text_font(name, &files_title_font, 0);
	lv_obj_set_style_text_color(name, theme_text(), 0);
	lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
	lv_label_set_text(name, entry->name);

	sub = lv_label_create(row);
	lv_obj_set_pos(sub, 60, 38);
	lv_obj_set_width(sub, 760);
	lv_obj_set_style_text_font(sub, &files_font, 0);
	lv_obj_set_style_text_color(sub, theme_text2(), 0);
	lv_label_set_long_mode(sub, LV_LABEL_LONG_MODE_DOTS);
	lv_label_set_text(sub, subtitle);

	if (size_buf[0]) {
		right = lv_label_create(row);
		lv_obj_set_style_text_font(right, FONT_SECTION, 0);
		lv_obj_set_style_text_color(right, theme_text2(), 0);
		lv_label_set_text(right, size_buf);
		lv_obj_align(right, LV_ALIGN_RIGHT_MID, -16, 0);
	} else {
		right = lv_label_create(row);
		lv_obj_set_style_text_font(right, FONT_ICON, 0);
		lv_obj_set_style_text_color(right, theme_text3(), 0);
		lv_label_set_text(right, UI_ICON_CHEVRON);
		lv_obj_align(right, LV_ALIGN_RIGHT_MID, -20, 0);
	}

	if (entry->is_dir) {
		files_row_t *row_data = calloc(1, sizeof(*row_data));

		if (row_data && files_join(full, sizeof(full), page->path,
					    entry->name)) {
			row_data->page = page;
			snprintf(row_data->path, sizeof(row_data->path), "%s",
				 full);
			lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
			click_input_mark(row);
			lv_obj_add_event_cb(row, files_enter_cb,
					    LV_EVENT_CLICKED, row_data);
			lv_obj_add_event_cb(row, files_row_delete_cb,
					    LV_EVENT_DELETE, row_data);
		} else {
			free(row_data);
		}
	}
}

static void files_rebuild(files_page_t *page)
{
	file_entry_t *entries = NULL;
	struct statvfs vfs;
	bool root;
	bool mounted;
	int count;
	int list_y;
	int i;
	lv_obj_t *list;

	files_font_init();
	lv_obj_clean(page->content);

	root = files_is_root(page);
	mounted = statvfs(files_root(), &vfs) == 0;
	files_path_bar(page);

	if (!mounted) {
		files_empty_state(page, 64, UI_ICON_SD,
				  color_hex(0xFF9F0A), "未检测到 SD 卡",
				  "插入 SD 卡后自动挂载");
		return;
	}

	if (root)
		files_storage_card(page, &vfs);
	list_y = root ? 164 : 64;

	count = files_read_entries(page->path, &entries);
	if (count < 0) {
		files_empty_state(page, list_y, UI_ICON_SD,
				  color_hex(0xFF9F0A), "SD 卡读取失败",
				  "请重新插拔 SD 卡");
		return;
	}
	if (count == 0) {
		free(entries);
		files_empty_state(page, list_y, UI_ICON_FOLDER,
				  color_hex(0x4A9EFF), "无文件",
				  "拷贝文件到 SD 卡后刷新");
		return;
	}

	list = ui_glass_card(page->content, 24, list_y, 976,
			     count * FILES_ROW_H - 1, CARD_RADIUS);
	for (i = 0; i < count; i++)
		files_row_add(page, list, &entries[i], i);

	free(entries);
	lv_obj_scroll_to_y(page->content, 0, LV_ANIM_OFF);
}

/*
 * Rebuilding from the clicked row's event callback would delete the event
 * target.  Defer the rebuild until the LVGL event loop is done.
 */
static void files_async_navigate(void *arg)
{
	files_nav_t *nav = arg;

	if (files_current_page == nav->page) {
		if (nav->path[0])
			snprintf(nav->page->path, sizeof(nav->page->path), "%s",
				 nav->path);
		files_rebuild(nav->page);
	}
	free(nav);
}

static void files_schedule_navigate(files_page_t *page, const char *path)
{
	files_nav_t *nav;

	if (!page)
		return;
	nav = calloc(1, sizeof(*nav));
	if (!nav)
		return;
	nav->page = page;
	if (path)
		snprintf(nav->path, sizeof(nav->path), "%s", path);
	if (lv_async_call(files_async_navigate, nav) != LV_RESULT_OK)
		free(nav);
}

static void files_refresh_cb(lv_event_t *e)
{
	files_page_t *page = lv_event_get_user_data(e);

	files_schedule_navigate(page, NULL);
}

static void files_back_cb(lv_event_t *e)
{
	files_page_t *page = lv_event_get_user_data(e);

	if (!page || files_is_root(page)) {
		ui_nav_back();
		return;
	}
	files_parent_path(page->path);
	files_rebuild(page);
}

static void files_page_delete_cb(lv_event_t *e)
{
	files_page_t *page = lv_event_get_user_data(e);

	if (files_current_page == page)
		files_current_page = NULL;
	free(page);
}

static lv_obj_t *app_files_create(app_ctx_t *ctx)
{
	files_page_t *page;
	lv_obj_t *screen;
	lv_obj_t *content;

	(void)ctx;

	page = calloc(1, sizeof(*page));
	if (!page)
		return NULL;
	snprintf(page->path, sizeof(page->path), "%s", files_root());

	screen = ui_std_screen_with_back("文件", &content, files_back_cb, page);
	if (!screen) {
		free(page);
		return NULL;
	}
	page->screen = screen;
	page->content = content;
	files_current_page = page;
	lv_obj_add_event_cb(screen, files_page_delete_cb, LV_EVENT_DELETE,
			    page);
	files_rebuild(page);
	return screen;
}

const app_desc_t app_files_desc = {
	.id = "files",
	.name = "文件",
	.icon150 = &img_app_files_150,
	.kind = APP_PAGE,
	.create = app_files_create,
};
