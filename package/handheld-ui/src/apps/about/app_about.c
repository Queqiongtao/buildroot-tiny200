#include <string.h>
#include <unistd.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>

#include "app.h"
#include "ui_common.h"
#include "ui_theme.h"

static lv_obj_t *app_about_create(app_ctx_t *ctx)
{
	(void)ctx;
	lv_obj_t *content;
	lv_obj_t *scr = ui_std_screen("关于", &content);
	struct utsname un;
	struct sysinfo si;
	struct statvfs vfs;
	char host[64] = "liulianpi";
	unsigned long long total_mb = 0, free_mb = 0, disk_mb = 0;
	lv_obj_t *card;
	lv_obj_t *img;
	lv_obj_t *label;
	lv_obj_t *group;
	lv_obj_t *footer;
	ui_row_t r;
	int y;

	if (uname(&un) != 0) {
		strcpy(un.release, "5.4.99");
		strcpy(un.sysname, "Linux");
	}
	if (sysinfo(&si) == 0) {
		total_mb = (unsigned long long)si.totalram * si.mem_unit /
			   (1024ULL * 1024ULL);
		free_mb = (unsigned long long)si.freeram * si.mem_unit /
			  (1024ULL * 1024ULL);
	}
	if (statvfs("/", &vfs) == 0)
		disk_mb = (unsigned long long)vfs.f_bavail * vfs.f_frsize /
			  (1024ULL * 1024ULL);
	(void)gethostname(host, sizeof(host) - 1);

	card = ui_glass_card(content, 24, 8, 976, 112, CARD_RADIUS);
	img = lv_image_create(card);
	lv_image_set_src(img, &img_device_80);
	lv_obj_set_pos(img, 22, 16);
	lv_obj_set_size(img, 80, 80);

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 14);
	lv_obj_set_style_text_font(label, FONT_TITLE, 0);
	lv_obj_set_style_text_color(label, theme_text(), 0);
	lv_label_set_text(label, "LiuLianPi 掌上终端");

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 50);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text2(), 0);
	lv_label_set_text(label, "F1C100s · 1024 × 600");

	label = lv_label_create(card);
	lv_obj_set_pos(label, 118, 72);
	lv_obj_set_style_text_font(label, FONT_SMALL, 0);
	lv_obj_set_style_text_color(label, theme_text3(), 0);
	lv_label_set_text(label, "LiuLianPi UI 1.0");

	y = 136;
	ui_section(content, y, "设备");
	group = ui_glass_card(content, 24, y + 24, 976, 4 * 64, CARD_RADIUS);
	r = ui_row(group, 0, 64, UI_ICON_COMPUTER, color_hex(0x4A9EFF),
		   "屏幕", "1024 × 600", false);
	ui_separator(group, 63, 60, 900);
	r = ui_row(group, 64, 64, UI_ICON_TOUCH, color_hex(0x4CD6E8),
		   "触摸", "GT911", false);
	ui_separator(group, 127, 60, 900);
	r = ui_row(group, 128, 64, UI_ICON_MEMORY, color_hex(0x8B7CFF),
		   "内存", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用 / %llu MB",
			      free_mb, total_mb);
	ui_separator(group, 191, 60, 900);
	r = ui_row(group, 192, 64, UI_ICON_SD, color_hex(0xFF9F0A),
		   "存储", "", false);
	lv_label_set_text_fmt(r.value, "%llu MB 可用", disk_mb);

	y = 432;
	ui_section(content, y, "系统");
	group = ui_glass_card(content, 24, y + 24, 976, 4 * 64, CARD_RADIUS);
	r = ui_row(group, 0, 64, UI_ICON_TERMINAL, color_hex(0x00C48C),
		   "内核", "", false);
	lv_label_set_text_fmt(r.value, "%s %s", un.sysname, un.release);
	ui_separator(group, 63, 60, 900);
	r = ui_row(group, 64, 64, UI_ICON_DEVICES, color_hex(0x4A9EFF),
		   "图形库", "LVGL 9.6.0", false);
	ui_separator(group, 127, 60, 900);
	r = ui_row(group, 128, 64, UI_ICON_HOME, color_hex(0x8E93A3),
		   "主机名", "", false);
	lv_label_set_text(r.value, host);
	ui_separator(group, 191, 60, 900);
	r = ui_row(group, 192, 64, UI_ICON_SETTINGS, color_hex(0x8B7CFF),
		   "版本", "LiuLianPi UI 1.0", false);

	footer = lv_label_create(content);
	lv_obj_set_style_text_font(footer, FONT_SMALL, 0);
	lv_obj_set_style_text_color(footer, theme_text3(), 0);
	lv_label_set_text(footer, "LiuLianPi · LVGL 9.6.0 · MiSans");
	lv_obj_align(footer, LV_ALIGN_TOP_MID, 0, 728);

	return scr;
}

const app_desc_t app_about_desc = {
	.id = "about",
	.name = "关于",
	.icon150 = &img_app_about_150,
	.kind = APP_PAGE,
	.create = app_about_create,
};
